/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
 *
 * This file is dual-licensed:
 *
 * - Under the GNU GPLv3 (or later) for builds that exclude Pro modules.
 * - Under the Serial Studio Commercial License for builds that include
 *   any Pro functionality.
 *
 * You must comply with the terms of one of these licenses, depending
 * on your use case.
 *
 * For GPL terms, see <https://www.gnu.org/licenses/gpl-3.0.html>
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

#include "FrameReader.h"

#include <chrono>
#include <cstring>
#include <utility>

#include "Core/Checksum.h"
#include "Core/IO/CanWire.h"
#include "Core/SSAssert.h"
#include "DataModel/NotificationCenter.h"
#include "Platform/AppPlatform.h"

//--------------------------------------------------------------------------------------------------
// Record batches
//--------------------------------------------------------------------------------------------------

static constexpr qsizetype kMaxRecordsPerChunk = 32768;

/**
 * @brief Counts the serialized bus frames in a chunk (spec 0132). Anything that is not a whole
 *        sequence of them within the split bound counts as one, so a truncated, malformed or
 *        reassembled chunk reaches the parser whole and never loses bytes.
 */
[[nodiscard]] static qsizetype countCanRecords(const QByteArray& chunk) noexcept
{
  const char* bytes    = chunk.constData();
  const qsizetype size = chunk.size();

  qsizetype offset  = 0;
  qsizetype records = 0;
  while (offset < size && records < kMaxRecordsPerChunk) {
    const qsizetype length = IO::CanWire::canRecordLength(bytes + offset, size - offset);
    if (length <= 0)
      return 1;

    offset += length;
    ++records;
  }

  return offset == size ? records : 1;
}

//--------------------------------------------------------------------------------------------------
// Constructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs a FrameReader with a 1 MiB scan buffer: pre-allocated frame-slot pool,
 *        best-effort resident pin against page faults. The drop-notify throttle starts armed
 *        so the first saturation defers its notification up to 5 s (the counters carry the
 *        truth), keeping the delimiter unit suite off NotificationCenter.
 */
IO::FrameReader::FrameReader(QObject* parent)
  : QObject(parent)
  , m_checksumLength(0)
  , m_bodyMask(0)
  , m_bodyValue(0)
  , m_headerMask(0)
  , m_headerValue(0)
  , m_fixedFrameLength(0)
  , m_finishAnchors{}
  , m_operationMode(SerialStudio::QuickPlot)
  , m_frameDetectionMode(SerialStudio::EndDelimiterOnly)
  , m_recordFraming(RecordFraming::None)
  , m_circularBuffer(1024 * 1024)
  , m_queue(65536)
  , m_capturedPoolHint(0)
  , m_bufferPinned(false)
  , m_bytesIn(0)
  , m_droppedFrames(0)
  , m_checksumErrors(0)
  , m_framesExtracted(0)
  , m_totalOverflowBytes(0)
  , m_lastDropNotify(CapturedData::SteadyClock::now())
  , m_lastOverflowLog()
  , m_lastChecksumLog()
{
  m_capturedPool.reserve(kCapturedPoolSize);
  for (int i = 0; i < kCapturedPoolSize; ++i)
    m_capturedPool.emplace_back(std::make_shared<CapturedData>());

  m_bufferPinned = Platform::AppPlatform::lockMemoryResident(
    m_circularBuffer.storage(), static_cast<size_t>(m_circularBuffer.capacity()));
}

/**
 * @brief Releases the scan-buffer pin so the lock quota returns before the buffer is freed.
 */
IO::FrameReader::~FrameReader()
{
  if (m_bufferPinned)
    Platform::AppPlatform::unlockMemoryResident(m_circularBuffer.storage(),
                                                static_cast<size_t>(m_circularBuffer.capacity()));
}

//--------------------------------------------------------------------------------------------------
// Diagnostic counters
//--------------------------------------------------------------------------------------------------

/**
 * @brief Zeroes the link-diagnostic counters. The reader is recreated on every connect and config
 *        change, so consumers must treat a decrease as a reset rather than a negative rate.
 */
void IO::FrameReader::resetDiagnosticCounters() noexcept
{
  m_bytesIn            = 0;
  m_droppedFrames      = 0;
  m_checksumErrors     = 0;
  m_framesExtracted    = 0;
  m_totalOverflowBytes = 0;
}

//--------------------------------------------------------------------------------------------------
// Data entry point
//--------------------------------------------------------------------------------------------------

/**
 * @brief Processes a chunk of received bytes and extracts complete frames. An out-of-range mode
 *        drops the chunk rather than muting the reader: the mode is owned by AppState and is
 *        re-applied on every reconfigure, so a reader that rewrote it would stay dead after the
 *        state it observed was already corrected.
 */
void IO::FrameReader::processData(const CapturedDataPtr& data)
{
  SS_ASSERT(m_operationMode >= SerialStudio::ProjectFile
              && m_operationMode <= SerialStudio::QuickPlot,
            return);
  SS_ASSERT(m_checksumLength >= 0, m_checksumLength = 0);

  if (!data || data->data.isEmpty())
    return;

  if (m_operationMode == SerialStudio::ConsoleOnly)
    return;

  m_bytesIn += static_cast<quint64>(data->data.size());

  bool framesEnqueued = false;

  if (m_operationMode == SerialStudio::ProjectFile
      && m_frameDetectionMode == SerialStudio::NoDelimiters) {
    const bool walk    = m_recordFraming == RecordFraming::CanFrames;
    const auto records = walk ? countCanRecords(data->data) : qsizetype(1);
    if (records > 1)
      framesEnqueued = enqueueRecords(data, records);
    else if (m_queue.try_enqueue(data)) [[likely]] {
      framesEnqueued = true;
      ++m_framesExtracted;
    }

    else
      noteDroppedFrame();
  }

  else {
    appendChunk(data);
    const auto overflow = m_circularBuffer.overflowCount();
    if (overflow > 0) [[unlikely]] {
      const auto now = CapturedData::SteadyClock::now();
      if (now - m_lastOverflowLog >= std::chrono::seconds(5)) {
        m_lastOverflowLog = now;
        qWarning() << "[FrameReader] Buffer overflow:" << overflow
                   << "bytes lost -- data rate exceeds processing capacity";
      }
      m_totalOverflowBytes += static_cast<quint64>(overflow);
      discardPendingBytes(overflow);
      m_circularBuffer.resetOverflowCount();
    }

    const auto initialSize = m_queue.size_approx();
    switch (m_operationMode) {
      case SerialStudio::QuickPlot:
        readEndDelimitedFrames();
        break;
      case SerialStudio::ProjectFile:
        switch (m_frameDetectionMode) {
          case SerialStudio::EndDelimiterOnly:
            readEndDelimitedFrames();
            break;
          case SerialStudio::StartDelimiterOnly:
            readStartDelimitedFrames();
            break;
          case SerialStudio::StartAndEndDelimiter:
            readStartEndDelimitedFrames();
            break;
          case SerialStudio::FixedLength:
            readFixedLengthFrames();
            break;
          default:
            break;
        }
        break;
      default:
        break;
    }

    framesEnqueued = (m_queue.size_approx() > initialSize);
  }

  if (framesEnqueued || m_queue.size_approx() > 0)
    Q_EMIT readyRead();
}

/**
 * @brief Appends a captured chunk and tracks its timing metadata.
 */
void IO::FrameReader::appendChunk(const CapturedDataPtr& data)
{
  SS_ASSERT(data, return);
  SS_ASSERT(!data->data.isEmpty(), return);

  // code-verify off
  // CircularBuffer is pre-sized SPSC; append is memcpy
  m_circularBuffer.append(data->data);
  // code-verify on

  PendingChunk chunk;
  chunk.chunk              = data;
  chunk.bytesRemaining     = data->data.size();
  chunk.nextFrameTimestamp = data->timestamp;
  chunk.frameStep          = std::max(std::chrono::nanoseconds(1), data->frameStep);
  // code-verify off
  // per-chunk timing record; deque only grows by 1 per chunk
  m_pendingChunks.push_back(std::move(chunk));
  // code-verify on
}

/**
 * @brief Drops timing-bookkeeping bytes for data lost to buffer overflow.
 */
void IO::FrameReader::discardPendingBytes(qsizetype size)
{
  if (size <= 0)
    return;

  while (size > 0 && !m_pendingChunks.empty()) {
    auto& chunk           = m_pendingChunks.front();
    const auto toConsume  = std::min(size, chunk.bytesRemaining);
    chunk.bytesRemaining -= toConsume;
    size                 -= toConsume;

    if (chunk.bytesRemaining == 0)
      m_pendingChunks.pop_front();
  }
}

/**
 * @brief Removes consumed bytes from the buffer and the pending-chunk tracker.
 */
void IO::FrameReader::consumeBytes(qsizetype size)
{
  if (size <= 0)
    return;

  m_circularBuffer.discard(size);
  discardPendingBytes(size);
}

//--------------------------------------------------------------------------------------------------
// Parameter setters
//--------------------------------------------------------------------------------------------------

/**
 * @brief Selects the checksum algorithm, caching the function and its output length so the
 *        per-frame validation never repeats the by-name map lookup.
 */
void IO::FrameReader::setChecksum(const QString& checksum)
{
  m_checksum      = checksum;
  const auto& map = IO::checksumFunctionMap();
  const auto it   = map.find(m_checksum);
  if (it != map.end()) {
    m_checksumFunc   = it.value();
    m_checksumLength = m_checksumFunc("", 0).size();
  } else {
    m_checksumFunc   = ChecksumFunc();
    m_checksumLength = 0;
  }
}

/**
 * @brief Configures the frame start delimiters and precomputes their KMP tables.
 */
void IO::FrameReader::setStartSequences(const QList<QByteArray>& starts)
{
  m_startSequences.clear();
  m_startSequenceLps.clear();

  for (const auto& s : starts) {
    if (s.isEmpty())
      continue;

    m_startSequences.append(s);
    m_startSequenceLps.append(m_circularBuffer.buildKMPTable(s));
  }

  SS_ASSERT(m_startSequences.size() == m_startSequenceLps.size(), {
    m_startSequences.clear();
    m_startSequenceLps.clear();
  });
}

/**
 * @brief Configures the frame end delimiters and precomputes their KMP tables.
 */
void IO::FrameReader::setFinishSequences(const QList<QByteArray>& finishes)
{
  m_finishSequences.clear();
  m_finishSequenceLps.clear();
  m_finishAnchors = {};

  for (const auto& f : finishes) {
    if (f.isEmpty())
      continue;

    m_finishSequences.append(f);
    m_finishSequenceLps.append(m_circularBuffer.buildKMPTable(f));
  }

  SS_ASSERT(m_finishSequences.size() == m_finishSequenceLps.size(), {
    m_finishSequences.clear();
    m_finishSequenceLps.clear();
  });

  if (!m_finishSequences.isEmpty())
    m_finishAnchors = m_circularBuffer.buildPatternAnchors(m_finishSequences);
}

/**
 * @brief Sets the operation mode and resets checksum state outside ProjectFile.
 */
void IO::FrameReader::setOperationMode(const SerialStudio::OperationMode mode)
{
  m_operationMode = mode;
  if (m_operationMode != SerialStudio::ProjectFile) {
    m_checksumLength = 0;
    m_checksumFunc   = ChecksumFunc();
    m_checksum       = QLatin1String("");
  }
}

/**
 * @brief Sets the Fixed Length frame size in bytes, checksum included. FrameConfigBuilder already
 *        repaired an unusable length to No Delimiters, so a non-positive one only parks the mode.
 */
void IO::FrameReader::setFixedLength(int length)
{
  m_fixedFrameLength = std::max(0, length);
}

/**
 * @brief Sets the Fixed Length byte rules: the first byte of a frame satisfies (b & headerMask) ==
 *        headerValue and every later payload byte (b & bodyMask) == bodyValue. A zero mask turns
 *        its rule off; values are normalised to their masks so the scans compare exactly.
 */
void IO::FrameReader::setByteRules(quint8 headerMask,
                                   quint8 headerValue,
                                   quint8 bodyMask,
                                   quint8 bodyValue)
{
  m_headerMask  = headerMask;
  m_headerValue = headerValue & headerMask;
  m_bodyMask    = bodyMask;
  m_bodyValue   = bodyValue & bodyMask;
}

/**
 * @brief Sets the frame detection mode (start/end/start+end/no delimiters/fixed length).
 */
void IO::FrameReader::setFrameDetectionMode(const SerialStudio::FrameDetection mode)
{
  m_frameDetectionMode = mode;
}

/**
 * @brief Sets how the No Delimiters lane cuts a chunk into frames (spec 0132). Like every other
 *        setter it is called before the reader is adopted, never on a live one.
 */
void IO::FrameReader::setRecordFraming(const RecordFraming framing)
{
  m_recordFraming = framing;
}

//--------------------------------------------------------------------------------------------------
// Frame detection
//--------------------------------------------------------------------------------------------------

/**
 * @brief Claims a free CapturedData slot (the pool holds its only reference) for in-place
 *        filling; falls back to a heap allocation when the queue backlog pins every slot.
 */
IO::CapturedData* IO::FrameReader::claimCapturedSlot(IO::CapturedDataPtr& ptr)
{
  const size_t n = m_capturedPool.size();
  SS_ASSERT_HOTPATH(n == static_cast<size_t>(kCapturedPoolSize));

  const size_t probes = std::min<size_t>(n, kMaxClaimProbes);
  for (size_t k = 0; k < probes; ++k) {
    const size_t idx      = (m_capturedPoolHint + k) % n;
    const auto& slotOwner = m_capturedPool[idx];
    if (slotOwner.use_count() != 1)
      continue;

    m_capturedPoolHint = idx;
    ptr                = CapturedDataPtr(slotOwner, slotOwner.get());
    return slotOwner.get();
  }

  auto heap = std::make_shared<CapturedData>();
  auto* raw = heap.get();
  ptr       = std::move(heap);
  return raw;
}

/**
 * @brief Stamps a filled slot with source timing and enqueues it, reporting queue overflow.
 */
void IO::FrameReader::enqueueCaptured(IO::CapturedDataPtr&& ptr,
                                      IO::CapturedData* cd,
                                      qsizetype frameEndPos)
{
  SS_ASSERT_HOTPATH(cd != nullptr);
  SS_ASSERT_HOTPATH(frameEndPos >= 0);

  cd->timestamp         = frameTimestamp(frameEndPos);
  cd->frameStep         = std::chrono::nanoseconds(1);
  cd->logicalFramesHint = 0;

  if (!m_queue.try_enqueue(std::move(ptr))) [[unlikely]]
    noteDroppedFrame();
  else
    ++m_framesExtracted;

  consumeBytes(frameEndPos);
}

/**
 * @brief Enqueues one pooled frame per bus frame of a chunk countCanRecords() found to hold
 *        @p records of them (spec 0132). Stamps derive from the driver's first stamp and step
 *        when its frame count matches the walk, else advance 1 ns, and never read the clock; a
 *        full queue counts each lost record as dropped. Returns whether any was enqueued.
 */
bool IO::FrameReader::enqueueRecords(const IO::CapturedDataPtr& data, const qsizetype records)
{
  SS_ASSERT(data != nullptr, return false);
  SS_ASSERT(records > 1 && records <= kMaxRecordsPerChunk, return false);

  const bool timed = data->logicalFramesHint == records;
  const auto step =
    timed ? std::max(std::chrono::nanoseconds(1), data->frameStep) : std::chrono::nanoseconds(1);
  const char* bytes = data->data.constData();
  const auto total  = data->data.size();
  qsizetype offset  = 0;
  bool enqueued     = false;
  for (qsizetype i = 0; i < records; ++i) {
    const qsizetype length = CanWire::canRecordLength(bytes + offset, total - offset);
    SS_ASSERT(length > 0, return enqueued);

    CapturedDataPtr ptr;
    CapturedData* cd = claimCapturedSlot(ptr);
    cd->data.resize(length);
    std::memcpy(cd->data.data(), bytes + offset, static_cast<size_t>(length));
    cd->timestamp          = data->timestamp + step * static_cast<std::chrono::nanoseconds::rep>(i);
    cd->frameStep          = std::chrono::nanoseconds(1);
    cd->logicalFramesHint  = 0;
    offset                += length;

    if (!m_queue.try_enqueue(std::move(ptr))) [[unlikely]] {
      noteDroppedFrame();
      continue;
    }

    enqueued = true;
    ++m_framesExtracted;
  }

  return enqueued;
}

/**
 * @brief Counts a dropped frame and posts a throttled saturation warning.
 */
void IO::FrameReader::noteDroppedFrame()
{
  ++m_droppedFrames;

  const auto now = CapturedData::SteadyClock::now();
  if (now - m_lastDropNotify < std::chrono::seconds(5)) [[likely]]
    return;

  m_lastDropNotify = now;
  qWarning() << "[FrameReader] Frame queue full -- frame dropped (total" << m_droppedFrames << ")";

  static auto& nc = DataModel::NotificationCenter::instance();
  QMetaObject::invokeMethod(
    &nc,
    "postWarning",
    Qt::QueuedConnection,
    Q_ARG(QString, QStringLiteral("FrameReader")),
    Q_ARG(QString, tr("Frames dropped")),
    Q_ARG(QString,
          tr("Data is arriving faster than Serial Studio can process it, and %1 frame(s) were "
             "dropped. Lower the data rate, or close widgets and recordings you don't need.")
            .arg(m_droppedFrames)));
}

/**
 * @brief Extracts frames terminated by an end delimiter from the buffer. An empty frame waits for
 *        its trailing checksum like any other: skipping what is buffered so far would leave the
 *        late checksum bytes to head, and corrupt, the next frame.
 */
void IO::FrameReader::readEndDelimitedFrames()
{
  SS_ASSERT(m_circularBuffer.capacity() > 0, return);
  SS_ASSERT(!m_finishSequences.isEmpty(), return);
  SS_ASSERT(m_operationMode == SerialStudio::QuickPlot
              || m_frameDetectionMode == SerialStudio::EndDelimiterOnly,
            return);

  constexpr int kMaxFramesPerCall = 32768;
  int iterations                  = 0;
  while (iterations < kMaxFramesPerCall) {
    ++iterations;

    int endIndex                = -1;
    const QByteArray* delimiter = nullptr;

    if (m_finishSequences.size() == 1) [[likely]] {
      endIndex  = m_circularBuffer.findPatternKMP(m_finishSequences[0], m_finishSequenceLps[0]);
      delimiter = &m_finishSequences[0];
    } else {
      const auto match = m_circularBuffer.findFirstOfPatterns(m_finishSequences, m_finishAnchors);
      if (match.position >= 0) {
        endIndex  = match.position;
        delimiter = &m_finishSequences[match.patternIndex];
      }
    }

    if (endIndex == -1)
      break;

    CapturedDataPtr ptr;
    CapturedData* cd = claimCapturedSlot(ptr);
    m_circularBuffer.peekRangeInto(0, endIndex, cd->data);

    const auto crcPosition = endIndex + delimiter->size();
    const auto frameEndPos = crcPosition + m_checksumLength;
    if (cd->data.isEmpty()) {
      if (m_circularBuffer.size() < frameEndPos)
        break;

      consumeBytes(frameEndPos);
      continue;
    }

    const auto result = checksum(cd->data, crcPosition);
    if (result == ValidationStatus::ChecksumIncomplete)
      break;

    if (result == ValidationStatus::FrameOk)
      enqueueCaptured(std::move(ptr), cd, frameEndPos);
    else
      consumeBytes(frameEndPos);
  }

  if (iterations >= kMaxFramesPerCall) [[unlikely]]
    qWarning() << "[FrameReader] Loop iteration limit reached in readEndDelimitedFrames";
}

/**
 * @brief Extracts frames bounded by consecutive start delimiters.
 */
void IO::FrameReader::readStartDelimitedFrames()
{
  SS_ASSERT(!m_startSequences.isEmpty(), return);
  SS_ASSERT(!m_startSequenceLps.isEmpty(), return);
  SS_ASSERT(m_circularBuffer.capacity() > 0, return);

  const auto& startSeq = m_startSequences[0];
  const auto& startLps = m_startSequenceLps[0];

  constexpr int kMaxFramesPerCall = 32768;
  int iterations                  = 0;
  while (iterations < kMaxFramesPerCall) {
    ++iterations;

    int startIndex = m_circularBuffer.findPatternKMP(startSeq, startLps);
    if (startIndex == -1)
      break;

    if (startIndex > 0)
      consumeBytes(startIndex);

    int nextStartIndex = m_circularBuffer.findPatternKMP(startSeq, startLps, startSeq.size());
    if (nextStartIndex == -1)
      break;

    qsizetype frameStart  = startSeq.size();
    qsizetype frameEndPos = nextStartIndex;
    qsizetype frameLength = frameEndPos - frameStart;

    if (frameLength <= 0) {
      consumeBytes(frameEndPos);
      continue;
    }

    const auto crcPosition = frameEndPos - m_checksumLength;
    if (crcPosition < frameStart) {
      consumeBytes(frameEndPos);
      continue;
    }

    CapturedDataPtr ptr;
    CapturedData* cd = claimCapturedSlot(ptr);
    m_circularBuffer.peekRangeInto(frameStart, frameLength - m_checksumLength, cd->data);
    if (cd->data.isEmpty()) {
      consumeBytes(frameEndPos);
      continue;
    }

    const auto result = checksum(cd->data, crcPosition);
    if (result == ValidationStatus::ChecksumIncomplete)
      break;

    if (result == ValidationStatus::FrameOk)
      enqueueCaptured(std::move(ptr), cd, frameEndPos);
    else
      consumeBytes(frameEndPos);
  }

  if (iterations >= kMaxFramesPerCall) [[unlikely]]
    qWarning() << "[FrameReader] Loop iteration limit reached in readStartDelimitedFrames";
}

/**
 * @brief Extracts frames bounded by matching start and end delimiters.
 */
void IO::FrameReader::readStartEndDelimitedFrames()
{
  SS_ASSERT(!m_startSequences.isEmpty(), return);
  SS_ASSERT(!m_startSequenceLps.isEmpty(), return);
  SS_ASSERT(!m_finishSequences.isEmpty(), return);
  SS_ASSERT(!m_finishSequenceLps.isEmpty(), return);

  const auto& startSeq  = m_startSequences[0];
  const auto& startLps  = m_startSequenceLps[0];
  const auto& finishSeq = m_finishSequences[0];
  const auto& finishLps = m_finishSequenceLps[0];

  constexpr int kMaxFramesPerCall = 32768;
  int iterations                  = 0;
  while (iterations < kMaxFramesPerCall) {
    ++iterations;

    int finishIndex = m_circularBuffer.findPatternKMP(finishSeq, finishLps);
    if (finishIndex == -1)
      break;

    int startIndex = m_circularBuffer.findPatternKMP(startSeq, startLps);
    if (startIndex == -1 || startIndex >= finishIndex) {
      consumeBytes(finishIndex + finishSeq.size());
      continue;
    }

    qsizetype frameStart  = startIndex + startSeq.size();
    qsizetype frameLength = finishIndex - frameStart;
    if (frameLength <= 0) {
      consumeBytes(finishIndex + finishSeq.size());
      continue;
    }

    const auto crcPosition = finishIndex + finishSeq.size();
    const auto frameEndPos = crcPosition + m_checksumLength;

    CapturedDataPtr ptr;
    CapturedData* cd = claimCapturedSlot(ptr);
    m_circularBuffer.peekRangeInto(frameStart, frameLength, cd->data);
    if (cd->data.isEmpty()) {
      consumeBytes(frameEndPos);
      continue;
    }

    const auto result = checksum(cd->data, crcPosition);
    if (result == ValidationStatus::ChecksumIncomplete)
      break;

    if (result == ValidationStatus::FrameOk)
      enqueueCaptured(std::move(ptr), cd, frameEndPos);
    else
      consumeBytes(frameEndPos);
  }

  if (iterations >= kMaxFramesPerCall) [[unlikely]]
    qWarning() << "[FrameReader] Loop iteration limit reached in readStartEndDelimitedFrames";
}

/**
 * @brief Extracts Fixed Length frames (spec 0103): the header rule aligns each candidate, the body
 *        rule rejects one at its first offending byte (which may be the next header), and a
 *        checksum error steps one byte when a header rule can resync, else a whole frame.
 */
void IO::FrameReader::readFixedLengthFrames()
{
  SS_ASSERT(m_circularBuffer.capacity() > m_fixedFrameLength, return);
  SS_ASSERT_HOTPATH(m_frameDetectionMode == SerialStudio::FixedLength);

  if (m_fixedFrameLength <= m_checksumLength) [[unlikely]] {
    consumeBytes(m_circularBuffer.size());
    return;
  }

  const qsizetype length  = m_fixedFrameLength;
  const qsizetype payload = length - m_checksumLength;

  constexpr int kMaxFramesPerCall = 32768;
  int iterations                  = 0;
  while (iterations < kMaxFramesPerCall) {
    ++iterations;

    if (!alignFixedLengthFrame(length))
      break;

    if (m_bodyMask != 0) {
      const int violation =
        m_circularBuffer.findMaskedMismatch(m_bodyMask, m_bodyValue, 1, payload);
      SS_ASSERT_HOTPATH(violation < payload);
      if (violation > 0) {
        consumeBytes(violation);
        continue;
      }
    }

    CapturedDataPtr ptr;
    CapturedData* cd = claimCapturedSlot(ptr);
    m_circularBuffer.peekRangeInto(0, payload, cd->data);
    SS_ASSERT_HOTPATH(cd->data.size() == payload);

    const auto result = checksum(cd->data, payload);
    if (result == ValidationStatus::ChecksumIncomplete) [[unlikely]]
      break;

    if (result == ValidationStatus::FrameOk)
      enqueueCaptured(std::move(ptr), cd, length);
    else
      consumeBytes(m_headerMask != 0 ? 1 : length);
  }

  if (iterations >= kMaxFramesPerCall) [[unlikely]]
    qWarning() << "[FrameReader] Loop iteration limit reached in readFixedLengthFrames";
}

/**
 * @brief Brings the next Fixed Length candidate to offset 0. With a header rule, the bytes before
 *        the first byte that can start a frame are dropped, and all of them when none can.
 *        Returns whether a whole frame is buffered at offset 0.
 */
bool IO::FrameReader::alignFixedLengthFrame(qsizetype length)
{
  SS_ASSERT_HOTPATH(length > 0);
  SS_ASSERT_HOTPATH(m_frameDetectionMode == SerialStudio::FixedLength);

  if (m_circularBuffer.size() < length)
    return false;

  if (m_headerMask == 0)
    return true;

  const int header = m_circularBuffer.findMaskedByte(m_headerMask, m_headerValue);
  SS_ASSERT(header < m_circularBuffer.size(), return false);
  if (header < 0) {
    consumeBytes(m_circularBuffer.size());
    return false;
  }

  consumeBytes(header);
  return m_circularBuffer.size() >= length;
}

//--------------------------------------------------------------------------------------------------
// Checksum validation
//--------------------------------------------------------------------------------------------------

/**
 * @brief Validates the checksum trailing the frame against the cached algorithm function, reading
 *        the received bytes into a reused member buffer to stay allocation-free. The mismatch dump
 *        is throttled to one every 5 s (a corrupt link would otherwise flood the console and the
 *        notification center); the failure counter carries the rate the log used to imply.
 */
IO::ValidationStatus IO::FrameReader::checksum(const QByteArray& frame, qsizetype crcPosition)
{
  SS_ASSERT(!frame.isEmpty(), return ValidationStatus::ChecksumError);
  SS_ASSERT(crcPosition >= 0, return ValidationStatus::ChecksumError);

  if (m_checksumLength == 0)
    return ValidationStatus::FrameOk;

  SS_ASSERT(m_checksumFunc, return ValidationStatus::ChecksumError);
  const auto bufferSize = m_circularBuffer.size();
  if (bufferSize < crcPosition + m_checksumLength)
    return ValidationStatus::ChecksumIncomplete;

  const auto calculated = m_checksumFunc(frame.constData(), static_cast<int>(frame.size()));
  m_circularBuffer.peekRangeInto(crcPosition, m_checksumLength, m_receivedChecksum);
  if (calculated == m_receivedChecksum)
    return ValidationStatus::FrameOk;

  ++m_checksumErrors;

  const auto now = CapturedData::SteadyClock::now();
  if (now - m_lastChecksumLog >= std::chrono::seconds(5)) {
    m_lastChecksumLog                       = now;
    static constexpr qsizetype kMaxLogBytes = 128;
    qWarning() << "\n"
               << m_checksum << "failed:\n"
               << "\t- Received:" << m_receivedChecksum.toHex(' ') << "\n"
               << "\t- Calculated:" << calculated.toHex(' ') << "\n"
               << "\t- Frame:" << frame.left(kMaxLogBytes).toHex(' ')
               << (frame.size() > kMaxLogBytes ? "...(truncated)" : "");
  }

  return ValidationStatus::ChecksumError;
}

//--------------------------------------------------------------------------------------------------
// Frame finalization
//--------------------------------------------------------------------------------------------------

/**
 * @brief Computes the source-derived timestamp for a frame ending at the given offset.
 */
IO::CapturedData::SteadyTimePoint IO::FrameReader::frameTimestamp(qsizetype endOffsetExclusive)
{
  if (m_pendingChunks.empty())
    return IO::CapturedData::SteadyClock::now();

  qsizetype offset = std::max<qsizetype>(0, endOffsetExclusive - 1);
  for (auto& chunk : m_pendingChunks) {
    if (offset < chunk.bytesRemaining) {
      const auto timestamp      = chunk.nextFrameTimestamp;
      chunk.nextFrameTimestamp += chunk.frameStep;
      return timestamp;
    }

    offset -= chunk.bytesRemaining;
  }

  auto& chunk               = m_pendingChunks.back();
  const auto stamp          = chunk.nextFrameTimestamp;
  chunk.nextFrameTimestamp += chunk.frameStep;
  return stamp;
}

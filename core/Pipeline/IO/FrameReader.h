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

#pragma once

#include <deque>
#include <memory>
#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QVector>
#include <vector>

#include "Core/Checksum.h"
#include "Core/CircularBuffer.h"
#include "Core/IO/FrameConfig.h"
#include "Core/IO/HAL_Driver.h"
#include "Core/SerialStudio.h"
#include "Core/ThirdParty/readerwriterqueue.h"

namespace IO {
/**
 * @brief Outcome of validating a candidate frame's checksum bytes.
 */
enum class ValidationStatus {
  FrameOk,
  ChecksumError,
  ChecksumIncomplete
};

/**
 * @brief Frame extractor for detecting and processing streamed data.
 */
class FrameReader : public QObject {
  Q_OBJECT

signals:
  void readyRead();

public:
  explicit FrameReader(QObject* parent = nullptr);
  ~FrameReader() override;

  inline void resetDroppedFrameCount() { m_droppedFrames = 0; }

  inline void resetOverflowCount() { m_circularBuffer.resetOverflowCount(); }

  inline qsizetype overflowCount() const { return m_circularBuffer.overflowCount(); }

  inline moodycamel::ReaderWriterQueue<IO::CapturedDataPtr>& queue() { return m_queue; }

  void resetDiagnosticCounters() noexcept;

  [[nodiscard]] inline quint64 bytesReceived() const noexcept { return m_bytesIn; }

  [[nodiscard]] inline quint64 droppedFrameCount() const noexcept { return m_droppedFrames; }

  [[nodiscard]] inline quint64 checksumErrorCount() const noexcept { return m_checksumErrors; }

  [[nodiscard]] inline quint64 framesExtracted() const noexcept { return m_framesExtracted; }

  [[nodiscard]] inline quint64 overflowBytes() const noexcept { return m_totalOverflowBytes; }

  [[nodiscard]] inline SerialStudio::OperationMode operationMode() const noexcept
  {
    return m_operationMode;
  }

public slots:
  void processData(const IO::CapturedDataPtr& data);

  void setFixedLength(int length);
  void setChecksum(const QString& checksum);
  void setStartSequences(const QList<QByteArray>& starts);
  void setByteRules(quint8 headerMask, quint8 headerValue, quint8 bodyMask, quint8 bodyValue);
  void setFinishSequences(const QList<QByteArray>& finishes);
  void setOperationMode(const SerialStudio::OperationMode mode);
  void setFrameDetectionMode(const SerialStudio::FrameDetection mode);
  void setRecordFraming(const RecordFraming framing);

private:
  struct PendingChunk {
    IO::CapturedDataPtr chunk;
    qsizetype bytesRemaining = 0;
    IO::CapturedData::SteadyTimePoint nextFrameTimestamp;
    std::chrono::nanoseconds frameStep = std::chrono::nanoseconds(1);
  };

  void appendChunk(const IO::CapturedDataPtr& data);
  void discardPendingBytes(qsizetype size);
  void consumeBytes(qsizetype size);

  void readEndDelimitedFrames();
  void readFixedLengthFrames();
  void readStartDelimitedFrames();
  void readStartEndDelimitedFrames();
  [[nodiscard]] bool alignFixedLengthFrame(qsizetype length);

  [[nodiscard]] IO::CapturedData* claimCapturedSlot(IO::CapturedDataPtr& ptr);
  void enqueueCaptured(IO::CapturedDataPtr&& ptr, IO::CapturedData* cd, qsizetype frameEndPos);
  [[nodiscard]] bool enqueueRecords(const IO::CapturedDataPtr& data, qsizetype records);
  void noteDroppedFrame();

  ValidationStatus checksum(const QByteArray& frame, qsizetype crcPosition);

  IO::CapturedData::SteadyTimePoint frameTimestamp(qsizetype endOffsetExclusive);

private:
  QString m_checksum;
  ChecksumFunc m_checksumFunc;
  QByteArray m_receivedChecksum;
  qsizetype m_checksumLength;

  quint8 m_bodyMask;
  quint8 m_bodyValue;
  quint8 m_headerMask;
  quint8 m_headerValue;
  qsizetype m_fixedFrameLength;

  QVector<QByteArray> m_startSequences;
  QVector<QByteArray> m_finishSequences;
  QVector<std::vector<int>> m_startSequenceLps;
  QVector<std::vector<int>> m_finishSequenceLps;
  CircularBuffer<QByteArray, char>::PatternAnchors m_finishAnchors;

  SerialStudio::OperationMode m_operationMode;
  SerialStudio::FrameDetection m_frameDetectionMode;
  RecordFraming m_recordFraming;
  CircularBuffer<QByteArray, char> m_circularBuffer;
  std::deque<PendingChunk> m_pendingChunks;
  moodycamel::ReaderWriterQueue<IO::CapturedDataPtr> m_queue;

  // Reused CapturedData slots: free when the pool holds the only reference (FIFO drain order)
  static constexpr int kCapturedPoolSize  = 4096;
  static constexpr size_t kMaxClaimProbes = 64;
  std::vector<std::shared_ptr<IO::CapturedData>> m_capturedPool;
  size_t m_capturedPoolHint;

  bool m_bufferPinned;
  quint64 m_bytesIn;
  quint64 m_droppedFrames;
  quint64 m_checksumErrors;
  quint64 m_framesExtracted;
  quint64 m_totalOverflowBytes;
  IO::CapturedData::SteadyTimePoint m_lastDropNotify;
  IO::CapturedData::SteadyTimePoint m_lastOverflowLog;
  IO::CapturedData::SteadyTimePoint m_lastChecksumLog;
};
}  // namespace IO

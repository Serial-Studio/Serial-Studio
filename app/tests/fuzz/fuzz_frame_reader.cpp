/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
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

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtLogging>

#include "Core/Checksum.h"
#include "Core/IO/CanWire.h"
#include "Core/IO/FrameConfig.h"
#include "Core/IO/FrameConfigBuilder.h"
#include "IO/FrameReader.h"

/**
 * @brief Longest stream one input may carry. It keeps the frame queue far from full, so the
 *        dropped-frame path and its notification singleton stay out of the harness.
 */
static constexpr size_t kMaxStreamBytes = 4096;

/**
 * @brief Read position over the input; a read past the end yields zeros.
 */
struct Cursor {
  const uint8_t* data;
  size_t size;
  size_t pos;
};

/**
 * @brief Next input byte, or zero once the input is spent.
 */
static quint8 nextByte(Cursor& cursor)
{
  if (cursor.pos >= cursor.size)
    return 0;

  return cursor.data[cursor.pos++];
}

/**
 * @brief Next @p count input bytes, fewer when the input runs out.
 */
static QByteArray takeBytes(Cursor& cursor, size_t count)
{
  const size_t available = cursor.size - cursor.pos;
  const size_t taken     = std::min(count, available);
  const QByteArray bytes(reinterpret_cast<const char*>(cursor.data + cursor.pos),
                         static_cast<qsizetype>(taken));
  cursor.pos += taken;
  return bytes;
}

/**
 * @brief Drops warnings and passes everything else to stderr. A fresh reader has never logged, so
 *        its five-second throttle lets the first checksum mismatch of every input through, and
 *        random streams mismatch nearly always: the fuzz log would be nothing else.
 */
static void quietWarnings(QtMsgType type, const QMessageLogContext&, const QString& message)
{
  if (type != QtWarningMsg)
    std::fprintf(stderr, "%s\n", qPrintable(message));
}

/**
 * @brief Picks the checksum whose name hashes (top byte of FNV-1a) nearest the selector; the
 *        list's empty name is "no checksum". Keyed on the name, so an algorithm added later
 *        leaves the checksum seeds on the algorithm they were computed for.
 */
static QString pickChecksum(quint8 selector)
{
  QString best;
  int best_distance = 256;
  for (const auto& name : IO::availableChecksums()) {
    quint32 hash = 2166136261u;
    for (const char byte : name.toUtf8())
      hash = (hash ^ static_cast<quint8>(byte)) * 16777619u;

    const int distance = static_cast<int>(hash >> 24) ^ selector;
    if (distance >= best_distance)
      continue;

    best          = name;
    best_distance = distance;
  }

  return best;
}

/**
 * @brief Reads a frame configuration from the input header. One finish sequence at most: with
 *        several, one being a prefix of another makes the cut depend on what has arrived so far,
 *        which is a property of the delimiters and not a reader defect. Quick Plot never carries
 *        a checksum and always has a line terminator, as the application configures it.
 */
static IO::FrameConfig readConfig(Cursor& cursor)
{
  IO::FrameConfig cfg;
  cfg.operationMode  = (nextByte(cursor) % 2) ? SerialStudio::QuickPlot : SerialStudio::ProjectFile;
  cfg.frameDetection = static_cast<SerialStudio::FrameDetection>(nextByte(cursor) % 5);

  cfg.checksumAlgorithm = pickChecksum(nextByte(cursor));

  const QByteArray start  = takeBytes(cursor, nextByte(cursor) % 5);
  const QByteArray finish = takeBytes(cursor, nextByte(cursor) % 5);
  cfg.startSequences      = start.isEmpty() ? QList<QByteArray>() : QList<QByteArray>({start});
  cfg.finishSequences     = finish.isEmpty() ? QList<QByteArray>() : QList<QByteArray>({finish});

  cfg.fixedFrameLength = nextByte(cursor) % 64;
  cfg.headerMask       = nextByte(cursor);
  cfg.headerValue      = nextByte(cursor);
  cfg.bodyMask         = nextByte(cursor);
  cfg.bodyValue        = nextByte(cursor);

  if (cfg.operationMode == SerialStudio::QuickPlot) {
    cfg.checksumAlgorithm.clear();
    if (cfg.finishSequences.isEmpty())
      cfg.finishSequences = {QByteArray("\n")};
  }

  return cfg;
}

/**
 * @brief Applies a configuration the way the application does: the detection mode goes through
 *        the same repair that keeps a reader from waiting on delimiters it was never given, and
 *        the checksum is set after the operation mode, which would otherwise clear it.
 */
static void configure(IO::FrameReader& reader, const IO::FrameConfig& cfg)
{
  reader.setOperationMode(cfg.operationMode);
  reader.setFrameDetectionMode(IO::FrameConfigBuilder::repairedDetection(cfg));
  reader.setRecordFraming(cfg.recordFraming);
  reader.setStartSequences(cfg.startSequences);
  reader.setFinishSequences(cfg.finishSequences);
  reader.setFixedLength(cfg.fixedFrameLength);
  reader.setByteRules(cfg.headerMask, cfg.headerValue, cfg.bodyMask, cfg.bodyValue);
  reader.setChecksum(cfg.checksumAlgorithm);
}

/**
 * @brief Feeds @p stream in chunks of @p chunk bytes with fixed timestamps, so a seed replays
 *        identically, and returns every frame the reader extracted in order.
 */
static QList<QByteArray> extract(const IO::FrameConfig& cfg,
                                 const QByteArray& stream,
                                 qsizetype chunk)
{
  IO::FrameReader reader;
  configure(reader, cfg);

  const IO::CapturedData::SteadyTimePoint epoch;
  for (qsizetype offset = 0; offset < stream.size(); offset += chunk) {
    const auto stamp = epoch + std::chrono::nanoseconds(offset + 1);
    reader.processData(IO::makeCapturedData(stream.mid(offset, chunk), stamp));
  }

  QList<QByteArray> frames;
  IO::CapturedDataPtr item;
  while (reader.queue().try_dequeue(item))
    frames.append(item->data);

  return frames;
}

/**
 * @brief Feeds @p stream as one chunk to a CAN-framed No Delimiters reader (spec 0132). However
 *        the chunk is cut, the frames must add up to the stream, byte for byte, and a chunk cut
 *        into several must hold nothing but whole bus frames.
 */
static void checkCanFraming(const QByteArray& stream)
{
  IO::FrameConfig cfg;
  cfg.operationMode  = SerialStudio::ProjectFile;
  cfg.frameDetection = SerialStudio::NoDelimiters;
  cfg.recordFraming  = IO::RecordFraming::CanFrames;

  const auto frames = extract(cfg, stream, stream.size());
  if (frames.join() != stream)
    std::abort();

  for (const auto& frame : frames)
    if (frames.size() > 1
        && IO::CanWire::canRecordLength(frame.constData(), frame.size()) != frame.size())
      std::abort();
}

/**
 * @brief Drives frame extraction with a device-chosen stream under an input-chosen configuration
 *        (spec 0131 R1, R5, R10). The stream is extracted once whole and once in small chunks by
 *        two fresh readers, and the frames must match: a serial port hands over bytes in
 *        arbitrary pieces, so a frame that survives only one way of cutting the stream is a
 *        frame lost in the field. No Delimiters mode is exempt, since there a chunk IS a frame;
 *        its inputs check the CAN record walk instead.
 */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  static const auto s_previous_handler = qInstallMessageHandler(quietWarnings);
  (void)s_previous_handler;

  Cursor cursor{data, size, 0};
  const IO::FrameConfig cfg = readConfig(cursor);
  const qsizetype chunk     = 1 + (nextByte(cursor) % 16);
  const QByteArray stream   = takeBytes(cursor, kMaxStreamBytes);
  if (stream.isEmpty())
    return 0;

  const auto detection = IO::FrameConfigBuilder::repairedDetection(cfg);
  const bool project   = cfg.operationMode == SerialStudio::ProjectFile;
  const auto whole     = extract(cfg, stream, stream.size());
  const auto split     = extract(cfg, stream, chunk);
  if (project && detection == SerialStudio::NoDelimiters) {
    checkCanFraming(stream);
    return 0;
  }

  if (whole != split)
    std::abort();

  return 0;
}

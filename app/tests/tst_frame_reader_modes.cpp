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

#include <chrono>
#include <QByteArray>
#include <QCoreApplication>
#include <QList>
#include <QSignalSpy>
#include <QString>
#include <QTest>

#include "Core/Bus/Messages.h"
#include "Core/Checksum.h"
#include "Core/DataModel/Frame.h"
#include "Core/IO/CanWire.h"
#include "Core/IO/FrameConfigBuilder.h"
#include "IO/FrameReader.h"

// Companion to tst_frame_delimiters: that suite pins delimiter scanning and the CRC-16 end
// delimited checksum path, so nothing here repeats it. What is covered instead is the product of
// checksum validation with the start-delimited and start+end detection modes, checksum widths
// other than two bytes, the zero-length frame branches, the NoDelimiters raw-chunk fast lane, the
// mode/checksum coupling in setOperationMode(), multi-chunk frame timestamps, and the captured
// slot pool's heap fallback. Every test builds its own reader on the calling thread, matching the
// production main-thread contract.

using SteadyClock     = IO::CapturedData::SteadyClock;
using SteadyTimePoint = IO::CapturedData::SteadyTimePoint;

//--------------------------------------------------------------------------------------------------
// Helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Wraps bytes as a driver capture, which is where a frame's timestamp is owned.
 */
static IO::CapturedDataPtr capture(const QByteArray& bytes,
                                   SteadyTimePoint stamp         = SteadyClock::now(),
                                   std::chrono::nanoseconds step = std::chrono::nanoseconds(1))
{
  return IO::makeCapturedData(bytes, stamp, step);
}

/**
 * @brief Drains every frame the reader has queued, in FIFO order.
 */
static QList<QByteArray> drainFrames(IO::FrameReader& reader)
{
  QList<QByteArray> frames;
  IO::CapturedDataPtr item;
  while (reader.queue().try_dequeue(item))
    frames.append(item->data);

  return frames;
}

/**
 * @brief Drains the queued captures themselves, so a test can inspect their timestamps.
 */
static QList<IO::CapturedDataPtr> drainCaptures(IO::FrameReader& reader)
{
  QList<IO::CapturedDataPtr> items;
  IO::CapturedDataPtr item;
  while (reader.queue().try_dequeue(item))
    items.append(item);

  return items;
}

/**
 * @brief Returns the nanoseconds from @p from to @p to, so a failed comparison prints both values.
 */
static qint64 nanosBetween(SteadyTimePoint from, SteadyTimePoint to)
{
  return qint64(std::chrono::duration_cast<std::chrono::nanoseconds>(to - from).count());
}

/**
 * @brief Serializes one bus frame with the CAN driver's own serializer and a recognisable payload.
 */
static QByteArray canRecord(quint32 id, bool extended, int payloadSize)
{
  return IO::CanWire::serializeFrame(
    id, extended, QByteArray(payloadSize, char(0x10 + (id & 0x0F))));
}

/**
 * @brief ProjectFile mode is the only one that validates checksums, so the checksum must be set
 *        after the operation mode: leaving ProjectFile clears the cached algorithm.
 */
static void configureProject(IO::FrameReader& reader,
                             SerialStudio::FrameDetection detection,
                             const QList<QByteArray>& starts,
                             const QList<QByteArray>& finishes,
                             const QString& checksum = QString())
{
  reader.setOperationMode(SerialStudio::ProjectFile);
  reader.setFrameDetectionMode(detection);
  reader.setStartSequences(starts);
  reader.setFinishSequences(finishes);
  reader.setChecksum(checksum);
}

/**
 * @brief Configures a Fixed Length ProjectFile reader; the checksum goes last for the same reason
 *        as in configureProject().
 */
static void configureFixed(IO::FrameReader& reader,
                           int length,
                           quint8 headerMask       = 0,
                           quint8 headerValue      = 0,
                           quint8 bodyMask         = 0,
                           quint8 bodyValue        = 0,
                           const QString& checksum = QString())
{
  reader.setOperationMode(SerialStudio::ProjectFile);
  reader.setFrameDetectionMode(SerialStudio::FixedLength);
  reader.setFixedLength(length);
  reader.setByteRules(headerMask, headerValue, bodyMask, bodyValue);
  reader.setChecksum(checksum);
}

/**
 * @brief A 3-byte payload (high bit set only on the first byte) whose CRC-16 trailer has the
 *        high bit @p wantHighBit on its second byte, found by varying the last payload byte.
 */
static QByteArray payloadWithTrailer(bool wantHighBit)
{
  for (int last = 1; last < 0x80; ++last) {
    const QByteArray payload = QByteArray("\x81\x11", 2) + char(last);
    const auto trailer       = IO::checksum(QStringLiteral("CRC-16"), payload);
    if (((static_cast<quint8>(trailer.at(1)) & 0x80) != 0) == wantHighBit)
      return payload;
  }

  return QByteArray();
}

/**
 * @brief Produces a trailer that is guaranteed to differ from the real one without ever spelling a
 *        delimiter byte, so a corrupted frame is rejected by the checksum and not by the scan.
 */
static QByteArray corruptTrailer(const QByteArray& trailer)
{
  QByteArray bad = trailer;
  bad[0]         = (trailer.at(0) == char(0x01)) ? char(0x02) : char(0x01);
  return bad;
}

/**
 * @brief Start-delimited framing carries the checksum immediately before the next start sequence,
 *        so a two-byte trailer can only be mistaken for a three-byte delimiter if it spells one:
 *        with "<S>" that is arithmetically impossible, which keeps these tests deterministic.
 */
static const QByteArray kStartSeq = QByteArray("<S>");

/**
 * @brief Checksum validation across the frame-detection modes, checksum widths, degenerate frame
 *        geometries, mode transitions, chunk-spanning timestamps, and slot-pool exhaustion.
 */
class TstFrameReaderModes : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();

  void startDelimitedValidChecksumIsAccepted();
  void startDelimitedInvalidChecksumDropsTheFrame();
  void startDelimitedFrameWaitsForTheNextStartDelimiter();
  void startDelimitedChecksumWiderThanTheFrameIsDiscarded();

  void startEndDelimitedChecksumIsValidated_data();
  void startEndDelimitedChecksumIsValidated();
  void startEndDelimitedIncompleteChecksumWaitsForMoreBytes();
  void startEndDelimiterWithoutAnyStartDiscardsBytes();

  void checksumAlgorithmWidths_data();
  void checksumAlgorithmWidths();
  void unknownChecksumNameDisablesValidation();

  void backToBackStartDelimitersYieldNoFrame();
  void adjacentStartAndEndDelimitersYieldNoFrame();
  void endDelimitedEmptyFrameSplitBeforeItsChecksumKeepsTheNextFrame();

  void noDelimiterModeCountsDroppedFramesWhenSaturated();
  void canFramedReaderSplitsABurstIntoOneFramePerRecord();
  void canFramedReaderKeepsMixedFormatsAndFdLengthsIntact();
  void canSourceConfigurationReplaysAnArchivedChunkLikeTheLiveRun();
  void canFramedReaderKeepsAMalformedChunkWhole();
  void readerWithoutRecordFramingKeepsACanShapedChunkWhole();
  void canFramedReaderCountsEachDroppedRecordWhenSaturated();
  void nullAndEmptyCapturesAreIgnored();

  void leavingProjectFileClearsTheChecksum();
  void checksumSetAfterTheModeIsHonouredInQuickPlot();

  void quickPlotIgnoresTheFrameDetectionMode_data();
  void quickPlotIgnoresTheFrameDetectionMode();

  void frameTimestampComesFromTheChunkHoldingTheLastByte();
  void frameTimestampsFollowSuccessiveProcessDataCalls();

  void heapFallbackKeepsFramesIntactWhenThePoolIsExhausted();

  void fixedLengthCutsTheStreamAtTheLength();
  void fixedLengthFrameSplitAcrossChunksWaits();
  void fixedLengthOfOneYieldsEveryByte();
  void fixedLengthHeaderRuleSkipsLeadingGarbage();
  void fixedLengthBodyRuleViolationResyncsToTheNextHeader();
  void fixedLengthChecksumIsAcceptedAndStripped();
  void fixedLengthChecksumByteIsExemptFromTheBodyRule();
  void fixedLengthBadChecksumWithHeaderRuleResyncs();
  void fixedLengthBadChecksumWithoutHeaderRuleDropsTheFrame();
  void fixedLengthIncompleteChecksumWaitsForMoreBytes();
  void fixedLengthChecksumWiderThanTheFrameIsDiscarded();
  void fixedLengthTimestampComesFromTheChunkHoldingTheLastByte();
  void fixedLengthWithoutALengthRepairsToNoDelimiters();
  void startAndEndWithoutAnEndDelimiterRepairsToStartOnly();
};

/**
 * @brief Pins the settings scope: the dropped-frame path lazily builds the notification center,
 *        whose constructor reads QSettings. A test-only identity keeps that away from the
 *        application's own configuration.
 */
void TstFrameReaderModes::initTestCase()
{
  QCoreApplication::setOrganizationName(QStringLiteral("SerialStudioTests"));
  QCoreApplication::setApplicationName(QStringLiteral("tst_frame_reader_modes"));
}

//--------------------------------------------------------------------------------------------------
// Start-delimited framing with a checksum
//--------------------------------------------------------------------------------------------------

/**
 * @brief In start-delimited framing the trailer sits between the payload and the next start
 *        sequence, so the reader must exclude it from the frame it publishes.
 */
void TstFrameReaderModes::startDelimitedValidChecksumIsAccepted()
{
  IO::FrameReader reader;
  configureProject(
    reader, SerialStudio::StartDelimiterOnly, {kStartSeq}, {}, QStringLiteral("CRC-16"));

  const QByteArray one = QByteArray("one");
  const QByteArray two = QByteArray("two");
  reader.processData(capture(kStartSeq + one + IO::checksum(QStringLiteral("CRC-16"), one)
                             + kStartSeq + two + IO::checksum(QStringLiteral("CRC-16"), two)
                             + kStartSeq));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({one, two}));
  QCOMPARE(reader.framesExtracted(), quint64(2));
  QCOMPARE(reader.checksumErrorCount(), quint64(0));
}

/**
 * @brief A bad trailer must consume the whole frame rather than resynchronising on the delimiter,
 *        so the next well-formed frame still lands.
 */
void TstFrameReaderModes::startDelimitedInvalidChecksumDropsTheFrame()
{
  IO::FrameReader reader;
  configureProject(
    reader, SerialStudio::StartDelimiterOnly, {kStartSeq}, {}, QStringLiteral("CRC-16"));

  const QByteArray bad  = QByteArray("bad");
  const QByteArray good = QByteArray("good");
  reader.processData(
    capture(kStartSeq + bad + corruptTrailer(IO::checksum(QStringLiteral("CRC-16"), bad))
            + kStartSeq + good + IO::checksum(QStringLiteral("CRC-16"), good) + kStartSeq));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({good}));
  QCOMPARE(reader.checksumErrorCount(), quint64(1));
  QCOMPARE(reader.framesExtracted(), quint64(1));
}

/**
 * @brief ChecksumIncomplete is unreachable here: the frame end is the next start sequence, so by
 *        the time the geometry is known the trailer has already arrived. The wait therefore
 *        happens one step earlier, on the missing delimiter, and must not lose the buffered bytes.
 */
void TstFrameReaderModes::startDelimitedFrameWaitsForTheNextStartDelimiter()
{
  IO::FrameReader reader;
  configureProject(
    reader, SerialStudio::StartDelimiterOnly, {kStartSeq}, {}, QStringLiteral("CRC-16"));

  const QByteArray payload = QByteArray("waiting");
  reader.processData(
    capture(kStartSeq + payload + IO::checksum(QStringLiteral("CRC-16"), payload)));
  QVERIFY(drainFrames(reader).isEmpty());
  QCOMPARE(reader.checksumErrorCount(), quint64(0));

  reader.processData(capture(kStartSeq));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({payload}));
  QCOMPARE(reader.framesExtracted(), quint64(1));
}

/**
 * @brief When two start sequences are closer together than the trailer is wide the checksum would
 *        begin before the payload does, so the candidate is discarded instead of read backwards.
 */
void TstFrameReaderModes::startDelimitedChecksumWiderThanTheFrameIsDiscarded()
{
  IO::FrameReader reader;
  configureProject(
    reader, SerialStudio::StartDelimiterOnly, {kStartSeq}, {}, QStringLiteral("CRC-16"));

  const QByteArray payload = QByteArray("ok");
  reader.processData(capture(kStartSeq + QByteArray("X") + kStartSeq + payload
                             + IO::checksum(QStringLiteral("CRC-16"), payload) + kStartSeq));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({payload}));
  QCOMPARE(reader.framesExtracted(), quint64(1));
  QCOMPARE(reader.checksumErrorCount(), quint64(0));
}

//--------------------------------------------------------------------------------------------------
// Start+end delimited framing with a checksum
//--------------------------------------------------------------------------------------------------

void TstFrameReaderModes::startEndDelimitedChecksumIsValidated_data()
{
  QTest::addColumn<QString>("algorithm");

  QTest::newRow("one byte") << QStringLiteral("XOR-8");
  QTest::newRow("two bytes") << QStringLiteral("CRC-16");
  QTest::newRow("four bytes") << QStringLiteral("CRC-32");
  QTest::newRow("four bytes, sum based") << QStringLiteral("Adler-32");
}

/**
 * @brief With both delimiters configured the trailer follows the end sequence, so the checksum
 *        window is offset from the frame body by the delimiter width at every checksum size.
 */
void TstFrameReaderModes::startEndDelimitedChecksumIsValidated()
{
  QFETCH(QString, algorithm);

  IO::FrameReader reader;
  configureProject(
    reader, SerialStudio::StartAndEndDelimiter, {QByteArray("/*")}, {QByteArray("*/")}, algorithm);

  const QByteArray good = QByteArray("abc");
  reader.processData(
    capture(QByteArray("/*") + good + QByteArray("*/") + IO::checksum(algorithm, good)));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({good}));
  QCOMPARE(reader.checksumErrorCount(), quint64(0));

  const QByteArray bad = QByteArray("def");
  reader.processData(capture(QByteArray("/*") + bad + QByteArray("*/")
                             + corruptTrailer(IO::checksum(algorithm, bad))));
  QVERIFY(drainFrames(reader).isEmpty());
  QCOMPARE(reader.checksumErrorCount(), quint64(1));
  QCOMPARE(reader.framesExtracted(), quint64(1));
}

/**
 * @brief A trailer that arrives one byte at a time must leave the frame buffered rather than
 *        failing validation against the bytes that happen to be present.
 */
void TstFrameReaderModes::startEndDelimitedIncompleteChecksumWaitsForMoreBytes()
{
  IO::FrameReader reader;
  configureProject(reader,
                   SerialStudio::StartAndEndDelimiter,
                   {QByteArray("/*")},
                   {QByteArray("*/")},
                   QStringLiteral("CRC-32"));

  const QByteArray payload = QByteArray("abc");
  const QByteArray trailer = IO::checksum(QStringLiteral("CRC-32"), payload);
  QCOMPARE(trailer.size(), qsizetype(4));

  reader.processData(capture(QByteArray("/*") + payload + QByteArray("*/")));
  QVERIFY(drainFrames(reader).isEmpty());

  for (qsizetype i = 0; i < trailer.size() - 1; ++i) {
    reader.processData(capture(trailer.mid(i, 1)));
    QVERIFY(drainFrames(reader).isEmpty());
    QCOMPARE(reader.checksumErrorCount(), quint64(0));
  }

  reader.processData(capture(trailer.right(1)));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({payload}));
  QCOMPARE(reader.framesExtracted(), quint64(1));
  QCOMPARE(reader.checksumErrorCount(), quint64(0));
}

/**
 * @brief An end delimiter with no start sequence anywhere in the buffer closes nothing: the bytes
 *        are dropped up to and including it, leaving the scan able to find the next real frame.
 */
void TstFrameReaderModes::startEndDelimiterWithoutAnyStartDiscardsBytes()
{
  IO::FrameReader reader;
  configureProject(
    reader, SerialStudio::StartAndEndDelimiter, {QByteArray("/*")}, {QByteArray("*/")});

  reader.processData(capture(QByteArray("junk*/")));
  QVERIFY(drainFrames(reader).isEmpty());
  QCOMPARE(reader.framesExtracted(), quint64(0));

  reader.processData(capture(QByteArray("/*ok*/")));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({QByteArray("ok")}));
}

//--------------------------------------------------------------------------------------------------
// Checksum width coverage
//--------------------------------------------------------------------------------------------------

void TstFrameReaderModes::checksumAlgorithmWidths_data()
{
  QTest::addColumn<QString>("algorithm");
  QTest::addColumn<qsizetype>("width");

  QTest::newRow("XOR-8") << QStringLiteral("XOR-8") << qsizetype(1);
  QTest::newRow("MOD-256") << QStringLiteral("MOD-256") << qsizetype(1);
  QTest::newRow("CRC-8") << QStringLiteral("CRC-8") << qsizetype(1);
  QTest::newRow("CRC-16-MODBUS") << QStringLiteral("CRC-16-MODBUS") << qsizetype(2);
  QTest::newRow("CRC-16-CCITT") << QStringLiteral("CRC-16-CCITT") << qsizetype(2);
  QTest::newRow("Fletcher-16") << QStringLiteral("Fletcher-16") << qsizetype(2);
  QTest::newRow("CRC-32") << QStringLiteral("CRC-32") << qsizetype(4);
  QTest::newRow("Adler-32") << QStringLiteral("Adler-32") << qsizetype(4);
}

/**
 * @brief The reader caches the trailer width from the algorithm itself, so every registered width
 *        must frame, validate, and consume end to end and not just the two-byte case.
 */
void TstFrameReaderModes::checksumAlgorithmWidths()
{
  QFETCH(QString, algorithm);
  QFETCH(qsizetype, width);

  IO::FrameReader reader;
  configureProject(reader, SerialStudio::EndDelimiterOnly, {}, {QByteArray("\n")}, algorithm);

  const QByteArray first = QByteArray("first");
  QCOMPARE(IO::checksum(algorithm, first).size(), width);

  reader.processData(capture(first + QByteArray("\n") + IO::checksum(algorithm, first)));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({first}));

  const QByteArray bad = QByteArray("broken");
  reader.processData(
    capture(bad + QByteArray("\n") + corruptTrailer(IO::checksum(algorithm, bad))));
  QVERIFY(drainFrames(reader).isEmpty());
  QCOMPARE(reader.checksumErrorCount(), quint64(1));

  const QByteArray last = QByteArray("last");
  reader.processData(capture(last + QByteArray("\n") + IO::checksum(algorithm, last)));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({last}));
  QCOMPARE(reader.framesExtracted(), quint64(2));
}

/**
 * @brief A name that is not in the algorithm map leaves the reader with no trailer at all, so
 *        frames must not stall waiting for bytes the sender never sends.
 */
void TstFrameReaderModes::unknownChecksumNameDisablesValidation()
{
  IO::FrameReader reader;
  configureProject(reader,
                   SerialStudio::EndDelimiterOnly,
                   {},
                   {QByteArray("\n")},
                   QStringLiteral("Not-A-Checksum"));

  reader.processData(capture(QByteArray("abc\ndef\n")));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({QByteArray("abc"), QByteArray("def")}));
  QCOMPARE(reader.checksumErrorCount(), quint64(0));
}

//--------------------------------------------------------------------------------------------------
// Degenerate frame geometries
//--------------------------------------------------------------------------------------------------

/**
 * @brief Two start sequences with nothing between them delimit an empty frame: the bytes are
 *        consumed, nothing is queued, and the scan keeps its place for the real frame behind them.
 */
void TstFrameReaderModes::backToBackStartDelimitersYieldNoFrame()
{
  IO::FrameReader reader;
  configureProject(reader, SerialStudio::StartDelimiterOnly, {QByteArray("$")}, {});

  reader.processData(capture(QByteArray("$$ok$")));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({QByteArray("ok")}));
  QCOMPARE(reader.framesExtracted(), quint64(1));
}

/**
 * @brief An end sequence immediately after a start sequence encloses no payload, so the pair is
 *        discarded rather than queued as an empty frame.
 */
void TstFrameReaderModes::adjacentStartAndEndDelimitersYieldNoFrame()
{
  IO::FrameReader reader;
  configureProject(
    reader, SerialStudio::StartAndEndDelimiter, {QByteArray("/*")}, {QByteArray("*/")});

  reader.processData(capture(QByteArray("/**//*ok*/")));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({QByteArray("ok")}));
  QCOMPARE(reader.framesExtracted(), quint64(1));
}

/**
 * @brief An empty frame still owns the checksum that trails its delimiter (spec 0131 R10). When
 *        that checksum arrives in a later chunk the reader must wait for it: skipping only what is
 *        buffered leaves the trailer to head the next frame, which then fails its own checksum.
 */
void TstFrameReaderModes::endDelimitedEmptyFrameSplitBeforeItsChecksumKeepsTheNextFrame()
{
  const QString algorithm  = QStringLiteral("CRC-16");
  const QByteArray payload = QByteArray("next");
  const QByteArray trailer = IO::checksum(algorithm, payload);
  const QByteArray stream  = QByteArray("\nZZ") + payload + QByteArray("\n") + trailer;

  IO::FrameReader whole;
  configureProject(whole, SerialStudio::EndDelimiterOnly, {}, {QByteArray("\n")}, algorithm);
  whole.processData(capture(stream));
  QCOMPARE(drainFrames(whole), QList<QByteArray>({payload}));

  IO::FrameReader split;
  configureProject(split, SerialStudio::EndDelimiterOnly, {}, {QByteArray("\n")}, algorithm);
  split.processData(capture(stream.left(1)));
  QVERIFY(drainFrames(split).isEmpty());

  split.processData(capture(stream.mid(1)));
  QCOMPARE(drainFrames(split), QList<QByteArray>({payload}));
  QCOMPARE(split.checksumErrorCount(), quint64(0));
}

//--------------------------------------------------------------------------------------------------
// Raw-chunk fast lane and input guards
//--------------------------------------------------------------------------------------------------

/**
 * @brief The NoDelimiters lane bypasses the scan buffer and enqueues the capture itself, so its
 *        only backpressure is the queue: past saturation every chunk must be counted as dropped,
 *        and the lane must resume once the consumer catches up.
 */
void TstFrameReaderModes::noDelimiterModeCountsDroppedFramesWhenSaturated()
{
  IO::FrameReader reader;
  configureProject(reader, SerialStudio::NoDelimiters, {}, {});

  constexpr int kChunks  = 70000;
  const QByteArray chunk = QByteArray("abcd");
  const auto stamp       = SteadyClock::now();
  for (int i = 0; i < kChunks; ++i)
    reader.processData(capture(chunk, stamp));

  QVERIFY(reader.droppedFrameCount() > 0);
  QVERIFY(reader.framesExtracted() >= 65536);
  QCOMPARE(reader.framesExtracted() + reader.droppedFrameCount(), quint64(kChunks));
  QCOMPARE(reader.bytesReceived(), quint64(kChunks) * quint64(chunk.size()));

  const auto drained = drainFrames(reader);
  QCOMPARE(quint64(drained.size()), reader.framesExtracted());
  QCOMPARE(drained.first(), chunk);

  const quint64 extracted = reader.framesExtracted();
  const quint64 dropped   = reader.droppedFrameCount();
  reader.processData(capture(QByteArray("tail")));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({QByteArray("tail")}));
  QCOMPARE(reader.framesExtracted(), extracted + 1);
  QCOMPARE(reader.droppedFrameCount(), dropped);
}

/**
 * @brief The CAN driver publishes every bus frame of one adapter read as a single chunk, and a
 *        parser reads one frame per call (spec 0132). A CAN-framed reader must hand each frame
 *        over on its own, in order, stamped from the driver's first stamp and step.
 */
void TstFrameReaderModes::canFramedReaderSplitsABurstIntoOneFramePerRecord()
{
  IO::FrameReader reader;
  configureProject(reader, SerialStudio::NoDelimiters, {}, {});
  reader.setRecordFraming(IO::RecordFraming::CanFrames);

  constexpr int kRecords = 5;
  QList<QByteArray> records;
  QByteArray batch;
  for (int i = 0; i < kRecords; ++i) {
    records.append(canRecord(0x100 + quint32(i), false, 8));
    batch.append(records.last());
  }

  const auto stamp = SteadyClock::now();
  const auto step  = std::chrono::microseconds(250);
  reader.processData(IO::makeCapturedData(batch, stamp, step, kRecords));

  const auto captures = drainCaptures(reader);
  QCOMPARE(captures.size(), kRecords);
  QCOMPARE(reader.framesExtracted(), quint64(kRecords));
  QCOMPARE(reader.droppedFrameCount(), quint64(0));
  QCOMPARE(reader.bytesReceived(), quint64(batch.size()));
  for (int i = 0; i < kRecords; ++i) {
    QCOMPARE(captures.at(i)->data, records.at(i));
    QCOMPARE(nanosBetween(stamp, captures.at(i)->timestamp), qint64(250000) * i);
    QCOMPARE(captures.at(i)->logicalFramesHint, qsizetype(0));
  }
}

/**
 * @brief One read can mix standard, extended and CAN FD frames of any payload length. The walk
 *        reads each frame's own format bit and length byte, so every one comes back intact.
 */
void TstFrameReaderModes::canFramedReaderKeepsMixedFormatsAndFdLengthsIntact()
{
  IO::FrameReader reader;
  configureProject(reader, SerialStudio::NoDelimiters, {}, {});
  reader.setRecordFraming(IO::RecordFraming::CanFrames);

  const QList<QByteArray> records = {canRecord(0x123, false, 3),
                                     canRecord(0x18FEF100, true, 8),
                                     canRecord(0x321, false, 12),
                                     canRecord(0x1ABCDE00, true, 64),
                                     canRecord(0x7FF, false, 0)};
  QCOMPARE(records.at(0).size(), 11);
  QCOMPARE(records.at(1).size(), 13);
  QCOMPARE(records.at(2).size(), 15);
  QCOMPARE(records.at(3).size(), 69);

  reader.processData(capture(records.join()));
  QCOMPARE(drainFrames(reader), records);
  QCOMPARE(reader.framesExtracted(), quint64(records.size()));
}

/**
 * @brief The session verifier replays an archived chunk with no frame count and no timing,
 *        through a reader built from the stored project. A CAN source must configure that reader
 *        to split exactly as the live one did, or a recording would never verify.
 */
void TstFrameReaderModes::canSourceConfigurationReplaysAnArchivedChunkLikeTheLiveRun()
{
#ifdef BUILD_COMMERCIAL
  DataModel::Source source;
  source.sourceId       = 0;
  source.busType        = static_cast<int>(SerialStudio::BusType::CanBus);
  source.frameDetection = static_cast<int>(SerialStudio::NoDelimiters);

  Core::Bus::ProjectStructureSnapshot project{};
  project.sources.push_back(source);
  const auto config =
    IO::FrameConfigBuilder::build(project, SerialStudio::ProjectFile, IO::FrameConfig{}, 0);
  QCOMPARE(config.recordFraming, IO::RecordFraming::CanFrames);

  project.sources[0].busType = static_cast<int>(SerialStudio::BusType::UART);
  const auto uart =
    IO::FrameConfigBuilder::build(project, SerialStudio::ProjectFile, IO::FrameConfig{}, 0);
  QCOMPARE(uart.recordFraming, IO::RecordFraming::None);

  IO::FrameReader reader;
  reader.setOperationMode(config.operationMode);
  reader.setFrameDetectionMode(config.frameDetection);
  reader.setRecordFraming(config.recordFraming);

  const QList<QByteArray> records = {
    canRecord(0x101, false, 8), canRecord(0x102, false, 8), canRecord(0x18DAF110, true, 8)};
  reader.processData(IO::makeCapturedData(records.join()));

  const auto captures = drainCaptures(reader);
  QCOMPARE(captures.size(), records.size());
  for (int i = 0; i < records.size(); ++i) {
    QCOMPARE(captures.at(i)->data, records.at(i));
    QCOMPARE(nanosBetween(captures.at(0)->timestamp, captures.at(i)->timestamp), qint64(i));
  }
#else
  QSKIP("The CAN bus type exists in commercial builds only");
#endif
}

/**
 * @brief A chunk that is not a whole sequence of bus frames cannot be cut safely, so it reaches
 *        the parser as one frame: a truncated frame, a length byte past 64, and a reassembled
 *        long message, whose 0xFF length marker means "the rest of the chunk".
 */
void TstFrameReaderModes::canFramedReaderKeepsAMalformedChunkWhole()
{
  IO::FrameReader reader;
  configureProject(reader, SerialStudio::NoDelimiters, {}, {});
  reader.setRecordFraming(IO::RecordFraming::CanFrames);

  const QByteArray truncated = canRecord(0x100, false, 8) + canRecord(0x101, false, 8).left(7);
  reader.processData(capture(truncated));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({truncated}));

  QByteArray bad_length = canRecord(0x100, false, 8) + canRecord(0x101, false, 8);
  bad_length[13]        = char(65);
  reader.processData(capture(bad_length));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({bad_length}));

  QByteArray reassembled = canRecord(0x18ECFF00, true, 8) + QByteArray(40, char(0x55));
  reassembled[4]         = char(0xFF);
  reader.processData(capture(reassembled));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({reassembled}));

  const QByteArray single = canRecord(0x100, false, 8);
  reader.processData(capture(single));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({single}));
  QCOMPARE(reader.framesExtracted(), quint64(4));
  QCOMPARE(reader.droppedFrameCount(), quint64(0));
}

/**
 * @brief Without record framing a CAN-shaped chunk stays one frame. That is every source that is
 *        not a CAN bus, and the replay of a session recorded before the split existed.
 */
void TstFrameReaderModes::readerWithoutRecordFramingKeepsACanShapedChunkWhole()
{
  IO::FrameReader reader;
  configureProject(reader, SerialStudio::NoDelimiters, {}, {});

  const QByteArray batch = canRecord(0x100, false, 8) + canRecord(0x101, false, 8);
  reader.processData(
    IO::makeCapturedData(batch, SteadyClock::now(), std::chrono::nanoseconds(1), 2));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({batch}));
  QCOMPARE(reader.framesExtracted(), quint64(1));
}

/**
 * @brief A split frame takes a queue slot like any other. Past saturation each lost bus frame is
 *        counted on its own, so extracted plus dropped still equals the frames the bus delivered.
 */
void TstFrameReaderModes::canFramedReaderCountsEachDroppedRecordWhenSaturated()
{
  IO::FrameReader reader;
  configureProject(reader, SerialStudio::NoDelimiters, {}, {});
  reader.setRecordFraming(IO::RecordFraming::CanFrames);

  constexpr int kBatches = 300;
  constexpr int kRecords = 256;
  QByteArray batch;
  for (int i = 0; i < kRecords; ++i)
    batch.append(canRecord(quint32(i), false, 8));

  for (int i = 0; i < kBatches; ++i)
    reader.processData(capture(batch));

  QVERIFY(reader.droppedFrameCount() > 0);
  QCOMPARE(reader.framesExtracted() + reader.droppedFrameCount(), quint64(kBatches) * kRecords);
  QCOMPARE(quint64(drainFrames(reader).size()), reader.framesExtracted());
}

/**
 * @brief A null or empty capture returns before the byte counter, so a driver that signals an
 *        empty read costs the reader nothing and never wakes the consumer.
 */
void TstFrameReaderModes::nullAndEmptyCapturesAreIgnored()
{
  IO::FrameReader reader;
  configureProject(reader, SerialStudio::EndDelimiterOnly, {}, {QByteArray("\n")});

  QSignalSpy spy(&reader, &IO::FrameReader::readyRead);

  reader.processData(IO::CapturedDataPtr());
  reader.processData(capture(QByteArray()));

  QCOMPARE(spy.count(), 0);
  QVERIFY(drainFrames(reader).isEmpty());
  QCOMPARE(reader.bytesReceived(), quint64(0));
  QCOMPARE(reader.framesExtracted(), quint64(0));
}

//--------------------------------------------------------------------------------------------------
// Mode transitions and the checksum coupling
//--------------------------------------------------------------------------------------------------

/**
 * @brief Leaving ProjectFile drops the cached algorithm, which releases a frame that was waiting
 *        for trailer bytes; re-entering ProjectFile does not bring the algorithm back.
 */
void TstFrameReaderModes::leavingProjectFileClearsTheChecksum()
{
  IO::FrameReader reader;
  configureProject(
    reader, SerialStudio::EndDelimiterOnly, {}, {QByteArray("\n")}, QStringLiteral("CRC-16"));

  reader.processData(capture(QByteArray("abc\n")));
  QVERIFY(drainFrames(reader).isEmpty());
  QCOMPARE(reader.checksumErrorCount(), quint64(0));

  reader.setOperationMode(SerialStudio::QuickPlot);
  reader.processData(capture(QByteArray("\n")));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({QByteArray("abc")}));

  reader.setOperationMode(SerialStudio::ProjectFile);
  reader.processData(capture(QByteArray("def\n")));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({QByteArray("def")}));
  QCOMPARE(reader.checksumErrorCount(), quint64(0));
}

/**
 * @brief Current behaviour, and the reason configuration order is load-bearing: only
 *        setOperationMode() clears the algorithm, so a checksum installed afterwards is validated
 *        even in QuickPlot, where the same configuration applied in the other order would not be.
 */
void TstFrameReaderModes::checksumSetAfterTheModeIsHonouredInQuickPlot()
{
  IO::FrameReader reader;
  reader.setOperationMode(SerialStudio::QuickPlot);
  reader.setFrameDetectionMode(SerialStudio::EndDelimiterOnly);
  reader.setFinishSequences({QByteArray("\n")});
  reader.setChecksum(QStringLiteral("CRC-16"));

  const QByteArray payload = QByteArray("abc");
  reader.processData(capture(payload + QByteArray("\n")));
  QVERIFY(drainFrames(reader).isEmpty());

  reader.processData(capture(IO::checksum(QStringLiteral("CRC-16"), payload)));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({payload}));
  QCOMPARE(reader.framesExtracted(), quint64(1));
}

void TstFrameReaderModes::quickPlotIgnoresTheFrameDetectionMode_data()
{
  QTest::addColumn<int>("detection");

  QTest::newRow("end delimiter only") << int(SerialStudio::EndDelimiterOnly);
  QTest::newRow("start and end delimiter") << int(SerialStudio::StartAndEndDelimiter);
  QTest::newRow("no delimiters") << int(SerialStudio::NoDelimiters);
  QTest::newRow("start delimiter only") << int(SerialStudio::StartDelimiterOnly);
}

/**
 * @brief QuickPlot dispatches on the operation mode alone: the detection mode and any configured
 *        start sequences are inert, and NoDelimiters does not divert to the raw-chunk lane, which
 *        belongs to ProjectFile.
 */
void TstFrameReaderModes::quickPlotIgnoresTheFrameDetectionMode()
{
  QFETCH(int, detection);

  IO::FrameReader reader;
  reader.setOperationMode(SerialStudio::QuickPlot);
  reader.setFrameDetectionMode(static_cast<SerialStudio::FrameDetection>(detection));
  reader.setStartSequences({QByteArray("$")});
  reader.setFinishSequences({QByteArray("\n")});

  reader.processData(capture(QByteArray("$one\n$two\n")));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({QByteArray("$one"), QByteArray("$two")}));
  QCOMPARE(reader.framesExtracted(), quint64(2));
}

//--------------------------------------------------------------------------------------------------
// Frame timing across chunks
//--------------------------------------------------------------------------------------------------

/**
 * @brief The source owns time: a frame assembled from three reads is stamped from the chunk that
 *        carried its last byte, not from the one that opened it and not from the wall clock.
 */
void TstFrameReaderModes::frameTimestampComesFromTheChunkHoldingTheLastByte()
{
  IO::FrameReader reader;
  reader.setOperationMode(SerialStudio::QuickPlot);
  reader.setFrameDetectionMode(SerialStudio::EndDelimiterOnly);
  reader.setFinishSequences({QByteArray("\n")});

  const auto first  = SteadyClock::now() - std::chrono::seconds(5);
  const auto second = first + std::chrono::milliseconds(1);
  const auto third  = first + std::chrono::milliseconds(2);

  reader.processData(capture(QByteArray("ab"), first));
  reader.processData(capture(QByteArray("cd"), second));
  QVERIFY(drainFrames(reader).isEmpty());

  reader.processData(capture(QByteArray("ef\n"), third));

  const auto captures = drainCaptures(reader);
  QCOMPARE(captures.size(), qsizetype(1));
  QCOMPARE(captures[0]->data, QByteArray("abcdef"));
  QVERIFY(captures[0]->timestamp == third);
}

/**
 * @brief Two frames split unevenly across two reads keep one stamp each: the frame completed by
 *        the second read must not inherit the first read's stamp.
 */
void TstFrameReaderModes::frameTimestampsFollowSuccessiveProcessDataCalls()
{
  IO::FrameReader reader;
  reader.setOperationMode(SerialStudio::QuickPlot);
  reader.setFrameDetectionMode(SerialStudio::EndDelimiterOnly);
  reader.setFinishSequences({QByteArray("\n")});

  const auto first  = SteadyClock::now() - std::chrono::seconds(5);
  const auto second = first + std::chrono::milliseconds(7);

  reader.processData(capture(QByteArray("one\ntw"), first));
  reader.processData(capture(QByteArray("o\n"), second));

  const auto captures = drainCaptures(reader);
  QCOMPARE(captures.size(), qsizetype(2));
  QCOMPARE(captures[0]->data, QByteArray("one"));
  QCOMPARE(captures[1]->data, QByteArray("two"));
  QVERIFY(captures[0]->timestamp == first);
  QVERIFY(captures[1]->timestamp == second);
}

//--------------------------------------------------------------------------------------------------
// Captured-slot pool
//--------------------------------------------------------------------------------------------------

/**
 * @brief A consumer that never drains pins all 4096 pooled slots, after which every frame comes
 *        from the heap fallback. The fallback is a correctness path, not just a pressure valve:
 *        the frames it produces must be complete, ordered, and none of them dropped.
 */
void TstFrameReaderModes::heapFallbackKeepsFramesIntactWhenThePoolIsExhausted()
{
  IO::FrameReader reader;
  reader.setOperationMode(SerialStudio::QuickPlot);
  reader.setFrameDetectionMode(SerialStudio::EndDelimiterOnly);
  reader.setFinishSequences({QByteArray("\n")});

  constexpr int kFrames = 5000;
  QByteArray stream;
  stream.reserve(kFrames * 5);
  for (int i = 0; i < kFrames; ++i)
    stream += QByteArray::number(i).rightJustified(4, '0') + QByteArray("\n");

  reader.processData(capture(stream));

  const auto frames = drainFrames(reader);
  QCOMPARE(frames.size(), qsizetype(kFrames));
  QCOMPARE(reader.framesExtracted(), quint64(kFrames));
  QCOMPARE(reader.droppedFrameCount(), quint64(0));

  for (int i = 0; i < kFrames; ++i)
    QCOMPARE(frames.at(i), QByteArray::number(i).rightJustified(4, '0'));
}

//--------------------------------------------------------------------------------------------------
// Fixed Length (spec 0103)
//--------------------------------------------------------------------------------------------------

/**
 * @brief With no rules the stream is assumed aligned and is cut every N bytes; the remainder
 *        waits for its frame to complete.
 */
void TstFrameReaderModes::fixedLengthCutsTheStreamAtTheLength()
{
  IO::FrameReader reader;
  configureFixed(reader, 4);

  reader.processData(capture(QByteArray("abcdefghij")));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({QByteArray("abcd"), QByteArray("efgh")}));

  reader.processData(capture(QByteArray("kl")));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({QByteArray("ijkl")}));
  QCOMPARE(reader.framesExtracted(), quint64(3));
  QCOMPARE(reader.checksumErrorCount(), quint64(0));
}

/**
 * @brief A frame arriving in two chunks is held until its last byte lands.
 */
void TstFrameReaderModes::fixedLengthFrameSplitAcrossChunksWaits()
{
  IO::FrameReader reader;
  configureFixed(reader, 5);

  reader.processData(capture(QByteArray("ab")));
  QVERIFY(drainFrames(reader).isEmpty());

  reader.processData(capture(QByteArray("cde")));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({QByteArray("abcde")}));
}

/**
 * @brief The smallest legal frame is one byte.
 */
void TstFrameReaderModes::fixedLengthOfOneYieldsEveryByte()
{
  IO::FrameReader reader;
  configureFixed(reader, 1);

  reader.processData(capture(QByteArray("abc")));
  QCOMPARE(drainFrames(reader),
           QList<QByteArray>({QByteArray("a"), QByteArray("b"), QByteArray("c")}));
}

/**
 * @brief Bytes before the first one satisfying the header rule are dropped, so a stream that
 *        starts mid-frame locks on.
 */
void TstFrameReaderModes::fixedLengthHeaderRuleSkipsLeadingGarbage()
{
  IO::FrameReader reader;
  configureFixed(reader, 3, 0x80, 0x80);

  const QByteArray a = QByteArray("\x81\x11\x12", 3);
  const QByteArray b = QByteArray("\x83\x21\x22", 3);
  reader.processData(capture(QByteArray("\x01\x02", 2) + a + b));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({a, b}));
}

/**
 * @brief A body byte that breaks the rule discards the partial frame up to it; the offender may
 *        itself be the next header.
 */
void TstFrameReaderModes::fixedLengthBodyRuleViolationResyncsToTheNextHeader()
{
  IO::FrameReader reader;
  configureFixed(reader, 3, 0x80, 0x80, 0x80, 0x00);

  const QByteArray good = QByteArray("\x90\x01\x02", 3);
  reader.processData(capture(QByteArray("\x81\x11", 2) + good));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({good}));
}

/**
 * @brief The checksum bytes are part of the frame length but not of the published frame.
 */
void TstFrameReaderModes::fixedLengthChecksumIsAcceptedAndStripped()
{
  IO::FrameReader reader;
  configureFixed(reader, 5, 0, 0, 0, 0, QStringLiteral("CRC-16"));

  const QByteArray p1 = QByteArray("abc");
  const QByteArray p2 = QByteArray("xyz");
  reader.processData(capture(p1 + IO::checksum(QStringLiteral("CRC-16"), p1) + p2
                             + IO::checksum(QStringLiteral("CRC-16"), p2)));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({p1, p2}));
  QCOMPARE(reader.framesExtracted(), quint64(2));
  QCOMPARE(reader.checksumErrorCount(), quint64(0));
}

/**
 * @brief The body rule covers the payload only: a checksum byte with the high bit set must not
 *        reject a frame under a "high bit clear" body rule.
 */
void TstFrameReaderModes::fixedLengthChecksumByteIsExemptFromTheBodyRule()
{
  const QByteArray payload = payloadWithTrailer(true);
  QVERIFY(!payload.isEmpty());

  IO::FrameReader reader;
  configureFixed(reader, 5, 0x80, 0x80, 0x80, 0x00, QStringLiteral("CRC-16"));

  reader.processData(capture(payload + IO::checksum(QStringLiteral("CRC-16"), payload)));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({payload}));
  QCOMPARE(reader.checksumErrorCount(), quint64(0));
}

/**
 * @brief With a header rule a bad checksum drops one byte, so the search for the next header
 *        restarts inside the rejected frame and the following good frame still lands.
 */
void TstFrameReaderModes::fixedLengthBadChecksumWithHeaderRuleResyncs()
{
  const QByteArray bad  = payloadWithTrailer(false);
  const QByteArray good = payloadWithTrailer(false);
  QVERIFY(!bad.isEmpty());

  IO::FrameReader reader;
  configureFixed(reader, 5, 0x80, 0x80, 0, 0, QStringLiteral("CRC-16"));

  reader.processData(capture(bad + corruptTrailer(IO::checksum(QStringLiteral("CRC-16"), bad))
                             + good + IO::checksum(QStringLiteral("CRC-16"), good)));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({good}));
  QCOMPARE(reader.checksumErrorCount(), quint64(1));
  QCOMPARE(reader.framesExtracted(), quint64(1));
}

/**
 * @brief Without a header rule the stream is trusted to be aligned: a bad frame is dropped whole.
 */
void TstFrameReaderModes::fixedLengthBadChecksumWithoutHeaderRuleDropsTheFrame()
{
  IO::FrameReader reader;
  configureFixed(reader, 5, 0, 0, 0, 0, QStringLiteral("CRC-16"));

  const QByteArray bad  = QByteArray("bad");
  const QByteArray good = QByteArray("ok!");
  reader.processData(capture(bad + corruptTrailer(IO::checksum(QStringLiteral("CRC-16"), bad))
                             + good + IO::checksum(QStringLiteral("CRC-16"), good)));

  QCOMPARE(drainFrames(reader), QList<QByteArray>({good}));
  QCOMPARE(reader.checksumErrorCount(), quint64(1));
}

/**
 * @brief A frame whose trailer has not fully arrived is held, not rejected.
 */
void TstFrameReaderModes::fixedLengthIncompleteChecksumWaitsForMoreBytes()
{
  IO::FrameReader reader;
  configureFixed(reader, 5, 0, 0, 0, 0, QStringLiteral("CRC-16"));

  const QByteArray payload = QByteArray("abc");
  const QByteArray trailer = IO::checksum(QStringLiteral("CRC-16"), payload);

  reader.processData(capture(payload + trailer.left(1)));
  QVERIFY(drainFrames(reader).isEmpty());
  QCOMPARE(reader.checksumErrorCount(), quint64(0));

  reader.processData(capture(trailer.mid(1)));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({payload}));
}

/**
 * @brief A length that cannot hold the checksum discards the buffered bytes instead of waiting.
 */
void TstFrameReaderModes::fixedLengthChecksumWiderThanTheFrameIsDiscarded()
{
  IO::FrameReader reader;
  configureFixed(reader, 2, 0, 0, 0, 0, QStringLiteral("CRC-16"));

  reader.processData(capture(QByteArray("abcdef")));
  QVERIFY(drainFrames(reader).isEmpty());
  QCOMPARE(reader.framesExtracted(), quint64(0));
}

/**
 * @brief A frame split over two chunks takes the stamp of the chunk holding its last byte.
 */
void TstFrameReaderModes::fixedLengthTimestampComesFromTheChunkHoldingTheLastByte()
{
  IO::FrameReader reader;
  configureFixed(reader, 4);

  const auto first  = SteadyClock::now() - std::chrono::seconds(5);
  const auto second = first + std::chrono::milliseconds(1);

  reader.processData(capture(QByteArray("ab"), first));
  reader.processData(capture(QByteArray("cd"), second));

  const auto captures = drainCaptures(reader);
  QCOMPARE(captures.size(), qsizetype(1));
  QCOMPARE(captures[0]->data, QByteArray("abcd"));
  QVERIFY(captures[0]->timestamp == second);
}

/**
 * @brief A Fixed Length configuration with no usable length is repaired to NoDelimiters before it
 *        reaches a reader; a usable one is left alone, and the other modes are unaffected.
 */
void TstFrameReaderModes::fixedLengthWithoutALengthRepairsToNoDelimiters()
{
  IO::FrameConfig cfg;
  cfg.frameDetection = SerialStudio::FixedLength;

  cfg.fixedFrameLength = 0;
  QCOMPARE(IO::FrameConfigBuilder::repairedDetection(cfg), SerialStudio::NoDelimiters);

  cfg.fixedFrameLength = IO::kMaxFixedFrameLength + 1;
  QCOMPARE(IO::FrameConfigBuilder::repairedDetection(cfg), SerialStudio::NoDelimiters);

  cfg.fixedFrameLength = 8;
  QCOMPARE(IO::FrameConfigBuilder::repairedDetection(cfg), SerialStudio::FixedLength);

  cfg.frameDetection = SerialStudio::NoDelimiters;
  QCOMPARE(IO::FrameConfigBuilder::repairedDetection(cfg), SerialStudio::NoDelimiters);
}

/**
 * @brief Start and End framing whose end delimiter is empty used to reach the reader as it was,
 *        which then extracted nothing. The repair turns it into Start Delimiter Only, and a
 *        reader configured from the repaired mode frames the stream on the start delimiter.
 */
void TstFrameReaderModes::startAndEndWithoutAnEndDelimiterRepairsToStartOnly()
{
  IO::FrameConfig cfg;
  cfg.frameDetection  = SerialStudio::StartAndEndDelimiter;
  cfg.startSequences  = {QByteArray("$")};
  cfg.finishSequences = {};

  const auto repaired = IO::FrameConfigBuilder::repairedDetection(cfg);
  QCOMPARE(repaired, SerialStudio::StartDelimiterOnly);

  IO::FrameReader reader;
  configureProject(reader, repaired, cfg.startSequences, {});
  reader.processData(capture(QByteArray("$ab$cd$")));
  QCOMPARE(drainFrames(reader), QList<QByteArray>({QByteArray("ab"), QByteArray("cd")}));

  cfg.finishSequences = {QByteArray(";")};
  QCOMPARE(IO::FrameConfigBuilder::repairedDetection(cfg), SerialStudio::StartAndEndDelimiter);
}

QTEST_GUILESS_MAIN(TstFrameReaderModes)

#include "tst_frame_reader_modes.moc"

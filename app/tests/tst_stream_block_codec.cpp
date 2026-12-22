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

#include <bit>
#include <cmath>
#include <limits>
#include <QByteArray>
#include <QTest>
#include <QVariant>
#include <vector>

#include "Sessions/StreamBlockCodec.h"

// The session stream-block wire format (spec 0054). Recording is only useful if what comes back
// is bit-identical to what went in -- AC2 and AC5 compare recorded samples for exact equality,
// with no tolerance, so a lossy or endian-dependent codec would silently fail those instead of
// failing here.

//--------------------------------------------------------------------------------------------------
// Test suite
//--------------------------------------------------------------------------------------------------

class StreamBlockCodecTest : public QObject {
  Q_OBJECT

private slots:
  void roundTripIsBitExact();
  void roundTripCarriesSpecialValues();
  void blobLengthIsEightBytesPerSample();
  void encodingIsExplicitlyLittleEndian();
  void truncatedBlobIsRejected();
  void misalignedBlobIsRejected();
  void frameCountMismatchIsRejected();
  void emptyBlockRoundTrips();
  void timesRoundTripBitExact();
  void textRoundTripsWithEmbeddedSeparators();
  void truncatedTextBlobIsRejected();
  void overlongTextBlobIsRejected();
  void float32StoresEachSampleNarrowed();
  void float32EncodingIsExplicitlyLittleEndian();
  void float32BlobOfTheWrongLengthIsRejected();
  void foldedRowExpandsToEveryFrame();
  void foldedRowMustHoldOneValueAndTwoFrames();
  void aBlobIsNeverDecodedAsAnotherLayout();
  void unknownLayoutIsRejected();
  void aLayoutCellOutsideTheKnownSetIsRefused();
  void oneValueReadMatchesTheFullDecode();
  void oneTextReadMatchesTheFullDecode();
  void oneSampleReadRefusesADamagedRow();
};

/**
 * @brief Every sample survives the round trip with its exact bit pattern.
 */
void StreamBlockCodecTest::roundTripIsBitExact()
{
  const std::vector<double> input{0.0,
                                  -0.0,
                                  1.0,
                                  -1.0,
                                  0.1,
                                  -0.004729501903,
                                  1.0e-300,
                                  1.0e300,
                                  std::numeric_limits<double>::min(),
                                  std::numeric_limits<double>::max()};

  const QByteArray blob = Sessions::packStreamSamples(input);

  std::vector<double> output;
  QVERIFY(Sessions::unpackStreamSamples(blob, static_cast<qint64>(input.size()), output));
  QCOMPARE(output.size(), input.size());

  for (std::size_t i = 0; i < input.size(); ++i)
    QCOMPARE(std::bit_cast<quint64>(output[i]), std::bit_cast<quint64>(input[i]));
}

/**
 * @brief Infinities and NaN survive as themselves: the codec must not canonicalise, because the
 *        recorded value has to match what the pipeline produced.
 */
void StreamBlockCodecTest::roundTripCarriesSpecialValues()
{
  const std::vector<double> input{std::numeric_limits<double>::infinity(),
                                  -std::numeric_limits<double>::infinity(),
                                  std::numeric_limits<double>::quiet_NaN()};

  const QByteArray blob = Sessions::packStreamSamples(input);

  std::vector<double> output;
  QVERIFY(Sessions::unpackStreamSamples(blob, static_cast<qint64>(input.size()), output));
  QVERIFY(std::isinf(output[0]) && output[0] > 0);
  QVERIFY(std::isinf(output[1]) && output[1] < 0);
  QVERIFY(std::isnan(output[2]));
}

/**
 * @brief The blob is exactly `frames * 8` bytes, which is what the stored `frames` column and
 *        the explorer's SUM(frames) aggregate both rely on.
 */
void StreamBlockCodecTest::blobLengthIsEightBytesPerSample()
{
  const std::vector<double> input(97, 1.5);
  const QByteArray blob = Sessions::packStreamSamples(input);
  QCOMPARE(blob.size(), static_cast<qsizetype>(97) * Sessions::kStreamSampleBytes);
  QCOMPARE(Sessions::kStreamSampleBytes, static_cast<qsizetype>(8));
}

/**
 * @brief The byte order is little-endian regardless of host order: session databases move
 *        between machines, so a host-order blob would misdecode on a big-endian reader.
 */
void StreamBlockCodecTest::encodingIsExplicitlyLittleEndian()
{
  const std::vector<double> input{1.0};
  const QByteArray blob = Sessions::packStreamSamples(input);
  QCOMPARE(blob.size(), static_cast<qsizetype>(8));

  // IEEE-754 1.0 is 0x3FF0000000000000; little-endian puts the low byte first.
  const QByteArray expected = QByteArray::fromHex(QByteArrayLiteral("000000000000f03f"));
  QCOMPARE(blob, expected);
}

/**
 * @brief A blob shorter than `frames * 8` is refused rather than decoded past its end.
 */
void StreamBlockCodecTest::truncatedBlobIsRejected()
{
  const std::vector<double> input(8, 3.25);
  QByteArray blob = Sessions::packStreamSamples(input);
  blob.chop(8);

  std::vector<double> output;
  QVERIFY(!Sessions::unpackStreamSamples(blob, 8, output));
}

/**
 * @brief A blob whose length is not a multiple of eight cannot be a valid sample array.
 */
void StreamBlockCodecTest::misalignedBlobIsRejected()
{
  QByteArray blob(13, '\0');

  std::vector<double> output;
  QVERIFY(!Sessions::unpackStreamSamples(blob, 1, output));
  QVERIFY(!Sessions::unpackStreamSamples(blob, 2, output));
}

/**
 * @brief A well-formed blob paired with the wrong frame count is refused: the row's `frames`
 *        column and its blob must agree or the sample times would be wrong.
 */
void StreamBlockCodecTest::frameCountMismatchIsRejected()
{
  const std::vector<double> input(4, 2.0);
  const QByteArray blob = Sessions::packStreamSamples(input);

  std::vector<double> output;
  QVERIFY(!Sessions::unpackStreamSamples(blob, 3, output));
  QVERIFY(!Sessions::unpackStreamSamples(blob, 5, output));
  QVERIFY(!Sessions::unpackStreamSamples(blob, -1, output));
  QVERIFY(Sessions::unpackStreamSamples(blob, 4, output));
}

/**
 * @brief A zero-sample block is representable and decodes to an empty vector.
 */
void StreamBlockCodecTest::emptyBlockRoundTrips()
{
  const QByteArray blob = Sessions::packStreamSamples({});
  QVERIFY(blob.isEmpty());

  std::vector<double> output{1.0, 2.0};
  QVERIFY(Sessions::unpackStreamSamples(blob, 0, output));
  QVERIFY(output.empty());
}

/**
 * @brief Explicit per-sample times survive bit-exact, including negatives: an irregular block's
 *        offsets are what reconstruct its clock on replay.
 */
void StreamBlockCodecTest::timesRoundTripBitExact()
{
  const std::vector<qint64> input{
    0, 1, -1, 4096, std::numeric_limits<qint64>::max(), std::numeric_limits<qint64>::min()};

  const QByteArray blob = Sessions::packStreamTimes(input);
  QCOMPARE(blob.size(), static_cast<qsizetype>(input.size()) * Sessions::kStreamSampleBytes);

  std::vector<qint64> output;
  QVERIFY(Sessions::unpackStreamTimes(blob, static_cast<qint64>(input.size()), output));
  QCOMPARE(output, input);
}

/**
 * @brief Text is length-prefixed, so a recorded value containing commas, quotes, newlines or NULs
 *        survives intact -- a delimited encoding would corrupt exactly the values worth recording.
 */
void StreamBlockCodecTest::textRoundTripsWithEmbeddedSeparators()
{
  const std::vector<QString> input{QStringLiteral("plain"),
                                   QStringLiteral("a,b"),
                                   QStringLiteral("say \"hi\""),
                                   QStringLiteral("line1\nline2"),
                                   QString(),
                                   QStringLiteral("uni\u00e7\u00f8de")};

  const QByteArray blob = Sessions::packStreamText(input);

  std::vector<QString> output;
  QVERIFY(Sessions::unpackStreamText(blob, static_cast<qint64>(input.size()), output));
  QCOMPARE(output, input);
}

/**
 * @brief A blob whose last entry is cut short is refused rather than decoded past its end.
 */
void StreamBlockCodecTest::truncatedTextBlobIsRejected()
{
  const std::vector<QString> pair{QStringLiteral("abcd"), QStringLiteral("efgh")};
  QByteArray blob = Sessions::packStreamText(pair);
  blob.chop(2);

  std::vector<QString> output;
  QVERIFY(!Sessions::unpackStreamText(blob, 2, output));
}

/**
 * @brief Trailing bytes past the declared entry count are refused: the row's frame count and its
 *        blob must agree, exactly as they must for the sample array.
 */
void StreamBlockCodecTest::overlongTextBlobIsRejected()
{
  const std::vector<QString> single{QStringLiteral("abcd")};
  QByteArray blob = Sessions::packStreamText(single);
  blob.append('x');

  std::vector<QString> output;
  QVERIFY(!Sessions::unpackStreamText(blob, 1, output));
  QVERIFY(!Sessions::unpackStreamText(blob, 2, output));
}

//--------------------------------------------------------------------------------------------------
// Row layouts (spec 0138)
//--------------------------------------------------------------------------------------------------

/**
 * @brief A float32 row is four bytes a sample and decodes to the nearest float of each input,
 *        with the non-finite values intact: lossy by the stated amount and no more.
 */
void StreamBlockCodecTest::float32StoresEachSampleNarrowed()
{
  const std::vector<double> input{0.0,
                                  -0.0,
                                  0.1,
                                  -43.19,
                                  1.0e-30,
                                  std::numeric_limits<double>::infinity(),
                                  -std::numeric_limits<double>::infinity(),
                                  std::numeric_limits<double>::quiet_NaN()};

  const QByteArray blob = Sessions::packStreamSamplesFloat32(input);
  QCOMPARE(blob.size(), static_cast<qsizetype>(input.size()) * Sessions::kStreamFloat32Bytes);

  std::vector<double> output;
  QVERIFY(Sessions::unpackStreamSamplesFloat32(blob, static_cast<qint64>(input.size()), output));
  QCOMPARE(output.size(), input.size());

  for (std::size_t i = 0; i + 1 < input.size(); ++i)
    QCOMPARE(std::bit_cast<quint64>(output[i]),
             std::bit_cast<quint64>(static_cast<double>(static_cast<float>(input[i]))));

  QVERIFY(std::isnan(output.back()));
  QVERIFY(std::signbit(output[1]));
}

/**
 * @brief The float32 byte order is fixed like the float64 one: 1.0f is 00 00 80 3F on every host.
 */
void StreamBlockCodecTest::float32EncodingIsExplicitlyLittleEndian()
{
  const std::vector<double> one{1.0};
  const QByteArray blob = Sessions::packStreamSamplesFloat32(one);

  QCOMPARE(blob, QByteArray::fromHex("0000803f"));
}

/**
 * @brief A float32 blob must be exactly four bytes per declared frame.
 */
void StreamBlockCodecTest::float32BlobOfTheWrongLengthIsRejected()
{
  const std::vector<double> pair{1.0, 2.0};
  const QByteArray blob = Sessions::packStreamSamplesFloat32(pair);

  std::vector<double> output;
  QVERIFY(!Sessions::unpackStreamSamplesFloat32(blob, 1, output));
  QVERIFY(!Sessions::unpackStreamSamplesFloat32(blob, 3, output));
  QVERIFY(!Sessions::unpackStreamSamplesFloat32(blob.left(7), 2, output));
  QVERIFY(!Sessions::unpackStreamSamplesFloat32(blob, -1, output));
}

/**
 * @brief A folded row holds one value and one text and decodes to that many identical frames,
 *        bit for bit: a folded -0 or NaN is still the sample that was recorded.
 */
void StreamBlockCodecTest::foldedRowExpandsToEveryFrame()
{
  const std::vector<double> single{-0.0};
  const std::vector<QString> label{QStringLiteral("idle|\n")};
  const QByteArray values = Sessions::packStreamSamples(single);
  const QByteArray texts  = Sessions::packStreamText(label);

  std::vector<double> numbers;
  QVERIFY(Sessions::unpackBlockValues(Sessions::kEncodingFolded, values, 5, numbers));
  QCOMPARE(numbers.size(), std::size_t{5});
  for (const double value : numbers)
    QCOMPARE(std::bit_cast<quint64>(value), std::bit_cast<quint64>(-0.0));

  std::vector<QString> strings;
  QVERIFY(Sessions::unpackBlockText(Sessions::kEncodingFolded, texts, 5, strings));
  QCOMPARE(strings.size(), std::size_t{5});
  for (const auto& value : strings)
    QCOMPARE(value, label.front());
}

/**
 * @brief The folded layout is refused unless it is exactly one value for at least two frames, and
 *        its frame count is bounded because the blob no longer bounds it.
 */
void StreamBlockCodecTest::foldedRowMustHoldOneValueAndTwoFrames()
{
  const std::vector<double> single{1.0};
  const std::vector<double> pair{1.0, 1.0};
  const QByteArray one = Sessions::packStreamSamples(single);
  const QByteArray two = Sessions::packStreamSamples(pair);

  std::vector<double> output;
  QVERIFY(!Sessions::unpackBlockValues(Sessions::kEncodingFolded, one, 1, output));
  QVERIFY(!Sessions::unpackBlockValues(Sessions::kEncodingFolded, one, 0, output));
  QVERIFY(!Sessions::unpackBlockValues(Sessions::kEncodingFolded, two, 2, output));
  QVERIFY(!Sessions::unpackBlockValues(Sessions::kEncodingFolded, QByteArray(), 2, output));
  QVERIFY(!Sessions::unpackBlockValues(
    Sessions::kEncodingFolded, one, Sessions::kMaxBlockFrames + 1, output));
  QVERIFY(Sessions::unpackBlockValues(Sessions::kEncodingFolded, one, 2, output));
}

/**
 * @brief A blob decodes only as the layout its row declares: a float32 row carries no text, and
 *        two float64 samples are never read as four float32 ones or the other way round.
 */
void StreamBlockCodecTest::aBlobIsNeverDecodedAsAnotherLayout()
{
  const std::vector<double> pair{1.0, 2.0};
  const std::vector<QString> label{QStringLiteral("a"), QStringLiteral("b")};
  const QByteArray wide   = Sessions::packStreamSamples(pair);
  const QByteArray narrow = Sessions::packStreamSamplesFloat32(pair);
  const QByteArray texts  = Sessions::packStreamText(label);

  std::vector<double> numbers;
  QVERIFY(!Sessions::unpackBlockValues(Sessions::kEncodingFloat32, wide, 2, numbers));
  QVERIFY(!Sessions::unpackBlockValues(Sessions::kEncodingPlain, narrow, 2, numbers));
  QVERIFY(Sessions::unpackBlockValues(Sessions::kEncodingPlain, wide, 2, numbers));
  QVERIFY(Sessions::unpackBlockValues(Sessions::kEncodingFloat32, narrow, 2, numbers));

  std::vector<QString> strings;
  QVERIFY(!Sessions::unpackBlockText(Sessions::kEncodingFloat32, texts, 2, strings));
  QVERIFY(Sessions::unpackBlockText(Sessions::kEncodingPlain, texts, 2, strings));
}

/**
 * @brief A layout this build does not know is refused by every decoder, so a row from a newer
 *        build is never decoded as a layout it is not.
 */
void StreamBlockCodecTest::unknownLayoutIsRejected()
{
  const std::vector<double> pair{1.0, 2.0};
  const std::vector<QString> label{QStringLiteral("a"), QStringLiteral("b")};
  const QByteArray values = Sessions::packStreamSamples(pair);
  const QByteArray texts  = Sessions::packStreamText(label);

  double number = 0.0;
  QString string;
  std::vector<double> numbers;
  std::vector<QString> strings;
  for (const int layout : {3, -1, 255}) {
    QVERIFY(!Sessions::unpackBlockValues(layout, values, 2, numbers));
    QVERIFY(!Sessions::unpackBlockText(layout, texts, 2, strings));
    QVERIFY(!Sessions::readBlockValueAt(layout, values, 2, 0, number));
    QVERIFY(!Sessions::readBlockTextAt(layout, texts, 2, 0, string));
  }
}

/**
 * @brief The layout cell is read at full width: NULL is plain, and an integer past the known set,
 *        one that would wrap onto it as 32 bits, or a cell that is not an integer is refused.
 */
void StreamBlockCodecTest::aLayoutCellOutsideTheKnownSetIsRefused()
{
  QCOMPARE(Sessions::blockEncodingFromCell(QVariant()), Sessions::kEncodingPlain);
  QCOMPARE(Sessions::blockEncodingFromCell(QVariant(qlonglong(0))), Sessions::kEncodingPlain);
  QCOMPARE(Sessions::blockEncodingFromCell(QVariant(qlonglong(1))), Sessions::kEncodingFolded);
  QCOMPARE(Sessions::blockEncodingFromCell(QVariant(qlonglong(2))), Sessions::kEncodingFloat32);

  QCOMPARE(Sessions::blockEncodingFromCell(QVariant(qlonglong(3))), -1);
  QCOMPARE(Sessions::blockEncodingFromCell(QVariant(qlonglong(-1))), -1);
  QCOMPARE(Sessions::blockEncodingFromCell(QVariant(qlonglong(4294967296LL))), -1);
  QCOMPARE(Sessions::blockEncodingFromCell(QVariant(qlonglong(4294967298LL))), -1);
  QCOMPARE(Sessions::blockEncodingFromCell(QVariant(QStringLiteral("1"))), -1);
  QCOMPARE(Sessions::blockEncodingFromCell(QVariant(QByteArray("2"))), -1);
  QCOMPARE(Sessions::blockEncodingFromCell(QVariant(2.0)), -1);
}

/**
 * @brief Reading one value out of a row gives what decoding the whole row gives at that index, in
 *        each layout. Replay depends on it: it reads one sample of a merged row per frame shown.
 */
void StreamBlockCodecTest::oneValueReadMatchesTheFullDecode()
{
  const std::vector<double> samples{0.25, -1.5, 1.0e9, 3.0};
  const std::vector<double> single{-7.5};
  const QByteArray plain   = Sessions::packStreamSamples(samples);
  const QByteArray narrow  = Sessions::packStreamSamplesFloat32(samples);
  const QByteArray folded  = Sessions::packStreamSamples(single);
  const QByteArray blobs[] = {plain, folded, narrow};

  for (int layout = Sessions::kEncodingPlain; layout <= Sessions::kEncodingFloat32; ++layout) {
    std::vector<double> whole;
    QVERIFY(Sessions::unpackBlockValues(layout, blobs[layout], 4, whole));

    for (qint64 i = 0; i < 4; ++i) {
      double value = 0.0;
      QVERIFY(Sessions::readBlockValueAt(layout, blobs[layout], 4, i, value));
      QCOMPARE(std::bit_cast<quint64>(value),
               std::bit_cast<quint64>(whole[static_cast<std::size_t>(i)]));
    }

    double unused = 0.0;
    QVERIFY(!Sessions::readBlockValueAt(layout, blobs[layout], 4, 4, unused));
    QVERIFY(!Sessions::readBlockValueAt(layout, blobs[layout], 4, -1, unused));
  }
}

/**
 * @brief The same for text, including empty strings and multi-byte ones, whose length prefixes
 *        the single read has to walk past.
 */
void StreamBlockCodecTest::oneTextReadMatchesTheFullDecode()
{
  const std::vector<QString> labels{
    QStringLiteral("RUN"), QString(), QStringLiteral("\u00b0C \u2014 ok"), QStringLiteral("x")};
  const std::vector<QString> single{QStringLiteral("HOLD")};
  const QByteArray plain  = Sessions::packStreamText(labels);
  const QByteArray folded = Sessions::packStreamText(single);

  for (qint64 i = 0; i < 4; ++i) {
    QString value;
    QVERIFY(Sessions::readBlockTextAt(Sessions::kEncodingPlain, plain, 4, i, value));
    QCOMPARE(value, labels[static_cast<std::size_t>(i)]);

    QVERIFY(Sessions::readBlockTextAt(Sessions::kEncodingFolded, folded, 4, i, value));
    QCOMPARE(value, single.front());
  }

  QString unused;
  QVERIFY(!Sessions::readBlockTextAt(Sessions::kEncodingPlain, plain, 4, 4, unused));
  QVERIFY(!Sessions::readBlockTextAt(Sessions::kEncodingFloat32, plain, 4, 0, unused));
}

/**
 * @brief A single read validates the row it reads from: a blob whose length does not match its
 *        frame count, or whose text is cut short after the wanted entry, is refused exactly as the
 *        full decode refuses it.
 */
void StreamBlockCodecTest::oneSampleReadRefusesADamagedRow()
{
  const std::vector<double> samples{1.0, 2.0, 3.0};
  const std::vector<QString> labels{QStringLiteral("abcd"), QStringLiteral("efgh")};
  const QByteArray values = Sessions::packStreamSamples(samples);
  QByteArray texts        = Sessions::packStreamText(labels);

  double number = 0.0;
  QVERIFY(!Sessions::readBlockValueAt(Sessions::kEncodingPlain, values, 2, 0, number));
  QVERIFY(!Sessions::readBlockValueAt(Sessions::kEncodingPlain, values.left(23), 3, 0, number));
  QVERIFY(!Sessions::readBlockValueAt(Sessions::kEncodingFolded, values, 3, 0, number));
  QVERIFY(!Sessions::readBlockValueAt(Sessions::kEncodingFloat32, values, 3, 0, number));

  texts.chop(2);
  QString string;
  QVERIFY(!Sessions::readBlockTextAt(Sessions::kEncodingPlain, texts, 2, 0, string));

  texts = Sessions::packStreamText(labels);
  texts.append('x');
  QVERIFY(!Sessions::readBlockTextAt(Sessions::kEncodingPlain, texts, 2, 1, string));
}

QTEST_APPLESS_MAIN(StreamBlockCodecTest)

#include "tst_stream_block_codec.moc"

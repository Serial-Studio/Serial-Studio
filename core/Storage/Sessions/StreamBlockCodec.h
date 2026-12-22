/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * This file is licensed under the Serial Studio Commercial License.
 *
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include <bit>
#include <cstring>
#include <QByteArray>
#include <QString>
#include <QtEndian>
#include <QVariant>
#include <span>
#include <vector>

namespace Sessions {

/**
 * @brief Wire format for a stream block's samples (spec 0054): IEEE-754 float64, explicitly
 *        little-endian, `frames * 8` bytes. Historian databases move between machines, so host
 *        order would let a foreign file misdecode silently instead of being byte-identical
 *        everywhere. Encoder and decoder live together so the two halves cannot drift apart.
 */
inline constexpr qsizetype kStreamSampleBytes = 8;

/**
 * @brief Bytes per sample of a float32 row (spec 0138): a dense column narrowed on request.
 */
inline constexpr qsizetype kStreamFloat32Bytes = 4;

/**
 * @brief Ceiling on a block's archive-declared sample count, bounding every resize made from it.
 *        Lives with the codec because a folded row's blob does not bound its own frame count.
 */
inline constexpr qint64 kMaxBlockFrames = 1 << 22;

/**
 * @brief Row layouts named by `blocks.encoding` (spec 0138). Plain is the spec-0055 layout and
 *        what a NULL column means; folded stores one value and one text for a run of identical
 *        samples; float32 stores a dense numeric column at half width.
 */
inline constexpr int kEncodingPlain   = 0;
inline constexpr int kEncodingFolded  = 1;
inline constexpr int kEncodingFloat32 = 2;

/**
 * @brief Reads a row's layout cell: NULL is plain and an integer in the known set is itself.
 *        Anything else reads as -1, which every decoder refuses: a wider integer must not wrap
 *        onto a known layout, and text or a blob must not read as plain.
 */
[[nodiscard]] inline int blockEncodingFromCell(const QVariant& cell)
{
  if (cell.isNull())
    return kEncodingPlain;

  bool ok            = false;
  const qint64 value = cell.toLongLong(&ok);
  const int type     = cell.typeId();
  if (!ok || (type != QMetaType::LongLong && type != QMetaType::Int))
    return -1;

  return value >= kEncodingPlain && value <= kEncodingFloat32 ? static_cast<int>(value) : -1;
}

/**
 * @brief Packs @p samples into the canonical little-endian float64 blob.
 */
[[nodiscard]] inline QByteArray packStreamSamples(std::span<const double> samples)
{
  QByteArray blob;
  blob.resize(static_cast<qsizetype>(samples.size()) * kStreamSampleBytes);

  char* out = blob.data();
  for (std::size_t i = 0; i < samples.size(); ++i) {
    const quint64 bits = qToLittleEndian(std::bit_cast<quint64>(samples[i]));
    std::memcpy(out + i * sizeof(quint64), &bits, sizeof(quint64));
  }

  return blob;
}

/**
 * @brief Decodes @p blob into @p out, returning false when its length is not `frames * 8`. A
 *        truncated or foreign blob must fail loudly rather than be decoded past its end.
 */
[[nodiscard]] inline bool unpackStreamSamples(const QByteArray& blob,
                                              qint64 frames,
                                              std::vector<double>& out)
{
  if (frames < 0)
    return false;

  if (blob.size() % kStreamSampleBytes != 0
      || blob.size() / kStreamSampleBytes != static_cast<qsizetype>(frames))
    return false;

  out.resize(static_cast<std::size_t>(frames));
  for (std::size_t i = 0; i < out.size(); ++i) {
    quint64 bits = 0;
    std::memcpy(&bits, blob.constData() + i * sizeof(quint64), sizeof(quint64));
    out[i] = std::bit_cast<double>(qFromLittleEndian(bits));
  }

  return true;
}

/**
 * @brief Packs @p times into the canonical little-endian int64 blob. Only an irregular block needs
 *        one: a uniform grid derives its offsets from dt and stores nothing.
 */
[[nodiscard]] inline QByteArray packStreamTimes(std::span<const qint64> times)
{
  QByteArray blob;
  blob.resize(static_cast<qsizetype>(times.size()) * kStreamSampleBytes);

  char* out = blob.data();
  for (std::size_t i = 0; i < times.size(); ++i) {
    const quint64 bits = qToLittleEndian(static_cast<quint64>(times[i]));
    std::memcpy(out + i * sizeof(quint64), &bits, sizeof(quint64));
  }

  return blob;
}

/**
 * @brief Decodes an explicit-times blob, refusing any length that is not `frames * 8`.
 */
[[nodiscard]] inline bool unpackStreamTimes(const QByteArray& blob,
                                            qint64 frames,
                                            std::vector<qint64>& out)
{
  if (frames < 0)
    return false;

  if (blob.size() % kStreamSampleBytes != 0
      || blob.size() / kStreamSampleBytes != static_cast<qsizetype>(frames))
    return false;

  out.resize(static_cast<std::size_t>(frames));
  for (std::size_t i = 0; i < out.size(); ++i) {
    quint64 bits = 0;
    std::memcpy(&bits, blob.constData() + i * sizeof(quint64), sizeof(quint64));
    out[i] = static_cast<qint64>(qFromLittleEndian(bits));
  }

  return true;
}

/**
 * @brief Packs @p strings as length-prefixed UTF-8: a little-endian uint32 byte count per entry,
 *        then the bytes. Length-prefixed rather than delimited because a recorded value may
 *        legitimately contain any byte, separators included.
 */
[[nodiscard]] inline QByteArray packStreamText(std::span<const QString> strings)
{
  QByteArray blob;
  for (const auto& value : strings) {
    const QByteArray utf8 = value.toUtf8();
    quint32 length        = qToLittleEndian(static_cast<quint32>(utf8.size()));
    blob.append(reinterpret_cast<const char*>(&length), sizeof(length));
    blob.append(utf8);
  }

  return blob;
}

/**
 * @brief Decodes a length-prefixed UTF-8 blob into exactly @p frames entries, refusing a payload
 *        that runs short, runs long, or declares a length past its own end.
 */
[[nodiscard]] inline bool unpackStreamText(const QByteArray& blob,
                                           qint64 frames,
                                           std::vector<QString>& out)
{
  if (frames < 0)
    return false;

  if (frames > blob.size() / static_cast<qsizetype>(sizeof(quint32)))
    return false;

  out.clear();
  out.reserve(static_cast<std::size_t>(frames));

  qsizetype offset = 0;
  for (qint64 i = 0; i < frames; ++i) {
    if (offset + static_cast<qsizetype>(sizeof(quint32)) > blob.size())
      return false;

    quint32 length = 0;
    std::memcpy(&length, blob.constData() + offset, sizeof(length));
    length  = qFromLittleEndian(length);
    offset += static_cast<qsizetype>(sizeof(quint32));

    if (offset + static_cast<qsizetype>(length) > blob.size())
      return false;

    out.push_back(QString::fromUtf8(blob.constData() + offset, static_cast<qsizetype>(length)));
    offset += static_cast<qsizetype>(length);
  }

  return offset == blob.size();
}

//--------------------------------------------------------------------------------------------------
// Compact layouts (spec 0138)
//--------------------------------------------------------------------------------------------------

/**
 * @brief Packs @p samples as little-endian float32. The caller has already checked that every
 *        finite value fits the float32 range, so the narrowing rounds and never overflows.
 */
[[nodiscard]] inline QByteArray packStreamSamplesFloat32(std::span<const double> samples)
{
  QByteArray blob;
  blob.resize(static_cast<qsizetype>(samples.size()) * kStreamFloat32Bytes);

  char* out = blob.data();
  for (std::size_t i = 0; i < samples.size(); ++i) {
    const auto narrowed = static_cast<float>(samples[i]);
    const quint32 bits  = qToLittleEndian(std::bit_cast<quint32>(narrowed));
    std::memcpy(out + i * sizeof(quint32), &bits, sizeof(quint32));
  }

  return blob;
}

/**
 * @brief Decodes a float32 blob into doubles, refusing any length that is not `frames * 4`.
 */
[[nodiscard]] inline bool unpackStreamSamplesFloat32(const QByteArray& blob,
                                                     qint64 frames,
                                                     std::vector<double>& out)
{
  if (frames < 0)
    return false;

  if (blob.size() % kStreamFloat32Bytes != 0
      || blob.size() / kStreamFloat32Bytes != static_cast<qsizetype>(frames))
    return false;

  out.resize(static_cast<std::size_t>(frames));
  for (std::size_t i = 0; i < out.size(); ++i) {
    quint32 bits = 0;
    std::memcpy(&bits, blob.constData() + i * sizeof(quint32), sizeof(quint32));
    out[i] = static_cast<double>(std::bit_cast<float>(qFromLittleEndian(bits)));
  }

  return true;
}

/**
 * @brief Decodes a row's value blob by its declared @p encoding into exactly @p frames doubles.
 *        A folded row must hold one float64 and at least two frames; a blob that does not match
 *        its declared layout is refused, never decoded as another one (spec 0138 R10).
 */
[[nodiscard]] inline bool unpackBlockValues(int encoding,
                                            const QByteArray& blob,
                                            qint64 frames,
                                            std::vector<double>& out)
{
  if (encoding == kEncodingPlain)
    return unpackStreamSamples(blob, frames, out);

  if (encoding == kEncodingFloat32)
    return unpackStreamSamplesFloat32(blob, frames, out);

  if (encoding != kEncodingFolded || frames < 2 || frames > kMaxBlockFrames)
    return false;

  std::vector<double> single;
  if (!unpackStreamSamples(blob, 1, single))
    return false;

  out.assign(static_cast<std::size_t>(frames), single.front());
  return true;
}

/**
 * @brief Decodes a row's text blob by its declared @p encoding into exactly @p frames strings.
 *        A float32 row carries no text, so any text blob beside that encoding is refused.
 */
[[nodiscard]] inline bool unpackBlockText(int encoding,
                                          const QByteArray& blob,
                                          qint64 frames,
                                          std::vector<QString>& out)
{
  if (encoding == kEncodingPlain)
    return unpackStreamText(blob, frames, out);

  if (encoding != kEncodingFolded || frames < 2 || frames > kMaxBlockFrames)
    return false;

  std::vector<QString> single;
  if (!unpackStreamText(blob, 1, single))
    return false;

  out.assign(static_cast<std::size_t>(frames), single.front());
  return true;
}

/**
 * @brief Reads the one value at @p index without decoding the rest of the row: what keeps replay
 *        of a 64-sample row at one sample decode per displayed frame (spec 0138 R9).
 */
[[nodiscard]] inline bool readBlockValueAt(
  int encoding, const QByteArray& blob, qint64 frames, qint64 index, double& out)
{
  if (index < 0 || index >= frames || frames > kMaxBlockFrames)
    return false;

  if (encoding == kEncodingFloat32) {
    if (blob.size() != static_cast<qsizetype>(frames) * kStreamFloat32Bytes)
      return false;

    quint32 bits = 0;
    std::memcpy(&bits, blob.constData() + index * kStreamFloat32Bytes, sizeof(quint32));
    out = static_cast<double>(std::bit_cast<float>(qFromLittleEndian(bits)));
    return true;
  }

  const bool folded = encoding == kEncodingFolded;
  if (!folded && encoding != kEncodingPlain)
    return false;

  if (folded && frames < 2)
    return false;

  const qint64 stored = folded ? 1 : frames;
  if (blob.size() != static_cast<qsizetype>(stored) * kStreamSampleBytes)
    return false;

  quint64 bits = 0;
  std::memcpy(&bits, blob.constData() + (folded ? 0 : index) * kStreamSampleBytes, sizeof(quint64));
  out = std::bit_cast<double>(qFromLittleEndian(bits));
  return true;
}

/**
 * @brief Reads the one string at @p index, walking the length prefixes before it without building
 *        their strings. The whole blob is still validated to its end, so a damaged row is refused
 *        here exactly as the full decode refuses it.
 */
[[nodiscard]] inline bool readBlockTextAt(
  int encoding, const QByteArray& blob, qint64 frames, qint64 index, QString& out)
{
  if (index < 0 || index >= frames || frames > kMaxBlockFrames)
    return false;

  const bool folded = encoding == kEncodingFolded;
  if (!folded && encoding != kEncodingPlain)
    return false;

  if (folded && frames < 2)
    return false;

  const qint64 stored = folded ? 1 : frames;
  const qint64 wanted = folded ? 0 : index;
  const auto prefix   = static_cast<qsizetype>(sizeof(quint32));
  if (stored > blob.size() / prefix)
    return false;

  qsizetype offset = 0;
  for (qint64 i = 0; i < stored; ++i) {
    if (offset + prefix > blob.size())
      return false;

    quint32 length = 0;
    std::memcpy(&length, blob.constData() + offset, sizeof(length));
    length  = qFromLittleEndian(length);
    offset += prefix;

    if (offset + static_cast<qsizetype>(length) > blob.size())
      return false;

    if (i == wanted)
      out = QString::fromUtf8(blob.constData() + offset, static_cast<qsizetype>(length));

    offset += static_cast<qsizetype>(length);
  }

  return offset == blob.size();
}

}  // namespace Sessions

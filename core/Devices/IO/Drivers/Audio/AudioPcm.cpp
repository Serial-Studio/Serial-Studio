/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru <https://aspatru.com>
 *
 * This file is part of the proprietary features of Serial Studio and is
 * licensed under the Serial Studio Commercial License.
 *
 * Redistribution, modification, or use of this file in any form is permitted
 * only under the terms of a valid Serial Studio Commercial License obtained
 * from the author.
 *
 * This file must not be used or included in builds distributed under the
 * GNU General Public License (GPL) unless explicitly permitted by a
 * commercial agreement.
 *
 * For details, see:
 * https://github.com/Serial-Studio/Serial-Studio/blob/master/LICENSE.md
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include "IO/Drivers/Audio/AudioPcm.h"

#include <algorithm>
#include <QDebug>

#include "Core/SSAssert.h"

/**
 * @brief Appends the native bytes of a value to the output buffer.
 */
template<typename T>
static void appendRaw(QVector<quint8>& out, const T& value)
{
  const quint8* bytes = reinterpret_cast<const quint8*>(&value);
  for (size_t b = 0; b < sizeof(T); ++b)
    out.append(bytes[b]);
}

/**
 * @brief Packs a single CSV sample into native bytes for the given ma_format.
 */
bool IO::Drivers::AudioPcm::packCsvSample(ma_format format,
                                          const QByteArray& token,
                                          QVector<quint8>& out)
{
  bool ok = false;

  if (format == ma_format_u8) {
    int value = token.toInt(&ok);
    if (!ok) {
      qWarning() << "Invalid Unsigned 8-bit number:" << token;
      return false;
    }

    out.append(static_cast<quint8>(qBound(0, value, 255)));
    return true;
  }

  if (format == ma_format_s16) {
    int value = token.toInt(&ok);
    if (!ok) {
      qWarning() << "Invalid Signed 16-bit number:" << token;
      return false;
    }

    const qint16 sample = static_cast<qint16>(qBound(-32768, value, 32767));
    appendRaw(out, sample);
    return true;
  }

  if (format == ma_format_s24) {
    int value = token.toInt(&ok);
    if (!ok) {
      qWarning() << "Invalid Signed 24-bit number:" << token;
      return false;
    }

    value = qBound(-8388608, value, 8388607);
    out.append(static_cast<quint8>(value & 0xFF));
    out.append(static_cast<quint8>((value >> 8) & 0xFF));
    out.append(static_cast<quint8>((value >> 16) & 0xFF));
    return true;
  }

  if (format == ma_format_s32) {
    qint32 value = token.toInt(&ok);
    if (!ok) {
      qWarning() << "Invalid Signed 32-bit number:" << token;
      return false;
    }

    value = qBound(-2147483647, value, 2147483647);
    appendRaw(out, value);
    return true;
  }

  if (format == ma_format_f32) {
    float value = token.toFloat(&ok);
    if (!ok) {
      qWarning() << "Invalid 32-bit Float number:" << token;
      return false;
    }

    value = qBound(-1.0f, value, 1.0f);
    appendRaw(out, value);
    return true;
  }

  qWarning() << "Unsupported format:" << static_cast<int>(format);
  return false;
}

/**
 * @brief Packs a single normalized -1..1 CSV sample into native bytes for the given ma_format;
 * the integer encodings use the positive full scale so the round trip stays symmetric.
 */
bool IO::Drivers::AudioPcm::packNormalizedSample(ma_format format,
                                                 const QByteArray& token,
                                                 QVector<quint8>& out)
{
  bool ok      = false;
  float sample = token.toFloat(&ok);
  if (!ok) {
    qWarning() << "Invalid normalized sample:" << token;
    return false;
  }

  sample = qBound(-1.0f, sample, 1.0f);

  if (format == ma_format_f32) {
    appendRaw(out, sample);
    return true;
  }

  if (format == ma_format_u8) {
    out.append(static_cast<quint8>(qBound(0, qRound(sample * 127.0f) + 128, 255)));
    return true;
  }

  if (format == ma_format_s16) {
    const qint16 value = static_cast<qint16>(qRound(sample * 32767.0f));
    appendRaw(out, value);
    return true;
  }

  if (format == ma_format_s24) {
    const qint32 value = qRound(sample * 8388607.0f);
    out.append(static_cast<quint8>(value & 0xFF));
    out.append(static_cast<quint8>((value >> 8) & 0xFF));
    out.append(static_cast<quint8>((value >> 16) & 0xFF));
    return true;
  }

  if (format == ma_format_s32) {
    const auto value = static_cast<qint32>(qRound(static_cast<double>(sample) * 2147483647.0));
    appendRaw(out, value);
    return true;
  }

  qWarning() << "Unsupported format:" << static_cast<int>(format);
  return false;
}

//--------------------------------------------------------------------------------------------------
// CSV block packing
//--------------------------------------------------------------------------------------------------

/**
 * @brief Packs one CSV frame onto the end of @p out. A frame that fails is rolled back whole,
 *        because half a frame would shift every channel after it; the tokens are views into the
 *        caller's bytes, never copies, so a block of thousands of frames allocates nothing.
 */
static IO::Drivers::AudioPcm::CsvPack packCsvLine(const IO::Drivers::AudioPcm::CsvLayout& layout,
                                                  QByteArrayView line,
                                                  QVector<quint8>& out,
                                                  qsizetype& fields)
{
  using namespace IO::Drivers::AudioPcm;

  SS_ASSERT(layout.channels > 0, return CsvPack::BadValue);
  SS_ASSERT(!line.isEmpty(), return CsvPack::BadValue);

  fields = static_cast<qsizetype>(std::count(line.begin(), line.end(), ',')) + 1;
  if (fields != layout.channels)
    return CsvPack::ChannelMismatch;

  const qsizetype mark = out.size();
  qsizetype start      = 0;
  bool packed          = true;
  for (int i = 0; i < layout.channels && packed; ++i) {
    qsizetype end = line.indexOf(',', start);
    if (end < 0)
      end = line.size();

    const auto token = QByteArray::fromRawData(line.data() + start, end - start);
    packed           = layout.normalized ? packNormalizedSample(layout.format, token, out)
                                         : packCsvSample(layout.format, token, out);
    start            = end + 1;
  }

  if (packed)
    return CsvPack::Complete;

  out.resize(mark);
  return CsvPack::BadValue;
}

/**
 * @brief Packs the newline-separated CSV frames of @p text onto @p out, walking the text in place.
 *        Stops at the first frame that cannot be packed, or once @p out holds more than @p limit
 *        bytes, which the playback ring could never take. @p fields receives the value count of a
 *        frame with the wrong channel count.
 */
IO::Drivers::AudioPcm::CsvPack IO::Drivers::AudioPcm::packCsvBlock(const CsvLayout& layout,
                                                                   QByteArrayView text,
                                                                   qsizetype limit,
                                                                   QVector<quint8>& out,
                                                                   qsizetype& fields)
{
  SS_ASSERT(layout.channels > 0, return CsvPack::BadValue);
  SS_ASSERT(limit > 0, return CsvPack::Full);

  qsizetype start = 0;
  while (start < text.size()) {
    qsizetype end = text.indexOf('\n', start);
    if (end < 0)
      end = text.size();

    const auto line = text.sliced(start, end - start).trimmed();
    start           = end + 1;
    if (!line.isEmpty() && out.size() > limit)
      return CsvPack::Full;

    const auto status = line.isEmpty() ? CsvPack::Complete : packCsvLine(layout, line, out, fields);
    if (status != CsvPack::Complete)
      return status;
  }

  return CsvPack::Complete;
}

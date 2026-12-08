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

#include <algorithm>
#include <QByteArray>
#include <QtTypes>

namespace IO::CanWire {

inline constexpr quint8 kExtendedFlag          = 0x80;
inline constexpr quint8 kLongFrameDlcMarker    = 0xFF;
inline constexpr qsizetype kStandardHeaderSize = 3;
inline constexpr qsizetype kExtendedHeaderSize = 5;
inline constexpr qsizetype kPaddedPayloadSize  = 8;
inline constexpr qsizetype kMaxPayloadSize     = 64;
inline constexpr qsizetype kMinRecordSize      = kStandardHeaderSize + kPaddedPayloadSize;

/**
 * @brief Serializes one bus frame into the CAN driver's wire layout: [ID_hi, ID_lo, DLC, payload]
 *        padded to 11 bytes, or, extended, [0x80|ID28..24, ID23..16, ID15..8, ID7..0, DLC,
 *        payload] padded to 13. CAN FD payloads run to 64 bytes, so a record's size varies.
 */
[[nodiscard]] inline QByteArray serializeFrame(quint32 can_id,
                                               bool extended,
                                               const QByteArray& payload)
{
  const qsizetype header = extended ? kExtendedHeaderSize : kStandardHeaderSize;
  QByteArray data;
  data.reserve(header + std::max(kPaddedPayloadSize, payload.size()));

  if (extended) {
    data.append(static_cast<char>(kExtendedFlag | ((can_id >> 24) & 0x1F)));
    data.append(static_cast<char>((can_id >> 16) & 0xFF));
  }

  data.append(static_cast<char>((can_id >> 8) & 0xFF));
  data.append(static_cast<char>(can_id & 0xFF));
  data.append(static_cast<char>(static_cast<quint8>(payload.size())));
  data.append(payload);
  data.resize(std::max(data.size(), header + kPaddedPayloadSize), char(0));
  return data;
}

/**
 * @brief Returns the size of the serialized bus frame starting at @p bytes, or 0 when the bytes
 *        are not one whole frame. A reassembled long message carries the 0xFF length marker and
 *        no length of its own, so it also returns 0: it is published alone and stays one frame.
 */
[[nodiscard]] constexpr qsizetype canRecordLength(const char* bytes, qsizetype remaining) noexcept
{
  if (bytes == nullptr || remaining < kMinRecordSize)
    return 0;

  const bool extended    = (static_cast<quint8>(bytes[0]) & kExtendedFlag) != 0;
  const qsizetype header = extended ? kExtendedHeaderSize : kStandardHeaderSize;
  const auto dlc         = static_cast<qsizetype>(static_cast<quint8>(bytes[header - 1]));
  if (dlc > kMaxPayloadSize)
    return 0;

  const qsizetype length = header + std::max(kPaddedPayloadSize, dlc);
  return length <= remaining ? length : 0;
}

}  // namespace IO::CanWire

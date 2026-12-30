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

#include <algorithm>
#include <QByteArray>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QString>
#include <QVariant>
#include <utility>
#include <vector>

#include "Core/SSAssert.h"

namespace Sessions {

/**
 * @brief One recorded chunk of a device's byte stream, as replay hands it on (spec 0150).
 */
struct ReplayRawChunk {
  int deviceId;
  QByteArray data;
};

/**
 * @brief Most rows one window read returns: a bound for the loop, far above any real window.
 */
inline constexpr int kReplayRawMaxRows = 65536;

/**
 * @brief The `raw_bytes` rows of @p sessionId stamped after @p fromNs up to and including
 *        @p toNs, in recorded order. When they hold more than @p maxBytes the newest are kept,
 *        because a picture scanner needs the end of the window, not its start. An archive that
 *        predates the table fails the query and reads as empty.
 */
[[nodiscard]] inline std::vector<ReplayRawChunk> readReplayRawWindow(
  const QSqlDatabase& db, int sessionId, qint64 fromNs, qint64 toNs, qint64 maxBytes)
{
  SS_ASSERT(maxBytes > 0, return {});

  std::vector<ReplayRawChunk> chunks;
  if (!db.isOpen() || sessionId < 0 || toNs <= fromNs)
    return chunks;

  QSqlQuery q(db);
  q.setForwardOnly(true);
  const bool prepared =
    q.prepare(QStringLiteral("SELECT device_id, data FROM raw_bytes "
                             "WHERE session_id = ? AND timestamp_ns > ? AND timestamp_ns <= ? "
                             "ORDER BY timestamp_ns DESC, raw_id DESC"));
  q.addBindValue(sessionId);
  q.addBindValue(fromNs);
  q.addBindValue(toNs);
  if (!prepared || !q.exec())
    return chunks;

  qint64 bytes = 0;
  for (int row = 0; row < kReplayRawMaxRows && bytes < maxBytes && q.next(); ++row) {
    QByteArray data  = q.value(1).toByteArray();
    bytes           += data.size();
    chunks.push_back({q.value(0).toInt(), std::move(data)});
  }

  std::reverse(chunks.begin(), chunks.end());
  return chunks;
}

}  // namespace Sessions

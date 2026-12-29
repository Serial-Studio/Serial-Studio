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

#include <chrono>
#include <QMetaType>
#include <QSqlQuery>
#include <QString>
#include <QtGlobal>
#include <QVariant>
#include <vector>

namespace Sessions {

/**
 * @brief Where recorded data can be lost between a driver and the session file (spec 0144). The
 *        ordinal is internal; the file stores the name, so a reader keeps a site it does not know.
 */
enum class LossSite : int {
  LinkQueue     = 0,
  StreamBlock   = 1,
  RecorderQueue = 2,
  RawQueue      = 3,
  SnapshotQueue = 4,
};

inline constexpr int kLossSiteCount  = 5;
inline constexpr int kNoLossSource   = -1;
inline constexpr size_t kMaxLossRows = 256;

inline constexpr auto kLossTableSql = "CREATE TABLE IF NOT EXISTS session_losses ("
                                      "  loss_id    INTEGER PRIMARY KEY AUTOINCREMENT,"
                                      "  session_id INTEGER NOT NULL,"
                                      "  noticed_ns INTEGER NOT NULL,"
                                      "  site       TEXT NOT NULL,"
                                      "  source_id  INTEGER,"
                                      "  amount     INTEGER NOT NULL,"
                                      "  unit       TEXT NOT NULL"
                                      ")";

inline constexpr auto kLossIndexSql = "CREATE INDEX IF NOT EXISTS idx_losses_session_ts "
                                      "ON session_losses (session_id, noticed_ns)";

inline constexpr auto kLossInsertSql =
  "INSERT INTO session_losses (session_id, noticed_ns, site, source_id, amount, unit) "
  "VALUES (?, ?, ?, ?, ?, ?)";

/**
 * @brief The name a loss site is stored under.
 */
[[nodiscard]] constexpr const char* lossSiteName(LossSite site) noexcept
{
  constexpr const char* kNames[kLossSiteCount] = {
    "link-queue", "stream-block", "recorder-queue", "raw-queue", "snapshot-queue"};
  const int index = static_cast<int>(site);
  return (index >= 0 && index < kLossSiteCount) ? kNames[index] : "unknown";
}

/**
 * @brief What one unit of a loss at @p site is.
 */
[[nodiscard]] constexpr const char* lossSiteUnit(LossSite site) noexcept
{
  constexpr const char* kUnits[kLossSiteCount] = {"frames", "blocks", "blocks", "chunks", "rows"};
  const int index                              = static_cast<int>(site);
  return (index >= 0 && index < kLossSiteCount) ? kUnits[index] : "items";
}

/**
 * @brief One counter as it reads now: a running total owned by the site, never a delta.
 */
struct LossReading {
  LossSite site;
  int sourceId;
  quint64 total;
};

/**
 * @brief One loss to record: what, whose, how much, and when the sample noticed it.
 */
struct LossEntry {
  std::chrono::steady_clock::time_point noticed;
  LossSite site;
  int sourceId;
  quint64 amount;
};

/**
 * @brief Turns counter totals sampled once a second into loss entries, and keeps what the writer
 *        could not take until it can (spec 0144 R4, R5). Pure: no clock, no queue, no database.
 */
class LossLedger {
public:
  /**
   * @brief A session opened: every counter's current total becomes its zero, nothing is pending.
   */
  void rebase(const std::vector<LossReading>& readings)
  {
    m_rows.clear();
    for (const auto& reading : readings)
      if (auto* row = rowFor(reading.site, reading.sourceId))
        row->last = reading.total;
  }

  /**
   * @brief Adds each counter's growth since the last sample to what is pending. A total that fell
   *        means its owner was recreated, so everything it shows was lost since then.
   */
  void sample(const std::vector<LossReading>& readings)
  {
    for (const auto& reading : readings) {
      auto* row = rowFor(reading.site, reading.sourceId);
      if (!row)
        continue;

      const quint64 delta  = reading.total >= row->last ? reading.total - row->last : reading.total;
      row->pending        += delta;
      row->last            = reading.total;
    }
  }

  /**
   * @brief Hands one entry per site and source with a pending amount to @p offer. An entry it
   *        refuses stays pending and is offered again, larger, at the next sample. Returns how
   *        many were taken.
   */
  template<typename Offer>
  int drain(std::chrono::steady_clock::time_point noticed, Offer&& offer)
  {
    int taken = 0;
    for (auto& row : m_rows) {
      if (row.pending == 0)
        continue;

      if (!offer(LossEntry{noticed, row.site, row.sourceId, row.pending}))
        continue;

      row.pending = 0;
      ++taken;
    }

    return taken;
  }

  /**
   * @brief The amount sampled and not yet handed over, across every site.
   */
  [[nodiscard]] quint64 pending() const noexcept
  {
    quint64 total = 0;
    for (const auto& row : m_rows)
      total += row.pending;

    return total;
  }

private:
  struct Row {
    LossSite site;
    int sourceId;
    quint64 last;
    quint64 pending;
  };

  /**
   * @brief The row for one counter, created on first sight; null once the table is full, so a
   *        runaway source list cannot grow it without bound.
   */
  [[nodiscard]] Row* rowFor(LossSite site, int sourceId)
  {
    for (auto& row : m_rows)
      if (row.site == site && row.sourceId == sourceId)
        return &row;

    if (m_rows.size() >= kMaxLossRows)
      return nullptr;

    m_rows.push_back(Row{site, sourceId, 0, 0});
    return &m_rows.back();
  }

  std::vector<Row> m_rows;
};

/**
 * @brief Writes one loss record through @p prepared (kLossInsertSql). The one insert the session
 *        worker and its test share; a loss with no source stores NULL.
 */
[[nodiscard]] inline bool insertLossRow(QSqlQuery& prepared,
                                        int sessionId,
                                        qint64 noticedNs,
                                        const LossEntry& entry)
{
  prepared.bindValue(0, sessionId);
  prepared.bindValue(1, noticedNs);
  prepared.bindValue(2, QString::fromLatin1(lossSiteName(entry.site)));
  prepared.bindValue(
    3, entry.sourceId >= 0 ? QVariant(entry.sourceId) : QVariant(QMetaType(QMetaType::Int)));
  prepared.bindValue(4, static_cast<qint64>(entry.amount));
  prepared.bindValue(5, QString::fromLatin1(lossSiteUnit(entry.site)));
  return prepared.exec();
}

}  // namespace Sessions

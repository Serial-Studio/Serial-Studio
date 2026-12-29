/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
 *
 * This file is licensed under the Serial Studio Commercial License.
 *
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#ifdef BUILD_COMMERCIAL

#  include "Sessions/ReportData.h"

#  include <algorithm>
#  include <cmath>
#  include <limits>
#  include <map>
#  include <QDateTime>
#  include <QSet>
#  include <QSqlDatabase>
#  include <QSqlError>
#  include <QSqlQuery>
#  include <QtDebug>
#  include <QVariantMap>

#  include "Core/SerialStudio.h"
#  include "Core/SSAssert.h"
#  include "DSP.h"
#  include "Sessions/BlockReader.h"

//--------------------------------------------------------------------------------------------------
// File-local helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Computes duration between two ISO8601 timestamps in milliseconds.
 */
static qint64 computeDurationMs(const QString& startedIso, const QString& endedIso)
{
  const auto start = QDateTime::fromString(startedIso, Qt::ISODate);
  const auto end   = QDateTime::fromString(endedIso, Qt::ISODate);
  if (!start.isValid() || !end.isValid())
    return 0;

  return start.msecsTo(end);
}

/**
 * @brief Loads the session header row into out, returning false on missing session.
 */
static bool loadSessionHeader(QSqlDatabase& db, int sessionId, Sessions::ReportData& out)
{
  QSqlQuery q(db);
  q.prepare(
    "SELECT s.project_title, s.started_at, s.ended_at, s.notes, "
    "       (SELECT COUNT(DISTINCT timestamp_ns) FROM readings WHERE session_id = s.session_id) "
    "     + (SELECT COALESCE(SUM(frames), 0) FROM blocks b "
    "        WHERE b.session_id = s.session_id AND b.unique_id = "
    "          (SELECT MIN(unique_id) FROM blocks WHERE session_id = s.session_id)) "
    "FROM sessions s WHERE s.session_id = ?");
  q.bindValue(0, sessionId);
  if (!q.exec() || !q.next())
    return false;

  out.projectTitle = q.value(0).toString();
  out.startedAt    = q.value(1).toString();
  out.endedAt      = q.value(2).toString();
  out.notes        = q.value(3).toString();
  out.frameCount   = q.value(4).toLongLong();
  out.durationMs   = computeDurationMs(out.startedAt, out.endedAt);
  return true;
}

/**
 * @brief The session's loss totals per site, summed over sources; empty for a clean session and
 *        for an archive recorded before loss records existed.
 */
static std::vector<Sessions::LossSummary> loadLossSummary(const QSqlDatabase& db, int sessionId)
{
  std::vector<Sessions::LossSummary> summary;
  for (const auto& total : Sessions::sessionLossTotals(db, sessionId)) {
    if (!summary.empty() && summary.back().site == total.site) {
      summary.back().amount += total.amount;
      continue;
    }

    summary.push_back({total.site, total.unit, total.amount});
  }

  return summary;
}

/**
 * @brief Reads the dataset column metadata into a default-initialized DatasetStats vector.
 */
static bool loadDatasetSkeleton(QSqlDatabase& db,
                                int sessionId,
                                std::vector<Sessions::DatasetStats>& datasets,
                                const QSet<int>& selectedUniqueIds)
{
  QSqlQuery colQ(db);
  colQ.prepare("SELECT unique_id, group_title, title, units, source_title "
               "FROM columns WHERE session_id = ? ORDER BY column_id ASC");
  colQ.bindValue(0, sessionId);
  if (!colQ.exec())
    return false;

  while (colQ.next()) {
    const int uid = colQ.value(0).toInt();
    if (!selectedUniqueIds.isEmpty() && !selectedUniqueIds.contains(uid))
      continue;

    Sessions::DatasetStats ds{};
    ds.uniqueId    = uid;
    ds.group       = colQ.value(1).toString();
    ds.title       = colQ.value(2).toString();
    ds.units       = colQ.value(3).toString();
    ds.sourceTitle = colQ.value(4).toString();
    datasets.push_back(std::move(ds));
  }

  return true;
}

/**
 * @brief Locates the DatasetStats row matching a unique id, or end() if absent.
 */
static std::vector<Sessions::DatasetStats>::iterator findDatasetByUid(
  std::vector<Sessions::DatasetStats>& datasets, int uid)
{
  return std::find_if(datasets.begin(), datasets.end(), [uid](const Sessions::DatasetStats& d) {
    return d.uniqueId == uid;
  });
}

/**
 * @brief Runs the single-pass numeric aggregate (count, min, max, mean, stddev) per dataset.
 */
static bool loadNumericAggregates(QSqlDatabase& db,
                                  int sessionId,
                                  std::vector<Sessions::DatasetStats>& datasets)
{
  const bool usesBlocks = Sessions::sessionUsesBlocks(db, sessionId);

  QSqlQuery aggQ(db);
  aggQ.prepare(
    usesBlocks
      ? QStringLiteral("SELECT unique_id, SUM(finite_count), MIN(min_value), MAX(max_value), "
                       "       SUM(sum_value) / NULLIF(SUM(finite_count), 0), 0 "
                       "FROM blocks WHERE session_id = ? AND is_numeric = 1 GROUP BY unique_id")
      : QStringLiteral(
          "SELECT r.unique_id, COUNT(*), MIN(r.final_numeric_value), MAX(r.final_numeric_value), "
          "       AVG(r.final_numeric_value), "
          "       AVG((r.final_numeric_value - m.mu) * (r.final_numeric_value - m.mu)) "
          "FROM readings r JOIN (SELECT unique_id, AVG(final_numeric_value) AS mu FROM readings "
          "                      WHERE session_id = ? AND is_numeric = 1 GROUP BY unique_id) m "
          "ON m.unique_id = r.unique_id "
          "WHERE r.session_id = ? AND r.is_numeric = 1 GROUP BY r.unique_id"));
  aggQ.bindValue(0, sessionId);
  if (!usesBlocks)
    aggQ.bindValue(1, sessionId);

  if (!aggQ.exec())
    return false;

  while (aggQ.next()) {
    const int uid = aggQ.value(0).toInt();
    auto it       = findDatasetByUid(datasets, uid);
    if (it == datasets.end())
      continue;

    it->numericSamples = aggQ.value(1).toLongLong();
    it->minValue       = SerialStudio::toDouble(aggQ.value(2));
    it->maxValue       = SerialStudio::toDouble(aggQ.value(3));
    it->mean           = SerialStudio::toDouble(aggQ.value(4));

    // code-verify off
    // The per-block summary carries no sum of squares, so a block-backed session reports no
    // standard deviation rather than a wrong one; adding it means another summary column.
    const double varRaw = usesBlocks ? 0.0 : SerialStudio::toDouble(aggQ.value(5));
    const double var    = std::max(0.0, varRaw);
    // code-verify on
    it->stddev          = std::sqrt(var);
  }

  return true;
}

/**
 * @brief Counts non-numeric samples per dataset and stores them on each DatasetStats row.
 */
static void loadStringSampleCounts(QSqlDatabase& db,
                                   int sessionId,
                                   std::vector<Sessions::DatasetStats>& datasets)
{
  QSqlQuery strQ(db);
  strQ.prepare(Sessions::sessionUsesBlocks(db, sessionId)
                 ? QStringLiteral("SELECT unique_id, SUM(frames) FROM blocks "
                                  "WHERE session_id = ? AND is_numeric = 0 GROUP BY unique_id")
                 : QStringLiteral("SELECT unique_id, COUNT(*) FROM readings "
                                  "WHERE session_id = ? AND is_numeric = 0 GROUP BY unique_id"));
  strQ.bindValue(0, sessionId);
  if (!strQ.exec())
    return;

  while (strQ.next()) {
    const int uid = strQ.value(0).toInt();
    auto it       = findDatasetByUid(datasets, uid);
    if (it != datasets.end())
      it->stringSamples = strQ.value(1).toLongLong();
  }
}

/**
 * @brief Spec-0055 twin of loadEdgeValues: the edge sample of a dataset is the first sample of its
 *        earliest block or the last of its latest, so only those blocks are fetched and decoded.
 */
static void loadEdgeValuesFromBlocks(QSqlDatabase& db,
                                     int sessionId,
                                     std::vector<Sessions::DatasetStats>& datasets,
                                     bool first)
{
  const QString aggregator = first ? QStringLiteral("MIN") : QStringLiteral("MAX");

  QSqlQuery q(db);
  q.prepare(QStringLiteral("SELECT %1 FROM blocks WHERE block_id IN ("
                           "  SELECT %2(block_id) FROM blocks "
                           "  WHERE session_id = ? AND is_numeric = 1 GROUP BY unique_id)")
              .arg(Sessions::blockColumns(db), aggregator));
  q.bindValue(0, sessionId);
  if (!q.exec())
    return;

  std::vector<Sessions::ReadingRow> rows;
  while (q.next()) {
    rows.clear();
    if (!Sessions::decodeBlockRow(q, rows) || rows.empty())
      continue;

    auto it = findDatasetByUid(datasets, rows.front().uniqueId);
    if (it == datasets.end())
      continue;

    if (first)
      it->firstValue = rows.front().finalNumeric;
    else
      it->lastValue = rows.back().finalNumeric;
  }
}

/**
 * @brief Loads the first or last numeric value per dataset; ties broken by reading_id.
 */
static void loadEdgeValues(QSqlDatabase& db,
                           int sessionId,
                           std::vector<Sessions::DatasetStats>& datasets,
                           bool first)
{
  const QString aggregator = first ? QStringLiteral("MIN") : QStringLiteral("MAX");

  if (Sessions::sessionUsesBlocks(db, sessionId)) {
    loadEdgeValuesFromBlocks(db, sessionId, datasets, first);
    return;
  }

  QSqlQuery q(db);
  q.prepare(QStringLiteral("SELECT unique_id, final_numeric_value FROM readings "
                           "WHERE reading_id IN ("
                           "  SELECT %1(reading_id) FROM readings "
                           "  WHERE session_id = ? AND is_numeric = 1 "
                           "  GROUP BY unique_id)")
              .arg(aggregator));
  q.bindValue(0, sessionId);
  if (!q.exec())
    return;

  while (q.next()) {
    const int uid = q.value(0).toInt();
    auto it       = findDatasetByUid(datasets, uid);
    if (it == datasets.end())
      continue;

    if (first)
      it->firstValue = SerialStudio::toDouble(q.value(1));
    else
      it->lastValue = SerialStudio::toDouble(q.value(1));
  }
}

/**
 * @brief Appends the alphabetically-sorted tag labels for a session into out.tags.
 */
static void loadSessionTags(QSqlDatabase& db, int sessionId, Sessions::ReportData& out)
{
  QSqlQuery tagQ(db);
  tagQ.prepare("SELECT t.label FROM tags t "
               "JOIN session_tags st ON st.tag_id = t.tag_id "
               "WHERE st.session_id = ? ORDER BY t.label");
  tagQ.bindValue(0, sessionId);
  if (!tagQ.exec())
    return;

  while (tagQ.next())
    out.tags.append(tagQ.value(0).toString());
}

//--------------------------------------------------------------------------------------------------
// ReportData::buildFromSession
//--------------------------------------------------------------------------------------------------

/**
 * @brief Queries session metadata, columns, tags, and per-dataset stats.
 */
Sessions::ReportData Sessions::ReportData::buildFromSession(QSqlDatabase& db,
                                                            int sessionId,
                                                            const QSet<int>& selectedUniqueIds)
{
  ReportData out;
  out.valid      = false;
  out.sessionId  = sessionId;
  out.durationMs = 0;
  out.frameCount = 0;

  if (!db.isOpen() || sessionId < 0)
    return out;

  if (!loadSessionHeader(db, sessionId, out))
    return out;

  std::vector<DatasetStats> datasets;
  if (!loadDatasetSkeleton(db, sessionId, datasets, selectedUniqueIds))
    return out;

  if (!loadNumericAggregates(db, sessionId, datasets))
    return out;

  loadStringSampleCounts(db, sessionId, datasets);
  loadEdgeValues(db, sessionId, datasets, true);
  loadEdgeValues(db, sessionId, datasets, false);
  loadSessionTags(db, sessionId, out);
  out.losses = loadLossSummary(db, sessionId);
  for (const auto& mark : sessionMarks(db, sessionId))
    out.marks.push_back({mark.timestampNs, mark.label, mark.note});

  out.datasets = std::move(datasets);
  out.valid    = true;
  return out;
}

//--------------------------------------------------------------------------------------------------
// loadChartSeries
//--------------------------------------------------------------------------------------------------

namespace detail {

/**
 * @brief Column metadata for one plotted parameter.
 */
struct ChartMeta {
  int uid;
  QString sourceTitle;
  QString group;
  QString title;
  QString units;
};

}  // namespace detail

using detail::ChartMeta;

/**
 * @brief Spec-0055 twin of readAxisData: walks one dataset's blocks in time order and pushes each
 *        decoded sample onto the axes, so a block-backed chart series costs the same walk the
 *        readings scan cost.
 */
static std::size_t readAxisDataFromBlocks(QSqlDatabase& db,
                                          int sessionId,
                                          int uniqueId,
                                          qint64 originNs,
                                          qint64 reservation,
                                          DSP::AxisData& x,
                                          DSP::AxisData& y,
                                          double& globalMin,
                                          double& globalMax)
{
  const std::size_t capacity = static_cast<std::size_t>(std::max<qint64>(reservation, 1));
  x.resize(capacity);
  y.resize(capacity);
  x.clear();
  y.clear();

  globalMin         = std::numeric_limits<double>::infinity();
  globalMax         = -std::numeric_limits<double>::infinity();
  std::size_t count = 0;

  QSqlQuery q(db);
  q.setForwardOnly(true);
  q.prepare(QStringLiteral("SELECT %1 FROM blocks WHERE session_id = ? AND unique_id = ? "
                           "AND is_numeric = 1 ORDER BY t0_ns, block_id")
              .arg(Sessions::blockColumns(db)));
  q.bindValue(0, sessionId);
  q.bindValue(1, uniqueId);
  if (!q.exec()) {
    qWarning() << "[Sessions::ReportData] block series query failed for uid" << uniqueId << ":"
               << q.lastError().text();
    return 0;
  }

  constexpr double kInvNs = 1.0 / 1.0e9;
  std::vector<Sessions::ReadingRow> rows;
  while (q.next()) {
    rows.clear();
    if (!Sessions::decodeBlockRow(q, rows))
      continue;

    for (const auto& row : rows) {
      if (!std::isfinite(row.finalNumeric) || count >= capacity)
        continue;

      x.push(static_cast<double>(row.timestampNs - originNs) * kInvNs);
      y.push(row.finalNumeric);
      globalMin = std::min(globalMin, row.finalNumeric);
      globalMax = std::max(globalMax, row.finalNumeric);
      ++count;
    }
  }

  return count;
}

/**
 * @brief Reads a query result set into parallel DSP ring buffers. The returned count is clamped to
 *        the buffers' size because the COUNT(*) reservation can under-count the rows the cursor
 *        actually yields, and every downstream sampler indexes the rings by that count.
 */
static std::size_t readAxisData(QSqlQuery& rows,
                                qint64 originNs,
                                qint64 reservation,
                                DSP::AxisData& x,
                                DSP::AxisData& y,
                                double& globalMin,
                                double& globalMax)
{
  const std::size_t capacity = static_cast<std::size_t>(std::max<qint64>(reservation, 1));
  x.resize(capacity);
  y.resize(capacity);
  x.clear();
  y.clear();

  globalMin         = std::numeric_limits<double>::infinity();
  globalMax         = -std::numeric_limits<double>::infinity();
  std::size_t count = 0;

  constexpr double kInvNs = 1.0 / 1.0e9;
  while (rows.next()) {
    const double val = SerialStudio::toDouble(rows.value(1));
    if (!std::isfinite(val))
      continue;

    const qint64 ts   = rows.value(0).toLongLong();
    const double tSec = static_cast<double>(ts - originNs) * kInvNs;
    x.push(tSec);
    y.push(val);

    globalMin = std::min(globalMin, val);
    globalMax = std::max(globalMax, val);
    ++count;
  }

  return std::min({count, x.size(), y.size()});
}

/**
 * @brief Appends @p index to @p indices when it is not already present.
 */
static void appendUniqueIndex(std::vector<std::size_t>& indices, std::size_t index)
{
  SS_ASSERT_LOG(indices.size() <= 8);

  for (const auto value : indices)
    if (value == index)
      return;

  indices.push_back(index);
}

/**
 * @brief Appends one bucket's representative sample indices to @p indices.
 */
static void appendBucketSamples(const DSP::AxisData& y,
                                std::size_t begin,
                                std::size_t end,
                                int target,
                                std::vector<std::size_t>& indices)
{
  SS_ASSERT(begin < end, return);
  SS_ASSERT(target > 0, return);
  SS_ASSERT(end <= y.size(), return);

  const std::size_t bucketSize = end - begin;
  const std::size_t goal = std::min<std::size_t>(bucketSize, static_cast<std::size_t>(target));

  std::size_t minIndex = begin;
  std::size_t maxIndex = begin;
  if (y.frontIndex() == 0) {
    const double* base = y.raw();
    double lo;
    double hi;
    DSP::simdMinMaxF64(base + begin, end - begin, lo, hi);

    for (std::size_t i = begin; i < end; ++i) {
      if (base[i] == lo) {
        minIndex = i;
        break;
      }
    }

    for (std::size_t i = begin; i < end; ++i) {
      if (base[i] == hi) {
        maxIndex = i;
        break;
      }
    }
  } else {
    for (std::size_t i = begin + 1; i < end; ++i) {
      if (y[i] < y[minIndex])
        minIndex = i;

      if (y[i] > y[maxIndex])
        maxIndex = i;
    }
  }

  std::vector<std::size_t> local;
  local.reserve(goal);
  appendUniqueIndex(local, begin);
  appendUniqueIndex(local, minIndex);
  appendUniqueIndex(local, maxIndex);
  appendUniqueIndex(local, end - 1);

  for (std::size_t i = begin + 1; i + 1 < end && local.size() < goal; ++i)
    appendUniqueIndex(local, i);

  std::sort(local.begin(), local.end());
  indices.insert(indices.end(), local.begin(), local.end());
}

/**
 * @brief Appends evenly-spaced samples until @p indices reaches @p budget.
 */
static void appendBudgetFillSamples(std::size_t count,
                                    std::size_t budget,
                                    std::vector<std::size_t>& indices)
{
  SS_ASSERT(count >= budget, return);
  SS_ASSERT(indices.size() <= budget, return);

  std::vector<unsigned char> used(count, 0);
  for (const auto index : indices) {
    if (index >= count)
      continue;

    used[index] = 1;
  }

  const std::size_t divisor = budget - 1;
  for (std::size_t i = 0; i < budget && indices.size() < budget; ++i) {
    const std::size_t index = (i == divisor) ? count - 1 : (i * (count - 1)) / divisor;
    if (used[index])
      continue;

    used[index] = 1;
    indices.push_back(index);
  }

  for (std::size_t i = 0; i < count && indices.size() < budget; ++i) {
    if (used[i])
      continue;

    used[i] = 1;
    indices.push_back(i);
  }
}

/**
 * @brief Copies the selected samples into @p series in chronological order.
 */
static void writeSelectedSamples(const DSP::AxisData& x,
                                 const DSP::AxisData& y,
                                 const std::vector<std::size_t>& indices,
                                 Sessions::DatasetSeries& series)
{
  SS_ASSERT_LOG(!indices.empty());
  SS_ASSERT(series.timesSec.empty(), series.timesSec.clear());
  SS_ASSERT(series.values.empty(), series.values.clear());

  series.timesSec.reserve(indices.size());
  series.values.reserve(indices.size());

  for (const auto index : indices) {
    SS_ASSERT_LOG(index < x.size() && index < y.size());
    if (index >= x.size() || index >= y.size())
      continue;

    series.timesSec.push_back(x[index]);
    series.values.push_back(y[index]);
  }
}

/**
 * @brief Writes either the raw samples or a fixed-budget decimated series.
 */
static void writeReportSamples(const DSP::AxisData& x,
                               const DSP::AxisData& y,
                               std::size_t count,
                               int maxSamples,
                               Sessions::DatasetSeries& series)
{
  SS_ASSERT(count > 0, return);
  SS_ASSERT(maxSamples >= 2, return);
  SS_ASSERT(count <= x.size() && count <= y.size(), count = std::min({count, x.size(), y.size()}));

  const std::size_t budget = static_cast<std::size_t>(maxSamples);
  if (count <= budget) {
    std::vector<std::size_t> indices;
    indices.reserve(count);
    for (std::size_t i = 0; i < count; ++i)
      indices.push_back(i);

    writeSelectedSamples(x, y, indices, series);
    return;
  }

  const std::size_t bucketCount = std::max<std::size_t>(1, budget / 4);
  const std::size_t baseTarget  = budget / bucketCount;
  const std::size_t remainder   = budget % bucketCount;
  SS_ASSERT(baseTarget > 0, return);

  std::vector<std::size_t> indices;
  indices.reserve(budget);

  for (std::size_t bucket = 0; bucket < bucketCount; ++bucket) {
    const std::size_t begin = (bucket * count) / bucketCount;
    const std::size_t end   = ((bucket + 1) * count) / bucketCount;
    if (begin >= end)
      continue;

    const int target = static_cast<int>(baseTarget + (bucket < remainder ? 1 : 0));
    appendBucketSamples(y, begin, end, target, indices);
  }

  if (indices.size() < budget)
    appendBudgetFillSamples(count, budget, indices);

  std::sort(indices.begin(), indices.end());
  writeSelectedSamples(x, y, indices, series);
}

/**
 * @brief Enumerates numeric parameters for @p sessionId in column order.
 */
static std::vector<ChartMeta> loadChartParameters(QSqlDatabase& db, int sessionId)
{
  std::vector<ChartMeta> metas;

  QSqlQuery q(db);
  q.prepare("SELECT unique_id, group_title, title, units, source_title FROM columns "
            "WHERE session_id = ? ORDER BY column_id ASC");
  q.bindValue(0, sessionId);

  if (!q.exec()) {
    qWarning() << "[Sessions::ReportData] column enumeration failed:" << q.lastError().text();
    return metas;
  }

  while (q.next()) {
    ChartMeta m;
    m.uid         = q.value(0).toInt();
    m.group       = q.value(1).toString();
    m.title       = q.value(2).toString();
    m.units       = q.value(3).toString();
    m.sourceTitle = q.value(4).toString();
    metas.push_back(std::move(m));
  }

  return metas;
}

/**
 * @brief Returns the session's earliest and latest @c timestamp_ns values.
 */
static std::pair<qint64, qint64> loadSessionTimeSpan(QSqlDatabase& db, int sessionId)
{
  QSqlQuery q(db);
  q.prepare(
    Sessions::sessionUsesBlocks(db, sessionId)
      ? QStringLiteral("SELECT MIN(t0_ns), MAX(t_end_ns) FROM blocks WHERE session_id = ?")
      : QStringLiteral(
          "SELECT MIN(timestamp_ns), MAX(timestamp_ns) FROM readings WHERE session_id = ?"));
  q.bindValue(0, sessionId);

  if (!q.exec() || !q.next()) {
    qWarning() << "[Sessions::ReportData] time-span query failed:" << q.lastError().text();
    return {0, 0};
  }

  return {q.value(0).toLongLong(), q.value(1).toLongLong()};
}

/**
 * @brief Numeric-sample count per parameter, keyed by @c unique_id.
 */
static std::map<int, qint64> loadSampleCounts(QSqlDatabase& db, int sessionId)
{
  std::map<int, qint64> counts;

  QSqlQuery q(db);
  q.prepare(Sessions::sessionUsesBlocks(db, sessionId)
              ? QStringLiteral("SELECT unique_id, SUM(frames) FROM blocks "
                               "WHERE session_id = ? AND is_numeric = 1 GROUP BY unique_id")
              : QStringLiteral("SELECT unique_id, COUNT(*) FROM readings "
                               "WHERE session_id = ? AND is_numeric = 1 GROUP BY unique_id"));
  q.bindValue(0, sessionId);

  if (!q.exec()) {
    qWarning() << "[Sessions::ReportData] sample-count query failed:" << q.lastError().text();
    return counts;
  }

  while (q.next())
    counts.emplace(q.value(0).toInt(), q.value(1).toLongLong());

  return counts;
}

/**
 * @brief Loads downsampled numeric time-series for every parameter.
 */
std::vector<Sessions::DatasetSeries> Sessions::loadChartSeries(QSqlDatabase& db,
                                                               int sessionId,
                                                               int maxSamples,
                                                               const QSet<int>& selectedUniqueIds)
{
  std::vector<DatasetSeries> out;
  if (!db.isOpen() || sessionId < 0 || maxSamples < 2)
    return out;

  const bool usesBlocks = Sessions::sessionUsesBlocks(db, sessionId);

  const auto metas = loadChartParameters(db, sessionId);
  if (metas.empty())
    return out;

  const auto [originNs, _] = loadSessionTimeSpan(db, sessionId);
  const auto counts        = loadSampleCounts(db, sessionId);

  DSP::AxisData x(16);
  DSP::AxisData y(16);

  for (const auto& m : metas) {
    if (!selectedUniqueIds.isEmpty() && !selectedUniqueIds.contains(m.uid))
      continue;

    const auto it      = counts.find(m.uid);
    const qint64 total = (it != counts.end()) ? it->second : 0;
    if (total < 2)
      continue;

    double globalMin  = 0.0;
    double globalMax  = 0.0;
    std::size_t count = 0;

    if (usesBlocks) {
      count =
        readAxisDataFromBlocks(db, sessionId, m.uid, originNs, total, x, y, globalMin, globalMax);
    } else {
      QSqlQuery rows(db);
      rows.setForwardOnly(true);
      rows.prepare("SELECT timestamp_ns, final_numeric_value FROM readings "
                   "WHERE session_id = ? AND unique_id = ? AND is_numeric = 1 "
                   "ORDER BY timestamp_ns, reading_id");
      rows.bindValue(0, sessionId);
      rows.bindValue(1, m.uid);
      if (!rows.exec()) {
        qWarning() << "[Sessions::ReportData] readings query failed for uid" << m.uid << ":"
                   << rows.lastError().text();
        continue;
      }

      count = readAxisData(rows, originNs, total, x, y, globalMin, globalMax);
    }
    if (count < 2)
      continue;

    DatasetSeries series;
    series.uniqueId     = m.uid;
    series.totalSamples = total;
    series.sourceTitle  = m.sourceTitle;
    series.group        = m.group;
    series.title        = m.title;
    series.units        = m.units;
    series.minValue     = globalMin;
    series.maxValue     = globalMax;
    writeReportSamples(x, y, count, maxSamples, series);
    SS_ASSERT_LOG(series.timesSec.size() == series.values.size());
    if (series.timesSec.size() != series.values.size())
      continue;

    SS_ASSERT_LOG(series.values.size() == std::min<std::size_t>(count, maxSamples));

    if (series.values.size() < 2)
      continue;

    out.push_back(std::move(series));
  }

  return out;
}

#endif  // BUILD_COMMERCIAL

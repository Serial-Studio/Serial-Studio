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

#include <optional>
#include <QDebug>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>
#include <vector>

#include "Core/SerialStudio.h"
#include "Sessions/StreamBlockCodec.h"

namespace Sessions {

/**
 * @brief One materialised per-sample reading, the shape every session reader worked in before
 *        spec 0055 unified the storage into blocks.
 */
struct ReadingRow {
  qint64 timestampNs  = 0;
  int uniqueId        = 0;
  double rawNumeric   = 0.0;
  double finalNumeric = 0.0;
  QString rawString;
  QString finalString;
  bool isNumeric = true;
};

/**
 * @brief The spec-0055 columns of a `blocks` row, in decode order. Never selected on its own:
 *        blockColumns() appends the spec-0138 layout column, or a literal 0 where the archive
 *        predates it, so the query and the decoder cannot drift apart.
 */
inline constexpr auto kBlockBaseColumns = "unique_id, t0_ns, dt_ns, frames, is_numeric, "
                                          "values_blob, raw_values, texts, raw_texts, times";

/**
 * @brief Whether @p table of the open archive has @p column. An archive opened read-only is never
 *        migrated, so a reader asks instead of naming a column the file may not have.
 */
[[nodiscard]] inline bool archiveHasColumn(const QSqlDatabase& db,
                                           const QString& table,
                                           const QString& column)
{
  QSqlQuery probe(db);
  if (!probe.exec(QStringLiteral("PRAGMA table_info(\"%1\")").arg(table))) {
    qWarning() << "[Sessions] Column probe on" << table << "failed:" << probe.lastError().text();
    return false;
  }

  while (probe.next())
    if (probe.value(1).toString().compare(column, Qt::CaseInsensitive) == 0)
      return true;

  return false;
}

/**
 * @brief The select-list term for a row's layout: the `encoding` column, or 0 (plain) for an
 *        archive written before spec 0138.
 */
[[nodiscard]] inline QString blockEncodingColumn(const QSqlDatabase& db)
{
  return archiveHasColumn(db, QStringLiteral("blocks"), QStringLiteral("encoding"))
         ? QStringLiteral("encoding")
         : QStringLiteral("0");
}

/**
 * @brief Column list every `blocks` SELECT feeding decodeBlockRow() must use, in this order.
 *        Probes the archive, so a caller on a per-frame path builds it once and keeps it.
 */
[[nodiscard]] inline QString blockColumns(const QSqlDatabase& db)
{
  return QLatin1String(kBlockBaseColumns) + QStringLiteral(", ") + blockEncodingColumn(db);
}

/**
 * @brief Expands a block's timing into one absolute nanosecond stamp per sample: a uniform grid
 *        derives them from t0 + i * dt, an irregular block (dt 0) reads its explicit offsets.
 */
[[nodiscard]] inline bool expandBlockTimes(
  qint64 t0Ns, qint64 dtNs, qint64 frames, const QByteArray& timesBlob, std::vector<qint64>& out)
{
  if (frames < 0 || frames > kMaxBlockFrames)
    return false;

  if (dtNs != 0) {
    out.resize(static_cast<std::size_t>(frames));
    for (qint64 i = 0; i < frames; ++i)
      out[static_cast<std::size_t>(i)] = t0Ns + i * dtNs;

    return true;
  }

  std::vector<qint64> offsets;
  if (!unpackStreamTimes(timesBlob, frames, offsets))
    return false;

  out.resize(static_cast<std::size_t>(frames));
  for (qint64 i = 0; i < frames; ++i)
    out[static_cast<std::size_t>(i)] = t0Ns + offsets[static_cast<std::size_t>(i)];

  return true;
}

/**
 * @brief The fields of the `blocks` row a blockColumns() query points at, before any blob decode.
 */
struct BlockRowFields {
  int uniqueId   = 0;
  qint64 t0Ns    = 0;
  qint64 dtNs    = 0;
  qint64 frames  = 0;
  bool isNumeric = true;
  int encoding   = kEncodingPlain;
  QByteArray values;
  QByteArray raws;
  QByteArray texts;
  QByteArray rawText;
  QByteArray times;
};

/**
 * @brief Rows longer than this take the whole-row decode in decodeBlockRowAt(). The recorder
 *        writes at most 64 samples to an irregular row, so only a foreign archive exceeds it.
 */
inline constexpr qint64 kSingleSampleReadMaxFrames = 256;

/**
 * @brief Reads the current row's fields. A NULL layout column reads as 0, the plain layout.
 */
[[nodiscard]] inline BlockRowFields readBlockRowFields(const QSqlQuery& query)
{
  BlockRowFields row;
  row.uniqueId  = query.value(0).toInt();
  row.t0Ns      = query.value(1).toLongLong();
  row.dtNs      = query.value(2).toLongLong();
  row.frames    = query.value(3).toLongLong();
  row.isNumeric = query.value(4).toInt() != 0;
  row.values    = query.value(5).toByteArray();
  row.raws      = query.value(6).toByteArray();
  row.texts     = query.value(7).toByteArray();
  row.rawText   = query.value(8).toByteArray();
  row.times     = query.value(9).toByteArray();
  row.encoding  = blockEncodingFromCell(query.value(10));
  return row;
}

/**
 * @brief Whether the row's declared layout is one this build writes: a folded row is irregular
 *        with at least two samples, a float32 row is uniform with no text and no raw twin. A row
 *        that says otherwise is damaged and is refused, never decoded as another layout (R10).
 */
[[nodiscard]] inline bool blockRowLayoutValid(const BlockRowFields& row)
{
  if (row.frames > kMaxBlockFrames)
    return false;

  if (row.encoding == kEncodingPlain)
    return true;

  if (row.encoding == kEncodingFolded)
    return row.dtNs == 0 && row.frames >= 2;

  if (row.encoding != kEncodingFloat32)
    return false;

  return row.dtNs != 0 && row.raws.isEmpty() && row.texts.isEmpty() && row.rawText.isEmpty();
}

/**
 * @brief Decodes the `blocks` row @p query currently points at into @p out, appending one
 *        ReadingRow per sample. Returns false on a malformed row rather than emitting partial
 *        samples: a blob whose length disagrees with `frames` means the archive is damaged, and
 *        half-decoding it would silently shift every later value onto the wrong timestamp.
 */
[[nodiscard]] inline bool decodeBlockRow(const QSqlQuery& query, std::vector<ReadingRow>& out)
{
  const BlockRowFields fields = readBlockRowFields(query);
  const qint64 frames         = fields.frames;
  if (frames <= 0)
    return true;

  if (!blockRowLayoutValid(fields))
    return false;

  std::vector<double> finals;
  if (!unpackBlockValues(fields.encoding, fields.values, frames, finals))
    return false;

  std::vector<qint64> stamps;
  if (!expandBlockTimes(fields.t0Ns, fields.dtNs, frames, fields.times, stamps))
    return false;

  std::vector<double> rawValues;
  const bool hasRaw = !fields.raws.isEmpty();
  if (hasRaw && !unpackBlockValues(fields.encoding, fields.raws, frames, rawValues))
    return false;

  std::vector<QString> finalStrings;
  const bool hasText = !fields.texts.isEmpty();
  if (hasText && !unpackBlockText(fields.encoding, fields.texts, frames, finalStrings))
    return false;

  std::vector<QString> rawStrings;
  const bool hasRawText = !fields.rawText.isEmpty();
  if (hasRawText && !unpackBlockText(fields.encoding, fields.rawText, frames, rawStrings))
    return false;

  out.reserve(out.size() + static_cast<std::size_t>(frames));
  for (qint64 i = 0; i < frames; ++i) {
    const auto slot = static_cast<std::size_t>(i);

    ReadingRow row;
    row.timestampNs  = stamps[slot];
    row.uniqueId     = fields.uniqueId;
    row.finalNumeric = finals[slot];
    row.rawNumeric   = hasRaw ? rawValues[slot] : finals[slot];
    row.isNumeric    = fields.isNumeric;

    if (hasText)
      row.finalString = finalStrings[slot];

    row.rawString = hasRawText ? rawStrings[slot] : row.finalString;
    out.push_back(std::move(row));
  }

  return true;
}

/**
 * @brief Decodes sample @p index of @p fields alone and appends it to @p out.
 */
[[nodiscard]] inline bool appendBlockSampleAt(const BlockRowFields& fields,
                                              qint64 index,
                                              qint64 timestampNs,
                                              std::vector<ReadingRow>& out)
{
  ReadingRow row;
  row.timestampNs = timestampNs;
  row.uniqueId    = fields.uniqueId;
  row.isNumeric   = fields.isNumeric;

  const int encoding  = fields.encoding;
  const qint64 frames = fields.frames;
  if (!readBlockValueAt(encoding, fields.values, frames, index, row.finalNumeric))
    return false;

  row.rawNumeric = row.finalNumeric;
  if (!fields.raws.isEmpty()
      && !readBlockValueAt(encoding, fields.raws, frames, index, row.rawNumeric))
    return false;

  if (!fields.texts.isEmpty()
      && !readBlockTextAt(encoding, fields.texts, frames, index, row.finalString))
    return false;

  row.rawString = row.finalString;
  if (!fields.rawText.isEmpty()
      && !readBlockTextAt(encoding, fields.rawText, frames, index, row.rawString))
    return false;

  out.push_back(std::move(row));
  return true;
}

/**
 * @brief Whole-row fallback of decodeBlockRowAt(): decodes every sample once and keeps the ones
 *        stamped @p timestampNs, so the cost stays linear in the row however many samples match.
 */
[[nodiscard]] inline bool decodeBlockRowMatching(const QSqlQuery& query,
                                                 qint64 timestampNs,
                                                 std::vector<ReadingRow>& out)
{
  std::vector<ReadingRow> rows;
  if (!decodeBlockRow(query, rows))
    return false;

  for (auto& row : rows)
    if (row.timestampNs == timestampNs)
      out.push_back(std::move(row));

  return true;
}

/**
 * @brief Appends only the samples of the current irregular row stamped exactly @p timestampNs:
 *        replay reads one instant per displayed frame, and a whole-row decode would multiply its
 *        cost by the row length (spec 0138 R9). Each match walks the row's text prefixes, so a
 *        row longer than the recorder writes is decoded whole and a crafted one stays linear.
 */
[[nodiscard]] inline bool decodeBlockRowAt(const QSqlQuery& query,
                                           qint64 timestampNs,
                                           std::vector<ReadingRow>& out)
{
  const BlockRowFields fields = readBlockRowFields(query);
  if (fields.frames <= 0)
    return true;

  if (!blockRowLayoutValid(fields) || fields.dtNs != 0)
    return false;

  if (fields.frames > kSingleSampleReadMaxFrames)
    return decodeBlockRowMatching(query, timestampNs, out);

  if (fields.times.size() != static_cast<qsizetype>(fields.frames) * kStreamSampleBytes)
    return false;

  const qint64 wanted = timestampNs - fields.t0Ns;
  for (qint64 i = 0; i < fields.frames; ++i) {
    quint64 bits = 0;
    std::memcpy(&bits, fields.times.constData() + i * kStreamSampleBytes, sizeof(quint64));
    if (static_cast<qint64>(qFromLittleEndian(bits)) != wanted)
      continue;

    if (!appendBlockSampleAt(fields, i, timestampNs, out))
      return false;
  }

  return true;
}

/**
 * @brief Whether @p table exists in the open archive. An archive written by an older build simply
 *        lacks the tables that build never had, so callers probe instead of assuming the current
 *        schema and turning an absent table into a read failure.
 */
[[nodiscard]] inline bool archiveHasTable(const QSqlDatabase& db, const QString& table)
{
  QSqlQuery probe(db);
  probe.prepare(QStringLiteral("SELECT name FROM sqlite_master WHERE type='table' AND name = ?"));
  probe.addBindValue(table);
  if (!probe.exec())
    return false;

  return probe.next();
}

/**
 * @brief One loss total of a session (spec 0144): what was lost where, for which source (-1 when
 *        the site belongs to no source), and how many one-second records make it up.
 */
struct LossTotal {
  int sessionId;
  QString site;
  int sourceId;
  QString unit;
  qint64 amount;
  qint64 records;
};

/**
 * @brief The loss totals of @p sessionId, or of every session when it is negative, grouped by
 *        site and source. An archive recorded before the loss table existed has none: the table
 *        is probed, never assumed, so a read-only legacy file reads as "no loss information".
 */
[[nodiscard]] inline std::vector<LossTotal> sessionLossTotals(const QSqlDatabase& db,
                                                              int sessionId = -1)
{
  std::vector<LossTotal> totals;
  if (!archiveHasTable(db, QStringLiteral("session_losses")))
    return totals;

  QSqlQuery q(db);
  q.prepare(QStringLiteral("SELECT session_id, site, source_id, unit, SUM(amount), COUNT(*) "
                           "FROM session_losses WHERE (? < 0 OR session_id = ?) "
                           "GROUP BY session_id, site, source_id, unit "
                           "ORDER BY session_id, site, source_id"));
  q.addBindValue(sessionId);
  q.addBindValue(sessionId);
  if (!q.exec()) {
    qWarning() << "[Sessions] loss totals query failed:" << q.lastError().text();
    return totals;
  }

  while (q.next())
    totals.push_back(LossTotal{q.value(0).toInt(),
                               q.value(1).toString(),
                               q.value(2).isNull() ? -1 : q.value(2).toInt(),
                               q.value(3).toString(),
                               q.value(4).toLongLong(),
                               q.value(5).toLongLong()});

  return totals;
}

/**
 * @brief One mark of a session (spec 0146): a named moment on the session's time base.
 */
struct SessionMark {
  int markId;
  int sessionId;
  qint64 timestampNs;
  QString label;
  QString note;
  QString origin;
};

/**
 * @brief The marks of @p sessionId in time order, or of every session when it is negative. The
 *        table is probed, never assumed: an archive recorded before marks existed has none.
 */
[[nodiscard]] inline std::vector<SessionMark> sessionMarks(const QSqlDatabase& db,
                                                           int sessionId = -1)
{
  std::vector<SessionMark> marks;
  if (!archiveHasTable(db, QStringLiteral("session_marks")))
    return marks;

  QSqlQuery q(db);
  q.prepare(QStringLiteral("SELECT mark_id, session_id, timestamp_ns, label, note, origin "
                           "FROM session_marks WHERE (? < 0 OR session_id = ?) "
                           "ORDER BY session_id, timestamp_ns, mark_id"));
  q.addBindValue(sessionId);
  q.addBindValue(sessionId);
  if (!q.exec()) {
    qWarning() << "[Sessions] marks query failed:" << q.lastError().text();
    return marks;
  }

  while (q.next())
    marks.push_back(SessionMark{q.value(0).toInt(),
                                q.value(1).toInt(),
                                q.value(2).toLongLong(),
                                q.value(3).toString(),
                                q.value(4).toString(),
                                q.value(5).toString()});

  return marks;
}

/**
 * @brief Whether @p sessionId's samples live in `blocks` (spec 0055) rather than the legacy
 *        `readings` table. Probed per session, not from PRAGMA user_version: opening a v1 archive
 *        with a current build migrates its schema, so the version says nothing about where an
 *        already-recorded session's data actually sits.
 */
[[nodiscard]] inline bool sessionUsesBlocks(const QSqlDatabase& db, int sessionId)
{
  if (!archiveHasTable(db, QStringLiteral("blocks")))
    return false;

  QSqlQuery rows(db);
  rows.prepare(QStringLiteral("SELECT 1 FROM blocks WHERE session_id = ? LIMIT 1"));
  rows.addBindValue(sessionId);
  if (!rows.exec())
    return false;

  return rows.next();
}

/**
 * @brief The query for the blocks of one dataset that touch a time window, in time order. Binds:
 *        session, dataset, window start minus the dataset's longest block, window end, window
 *        start. The block start is bounded on BOTH sides: with only `t0_ns <= end` the engine
 *        walks every earlier block of the dataset, which works and is slow (spec 0147).
 */
[[nodiscard]] inline QString blockWindowSql(const QString& columns)
{
  return QStringLiteral("SELECT %1 FROM blocks WHERE session_id = ? AND unique_id = ? "
                        "AND t0_ns >= ? AND t0_ns <= ? AND t_end_ns >= ? "
                        "ORDER BY t0_ns, block_id")
    .arg(columns);
}

/**
 * @brief Streams a session's readings in time order from whichever storage holds them, decoding a
 *        spec-0055 archive one block at a time so memory stays bounded by a block rather than by
 *        session length. Lets a consumer comparing two archives keep one path when the two sides
 *        sit in different storages (spec 0044 / 0047).
 */
class ReadingCursor {
public:
  /**
   * @brief Opens the cursor over @p sessionId, optionally restricted to one dataset. Returns false
   *        when the underlying query fails, which callers must report as an error rather than as
   *        an empty comparison.
   */
  [[nodiscard]] bool open(const QSqlDatabase& db, int sessionId, qint64 uniqueId = -1)
  {
    m_blocks  = sessionUsesBlocks(db, sessionId);
    m_damaged = false;
    m_buffer.clear();
    m_cursor = 0;

    m_query.emplace(db);
    m_query->setForwardOnly(true);

    if (m_blocks) {
      const auto sql = uniqueId >= 0
                       ? QStringLiteral("SELECT %1 FROM blocks WHERE session_id = ? AND "
                                        "unique_id = ? ORDER BY t0_ns, block_id")
                       : QStringLiteral("SELECT %1 FROM blocks WHERE session_id = ? "
                                        "ORDER BY t0_ns, block_id");
      m_query->prepare(sql.arg(blockColumns(db)));
    } else {
      const auto sql =
        uniqueId >= 0
          ? QStringLiteral("SELECT timestamp_ns, unique_id, raw_numeric_value, raw_string_value, "
                           "final_numeric_value, final_string_value, is_numeric FROM readings "
                           "WHERE session_id = ? AND unique_id = ? ORDER BY timestamp_ns, "
                           "reading_id")
          : QStringLiteral("SELECT timestamp_ns, unique_id, raw_numeric_value, raw_string_value, "
                           "final_numeric_value, final_string_value, is_numeric FROM readings "
                           "WHERE session_id = ? ORDER BY timestamp_ns, reading_id");
      m_query->prepare(sql);
    }

    m_query->addBindValue(sessionId);
    if (uniqueId >= 0)
      m_query->addBindValue(uniqueId);

    return m_query->exec();
  }

  /**
   * @brief Yields the next reading, or false once the session is exhausted.
   */
  [[nodiscard]] bool next(ReadingRow& out)
  {
    if (!m_query)
      return false;

    if (!m_blocks)
      return nextLegacy(out);

    // code-verify off
    // Bounded: each pass either serves a buffered row or decodes one more block, and the query
    // is finite.
    while (m_cursor >= m_buffer.size()) {
      m_buffer.clear();
      m_cursor = 0;
      if (!m_query->next())
        return false;

      if (!decodeBlockRow(*m_query, m_buffer)) {
        m_damaged = true;
        return false;
      }
    }
    // code-verify on

    out = std::move(m_buffer[m_cursor++]);
    return true;
  }

  /**
   * @brief Whether the walk stopped on a malformed block rather than at the end of the session.
   *        A consumer that cannot tell these apart reports archive damage as a value mismatch.
   */
  [[nodiscard]] bool damaged() const noexcept { return m_damaged; }

private:
  /**
   * @brief Serves one row straight from the legacy `readings` result set.
   */
  [[nodiscard]] bool nextLegacy(ReadingRow& out)
  {
    if (!m_query->next())
      return false;

    out.timestampNs  = m_query->value(0).toLongLong();
    out.uniqueId     = m_query->value(1).toInt();
    out.rawNumeric   = SerialStudio::toDouble(m_query->value(2));
    out.rawString    = m_query->value(3).toString();
    out.finalNumeric = SerialStudio::toDouble(m_query->value(4));
    out.finalString  = m_query->value(5).toString();
    out.isNumeric    = m_query->value(6).toInt() != 0;
    return true;
  }

private:
  bool m_blocks        = false;
  bool m_damaged       = false;
  std::size_t m_cursor = 0;
  std::vector<ReadingRow> m_buffer;
  std::optional<QSqlQuery> m_query;
};

}  // namespace Sessions

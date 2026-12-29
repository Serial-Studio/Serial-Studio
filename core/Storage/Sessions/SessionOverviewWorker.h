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

#ifdef BUILD_COMMERCIAL

#  include <memory>
#  include <QObject>
#  include <QSqlDatabase>
#  include <QString>
#  include <vector>

#  include "Sessions/SessionOverview.h"

namespace Sessions {

/**
 * @brief What a cursor pair reads from one dataset: the value at each cursor (NaN where the
 *        dataset has no sample near it) and the exact statistics of the samples between them.
 */
struct CursorReadout {
  double valueA;
  double valueB;
  RangeStatistics between;
};

/**
 * @brief The answer to one `sessions.getOverview` request.
 */
struct OverviewReply {
  OverviewStatus status;
  qint64 fromNs;
  qint64 toNs;
  qint64 samples;
  std::vector<OverviewColumn> columns;
};

/**
 * @brief Reads one dataset's columns straight from a session file on the calling thread, over a
 *        read-only connection it opens and closes. For the API, never for the view: the view
 *        reads on its worker. A range left at -1 means the dataset's first or last sample.
 */
[[nodiscard]] OverviewReply readOverview(
  const QString& filePath, int sessionId, int uniqueId, qint64 fromNs, qint64 toNs, int columns);

/**
 * @brief The session explorer's reader (spec 0147): one read-only connection to the session file,
 *        owned by the thread the object lives on. Every member runs on that thread; the view
 *        posts a call and takes the result back in a queued functor. It never writes.
 */
class OverviewWorker : public QObject {
  Q_OBJECT

public:
  explicit OverviewWorker(QObject* parent = nullptr);
  ~OverviewWorker() override;

  OverviewWorker(OverviewWorker&&)                 = delete;
  OverviewWorker(const OverviewWorker&)            = delete;
  OverviewWorker& operator=(OverviewWorker&&)      = delete;
  OverviewWorker& operator=(const OverviewWorker&) = delete;

  [[nodiscard]] bool open(const QString& filePath);
  [[nodiscard]] std::shared_ptr<const SessionOutline> outline(int sessionId);
  [[nodiscard]] DatasetSummaryPtr summary(int sessionId, int uniqueId);
  [[nodiscard]] SampleWindowPtr window(
    int sessionId, int uniqueId, qint64 fromNs, qint64 toNs, qint64 maxSpanNs);
  [[nodiscard]] CursorReadout readout(
    int sessionId, int uniqueId, const DatasetSummaryPtr& summary, qint64 aNs, qint64 bNs);

public slots:
  void close();

private:
  [[nodiscard]] SampleSource source(int sessionId, int uniqueId, qint64 maxSpanNs);

private:
  QString m_columns;
  QSqlDatabase m_db;
  QString m_connection;
};

}  // namespace Sessions

#endif  // BUILD_COMMERCIAL

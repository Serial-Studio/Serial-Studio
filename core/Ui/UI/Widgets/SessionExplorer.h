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
#  include <QColor>
#  include <QHash>
#  include <QList>
#  include <QObject>
#  include <QPointF>
#  include <QSet>
#  include <QSettings>
#  include <QString>
#  include <QThread>
#  include <QTimer>
#  include <QVariantList>
#  include <QXYSeries>
#  include <vector>

#  include "Sessions/SessionOverviewWorker.h"

namespace Widgets {

/**
 * @brief View model of the Historian's session explorer (spec 0147): the whole run of the chosen
 *        datasets of one stored session, and optionally of a second one laid over it. Lives on
 *        the GUI thread; the file is read by a Sessions::OverviewWorker on a thread this object
 *        owns. A zoom above block resolution is arithmetic on summaries already in memory.
 */
class SessionExplorer : public QObject {
  // clang-format off
  Q_OBJECT
  Q_PROPERTY(bool busy
             READ busy
             NOTIFY busyChanged)
  Q_PROPERTY(bool ready
             READ ready
             NOTIFY outlineChanged)
  Q_PROPERTY(bool comparing
             READ comparing
             NOTIFY outlineChanged)
  Q_PROPERTY(bool differenceMode
             READ differenceMode
             WRITE setDifferenceMode
             NOTIFY tracesChanged)
  Q_PROPERTY(int revision
             READ revision
             NOTIFY redrawn)
  Q_PROPERTY(int traceCount
             READ traceCount
             NOTIFY tracesChanged)
  Q_PROPERTY(int sessionId
             READ sessionId
             NOTIFY outlineChanged)
  Q_PROPERTY(int comparisonSessionId
             READ comparisonSessionId
             NOTIFY outlineChanged)
  Q_PROPERTY(double duration
             READ duration
             NOTIFY durationChanged)
  Q_PROPERTY(double offset
             READ offset
             WRITE setOffset
             NOTIFY offsetChanged)
  Q_PROPERTY(QString message
             READ message
             NOTIFY outlineChanged)
  Q_PROPERTY(QString startedAt
             READ startedAt
             NOTIFY outlineChanged)
  Q_PROPERTY(QVariantList marks
             READ marks
             NOTIFY outlineChanged)
  Q_PROPERTY(QVariantList losses
             READ losses
             NOTIFY outlineChanged)
  Q_PROPERTY(QVariantList comparisonMarks
             READ comparisonMarks
             NOTIFY outlineChanged)
  Q_PROPERTY(QVariantList traces
             READ traces
             NOTIFY tracesChanged)
  Q_PROPERTY(QVariantList datasets
             READ datasets
             NOTIFY datasetsChanged)
  Q_PROPERTY(QVariantList readouts
             READ readouts
             NOTIFY readoutsChanged)
  // clang-format on

signals:
  void redrawn();
  void busyChanged();
  void offsetChanged();
  void tracesChanged();
  void outlineChanged();
  void datasetsChanged();
  void durationChanged();
  void readoutsChanged();

public:
  explicit SessionExplorer(QObject* parent = nullptr);
  ~SessionExplorer() override;

  SessionExplorer(SessionExplorer&&)                 = delete;
  SessionExplorer(const SessionExplorer&)            = delete;
  SessionExplorer& operator=(SessionExplorer&&)      = delete;
  SessionExplorer& operator=(const SessionExplorer&) = delete;

  static constexpr int kMaxShownDatasets = 16;

  static void registerQmlType();

  [[nodiscard]] bool busy() const noexcept;
  [[nodiscard]] bool ready() const noexcept;
  [[nodiscard]] bool comparing() const noexcept;
  [[nodiscard]] bool differenceMode() const noexcept;
  [[nodiscard]] int revision() const noexcept;
  [[nodiscard]] int traceCount() const noexcept;
  [[nodiscard]] int sessionId() const noexcept;
  [[nodiscard]] int comparisonSessionId() const noexcept;
  [[nodiscard]] double duration() const noexcept;
  [[nodiscard]] double offset() const noexcept;
  [[nodiscard]] QString message() const;
  [[nodiscard]] QString startedAt() const;
  [[nodiscard]] QVariantList marks() const;
  [[nodiscard]] QVariantList losses() const;
  [[nodiscard]] QVariantList comparisonMarks() const;
  [[nodiscard]] QVariantList traces() const;
  [[nodiscard]] QVariantList datasets() const;
  [[nodiscard]] const QVariantList& readouts() const noexcept;

  Q_INVOKABLE [[nodiscard]] double snapToMark(double seconds, double tolerance) const;

public slots:
  void openSession(const QString& filePath, int sessionId);
  void closeSession();
  void compareWith(int sessionId);
  void stopComparing();
  void setShown(int uniqueId, bool shown);
  void setOwnAxis(int uniqueId, bool own);
  void setDifferenceMode(bool enabled);
  void setOffset(double seconds);
  void alignByStart();
  void alignByMarks(int markId, int comparisonMarkId);
  void setView(double fromSeconds, double toSeconds, int columns);
  void setCursors(double aSeconds, double bSeconds, bool aShown, bool bShown);
  void draw(QXYSeries* series, int index);

private slots:
  void requestReadouts();

private:
  /**
   * @brief One curve on screen: a dataset of the first session, its partner in the second, or
   *        the first minus the second.
   */
  struct Trace {
    int slot;
    int uniqueId;
    int partnerId;
    bool difference;
    double yMin;
    double yMax;
    QColor color;
    QString title;
    QString units;
    QList<QPointF> points;
  };

  /**
   * @brief The decoded samples held for one dataset, and the time range they cover.
   */
  struct Window {
    bool pending;
    bool failed;
    qint64 fromNs;
    qint64 toNs;
    Sessions::SampleWindowPtr samples;
  };

  using OutlinePtr = std::shared_ptr<const Sessions::SessionOutline>;

  template<typename Work, typename Done>
  void post(Work work, Done done);

  void resetSession();
  void restoreShown();
  void storeShown();
  void rebuildTraces();
  void assignRanges();
  void reduceAll();
  void reduceTrace(Trace& trace);
  void requestSummary(int slot, int uniqueId);
  void requestWindow(int slot, int uniqueId, qint64 fromNs, qint64 toNs);
  void onOutline(int slot, const OutlinePtr& outline);
  void onSummary(int slot, int session, int uniqueId, const Sessions::DatasetSummaryPtr& summary);
  void onWindow(int slot, int session, int uniqueId, const Window& window);
  void onReadout(quint64 serial, quint64 key, const Sessions::CursorReadout& readout);
  void dropComparison();
  void rebuildReadouts();

  [[nodiscard]] static quint64 keyOf(int slot, int uniqueId) noexcept;
  [[nodiscard]] QString settingsKey() const;
  [[nodiscard]] qint64 originNs(int slot) const noexcept;
  [[nodiscard]] qint64 viewNs(int slot, double seconds) const noexcept;
  [[nodiscard]] const Sessions::OutlineDataset* dataset(int slot, int uniqueId) const noexcept;
  [[nodiscard]] bool slotHolds(int slot, int session) const noexcept;
  [[nodiscard]] Sessions::SampleSpan windowSamples(int slot,
                                                   int uniqueId,
                                                   qint64 fromNs,
                                                   qint64 toNs);
  [[nodiscard]] std::vector<Sessions::OverviewColumn> columnsOf(int slot, int uniqueId);
  [[nodiscard]] QVariantMap readoutRow(int index) const;

private:
  int m_columns;
  int m_pending;
  int m_revision;
  bool m_cursorA;
  bool m_cursorB;
  bool m_difference;
  int m_comparisonRequest;
  quint64 m_generation;
  quint64 m_cursorSerial;
  double m_offset;
  double m_viewFrom;
  double m_viewTo;
  double m_cursorASeconds;
  double m_cursorBSeconds;
  QThread m_thread;
  QString m_filePath;
  QSettings m_settings;
  QTimer m_cursorTimer;
  QList<int> m_shown;
  QSet<int> m_ownAxis;
  OutlinePtr m_outline[2];
  QVariantList m_readouts;
  std::vector<Trace> m_traces;
  Sessions::OverviewWorker* m_worker;
  QHash<quint64, Window> m_windows;
  QHash<quint64, QPointF> m_extents;
  QHash<quint64, Sessions::CursorReadout> m_readoutData;
  QHash<quint64, Sessions::DatasetSummaryPtr> m_summaries;
};

}  // namespace Widgets

#endif  // BUILD_COMMERCIAL

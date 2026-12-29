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

#pragma once

#include <array>
#include <memory>
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>
#include <vector>

#include "UI/AlarmDelay.h"

namespace DataModel {
class NotificationCenter;
}  // namespace DataModel

namespace UI {
class Dashboard;
class UISessionRegistry;
class WidgetVisibility;

/**
 * @brief Dataset-level alarm-band tracker for datasets whose bands a widget draws, unless
 *        suppressed (spec 0093); notifies whether or not that widget is on screen, except for a
 *        dataset that opted into Alarms only while visible, which alarms only while
 *        WidgetVisibility reports a widget showing it on screen (spec 0105).
 */
class AlarmMonitor : public QObject {
  Q_OBJECT

signals:
  void trackersRebuilt();
  void bandTransition(int uniqueId,
                      int severity,
                      const QString& title,
                      const QString& label,
                      const QString& sound,
                      double value);

private:
  explicit AlarmMonitor();
  ~AlarmMonitor() override;
  AlarmMonitor(AlarmMonitor&&)                 = delete;
  AlarmMonitor(const AlarmMonitor&)            = delete;
  AlarmMonitor& operator=(AlarmMonitor&&)      = delete;
  AlarmMonitor& operator=(const AlarmMonitor&) = delete;

public:
  [[nodiscard]] static AlarmMonitor& instance();

  [[nodiscard]] bool tracks(int uniqueId) const noexcept;

  void setupExternalConnections(UISessionRegistry& registry);

private slots:
  void rebuildTrackers();
  void resetTrackers();
  void evaluateAlarms();
  void evaluatePending();
  void applyVisibility();

private:
  struct Band {
    double min;
    double max;
    int severity;
    QString label;
    QString sound;
  };

  struct Tracker {
    int uniqueId;
    int hint;
    int lastFiredBand;
    bool initialized;
    bool whileVisible;
    bool shown;
    bool revealPending;
    int quietSeverity;
    double rangeMin;
    double rangeMax;
    double deadband;
    double lastValue;
    qint64 delayMs;
    qint64 deadlineMs;
    QString title;
    QString units;
    AlarmDelay::State delay;
    std::array<qint64, 4> lastFireMs;
    std::vector<Band> bands;
  };

  [[nodiscard]] static int bandIndexFor(const Tracker& tracker, double value) noexcept;
  [[nodiscard]] static int resolveBand(const Tracker& tracker, double value) noexcept;
  [[nodiscard]] static int settleBand(Tracker& tracker, int candidate, qint64 nowMs) noexcept;
  [[nodiscard]] static bool sameBands(const Tracker& a, const Tracker& b) noexcept;
  static void carryDelayState(Tracker& tracker, const std::vector<Tracker>& previous) noexcept;
  void processValue(Tracker& tracker, double value);
  void armDelayTimer();

  QTimer m_delayTimer;
  QElapsedTimer m_clock;
  qint64 m_armedDeadlineMs;
  std::vector<Tracker> m_trackers;
  Dashboard* m_dashboard;
  DataModel::NotificationCenter* m_notificationCenter;
  std::unique_ptr<WidgetVisibility> m_visibility;
};
}  // namespace UI

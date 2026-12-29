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

#include <cmath>
#include <vector>

#include "AppState.h"
#include "Core/Bus/Messages.h"
#include "Core/DataModel/Frame.h"
#include "Core/SerialStudio.h"
#include "Core/SSAssert.h"
#include "DataModel/NotificationCenter.h"
#include "DataModel/PipelineModules.h"
#include "DataModel/ProjectModel.h"
#include "IO/ConnectionManager.h"
#include "IO/PipelineHost.h"
#include "Replay/PlayerState.h"
#include "UI/Alarms/AlarmAnnunciator.h"

//--------------------------------------------------------------------------------------------------
// No-data alarm (spec 0142): the annunciator's source-silence members
//--------------------------------------------------------------------------------------------------

/**
 * @brief The limits the loaded project sets, one per source with a No-Data Alarm above zero. A
 *        project that is not the active operation mode sets none.
 */
static std::vector<UI::Alarms::SourceSilenceWatch::Limit> sourceLimits(
  const DataModel::ProjectModel& project, bool projectMode)
{
  std::vector<UI::Alarms::SourceSilenceWatch::Limit> limits;
  if (!projectMode)
    return limits;

  for (const auto& source : project.sources()) {
    const double seconds = DataModel::sanitizedNoDataTimeout(source.noDataTimeout);
    if (seconds > 0)
      limits.push_back({source.sourceId, static_cast<qint64>(std::llround(seconds * 1000.0))});
  }

  return limits;
}

/**
 * @brief The name a no-data point shows for @p sourceId.
 */
static QString sourceTitle(const DataModel::ProjectModel& project, int sourceId)
{
  for (const auto& source : project.sources())
    if (source.sourceId == sourceId && !source.title.isEmpty())
      return source.title;

  return UI::Alarms::AlarmAnnunciator::tr("Source %1").arg(sourceId);
}

/**
 * @brief The 1 Hz no-data pass. Re-reads the limits (form edits emit no signal this listens to),
 *        runs the watch only while a link is open, unpaused and not a replay, and turns its
 *        transitions into a Caution point per silent source. Delivery counts are pulled from the
 *        pipeline host exactly as linkStats() is: nothing here runs on the frame path.
 */
void UI::Alarms::AlarmAnnunciator::sampleSourceSilence()
{
  auto& pipeline = DataModel::pipelineModules();
  if (!m_silenceClock.isValid())
    m_silenceClock.start();

  const qint64 now   = m_silenceClock.elapsed();
  const bool project = pipeline.appState.operationMode() == SerialStudio::ProjectFile;
  m_silence.configure(sourceLimits(m_modules.project, project), now);

  auto& link      = m_modules.connectionManager;
  const bool live = link.isConnected() && !link.paused() && !SerialStudio::isAnyPlayerOpen();
  if (!live || m_silence.empty()) {
    stopSourceWatch();
    return;
  }

  reapUnwatchedSourcePoints();
  if (!m_silence.running())
    m_silence.restart(now);

  std::vector<SourceSilenceWatch::Count> counts;
  for (const auto& row : pipeline.pipelineHost.sourceActivity())
    counts.push_back({row.sourceId, row.delivered});

  for (const auto& change : m_silence.sample(now, counts)) {
    const PointKey key{PointKind::Source, change.sourceId};
    if (!change.silent) {
      clearPoint(key);
      continue;
    }

    const QString title = sourceTitle(m_modules.project, change.sourceId);
    raisePoint(key, Priority::Caution, title, tr("Alarms"), tr("No data"), QString());
    m_modules.notifications.post(DataModel::NotificationCenter::Warning,
                                 tr("Alarms"),
                                 title,
                                 tr("No data received within the source's No-Data Alarm limit."),
                                 Core::Bus::kNotificationOriginAlarmMonitor);
  }
}

/**
 * @brief Stops the watch and removes every no-data point outright: a closed or paused link has
 *        no silence to report, and a no-data point is never held across a dropped link.
 */
void UI::Alarms::AlarmAnnunciator::stopSourceWatch()
{
  m_silence.stop();

  bool any = false;
  for (const auto& point : m_sequence.points())
    any = any || point.key.kind == PointKind::Source;

  if (!any)
    return;

  m_sequence.clearKind(PointKind::Source);
  updateAudible(false);
  scheduleStateChanged();
}

/**
 * @brief Returns to normal the no-data points whose source lost its limit or left the project,
 *        through the sequence, as the band reap does for a dataset that stopped being tracked.
 */
void UI::Alarms::AlarmAnnunciator::reapUnwatchedSourcePoints()
{
  std::vector<PointKey> stale;
  for (const auto& point : m_sequence.points())
    if (point.key.kind == PointKind::Source && !m_silence.watches(point.key.id))
      stale.push_back(point.key);

  if (stale.empty())
    return;

  SS_ASSERT(stale.size() <= static_cast<size_t>(AnnunciatorSequence::kMaxPoints), return);
  for (const auto& key : stale)
    (void)m_sequence.clear(key, nowMs());

  updateAudible(false);
  scheduleStateChanged();
}

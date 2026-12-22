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

#include "Misc/Problems/StartupCheckers.h"

#include <QCoreApplication>
#include <QDir>
#include <QLocale>
#include <QString>

#include "Core/Services.h"
#include "Core/SSAssert.h"
#include "Core/StartupTrace.h"
#include "Core/WorkspaceManager.h"
#include "Misc/ProblemCenter.h"

//--------------------------------------------------------------------------------------------------
// Constants & local aliases
//--------------------------------------------------------------------------------------------------

using Finding = Misc::ProblemCenter::Finding;

static bool s_fallbackListed         = false;
static Misc::ProblemCenter* s_center = nullptr;

//--------------------------------------------------------------------------------------------------
// Shared helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the translated text for the shared "Problems" translation context.
 */
[[nodiscard]] static QString trStartupProblem(const char* text)
{
  return QCoreApplication::translate("Problems", text);
}

/**
 * @brief Formats a duration in milliseconds as seconds with one decimal, in the user's locale.
 */
[[nodiscard]] static QString secondsText(const qint64 milliseconds)
{
  return QLocale().toString(static_cast<double>(milliseconds) * 0.001, 'f', 1);
}

//--------------------------------------------------------------------------------------------------
// Checks
//--------------------------------------------------------------------------------------------------

/**
 * @brief Reports a start that passed the recorder's threshold: how long it took, the stage with
 *        the most time of its own, and where the report is. A start still in progress reports
 *        nothing, so a project restored during the launch does not announce it early.
 */
static void checkSlowStart(QList<Finding>& out)
{
  const auto summary = Core::StartupTrace::summary();
  if (!summary.slow)
    return;

  auto explanation =
    trStartupProblem("This launch took %1 seconds. The slowest stage was \"%2\", "
                     "at %3 seconds.")
      .arg(secondsText(summary.totalMs), summary.slowestStage, secondsText(summary.slowestMs));
  if (!summary.reportPath.isEmpty())
    explanation += QLatin1Char(' ')
                 + trStartupProblem("The startup report was saved to \"%1\".")
                     .arg(QDir::toNativeSeparators(summary.reportPath));

  Finding finding;
  finding.severity    = Misc::ProblemCenter::Info;
  finding.code        = QStringLiteral("slow-start");
  finding.title       = trStartupProblem("Serial Studio took a long time to start");
  finding.explanation = explanation;
  finding.remedy      = trStartupProblem(
    "If this happens again, attach the startup report to a bug report. It lists each startup "
    "stage and how long it took, and holds none of your data.");
  out.append(finding);
}

/**
 * @brief Reports a workspace folder that could not be used. Recordings and exports of the session
 *        go to the temporary folder instead, which the user has no other way to learn.
 */
static void checkWorkspaceFallback(QList<Finding>& out)
{
  const auto& workspace = Core::services().workspaceManager;
  s_fallbackListed      = workspace.usingFallback();
  if (!s_fallbackListed)
    return;

  Finding finding;
  finding.severity = Misc::ProblemCenter::Warning;
  finding.code     = QStringLiteral("workspace-fallback");
  finding.title    = trStartupProblem("The workspace folder is not available");
  finding.explanation =
    trStartupProblem("The workspace folder \"%1\" could not be used, so this session works "
                     "from the temporary folder \"%2\". Recordings and exports made in this "
                     "session are saved there.")
      .arg(QDir::toNativeSeparators(workspace.configuredPath()),
           QDir::toNativeSeparators(workspace.path()));
  finding.remedy = trStartupProblem(
    "Reconnect the drive and restart Serial Studio, or choose another workspace folder in the "
    "settings. Copy what you want to keep out of the temporary folder first.");
  out.append(finding);
}

//--------------------------------------------------------------------------------------------------
// Registration
//--------------------------------------------------------------------------------------------------

/**
 * @brief Re-runs the center when the workspace folder changes while the fallback warning is
 *        listed, so choosing a folder (the warning's own remedy) clears it. A session that never
 *        fell back runs nothing here.
 */
static void onWorkspacePathChanged()
{
  if (s_center != nullptr && s_fallbackListed)
    s_center->runNow();
}

/**
 * @brief Registers both launch checkers and keeps @p center for startupFinished(). They re-run
 *        with the project and on an explicit request; neither reads the project.
 */
void Misc::StartupCheckers::registerAll(Misc::ProblemCenter& center)
{
  SS_ASSERT(s_center == nullptr, return);

  s_center              = &center;
  const quint8 triggers = Misc::ProblemCenter::ProjectChanged | Misc::ProblemCenter::OnDemand;

  center.registerChecker(QStringLiteral("startup.slow"), triggers, checkSlowStart);
  center.registerChecker(
    QStringLiteral("startup.workspace-fallback"), triggers, checkWorkspaceFallback);

  QObject::connect(&Core::services().workspaceManager,
                   &Misc::WorkspaceManager::pathChanged,
                   &center,
                   &onWorkspacePathChanged);
}

/**
 * @brief Runs the registered center once when the finished start has something to report. Called
 *        by the launch path on the GUI thread, after the recorder's finish().
 */
void Misc::StartupCheckers::startupFinished()
{
  if (s_center == nullptr)
    return;

  const bool slow     = Core::StartupTrace::summary().slow;
  const bool fallback = Core::services().workspaceManager.usingFallback();
  if (slow || fallback)
    s_center->runNow();
}

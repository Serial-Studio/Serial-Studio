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

#include "Misc/Problems/ScriptCheckers.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <QString>
#include <vector>

#include "DataModel/Filters/FilterRegistry.h"
#include "DataModel/FrameBuilder.h"
#include "DataModel/FrameBuilder/DatasetFilterBank.h"
#include "DataModel/FrameBuilder/TransformCompiler.h"
#include "DataModel/PipelineModules.h"
#include "DataModel/ProjectModel.h"
#include "DataModel/Scripting/ControlScript.h"
#include "DataModel/Scripting/FrameParser.h"
#include "IO/PipelineHost.h"
#include "IO/StreamWorker.h"
#include "Misc/ProblemCenter.h"

//--------------------------------------------------------------------------------------------------
// Constants & local aliases
//--------------------------------------------------------------------------------------------------

using Finding  = Misc::ProblemCenter::Finding;
using Severity = Misc::ProblemCenter::Severity;

static const QString kScriptJumpDataset = QStringLiteral("dataset");

//--------------------------------------------------------------------------------------------------
// Shared helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the translated text for the shared "Problems" translation context.
 */
[[nodiscard]] static QString trScriptProblem(const char* text)
{
  return QCoreApplication::translate("Problems", text);
}

/**
 * @brief Assembles one finding; the checker id is stamped by the problem center after the run.
 */
[[nodiscard]] static Finding makeScriptFinding(Severity severity,
                                               const char* code,
                                               const QString& title,
                                               const QString& explanation,
                                               const QString& remedy,
                                               int entityUniqueId,
                                               const QString& jump)
{
  Finding finding;
  finding.severity       = severity;
  finding.entityUniqueId = entityUniqueId;
  finding.code           = QString::fromLatin1(code);
  finding.jump           = jump;
  finding.title          = title;
  finding.remedy         = remedy;
  finding.explanation    = explanation;
  return finding;
}

/**
 * @brief The project document the label helpers read, resolved once: the checkers are free
 *        functions with no constructor to capture in, so the singleton reach is funnelled through
 *        one accessor instead of a per-helper static.
 */
[[nodiscard]] static DataModel::ProjectModel& scriptProjectModel()
{
  auto& model = DataModel::pipelineModules().projectModel;
  return model;
}

/**
 * @brief Maps a live error counter onto a decade bucket, so the finding text stays identical while
 *        the failure keeps repeating and the panel is not reset once per second.
 */
[[nodiscard]] static QString scriptBucketLabel(quint64 value)
{
  if (value >= 1000000)
    return trScriptProblem("more than a million times");

  if (value >= 100000)
    return trScriptProblem("more than 100,000 times");

  if (value >= 10000)
    return trScriptProblem("more than 10,000 times");

  if (value >= 1000)
    return trScriptProblem("more than 1,000 times");

  if (value >= 100)
    return trScriptProblem("more than 100 times");

  if (value >= 10)
    return trScriptProblem("more than 10 times");

  if (value > 1)
    return trScriptProblem("a few times");

  return trScriptProblem("once");
}

/**
 * @brief Returns a printable name for a source, falling back to its identity when untitled.
 */
[[nodiscard]] static QString scriptSourceLabel(int sourceId)
{
  const auto& sources = scriptProjectModel().sources();
  for (const auto& source : sources)
    if (source.sourceId == sourceId && !source.title.isEmpty())
      return source.title;

  return trScriptProblem("Source %1").arg(sourceId);
}

/**
 * @brief Returns a printable name for the dataset that owns a failing transform, falling back to
 *        its identity when the dataset is untitled or already gone.
 */
[[nodiscard]] static QString scriptDatasetLabel(int uniqueId)
{
  if (uniqueId == DataModel::kTransformLibraryErrorId)
    return trScriptProblem("the shared Lua library");

  if (uniqueId == DataModel::kTransformLibraryJsErrorId)
    return trScriptProblem("the shared JavaScript library");

  const auto& groups = scriptProjectModel().groups();
  for (const auto& group : groups) {
    for (const auto& dataset : group.datasets)
      if (dataset.uniqueId == uniqueId && !dataset.title.isEmpty())
        return dataset.title;
  }

  return trScriptProblem("Dataset %1").arg(uniqueId);
}

//--------------------------------------------------------------------------------------------------
// Parser checks
//--------------------------------------------------------------------------------------------------

/**
 * @brief Reports a parser engine the watchdog switched off after repeated frame-budget overruns;
 *        the source then produces no data at all until the script is fixed and reloaded.
 */
static void reportDisabledEngine(const DataModel::ScriptStat& stat, QList<Finding>& out)
{
  out.append(makeScriptFinding(
    Misc::ProblemCenter::Error,
    "parser-disabled",
    trScriptProblem("Frame parser was switched off"),
    trScriptProblem("The frame parser of \"%1\" exceeded its time budget on too "
                    "many consecutive frames and was switched off. Last error: %2")
      .arg(scriptSourceLabel(stat.sourceId), stat.lastError),
    trScriptProblem("Simplify the parser so it returns within the frame budget, "
                    "then reload the script to re-enable it."),
    -1,
    QString()));
}

/**
 * @brief Reports a parser that keeps throwing, carrying the retained message and a bucketed count.
 */
static void reportParserErrors(const DataModel::ScriptStat& stat, QList<Finding>& out)
{
  out.append(makeScriptFinding(
    Misc::ProblemCenter::Warning,
    "parser-errors",
    trScriptProblem("Frame parser is failing"),
    trScriptProblem("The frame parser of \"%1\" has failed %2. Last error: %3")
      .arg(scriptSourceLabel(stat.sourceId), scriptBucketLabel(stat.errorCount), stat.lastError),
    trScriptProblem("Open the frame parser and fix the reported error; frames that "
                    "fail to parse produce no dataset values."),
    -1,
    QString()));
}

/**
 * @brief Walks the per-source parser engines and reports the ones that are disabled or failing.
 */
static void checkParserErrors(QList<Finding>& out)
{
  auto& parser = DataModel::pipelineModules().frameParser;

  const auto stats = parser.scriptStats();
  for (const auto& stat : stats) {
    if (stat.disabled) {
      reportDisabledEngine(stat, out);
      continue;
    }

    if (stat.errorCount > 0)
      reportParserErrors(stat, out);
  }
}

//--------------------------------------------------------------------------------------------------
// Transform checks
//--------------------------------------------------------------------------------------------------

/**
 * @brief Reports dense-lane transforms that keep failing; a failing or timed-out block falls back
 *        to the source's raw samples. Counters are worker-written atomics sampled here at 1 Hz
 *        (spec 0033); the block path never signals.
 */
static void checkStreamTransformErrors(QList<Finding>& out)
{
  const auto& workers = DataModel::pipelineModules().pipelineHost.streamWorkers();
  for (const auto& worker : workers) {
    const auto* processor = worker ? worker->processor() : nullptr;
    if (!processor)
      continue;

    const quint64 fails = processor->transformErrorCount();
    if (fails == 0)
      continue;

    out.append(makeScriptFinding(
      Misc::ProblemCenter::Warning,
      "stream-transform-errors",
      trScriptProblem("A stream transform is failing"),
      trScriptProblem("The dense-lane transforms of \"%1\" have failed %2, so the affected "
                      "blocks show raw samples.")
        .arg(scriptSourceLabel(worker->sourceId()), scriptBucketLabel(fails)),
      trScriptProblem("Check this source's dataset transforms; the stream lane keeps no "
                      "per-dataset error detail, so validate each one in its editor."),
      -1,
      QString()));
  }
}

/**
 * @brief Reports per-dataset value transforms that keep throwing; the dataset silently falls back
 *        to its raw value, which looks like a wrong reading rather than a broken script.
 */
static void checkTransformErrors(QList<Finding>& out)
{
  auto& builder = DataModel::pipelineModules().frameBuilder;

  checkStreamTransformErrors(out);

  const quint64 fails = builder.transformErrorCount();
  if (fails == 0)
    return;

  int uniqueId = -1;
  QString lastError;
  builder.invokeOnBuilderThreadBlocking([&] {
    uniqueId  = builder.lastTransformDataset();
    lastError = builder.lastTransformError();
  });

  out.append(
    makeScriptFinding(Misc::ProblemCenter::Warning,
                      "transform-errors",
                      trScriptProblem("A value transform is failing"),
                      trScriptProblem("The transform of \"%1\" has failed %2, so the dataset shows "
                                      "its untransformed value. Last error: %3")
                        .arg(scriptDatasetLabel(uniqueId), scriptBucketLabel(fails), lastError),
                      trScriptProblem("Open the dataset's transform and fix the reported error."),
                      uniqueId,
                      kScriptJumpDataset));
}

//--------------------------------------------------------------------------------------------------
// Filter checks (spec 0133)
//--------------------------------------------------------------------------------------------------

/**
 * @brief Assembles the finding for one dataset whose filter is not running.
 */
[[nodiscard]] static Finding filterFinding(int uniqueId, const QString& reason)
{
  return makeScriptFinding(
    Misc::ProblemCenter::Warning,
    "filter-not-running",
    trScriptProblem("A dataset filter is not running"),
    trScriptProblem("The filter of \"%1\" is not running, so the dataset shows its unfiltered "
                    "value. %2")
      .arg(scriptDatasetLabel(uniqueId), reason),
    trScriptProblem("Open the dataset's filter and correct its settings, or remove the filter."),
    uniqueId,
    kScriptJumpDataset);
}

/**
 * @brief Reports dense-lane filters that cannot run at their source's sample rate. The counter is
 *        a worker-written atomic sampled here at 1 Hz (spec 0033); the block path never signals.
 */
static void checkStreamFilters(QList<Finding>& out)
{
  const auto& workers = DataModel::pipelineModules().pipelineHost.streamWorkers();
  for (const auto& worker : workers) {
    const auto* processor = worker ? worker->processor() : nullptr;
    if (!processor || processor->filterFailureCount() == 0)
      continue;

    out.append(makeScriptFinding(
      Misc::ProblemCenter::Warning,
      "stream-filter-not-running",
      trScriptProblem("A stream filter is not running"),
      trScriptProblem("At least one dataset filter of \"%1\" cannot work at this source's "
                      "sample rate, so that dataset shows unfiltered samples. A cutoff or centre "
                      "frequency must stay below half the sample rate.")
        .arg(scriptSourceLabel(worker->sourceId())),
      trScriptProblem("Lower the frequency in each of this source's dataset filters."),
      -1,
      QString()));
  }
}

/**
 * @brief Reports every dataset whose filter is not running (R15). An unknown filter or values it
 *        refuses are read from the project on this thread; a filter that fails only at the rate
 *        measured on the wire is pulled from the pipeline thread, and only while the bank
 *        counts one. The pipeline never signals.
 */
static void checkFilters(QList<Finding>& out)
{
  checkStreamFilters(out);

  bool anyRunnable = false;
  QList<int> reported;
  for (const auto& group : scriptProjectModel().groups()) {
    for (const auto& dataset : group.datasets) {
      if (dataset.filter.trimmed().isEmpty())
        continue;

      QString error;
      const auto params = QJsonObject::fromVariantMap(dataset.filterParams);
      if (DataModel::makeFilterChannel(dataset.filter.trimmed(), params, error)) {
        anyRunnable = true;
        continue;
      }

      reported.append(dataset.uniqueId);
      out.append(filterFinding(dataset.uniqueId, error));
    }
  }

  auto& builder = DataModel::pipelineModules().frameBuilder;
  if (!anyRunnable || builder.filterBank().failedCount() == 0)
    return;

  std::vector<DataModel::DatasetFilterBank::Problem> problems;
  builder.invokeOnBuilderThreadBlocking([&] { problems = builder.filterBank().problems(); });
  for (const auto& problem : problems)
    if (!reported.contains(problem.uniqueId))
      out.append(filterFinding(problem.uniqueId, problem.message));
}

//--------------------------------------------------------------------------------------------------
// Control-script check
//--------------------------------------------------------------------------------------------------

/**
 * @brief Reports a control script stopped by a runtime error (spec 0088 R6): it drives nothing
 *        until fixed, and a notification it raised can no longer resolve itself, so any alarm it
 *        holds open needs an operator. Clears once the script runs again.
 */
static void checkControlScriptStopped(QList<Finding>& out)
{
  auto& script = DataModel::pipelineModules().controlScript;
  if (!script.stoppedOnError())
    return;

  out.append(makeScriptFinding(
    Misc::ProblemCenter::Warning,
    "control-script-stopped",
    trScriptProblem("The Control Loop stopped with an error"),
    trScriptProblem("The project's Control Loop raised a runtime error and is no longer "
                    "running. Notifications it raised can no longer resolve themselves, so any "
                    "alarm they hold open needs an acknowledge. Error: %1")
      .arg(script.lastError()),
    trScriptProblem("Open the Control Loop in the Project Editor, fix the reported error and "
                    "reconnect to restart it."),
    -1,
    QString()));
}

//--------------------------------------------------------------------------------------------------
// Registration
//--------------------------------------------------------------------------------------------------

/**
 * @brief Registers the script checkers, which poll the engine counters on the shared 1 Hz sample
 *        tick and on an explicit re-run request.
 */
void Misc::ScriptCheckers::registerAll()
{
  static auto& center   = Misc::ProblemCenter::instance();
  const quint8 triggers = Misc::ProblemCenter::LinkSample | Misc::ProblemCenter::OnDemand;

  center.registerChecker(QStringLiteral("script.parser"), triggers, checkParserErrors);
  center.registerChecker(QStringLiteral("script.transform"), triggers, checkTransformErrors);
  center.registerChecker(QStringLiteral("script.filter"), triggers, checkFilters);
  center.registerChecker(QStringLiteral("script.control"), triggers, checkControlScriptStopped);
}

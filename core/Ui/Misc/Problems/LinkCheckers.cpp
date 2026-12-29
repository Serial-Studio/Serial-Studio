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

#include "Misc/Problems/LinkCheckers.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QList>
#include <QString>

#include "API/HandlerContext.h"
#include "AppState.h"
#include "Core/SerialStudio.h"
#include "CSV/Export.h"
#include "DataModel/FrameBuilder.h"
#include "DataModel/PipelineModules.h"
#include "DataModel/ProjectModel.h"
#include "IO/ConnectionManager.h"
#include "IO/PipelineHost.h"
#include "IO/StreamWorker.h"
#include "MDF4/Export.h"
#include "Misc/ProblemCenter.h"
#include "Replay/PlayerState.h"
#ifdef BUILD_COMMERCIAL
#  include "Sessions/Export.h"
#endif

//--------------------------------------------------------------------------------------------------
// Constants, local aliases & sampler state
//--------------------------------------------------------------------------------------------------

using Finding  = Misc::ProblemCenter::Finding;
using Severity = Misc::ProblemCenter::Severity;

static constexpr int kSustainTicks           = 3;
static constexpr qint64 kMinSampleMs         = 500;
static constexpr double kChecksumWarnRate    = 0.05;
static constexpr quint64 kMinChecksumSamples = 20;

static bool s_haveBaseline   = false;
static qint64 s_lastSampleMs = 0;
static IO::LinkStats s_previousStats{};
static quint64 s_previousParsedFrames = 0;

static int s_noFrameTicks    = 0;
static int s_noParseTicks    = 0;
static int s_shortFrameTicks = 0;

static quint64 s_windowBytes         = 0;
static quint64 s_windowExtracted     = 0;
static quint64 s_totalExtracted      = 0;
static quint64 s_totalDroppedFrames  = 0;
static quint64 s_totalChecksumErrors = 0;
static quint64 s_totalOverflowBytes  = 0;

//--------------------------------------------------------------------------------------------------
// Shared helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the translated text for the shared "Problems" translation context.
 */
[[nodiscard]] static QString trLinkProblem(const char* text)
{
  return QCoreApplication::translate("Problems", text);
}

/**
 * @brief The link owner these checkers sample, resolved once: the checkers are free functions with
 *        no constructor to capture in, so the singleton reach is funnelled through one accessor.
 */
[[nodiscard]] static IO::ConnectionManager& linkConnectionManager()
{
  auto& manager = API::handlerContext().connectionManager;
  return manager;
}

/**
 * @brief The frame builder these checkers sample, resolved once, for the same reason as above.
 */
[[nodiscard]] static DataModel::FrameBuilder& frameBuilder()
{
  auto& builder = DataModel::pipelineModules().frameBuilder;
  return builder;
}

/**
 * @brief Assembles one finding; the checker id is stamped by the problem center after the run.
 */
[[nodiscard]] static Finding makeLinkFinding(Severity severity,
                                             const char* code,
                                             const QString& title,
                                             const QString& explanation,
                                             const QString& remedy)
{
  Finding finding;
  finding.severity    = severity;
  finding.code        = QString::fromLatin1(code);
  finding.title       = title;
  finding.remedy      = remedy;
  finding.explanation = explanation;
  return finding;
}

/**
 * @brief Maps a live counter onto a decade bucket, so the finding text stays identical while the
 *        condition stays the same and the panel is not reset once per second.
 */
[[nodiscard]] static QString bucketLabel(quint64 value)
{
  if (value >= 1000000)
    return trLinkProblem("more than a million");

  if (value >= 100000)
    return trLinkProblem("more than 100,000");

  if (value >= 10000)
    return trLinkProblem("more than 10,000");

  if (value >= 1000)
    return trLinkProblem("more than 1,000");

  if (value >= 100)
    return trLinkProblem("more than 100");

  if (value >= 10)
    return trLinkProblem("more than 10");

  return trLinkProblem("a few");
}

/**
 * @brief Maps a failure ratio onto a coarse band, for the same text-stability reason as
 *        bucketLabel().
 */
[[nodiscard]] static QString rateBand(double rate)
{
  if (rate >= 0.5)
    return trLinkProblem("More than half");

  if (rate >= 0.2)
    return trLinkProblem("More than a fifth");

  return trLinkProblem("More than one in twenty");
}

//--------------------------------------------------------------------------------------------------
// Sampler
//--------------------------------------------------------------------------------------------------

/**
 * @brief Clears the sustained-condition windows and the accumulated totals; called whenever the
 *        link goes away or the reader is recreated, so a fixed link starts from a clean slate.
 */
static void resetWindows()
{
  s_noFrameTicks        = 0;
  s_noParseTicks        = 0;
  s_shortFrameTicks     = 0;
  s_windowBytes         = 0;
  s_windowExtracted     = 0;
  s_totalExtracted      = 0;
  s_totalDroppedFrames  = 0;
  s_totalChecksumErrors = 0;
  s_totalOverflowBytes  = 0;
}

/**
 * @brief Drops the sampler baseline as well, so the next sample re-seeds instead of computing a
 *        delta against counters that belong to a different reader.
 */
static void resetSampler()
{
  resetWindows();
  s_haveBaseline         = false;
  s_previousStats        = IO::LinkStats{};
  s_previousParsedFrames = 0;
}

/**
 * @brief Reports whether link diagnostics apply right now: a replay bypasses FrameReader entirely
 *        and a closed link produces no counters, so both suppress the checks instead of reporting
 *        a silent stream.
 */
[[nodiscard]] static bool linkSuppressed()
{
  if (SerialStudio::isAnyPlayerOpen())
    return true;

  return !linkConnectionManager().isConnected();
}

/**
 * @brief Detects a recreated FrameReader: reconnecting or reconfiguring builds a fresh reader whose
 *        counters restart at zero, so any decrease means "reset", never a negative rate.
 */
[[nodiscard]] static bool countersWereReset(const IO::LinkStats& stats, quint64 parsed)
{
  return stats.bytesIn < s_previousStats.bytesIn
      || stats.framesExtracted < s_previousStats.framesExtracted
      || stats.checksumErrors < s_previousStats.checksumErrors
      || stats.droppedFrames < s_previousStats.droppedFrames
      || stats.overflowBytes < s_previousStats.overflowBytes || parsed < s_previousParsedFrames;
}

/**
 * @brief Folds one sample's deltas into the accumulated totals and advances the sustained-condition
 *        tick counters.
 */
static void accumulate(const IO::LinkStats& stats, quint64 parsed)
{
  const quint64 bytes     = stats.bytesIn - s_previousStats.bytesIn;
  const quint64 extracted = stats.framesExtracted - s_previousStats.framesExtracted;
  const quint64 parsedNow = parsed - s_previousParsedFrames;

  s_totalExtracted      += extracted;
  s_totalDroppedFrames  += stats.droppedFrames - s_previousStats.droppedFrames;
  s_totalChecksumErrors += stats.checksumErrors - s_previousStats.checksumErrors;
  s_totalOverflowBytes  += stats.overflowBytes - s_previousStats.overflowBytes;

  if (bytes > 0 && extracted == 0) {
    ++s_noFrameTicks;
    s_windowBytes += bytes;
  } else {
    s_noFrameTicks = 0;
    s_windowBytes  = 0;
  }

  if (extracted > 0 && parsedNow == 0) {
    ++s_noParseTicks;
    s_windowExtracted += extracted;
  } else {
    s_noParseTicks    = 0;
    s_windowExtracted = 0;
  }
}

/**
 * @brief Takes at most one sample per half second, so an on-demand re-run reports the state the
 *        1 Hz tick built instead of collapsing the sustained-condition windows.
 */
static void advanceSampler()
{
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  if (s_haveBaseline && (now - s_lastSampleMs) < kMinSampleMs)
    return;

  const auto stats  = linkConnectionManager().linkStats();
  const auto parsed = frameBuilder().parsedFrameCount();
  if (!s_haveBaseline || countersWereReset(stats, parsed))
    resetWindows();
  else
    accumulate(stats, parsed);

  s_lastSampleMs         = now;
  s_haveBaseline         = true;
  s_previousStats        = stats;
  s_previousParsedFrames = parsed;
}

//--------------------------------------------------------------------------------------------------
// Individual reports
//--------------------------------------------------------------------------------------------------

/**
 * @brief Reports a link that receives bytes without ever completing a frame, the signature of a
 *        delimiter that does not match what the device sends.
 */
static void reportNoFrames(QList<Finding>& out)
{
  if (s_noFrameTicks < kSustainTicks)
    return;

  out.append(
    makeLinkFinding(Misc::ProblemCenter::Error,
                    "bytes-without-frames",
                    trLinkProblem("Data is arriving but no frames are extracted"),
                    trLinkProblem("The link has received %1 bytes over the last few seconds "
                                  "without completing a single frame.")
                      .arg(bucketLabel(s_windowBytes)),
                    trLinkProblem("Check the frame detection mode and the start/end delimiters "
                                  "of the source; they must match what the device sends.")));
}

/**
 * @brief Reports whether every dataset of the loaded project is computed: such a parser feeds the
 *        data tables and returns no rows by design, so frames without values are its normal state.
 */
[[nodiscard]] static bool everyDatasetIsComputed()
{
  const auto& modules = DataModel::pipelineModules();
  if (modules.appState.operationMode() != SerialStudio::ProjectFile)
    return false;

  bool has_datasets = false;
  for (const auto& group : modules.projectModel.groups())
    for (const auto& dataset : group.datasets) {
      if (!dataset.virtual_)
        return false;

      has_datasets = true;
    }

  return has_datasets;
}

/**
 * @brief Reports frames that are extracted but yield no dataset values, the signature of a parser
 *        that returns an empty result, except in a project whose datasets are all computed.
 */
static void reportNoParsedFrames(QList<Finding>& out)
{
  if (s_noParseTicks < kSustainTicks || everyDatasetIsComputed())
    return;

  out.append(
    makeLinkFinding(Misc::ProblemCenter::Error,
                    "frames-without-values",
                    trLinkProblem("Frames are arriving but none are parsed"),
                    trLinkProblem("%1 frames were extracted from the link over the last few "
                                  "seconds, and none of them produced dataset values.")
                      .arg(bucketLabel(s_windowExtracted)),
                    trLinkProblem("Open the frame parser and confirm it returns one value per "
                                  "dataset for the frames the device sends.")));
}

/**
 * @brief Reports a checksum failure rate above the threshold, computed over the totals accumulated
 *        since the link opened so the reported band does not flicker.
 */
static void reportChecksumFailures(QList<Finding>& out)
{
  const quint64 total = s_totalChecksumErrors + s_totalExtracted;
  if (total < kMinChecksumSamples || s_totalChecksumErrors == 0)
    return;

  const double rate = static_cast<double>(s_totalChecksumErrors) / static_cast<double>(total);
  if (rate < kChecksumWarnRate)
    return;

  out.append(
    makeLinkFinding(Misc::ProblemCenter::Warning,
                    "checksum-failures",
                    trLinkProblem("Frames are failing the checksum"),
                    trLinkProblem("%1 of the frames received on this link failed the configured "
                                  "checksum and were discarded.")
                      .arg(rateBand(rate)),
                    trLinkProblem("Confirm the checksum algorithm of the source matches the "
                                  "device, and check the link for noise or a baud-rate "
                                  "mismatch.")));
}

/**
 * @brief Reports frames discarded because the frame queue could not be drained fast enough.
 */
static void reportDroppedFrames(QList<Finding>& out)
{
  if (s_totalDroppedFrames == 0)
    return;

  out.append(
    makeLinkFinding(Misc::ProblemCenter::Warning,
                    "dropped-frames",
                    trLinkProblem("Frames are being dropped"),
                    trLinkProblem("The frame queue overflowed and %1 frames were discarded "
                                  "before they could be processed.")
                      .arg(bucketLabel(s_totalDroppedFrames)),
                    trLinkProblem("Lower the data rate, simplify the frame parser, or reduce the "
                                  "number of widgets on the dashboard.")));
}

/**
 * @brief Maps an EWMA parse duty onto a coarse band, for the same text-stability reason as
 *        bucketLabel().
 */
[[nodiscard]] static QString dutyBand(double duty)
{
  if (duty >= 0.9)
    return trLinkProblem("almost all");

  if (duty >= 0.5)
    return trLinkProblem("more than half");

  if (duty >= 0.25)
    return trLinkProblem("more than a quarter");

  return trLinkProblem("a significant share");
}

/**
 * @brief Maps a keep-every-Nth decimation factor onto a coarse band so the finding text stays
 *        stable while the governor fine-tunes N.
 */
[[nodiscard]] static QString thinningBand(int decimateN)
{
  if (decimateN >= 10)
    return trLinkProblem("most of its frames are being dropped");

  if (decimateN >= 4)
    return trLinkProblem("roughly one in several frames is processed");

  return trLinkProblem("every second or third frame is processed");
}

/**
 * @brief Returns the project title for @p sourceId, falling back to a numbered label. The label
 *        walk marshals to the builder thread: m_frame.sources is rebuilt there (spec 0051 M3).
 */
[[nodiscard]] static QString sourceLabel(int sourceId)
{
  auto& builder = frameBuilder();

  QString title;
  builder.invokeOnBuilderThreadBlocking([&] {
    const auto& sources = builder.frame().sources;
    for (const auto& source : sources)
      if (source.sourceId == sourceId && !source.title.isEmpty()) {
        title = source.title;
        return;
      }
  });

  if (!title.isEmpty())
    return title;

  return trLinkProblem("Source %1").arg(sourceId);
}

/**
 * @brief Returns the project title for @p sourceId from the GUI-owned project model, with no hop
 *        to the pipeline thread. A finding that stays for the life of a link resolves its label
 *        on every sample, and a marshal there spins a nested loop while the caller walks the
 *        live stream-worker list, which a disconnect served in that loop would destroy.
 */
[[nodiscard]] static QString projectSourceLabel(int sourceId)
{
  const auto& sources = DataModel::pipelineModules().projectModel.sources();
  for (const auto& source : sources)
    if (source.sourceId == sourceId && !source.title.isEmpty())
      return source.title;

  return trLinkProblem("Source %1").arg(sourceId);
}

/**
 * @brief Reports every stream source that has lost whole blocks since its link opened (spec
 *        0139): the hold behind a waiting transform filled up, or every pooled block was pinned
 *        by a stalled consumer. The counter is a worker-written atomic sampled here at 1 Hz; it
 *        lives in the worker, so the finding goes away when the link closes.
 */
static void reportStreamBlocksLost(QList<Finding>& out)
{
  const auto& workers = DataModel::pipelineModules().pipelineHost.streamWorkers();
  for (const auto& worker : workers) {
    const auto* processor = worker ? worker->processor() : nullptr;
    const quint64 lost    = processor ? processor->lostBlockCount() : 0;
    if (lost == 0)
      continue;

    out.append(makeLinkFinding(
      Misc::ProblemCenter::Warning,
      "stream-blocks-lost",
      trLinkProblem("A stream source is losing data"),
      trLinkProblem("\"%1\" has discarded %2 blocks of samples before they reached the "
                    "dashboard or the recorder.")
        .arg(projectSourceLabel(worker->sourceId()), bucketLabel(lost)),
      trLinkProblem("Move data-table calls out of this source's per-block transforms, simplify "
                    "the transforms, or lower the block rate.")));
  }
}

/**
 * @brief What the checker remembers about one recorder between samples: whether its file was open
 *        and what its overrun counter read when it opened.
 */
struct RecorderWatch {
  bool open;
  quint64 baseline;
};

/**
 * @brief Reports @p recorder when its queue has discarded blocks since its file opened (spec
 *        0144). The counter runs for the life of the sink, so the first open sample only takes
 *        the baseline; the finding then stays, banded, until the file closes.
 */
template<typename Recorder>
static void reportRecorderLoss(QList<Finding>& out,
                               const Recorder& recorder,
                               RecorderWatch& watch,
                               const QString& name)
{
  const bool open     = recorder.isOpen();
  const quint64 total = recorder.queueOverruns();
  if (!open || !watch.open || total < watch.baseline) {
    watch.open     = open;
    watch.baseline = total;
    return;
  }

  const quint64 lost = total - watch.baseline;
  if (lost == 0)
    return;

  out.append(makeLinkFinding(
    Misc::ProblemCenter::Warning,
    "recorder-blocks-lost",
    trLinkProblem("A recording is missing data"),
    trLinkProblem("The %1 could not keep up and has discarded %2 blocks of samples. The file "
                  "has a gap where they belonged.")
      .arg(name, bucketLabel(lost)),
    trLinkProblem("Record to a faster disk, record fewer datasets, or lower the data rate.")));
}

/**
 * @brief Samples the three file recorders for discarded blocks: CSV in every build, MDF4 and the
 *        session database in commercial ones.
 */
static void reportRecordersLosingData(QList<Finding>& out)
{
  static RecorderWatch csvWatch{false, 0};
  auto& context = API::handlerContext();
  reportRecorderLoss(out, context.csvExport, csvWatch, trLinkProblem("CSV recorder"));

#ifdef BUILD_COMMERCIAL
  static RecorderWatch mdfWatch{false, 0};
  static RecorderWatch sessionWatch{false, 0};
  reportRecorderLoss(out, context.mdf4Export, mdfWatch, trLinkProblem("MDF4 recorder"));
  reportRecorderLoss(out, context.sessionsExport, sessionWatch, trLinkProblem("session recorder"));
#endif
}

/**
 * @brief Reports every source the fair-share parse governor is currently thinning (spec 0051):
 *        one finding per offender, banded so the text stays stable while the condition holds.
 */
static void reportParseThinning(QList<Finding>& out)
{
  auto& builder = frameBuilder();
  if (!builder.parseBudgetThinning())
    return;

  const auto loads = builder.parseLoadSnapshot();
  for (const auto& load : loads) {
    if (load.decimateN <= 1)
      continue;

    auto finding = makeLinkFinding(
      Misc::ProblemCenter::Warning,
      "parse-thinning",
      trLinkProblem("Dashboard data from \"%1\" is being thinned").arg(sourceLabel(load.sourceId)),
      trLinkProblem("Scripts for this source are using %1 of the available parse "
                    "capacity, so %2 until its load falls back under the fair share.")
        .arg(dutyBand(load.duty), thinningBand(load.decimateN)),
      trLinkProblem("Simplify or batch the source's parser and transform scripts, lower "
                    "its data rate, or move heavy math into native pre-processing."));

    finding.entityUniqueId = load.sourceId;
    out.append(finding);
  }
}

/**
 * @brief Collects one group's starved dataset names (frame index above @p watermark), counting
 *        overflow past the cap into @p extra so the finding text stays short and stable, and
 *        records the first starved dataset in @p firstUniqueId as the finding's Go To target.
 */
static void appendStarvedNames(
  const DataModel::Group& group, int watermark, QStringList& names, int& extra, int& firstUniqueId)
{
  constexpr int kMaxNamed = 5;

  for (const auto& dataset : group.datasets) {
    if (!dataset.enabled || dataset.virtual_ || dataset.index <= watermark)
      continue;

    if (firstUniqueId < 0)
      firstUniqueId = dataset.uniqueId;

    if (names.size() >= kMaxNamed) {
      ++extra;
      continue;
    }

    if (dataset.title.isEmpty())
      names.append(trLinkProblem("Dataset %1").arg(dataset.uniqueId));
    else
      names.append(dataset.title);
  }
}

/**
 * @brief Names the datasets of @p sourceId whose frame index exceeds @p watermark; the first one
 *        found lands in @p firstUniqueId (-1 when none).
 */
[[nodiscard]] static QString starvedDatasetNames(int sourceId, int watermark, int& firstUniqueId)
{
  QStringList names;
  int extra          = 0;
  firstUniqueId      = -1;
  const auto& groups = DataModel::pipelineModules().projectModel.groups();
  for (const auto& group : groups)
    if (group.sourceId == sourceId && group.enabled)
      appendStarvedNames(group, watermark, names, extra, firstUniqueId);

  QString joined = names.join(QStringLiteral(", "));
  if (extra > 0)
    joined = trLinkProblem("%1 and %2 more").arg(joined, QString::number(extra));

  return joined;
}

/**
 * @brief Appends the short-frame finding for one offending source, pointing Go To at its first
 *        starved dataset.
 */
static void appendShortFrameFinding(QList<Finding>& out,
                                    const DataModel::FrameBuilder::ShortFrameStat& offender)
{
  int firstUniqueId     = -1;
  const QString starved = starvedDatasetNames(offender.sourceId, offender.watermark, firstUniqueId);
  if (starved.isEmpty())
    return;

  auto finding = makeLinkFinding(
    Misc::ProblemCenter::Warning,
    "short-frames",
    trLinkProblem("Frames deliver fewer values than the project expects"),
    trLinkProblem("The received frames carry at most %1 values, but the project "
                  "maps datasets up to frame index %2. These datasets never "
                  "receive data and keep a stale value: %3.")
      .arg(QString::number(offender.watermark), QString::number(offender.maxIndex), starved),
    trLinkProblem("Confirm the device sends every expected value per frame, or "
                  "fix the affected datasets' frame index in the Project "
                  "Editor."));

  finding.entityUniqueId = firstUniqueId;
  finding.jump           = QStringLiteral("dataset");
  out.append(finding);
}

/**
 * @brief Reports datasets starved by short frames (spec 0088 R5, spec 0100 R12): every source
 *        whose frames deliver fewer values than its highest configured frame index, sustained
 *        across the window, gets its own finding, because the starved datasets keep a stale
 *        value that looks live.
 */
static void reportShortFrames(QList<Finding>& out)
{
  QList<DataModel::FrameBuilder::ShortFrameStat> offenders;
  const auto stats = frameBuilder().shortFrameStats();
  for (const auto& stat : stats)
    if (stat.watermark > 0 && stat.watermark < stat.maxIndex)
      offenders.append(stat);

  if (offenders.isEmpty()) {
    s_shortFrameTicks = 0;
    return;
  }

  s_shortFrameTicks = qMin(s_shortFrameTicks + 1, kSustainTicks);
  if (s_shortFrameTicks < kSustainTicks)
    return;

  for (const auto& offender : std::as_const(offenders))
    appendShortFrameFinding(out, offender);
}

/**
 * @brief Reports bytes lost because the receive buffer filled up before it could be drained.
 */
static void reportBufferOverflow(QList<Finding>& out)
{
  if (s_totalOverflowBytes == 0)
    return;

  out.append(
    makeLinkFinding(Misc::ProblemCenter::Warning,
                    "buffer-overflow",
                    trLinkProblem("The receive buffer is overflowing"),
                    trLinkProblem("%1 bytes were discarded because the receive buffer filled up "
                                  "before the data could be read.")
                      .arg(bucketLabel(s_totalOverflowBytes)),
                    trLinkProblem("Lower the data rate, or confirm the frames end with the "
                                  "configured delimiter so the buffer is drained.")));
}

//--------------------------------------------------------------------------------------------------
// Registration
//--------------------------------------------------------------------------------------------------

/**
 * @brief Samples the link counters once and reports every condition they show; a suppressed link
 *        clears the windows and returns no findings. The recorders are still sampled then, so a
 *        file closed by a disconnect drops its baseline and the next file starts from its own.
 */
static void checkLinkStatistics(QList<Finding>& out)
{
  if (linkSuppressed()) {
    QList<Finding> unreported;
    reportRecordersLosingData(unreported);
    resetSampler();
    return;
  }

  advanceSampler();
  reportNoFrames(out);
  reportNoParsedFrames(out);
  reportShortFrames(out);
  reportChecksumFailures(out);
  reportDroppedFrames(out);
  reportBufferOverflow(out);
  reportStreamBlocksLost(out);
  reportRecordersLosingData(out);
  reportParseThinning(out);
}

/**
 * @brief Registers the link checker, which runs on the shared 1 Hz sample tick and on an explicit
 *        re-run request.
 */
void Misc::LinkCheckers::registerAll()
{
  static auto& center   = Misc::ProblemCenter::instance();
  const quint8 triggers = Misc::ProblemCenter::LinkSample | Misc::ProblemCenter::OnDemand;

  center.registerChecker(QStringLiteral("link.statistics"), triggers, checkLinkStatistics);
}

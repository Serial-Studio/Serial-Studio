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

#include "Core/StartupTrace.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimeZone>
#include <system_error>
#include <thread>

#include "Core/SSAssert.h"

//--------------------------------------------------------------------------------------------------
// Recorder state
//--------------------------------------------------------------------------------------------------

static constexpr int kIdle            = 0;
static constexpr int kRunning         = 1;
static constexpr int kFinished        = 2;
static constexpr int kMaxDepth        = 16;
static constexpr int kMaxPruned       = 64;
static constexpr int kMaxRecords      = 96;
static constexpr int kMaxReports      = 5;
static constexpr int kSampleSecs      = 5;
static constexpr qint64 kPollMs       = 50;
static constexpr qint64 kNsPerMs      = 1000000;
static constexpr char kSampleSuffix[] = ".sample.txt";

/**
 * @brief One stage slot. The launching thread fills it and only then publishes it through the
 *        record count, so the watchdog reads a published slot without a lock; the end time is the
 *        one field written afterwards, which is why it alone is atomic.
 */
struct StageRecord {
  int depth;
  bool sequential;
  qint64 startNs;
  const char* name;
  std::atomic<qint64> endNs;
};

/**
 * @brief The report mutex is never destroyed: a process that leaves through exit() runs static
 *        destructors while the detached watchdog may still be about to lock it.
 */
static std::mutex& s_reportMutex = *new std::mutex;

static int s_stackSize       = 0;
static bool s_exitHooked     = false;
static qint64 s_beginEpochMs = 0;
static int s_stack[kMaxDepth];
static QString s_reportPath;
static std::atomic<int> s_count{0};
static std::atomic<int> s_state{kIdle};
static std::atomic<int> s_dropped{0};
static std::atomic<int> s_generation{0};
static std::atomic<qint64> s_totalNs{0};
static StageRecord s_records[kMaxRecords];
static Core::StartupTrace::Options s_options;
static thread_local bool s_recordingThread = false;
static std::chrono::steady_clock::time_point s_origin;

//--------------------------------------------------------------------------------------------------
// Recording, on the launching thread
//--------------------------------------------------------------------------------------------------

/**
 * @brief Nanoseconds on the steady clock since @p origin.
 */
static qint64 nsSince(const std::chrono::steady_clock::time_point origin) noexcept
{
  const auto elapsed = std::chrono::steady_clock::now() - origin;
  return std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
}

/**
 * @brief Whether the calling thread may write records: a start is running and this is the thread
 *        that began it. Everywhere else it is one atomic load and one thread-local read.
 */
static bool recording() noexcept
{
  return s_state.load(std::memory_order_acquire) == kRunning && s_recordingThread;
}

/**
 * @brief Opens a record under the current stack top and publishes it; returns its index, or -1
 *        when the table or the stack is full, in which case the stage is counted as dropped.
 */
static int openRecord(const char* name, const bool sequential) noexcept
{
  SS_ASSERT(name != nullptr, return -1);
  SS_ASSERT(s_stackSize >= 0 && s_stackSize <= kMaxDepth, return -1);

  const int index = s_count.load(std::memory_order_relaxed);
  if (index >= kMaxRecords || s_stackSize >= kMaxDepth) {
    s_dropped.fetch_add(1, std::memory_order_relaxed);
    return -1;
  }

  auto& record      = s_records[index];
  record.name       = name;
  record.depth      = s_stackSize;
  record.startNs    = nsSince(s_origin);
  record.sequential = sequential;
  record.endNs.store(-1, std::memory_order_relaxed);

  s_stack[s_stackSize] = index;
  ++s_stackSize;
  s_count.store(index + 1, std::memory_order_release);
  return index;
}

/**
 * @brief Closes the record on top of the stack at @p now and pops it.
 */
static void closeTop(const qint64 now) noexcept
{
  SS_ASSERT(s_stackSize > 0 && s_stackSize <= kMaxDepth, return);

  --s_stackSize;
  const int index = s_stack[s_stackSize];
  SS_ASSERT(index >= 0 && index < kMaxRecords, return);
  s_records[index].endNs.store(now, std::memory_order_release);
}

/**
 * @brief Whether the record at @p index is still open on the stack.
 */
static bool onStack(const int index) noexcept
{
  SS_ASSERT(s_stackSize >= 0 && s_stackSize <= kMaxDepth, return false);

  for (int i = 0; i < s_stackSize; ++i)
    if (s_stack[i] == index)
      return true;

  return false;
}

//--------------------------------------------------------------------------------------------------
// Reading the table
//--------------------------------------------------------------------------------------------------

/**
 * @brief Takes the time of every directly nested stage out of its parent's self time, so the
 *        self column of a parent is the time no named stage accounts for.
 */
static void subtractNested(QList<Core::StartupTrace::Stage>& stages)
{
  SS_ASSERT(stages.size() <= kMaxRecords, return);

  const qsizetype count = stages.size();
  for (qsizetype i = 0; i < count; ++i) {
    for (qsizetype j = i + 1; j < count && stages[j].depth > stages[i].depth; ++j)
      if (stages[j].depth == stages[i].depth + 1)
        stages[i].selfMs -= stages[j].durationMs;
  }
}

/**
 * @brief Copies the published records into reader form; an open stage runs up to @p now. The
 *        caller holds the report mutex, which keeps begin() from recycling the table underneath.
 */
static QList<Core::StartupTrace::Stage> snapshot(const qint64 now)
{
  SS_ASSERT(now >= 0, return {});

  const int count = qBound(0, s_count.load(std::memory_order_acquire), kMaxRecords);
  QList<Core::StartupTrace::Stage> stages;
  stages.reserve(count);
  for (int i = 0; i < count; ++i) {
    const auto& record = s_records[i];
    const qint64 end   = record.endNs.load(std::memory_order_acquire);

    Core::StartupTrace::Stage stage;
    stage.open       = end < 0;
    stage.name       = QString::fromLatin1(record.name);
    stage.depth      = record.depth;
    stage.offsetMs   = record.startNs / kNsPerMs;
    stage.durationMs = ((stage.open ? now : end) - record.startNs) / kNsPerMs;
    stage.selfMs     = stage.durationMs;
    stages.append(stage);
  }

  subtractNested(stages);
  return stages;
}

/**
 * @brief The instant a reader measures open stages against: the finish time once the start has
 *        finished, the present while it runs.
 */
static qint64 readerNow() noexcept
{
  if (s_state.load(std::memory_order_acquire) == kFinished)
    return s_totalNs.load(std::memory_order_acquire);

  return nsSince(s_origin);
}

//--------------------------------------------------------------------------------------------------
// Report
//--------------------------------------------------------------------------------------------------

/**
 * @brief The line that says how the start stands: finished, or stuck in its innermost open stage.
 */
static QString stateLine(const QList<Core::StartupTrace::Stage>& stages,
                         const qint64 totalMs,
                         const bool stuck)
{
  SS_ASSERT(totalMs >= 0, return {});

  if (!stuck)
    return QStringLiteral("State:     finished in %1 ms\n").arg(totalMs);

  QString innermost = QStringLiteral("no named stage");
  for (const auto& stage : stages)
    if (stage.open)
      innermost = stage.name;

  return QStringLiteral("State:     still starting after %1 ms, in \"%2\"\n")
    .arg(totalMs)
    .arg(innermost);
}

/**
 * @brief Renders the report: what ran, on what, and one line per stage with its start offset, its
 *        duration and the part of it no nested stage accounts for.
 */
static QString reportText(const Core::StartupTrace::Options& options,
                          const QList<Core::StartupTrace::Stage>& stages,
                          const qint64 totalMs,
                          const bool stuck)
{
  SS_ASSERT(options.thresholdMs > 0, return {});

  const auto launched = QDateTime::fromMSecsSinceEpoch(s_beginEpochMs, QTimeZone::UTC);
  QString text        = QStringLiteral("Serial Studio startup report\n");
  text += QStringLiteral("Version:   %1\n").arg(QCoreApplication::applicationVersion());
  text += QStringLiteral("System:    %1 (%2)\n")
            .arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture());
  text += QStringLiteral("Launched:  %1\n").arg(launched.toString(Qt::ISODate));
  text += QStringLiteral("Threshold: %1 ms\n").arg(options.thresholdMs);
  text += stateLine(stages, totalMs, stuck);

  const int dropped = s_dropped.load(std::memory_order_relaxed);
  if (dropped > 0)
    text += QStringLiteral("Dropped:   %1 stages past the recorder's bounds\n").arg(dropped);

  text += QStringLiteral("\n offset ms    took ms    self ms  stage\n");
  for (const auto& stage : stages) {
    text += QStringLiteral("%1 %2 %3  %4%5%6\n")
              .arg(stage.offsetMs, 10)
              .arg(stage.durationMs, 10)
              .arg(stage.selfMs, 10)
              .arg(QString(stage.depth * 2, QLatin1Char(' ')),
                   stage.name,
                   stage.open ? QStringLiteral(" (running)") : QString());
  }

  return text;
}

/**
 * @brief Writes the report for this launch into the report folder and returns its path, or an
 *        empty string when the folder or the file cannot be written. A stuck report and the final
 *        one share a name, and the save is atomic, so the final one replaces the stuck one only
 *        once it is whole on disk. The caller holds the report mutex.
 */
static QString writeReport(const Core::StartupTrace::Options& options, const bool stuck)
{
  SS_ASSERT(!options.reportFolder.isEmpty(), return {});

  QDir folder(options.reportFolder);
  if (!folder.mkpath(QStringLiteral(".")))
    return {};

  const auto launched = QDateTime::fromMSecsSinceEpoch(s_beginEpochMs, QTimeZone::UTC);
  const auto stamp    = launched.toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
  const auto path     = folder.filePath(QStringLiteral("startup-%1.txt").arg(stamp));
  const qint64 now    = readerNow();
  const auto text     = reportText(options, snapshot(now), now / kNsPerMs, stuck).toUtf8();

  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly))
    return {};

  if (file.write(text) != text.size()) {
    file.cancelWriting();
    return {};
  }

  if (!file.commit())
    return {};

  s_reportPath = path;
  return path;
}

/**
 * @brief Where the stack sample of the report at @p reportPath is saved; pruning and capturing
 *        must agree on it, or a pruned report leaves its sample behind.
 */
static QString samplePathFor(const QString& reportPath)
{
  SS_ASSERT(reportPath.endsWith(QStringLiteral(".txt")), return {});

  return reportPath.chopped(4) + QString::fromLatin1(kSampleSuffix);
}

/**
 * @brief Keeps the newest reports and removes the rest, each with the stack sample saved beside
 *        it. Runs wherever a report was just written, so force-quit starts are pruned too.
 */
static void pruneReports(const QString& reportFolder)
{
  SS_ASSERT(!reportFolder.isEmpty(), return);

  const QDir folder(reportFolder);
  QStringList reports;
  const auto entries = folder.entryList({QStringLiteral("startup-*.txt")}, QDir::Files, QDir::Name);
  for (const auto& entry : entries)
    if (!entry.endsWith(QLatin1StringView(kSampleSuffix)))
      reports.append(entry);

  const qsizetype excess = qMin<qsizetype>(reports.size() - kMaxReports, kMaxPruned);
  for (qsizetype i = 0; i < excess; ++i) {
    const auto report = folder.filePath(reports.at(i));
    if (!QFile::remove(report))
      qWarning() << "[StartupTrace] Could not remove" << report;

    const auto beside = samplePathFor(report);
    if (QFile::exists(beside) && !QFile::remove(beside))
      qWarning() << "[StartupTrace] Could not remove" << beside;
  }
}

//--------------------------------------------------------------------------------------------------
// Watchdog
//--------------------------------------------------------------------------------------------------

/**
 * @brief Whether the operating system ships a sampler this process can point at itself.
 */
static bool sampleSupported() noexcept
{
#ifdef Q_OS_MACOS
  return true;
#else
  return false;
#endif
}

/**
 * @brief Starts the system sampler on this process for five seconds, writing beside the report.
 *        Detached, so nothing waits for it and a refused sample costs the start nothing.
 */
static bool captureSample(const QString& reportPath)
{
  SS_ASSERT(reportPath.endsWith(QStringLiteral(".txt")), return false);

  const QStringList arguments{QString::number(QCoreApplication::applicationPid()),
                              QString::number(kSampleSecs),
                              QStringLiteral("-file"),
                              samplePathFor(reportPath)};
  return QProcess::startDetached(QStringLiteral("/usr/bin/sample"), arguments);
}

/**
 * @brief Whether the start the watchdog was created for is still the one running.
 */
static bool sameRun(const int generation) noexcept
{
  return s_generation.load(std::memory_order_acquire) == generation
      && s_state.load(std::memory_order_acquire) == kRunning;
}

/**
 * @brief The watchdog thread. Sleeps in short slices until the start finishes or the threshold
 *        passes; past it, writes the report while the launching thread is still stuck and asks
 *        for a stack sample. It works on its own copies and on the published records, and exits
 *        after that one report: the final one is written by finish().
 */
static void watch(const int generation,
                  const std::chrono::steady_clock::time_point origin,
                  const Core::StartupTrace::Options options)
{
  SS_ASSERT(options.thresholdMs > 0, return);

  const qint64 slices = options.thresholdMs / kPollMs + 2;
  for (qint64 i = 0; i < slices; ++i) {
    if (!sameRun(generation))
      return;

    const qint64 remaining = options.thresholdMs - nsSince(origin) / kNsPerMs;
    if (remaining <= 0)
      break;

    std::this_thread::sleep_for(std::chrono::milliseconds(qMin(kPollMs, remaining)));
  }

  const std::lock_guard<std::mutex> lock(s_reportMutex);
  if (!sameRun(generation))
    return;

  const auto path = writeReport(options, true);
  if (path.isEmpty())
    return;

  pruneReports(options.reportFolder);
  if (!options.captureSample || !sampleSupported())
    return;

  if (!captureSample(path))
    qWarning() << "[StartupTrace] The system sampler could not be started";
}

//--------------------------------------------------------------------------------------------------
// Scope
//--------------------------------------------------------------------------------------------------

/**
 * @brief Opens the stage when a start is being recorded on this thread, and is inert otherwise.
 */
Core::StartupTrace::Scope::Scope(const char* name) noexcept : m_index(-1), m_generation(0)
{
  if (!recording())
    return;

  m_index      = openRecord(name, false);
  m_generation = s_generation.load(std::memory_order_relaxed);
}

/**
 * @brief Closes the stage, and with it any sequential step opened inside it. A scope that outlives
 *        the start it was opened in, or whose record is no longer open, closes nothing.
 */
Core::StartupTrace::Scope::~Scope()
{
  if (m_index < 0 || !recording())
    return;

  if (m_generation != s_generation.load(std::memory_order_relaxed) || !onStack(m_index))
    return;

  const qint64 now = nsSince(s_origin);
  for (int i = 0; i < kMaxDepth && s_stackSize > 0; ++i) {
    const int top = s_stack[s_stackSize - 1];
    closeTop(now);
    if (top == m_index)
      return;
  }
}

//--------------------------------------------------------------------------------------------------
// Lifecycle
//--------------------------------------------------------------------------------------------------

/**
 * @brief Ends the recording when the process leaves through exit() (Qt's command-line parser does
 *        on a bad option), which skips every scope guard. Registered after the statics were
 *        built, so it runs before they are destroyed and the watchdog never reads a dead one.
 */
static void endAtExit()
{
  const std::lock_guard<std::mutex> lock(s_reportMutex);
  s_state.store(kIdle, std::memory_order_release);
}

/**
 * @brief Ends the start at @p now: closes every open stage and writes the final report when the
 *        start passed the threshold or the watchdog already reported it, so a stuck report never
 *        outlives a finished start. The state changes under the report mutex: a watchdog in the
 *        middle of its report finishes it first, and one that has not started it never will.
 */
static void finishAt(const qint64 now)
{
  SS_ASSERT(now >= 0, return);
  SS_ASSERT(s_stackSize >= 0 && s_stackSize <= kMaxDepth, return);

  for (int i = 0; i < kMaxDepth && s_stackSize > 0; ++i)
    closeTop(now);

  const std::lock_guard<std::mutex> lock(s_reportMutex);
  s_totalNs.store(now, std::memory_order_release);
  s_state.store(kFinished, std::memory_order_release);
  s_recordingThread = false;
  if (now / kNsPerMs < s_options.thresholdMs && s_reportPath.isEmpty())
    return;

  if (writeReport(s_options, false).isEmpty())
    qWarning() << "[StartupTrace] Could not write the report in" << s_options.reportFolder;

  pruneReports(s_options.reportFolder);
}

/**
 * @brief What a real launch records with: the report folder under the application's local data,
 *        on the system disk and never in the workspace, and the ten second threshold unless
 *        SS_STARTUP_STALL_MS names another.
 */
Core::StartupTrace::Options Core::StartupTrace::defaultOptions()
{
  Options options;
  options.reportFolder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                       + QStringLiteral("/Diagnostics");

  bool ok             = false;
  const int requested = qEnvironmentVariableIntValue("SS_STARTUP_STALL_MS", &ok);
  if (ok && requested > 0)
    options.thresholdMs = requested;

  SS_ASSERT_LOG(options.thresholdMs > 0);
  return options;
}

/**
 * @brief Starts recording on the calling thread and arms the watchdog. A start already running is
 *        left alone. Without a watchdog thread the stages are still timed and finish() still
 *        writes the report of a slow start; only the report of a start that never ends is lost.
 */
void Core::StartupTrace::begin(const Options& options)
{
  SS_ASSERT(options.thresholdMs > 0, return);
  SS_ASSERT(!options.reportFolder.isEmpty(), return);

  if (s_state.load(std::memory_order_acquire) == kRunning)
    return;

  int generation = 0;
  {
    const std::lock_guard<std::mutex> lock(s_reportMutex);
    generation        = s_generation.fetch_add(1, std::memory_order_acq_rel) + 1;
    s_options         = options;
    s_origin          = std::chrono::steady_clock::now();
    s_stackSize       = 0;
    s_beginEpochMs    = QDateTime::currentMSecsSinceEpoch();
    s_recordingThread = true;
    s_reportPath.clear();
    s_count.store(0, std::memory_order_release);
    s_dropped.store(0, std::memory_order_relaxed);
    s_totalNs.store(0, std::memory_order_relaxed);
    s_state.store(kRunning, std::memory_order_release);
  }

  if (!s_exitHooked)
    s_exitHooked = std::atexit(endAtExit) == 0;

  try {
    std::thread(watch, generation, s_origin, options).detach();
  } catch (const std::system_error&) {
    qWarning() << "[StartupTrace] No watchdog thread; stages are still timed";
  }
}

/**
 * @brief Opens a stage that ends at the next step on the same level, or with the scope around it.
 */
void Core::StartupTrace::step(const char* name) noexcept
{
  if (!recording())
    return;

  SS_ASSERT(name != nullptr, return);
  SS_ASSERT(s_stackSize >= 0 && s_stackSize <= kMaxDepth, return);

  if (s_stackSize > 0 && s_records[s_stack[s_stackSize - 1]].sequential)
    closeTop(nsSince(s_origin));

  (void)openRecord(name, true);
}

/**
 * @brief Ends the start now, on the launching thread. Does nothing anywhere else, or twice.
 */
void Core::StartupTrace::finish()
{
  if (!recording())
    return;

  finishAt(nsSince(s_origin));
}

/**
 * @brief Ends the start at the moment its open step began, so a wait that was not part of the
 *        launch (the grace period for a first frame that never came) is not counted as startup
 *        time. With no step open it ends the start now.
 */
void Core::StartupTrace::finishAtOpenStep()
{
  if (!recording())
    return;

  SS_ASSERT(s_stackSize >= 0 && s_stackSize <= kMaxDepth, return);

  if (s_stackSize == 0) {
    finishAt(nsSince(s_origin));
    return;
  }

  finishAt(s_records[s_stack[s_stackSize - 1]].startNs);
}

/**
 * @brief Drops a start that will never show a window (a command-line run that exits), so the
 *        watchdog does not report it. A report it already wrote stays.
 */
void Core::StartupTrace::cancel()
{
  if (s_state.load(std::memory_order_acquire) != kRunning)
    return;

  SS_ASSERT(s_recordingThread, return);

  const std::lock_guard<std::mutex> lock(s_reportMutex);
  s_stackSize       = 0;
  s_recordingThread = false;
  s_count.store(0, std::memory_order_release);
  s_state.store(kIdle, std::memory_order_release);
}

/**
 * @brief Whether a start is being recorded.
 */
bool Core::StartupTrace::running() noexcept
{
  return s_state.load(std::memory_order_acquire) == kRunning;
}

/**
 * @brief How the start went so far. Empty before begin() and after cancel().
 */
Core::StartupTrace::Summary Core::StartupTrace::summary()
{
  Summary result;
  const std::lock_guard<std::mutex> lock(s_reportMutex);
  const int state = s_state.load(std::memory_order_acquire);
  if (state == kIdle)
    return result;

  const qint64 now  = readerNow();
  result.finished   = state == kFinished;
  result.totalMs    = now / kNsPerMs;
  result.slow       = result.finished && result.totalMs >= s_options.thresholdMs;
  result.reportPath = s_reportPath;
  if (result.finished && !result.slow)
    return result;

  const auto all = snapshot(now);
  for (const auto& stage : all) {
    if (stage.selfMs <= result.slowestMs)
      continue;

    result.slowestMs    = stage.selfMs;
    result.slowestStage = stage.name;
  }

  SS_ASSERT_LOG(result.totalMs >= 0);
  return result;
}

/**
 * @brief Every stage recorded so far, in the order they were opened. Empty before begin() and
 *        after cancel().
 */
QList<Core::StartupTrace::Stage> Core::StartupTrace::stages()
{
  const std::lock_guard<std::mutex> lock(s_reportMutex);
  if (s_state.load(std::memory_order_acquire) == kIdle)
    return {};

  const qint64 now = readerNow();
  SS_ASSERT(now >= 0, return {});
  return snapshot(now);
}

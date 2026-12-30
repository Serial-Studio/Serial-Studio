/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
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

#include "Misc/CLI.h"

#include <cstdio>
#include <cstring>
#include <limits>
#include <QApplication>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTimer>

#include "API/CommandRegistry.h"
#include "API/Server.h"
#include "AppState.h"
#include "Benchmark/HotpathBenchmark.h"
#include "Core/AppInfo.h"
#include "Core/Runtime.h"
#include "Core/SerialStudio.h"
#include "Core/TimerEvents.h"
#include "DataModel/FrameBuilder.h"
#include "DataModel/ProjectModel.h"
#include "IO/ConnectionManager.h"
#include "IO/FileTransmission.h"
#include "Misc/CLI/CliBusConfig.h"
#include "Misc/CLI/CliSpecParsers.h"
#include "Misc/CrashTracker.h"
#include "Misc/ModuleManager.h"
#include "SessionContext.h"
#include "UI/Dashboard.h"
#include "UI/TaskbarSettings.h"

#ifdef SS_INAPP_TESTS
#  include "SelfTest/SelfTest.h"
#endif

#ifdef BUILD_COMMERCIAL
#  include <QAbstractButton>
#  include <QFileInfo>
#  include <QMessageBox>
#  include <QPushButton>
#  include <QStringList>

#  include "Console/Export.h"
#  include "CSV/Export.h"
#  include "Licensing/GuardSelfTest.h"
#  include "Licensing/OfflineSelfTest.h"
#  include "Licensing/Polar.h"
#  include "Licensing/Trial.h"
#  include "MDF4/Export.h"
#  include "Misc/DeploymentSession.h"
#  include "Misc/ShortcutGenerator.h"
#  include "Misc/ThemeManager.h"
#  include "Sessions/BlockCompactor.h"
#  include "Sessions/DatabaseManager.h"
#  include "Sessions/Export.h"
#  include "Sessions/Player.h"
#  include "Sessions/SessionDbFile.h"
#  include "Sessions/Verifier.h"
#endif

namespace Misc {

//---------------------------------------------------------------------------------------------------
// One-run overrides
//---------------------------------------------------------------------------------------------------

/**
 * @brief The application's own persisted settings, without the platform fallbacks.
 */
[[nodiscard]] static QHash<QString, QVariant> settingsSnapshot()
{
  QSettings settings;
  settings.setFallbacksEnabled(false);

  QHash<QString, QVariant> values;
  const auto keys = settings.allKeys();
  values.reserve(keys.size());
  for (const auto& key : keys)
    values.insert(key, settings.value(key));

  return values;
}

/**
 * @brief Puts every persisted setting back to @p before. The API token is kept: --api-token
 *        provisions the machine's credential, the one flag meant to outlive the run.
 */
static void restoreSettings(const QHash<QString, QVariant>& before)
{
  QSettings settings;
  settings.setFallbacksEnabled(false);

  const auto token = QStringLiteral("API/AuthToken");
  const auto keys  = settings.allKeys();
  for (const auto& key : keys)
    if (key != token && !before.contains(key))
      settings.remove(key);

  for (auto it = before.cbegin(); it != before.cend(); ++it)
    if (it.key() != token && settings.value(it.key()) != it.value())
      settings.setValue(it.key(), it.value());
}

/**
 * @brief Runs @p apply so the options it sets hold for this run only: the modules keep the new
 *        values in memory while the settings file keeps the user's own, so a one-off headless or
 *        CI launch never reconfigures the next interactive one.
 */
template<typename Apply>
static void forThisRun(Apply&& apply)
{
  const auto before = settingsSnapshot();
  apply();
  restoreSettings(before);
}

//---------------------------------------------------------------------------------------------------
// Construction & registration
//---------------------------------------------------------------------------------------------------

/**
 * @brief Builds the CLI parser, application description, and option set.
 */
CLI::CLI()
#ifdef BUILD_COMMERCIAL
  : m_deployment(nullptr), m_packageOptionsAdopted(false)
#endif
{
  registerOptions();
}

/**
 * @brief Configures the parser application description and registers every option.
 */
void CLI::registerOptions()
{
  m_parser.setApplicationDescription(PROJECT_DESCRIPTION_SUMMARY);
  m_parser.addHelpOption();
  m_parser.addPositionalArgument("project", "Project file to open", "[project]");
  m_parser.addOption(m_opts.versionOpt);
  m_parser.addOption(m_opts.resetOpt);
  m_parser.addOption(m_opts.fullscreenOpt);
  m_parser.addOption(m_opts.headlessOpt);
  m_parser.addOption(m_opts.apiServerOpt);
  m_parser.addOption(m_opts.apiExternalOpt);
  m_parser.addOption(m_opts.apiTokenOpt);
  m_parser.addOption(m_opts.apiTokenFileOpt);
  m_parser.addOption(m_opts.apiPortOpt);
  m_parser.addOption(m_opts.dumpApiSchemaOpt);
  m_parser.addOption(m_opts.projectOpt);
  m_parser.addOption(m_opts.profileOpt);
  m_parser.addOption(m_opts.quickPlotOpt);
  m_parser.addOption(m_opts.fpsOpt);
  m_parser.addOption(m_opts.pointsOpt);
  m_parser.addOption(m_opts.uartOpt);
  m_parser.addOption(m_opts.baudOpt);
  m_parser.addOption(m_opts.tcpOpt);
  m_parser.addOption(m_opts.udpOpt);
  m_parser.addOption(m_opts.udpRemoteOpt);
  m_parser.addOption(m_opts.udpMulticastOpt);
  m_parser.addOption(m_opts.wsOpt);
  m_parser.addOption(m_opts.httpOpt);
  m_parser.addOption(m_opts.httpMethodOpt);
  m_parser.addOption(m_opts.httpIntervalOpt);
  m_parser.addOption(m_opts.httpHeaderOpt);
  m_parser.addOption(m_opts.defineOpt);
  m_parser.addOption(m_opts.insecureTlsOpt);
  m_parser.addOption(m_opts.benchmarkHotpathOpt);
  m_parser.addOption(m_opts.minFpsOpt);
  m_parser.addOption(m_opts.benchmarkFramesOpt);
  m_parser.addOption(m_opts.benchmarkSecondsOpt);
  m_parser.addOption(m_opts.benchmarkOutputOpt);
  m_parser.addOption(m_opts.benchmarkChannelsOpt);
  m_parser.addOption(m_opts.exitAfterOpt);
  m_parser.addOption(m_opts.simdLevelOpt);
#ifdef SS_INAPP_TESTS
  m_parser.addOption(m_opts.selftestOpt);
  m_parser.addOption(m_opts.selftestSuiteOpt);
#endif
  registerCommercialOptions();
}

/**
 * @brief Registers the Pro-only options. Split from registerOptions() to keep both bodies inside
 *        the function-length cap, not because the two sets are wired differently.
 */
void CLI::registerCommercialOptions()
{
#ifdef BUILD_COMMERCIAL
  m_parser.addOption(m_opts.noToolbarOpt);
  m_parser.addOption(m_opts.runtimeOpt);
  m_parser.addOption(m_opts.kioskOpt);
  m_parser.addOption(m_opts.kioskScreenOpt);
  m_parser.addOption(m_opts.kioskReserveLeftOpt);
  m_parser.addOption(m_opts.kioskControlOpt);
  m_parser.addOption(m_opts.shortcutPathOpt);
  m_parser.addOption(m_opts.deploymentOpt);
  m_parser.addOption(m_opts.csvExportOpt);
  m_parser.addOption(m_opts.mdfExportOpt);
  m_parser.addOption(m_opts.sessionExportOpt);
  m_parser.addOption(m_opts.sessionDbOpt);
  m_parser.addOption(m_opts.sessionStorageOpt);
  m_parser.addOption(m_opts.consoleExportOpt);
  m_parser.addOption(m_opts.actionsPanelOpt);
  m_parser.addOption(m_opts.fileTransmissionOpt);
  m_parser.addOption(m_opts.taskbarModeOpt);
  m_parser.addOption(m_opts.taskbarButtonsOpt);
  m_parser.addOption(m_opts.noTaskbarSearchOpt);
  m_parser.addOption(m_opts.themeOpt);
  m_parser.addOption(m_opts.activateOpt);
  m_parser.addOption(m_opts.deactivateOpt);
  m_parser.addOption(m_opts.selftestOfflineOpt);
  m_parser.addOption(m_opts.verifySessionOpt);
  m_parser.addOption(m_opts.verifySessionIdOpt);
  m_parser.addOption(m_opts.verifyKeepRegenOpt);
  m_parser.addOption(m_opts.regressSessionOpt);
  m_parser.addOption(m_opts.regressSessionIdOpt);
  m_parser.addOption(m_opts.regressProjectOpt);
  m_parser.addOption(m_opts.regressKeepRegenOpt);
  m_parser.addOption(m_opts.validateGuardsOpt);
  m_parser.addOption(m_opts.modbusRtuOpt);
  m_parser.addOption(m_opts.modbusTcpOpt);
  m_parser.addOption(m_opts.modbusSlaveOpt);
  m_parser.addOption(m_opts.modbusPollOpt);
  m_parser.addOption(m_opts.modbusBaudOpt);
  m_parser.addOption(m_opts.modbusParityOpt);
  m_parser.addOption(m_opts.modbusDataBitsOpt);
  m_parser.addOption(m_opts.modbusStopBitsOpt);
  m_parser.addOption(m_opts.modbusRegisterOpt);
  m_parser.addOption(m_opts.canbusOpt);
  m_parser.addOption(m_opts.canbusBitrateOpt);
  m_parser.addOption(m_opts.canbusFdOpt);
  m_parser.addOption(m_opts.opcuaOpt);
  m_parser.addOption(m_opts.opcuaUserOpt);
  m_parser.addOption(m_opts.opcuaPassOpt);
  m_parser.addOption(m_opts.opcuaIntervalOpt);
  m_parser.addOption(m_opts.opcuaTagOpt);
  m_parser.addOption(m_opts.s7Opt);
  m_parser.addOption(m_opts.s7RackOpt);
  m_parser.addOption(m_opts.s7SlotOpt);
  m_parser.addOption(m_opts.s7IntervalOpt);
  m_parser.addOption(m_opts.s7VariableOpt);
  m_parser.addOption(m_opts.eipOpt);
  m_parser.addOption(m_opts.eipPathOpt);
  m_parser.addOption(m_opts.eipPlcOpt);
  m_parser.addOption(m_opts.eipIntervalOpt);
  m_parser.addOption(m_opts.eipTagOpt);
  m_parser.addOption(m_opts.iec104Opt);
  m_parser.addOption(m_opts.iec104PortOpt);
  m_parser.addOption(m_opts.iec104CaOpt);
  m_parser.addOption(m_opts.iec104KOpt);
  m_parser.addOption(m_opts.iec104WOpt);
  m_parser.addOption(m_opts.iec104T1Opt);
  m_parser.addOption(m_opts.iec104T2Opt);
  m_parser.addOption(m_opts.iec104T3Opt);
#endif
}

//---------------------------------------------------------------------------------------------------
// Pre-QApplication argv scanning
//---------------------------------------------------------------------------------------------------

/**
 * @brief Returns true if @p flag is present in raw argv (used before parsing).
 */
bool CLI::argvHasFlag(int argc, char** argv, const char* flag)
{
  for (int i = 1; i < argc; ++i)
    if (std::strcmp(argv[i], flag) == 0)
      return true;

  return false;
}

/**
 * @brief Reads the value of @p flag from raw argv (used before parsing), in both the
 *        "--flag value" and the "--flag=value" spellings QCommandLineParser accepts later, so a
 *        pre-parse consumer never silently ignores the second form.
 */
QString CLI::argvValueFor(int argc, char** argv, const char* flag)
{
  const std::size_t flag_len = std::strlen(flag);
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], flag) == 0 && i + 1 < argc)
      return QString::fromLocal8Bit(argv[i + 1]);

    if (std::strncmp(argv[i], flag, flag_len) == 0 && argv[i][flag_len] == '=')
      return QString::fromLocal8Bit(argv[i] + flag_len + 1);
  }

  return QString();
}

/**
 * @brief True if argv requests a CLI command that prints and exits (no GUI session).
 */
bool CLI::isCliEarlyExit(int argc, char** argv)
{
  static const char* const kFlags[] = {"-v",
                                       "--version",
                                       "-h",
                                       "--help",
                                       "-r",
                                       "--reset",
                                       "--activate",
                                       "--deactivate",
                                       "--selftest-offline-license",
                                       "--validate-guards",
                                       "--verify-session",
                                       "--regress-session",
                                       "--dump-api-schema"};

  for (const char* flag : kFlags)
    if (argvHasFlag(argc, argv, flag))
      return true;

#ifdef SS_INAPP_TESTS
  if (argvHasFlag(argc, argv, "--selftest") || argvHasFlag(argc, argv, "--selftest-suite"))
    return true;
#endif

  return isBenchmarkRequested(argc, argv);
}

/**
 * @brief True if argv requests the hotpath benchmark via any of its flags.
 */
bool CLI::isBenchmarkRequested(int argc, char** argv)
{
  return argvHasFlag(argc, argv, "--benchmark-hotpath")
      || argvHasFlag(argc, argv, "--benchmark-frames")
      || argvHasFlag(argc, argv, "--benchmark-seconds")
      || argvHasFlag(argc, argv, "--benchmark-channels") || argvHasFlag(argc, argv, "--min-fps");
}

//---------------------------------------------------------------------------------------------------
// Launch defines
//---------------------------------------------------------------------------------------------------

/**
 * @brief Validates every --define (spec 0126) and records them for the scripts; the last value of
 *        a repeated key wins. A malformed one writes one line straight to stderr and returns
 *        false, so the process ends instead of starting with a value silently dropped; Qt's
 *        logging would send that line to the debugger on a Windows build without a console.
 */
bool CLI::applyDefines() const
{
  QMap<QString, QString> defines;
  const QStringList arguments = m_parser.values(m_opts.defineOpt);
  for (const QString& argument : arguments) {
    QString key;
    QString value;
    QString error;
    if (CliSpecParsers::parseDefine(argument, key, value, error)) {
      defines.insert(key, value);
      continue;
    }

    const QByteArray line =
      QStringLiteral("[CLI] --define \"%1\": %2\n").arg(argument.left(80), error).toLocal8Bit();
    std::fputs(line.constData(), stderr);
    std::fflush(stderr);
    return false;
  }

  Core::Runtime::setDefines(defines);
  return true;
}

//---------------------------------------------------------------------------------------------------
// Session database of this run
//---------------------------------------------------------------------------------------------------

#ifdef BUILD_COMMERCIAL
/**
 * @brief Checks the --session-db file. One that cannot hold the recording writes one line straight
 *        to stderr and returns false, so the process ends instead of starting a run that is not
 *        recorded. Only the path is kept here: the override itself asks the session exporter,
 *        which must not be built before its place in the pinned module order.
 */
bool CLI::prepareSessionDb()
{
  if (!m_parser.isSet(m_opts.sessionDbOpt))
    return true;

  QString error;
  const QString argument = m_parser.value(m_opts.sessionDbOpt);
  if (Sessions::prepareSessionDbFile(argument, m_sessionDbPath, error))
    return true;

  const QByteArray line =
    QStringLiteral("[CLI] --session-db \"%1\": %2\n").arg(argument, error).toLocal8Bit();
  std::fputs(line.constData(), stderr);
  std::fflush(stderr);
  return false;
}

/**
 * @brief Applies --session-storage for this run: the recorder then ignores the project's own
 *        storage options (spec 0138). A value it does not know writes one line to stderr and
 *        returns false, so the process ends instead of recording in a layout nobody asked for.
 */
bool CLI::prepareSessionStorage()
{
  if (!m_parser.isSet(m_opts.sessionStorageOpt))
    return true;

  const QString argument = m_parser.value(m_opts.sessionStorageOpt);
  const auto options     = Sessions::parseStorageOptions(argument);
  if (options) {
    Sessions::setStorageOverride(options);
    return true;
  }

  const QByteArray line =
    QStringLiteral("[CLI] --session-storage \"%1\": expected plain, or fold and float32 "
                   "separated by commas\n")
      .arg(argument)
      .toLocal8Bit();
  std::fputs(line.constData(), stderr);
  std::fflush(stderr);
  return false;
}
#endif

//---------------------------------------------------------------------------------------------------
// Top-level processing
//---------------------------------------------------------------------------------------------------

/**
 * @brief Parses the command line and runs early-exit flows (version/reset/license).
 */
CLI::ProcessResult CLI::process(QApplication& app)
{
  m_parser.process(app);
  if (!applyDefines())
    return ProcessResult::ExitFailure;

#ifdef BUILD_COMMERCIAL
  m_deploymentPath = resolveDeploymentPath();
#endif

  if (m_parser.isSet(m_opts.versionOpt)) {
    qDebug() << APP_NAME << "version" << APP_VERSION;
    qDebug() << "Written by Alex Spataru <https://github.com/alex-spataru>";
    return ProcessResult::ExitSuccess;
  }

  if (m_parser.isSet(m_opts.resetOpt)) {
    QSettings settings;
    Misc::CrashTracker::resetSettingsPreservingLicense(settings);
    qDebug() << APP_NAME << "settings cleared!";
    return ProcessResult::ExitSuccess;
  }

  if (m_parser.isSet(m_opts.benchmarkHotpathOpt) || m_parser.isSet(m_opts.benchmarkFramesOpt)
      || m_parser.isSet(m_opts.benchmarkSecondsOpt) || m_parser.isSet(m_opts.benchmarkChannelsOpt)
      || m_parser.isSet(m_opts.minFpsOpt))
    return runHotpathBenchmark();

  if (m_parser.isSet(m_opts.dumpApiSchemaOpt))
    return dumpApiSchema(m_parser.value(m_opts.dumpApiSchemaOpt));

#ifdef SS_INAPP_TESTS
  if ((m_parser.isSet(m_opts.selftestOpt) || m_parser.isSet(m_opts.selftestSuiteOpt))
      && !postRootSelfTestRequested())
    return runSelfTests();
#endif

#ifdef BUILD_COMMERCIAL
  if (m_parser.isSet(m_opts.verifySessionOpt))
    return runSessionVerification();

  if (m_parser.isSet(m_opts.regressSessionOpt))
    return runSessionRegression();
#endif

#ifdef BUILD_COMMERCIAL
  if (m_parser.isSet(m_opts.validateGuardsOpt)) {
    return Licensing::runGuardSelfTest() == 0 ? ProcessResult::ExitSuccess
                                              : ProcessResult::ExitFailure;
  }
#endif

#ifdef BUILD_COMMERCIAL
  if (m_parser.isSet(m_opts.selftestOfflineOpt)) {
    return Licensing::runOfflineSelfTest() == 0 ? ProcessResult::ExitSuccess
                                                : ProcessResult::ExitFailure;
  }

  if (m_parser.isSet(m_opts.activateOpt)) {
    return activateLicense(app, m_parser.value(m_opts.activateOpt)) == EXIT_SUCCESS
           ? ProcessResult::ExitSuccess
           : ProcessResult::ExitFailure;
  }

  if (m_parser.isSet(m_opts.deactivateOpt)) {
    return deactivateLicense(app) == EXIT_SUCCESS ? ProcessResult::ExitSuccess
                                                  : ProcessResult::ExitFailure;
  }

  if (!deploymentPath().isEmpty()) {
    if (m_parser.isSet(m_opts.headlessOpt)) {
      qCritical() << "[CLI] --headless cannot open a deployment package";
      return ProcessResult::ExitFailure;
    }

    warnIgnoredDeploymentFlags();
  }

  else if (!prepareSessionDb() || !prepareSessionStorage())
    return ProcessResult::ExitFailure;
#endif

  scheduleExitAfter(app);

  return ProcessResult::Continue;
}

/**
 * @brief Schedules a graceful quit N seconds after startup when --exit-after is set. Exiting
 *        through the event loop (not a kill) is what lets PGO training runs flush their profile.
 */
void CLI::scheduleExitAfter(QApplication& app)
{
  if (!m_parser.isSet(m_opts.exitAfterOpt))
    return;

  bool ok          = false;
  const double val = SerialStudio::toDouble(m_parser.value(m_opts.exitAfterOpt), &ok);
  if (!ok || val <= 0.0)
    return;

  const int msec = static_cast<int>(qMin(val, 86400.0) * 1000.0);
  QTimer::singleShot(msec, &app, &QCoreApplication::quit);
}

/**
 * @brief Runs the frame-extraction throughput benchmark and maps the result to an exit code.
 *        The benchmark exits before any ModuleManager is built, so it composes the session itself
 *        through composeSession(), interface bind included: the publish path holds its pipeline as
 *        a pointer (spec 0039 M2), and an unbound root would publish through a null host.
 */
CLI::ProcessResult CLI::runHotpathBenchmark()
{
  quint64 frames = 1'000'000;
  double minFps  = 256'000.0;
  double seconds = 10.0;

  if (m_parser.isSet(m_opts.benchmarkFramesOpt)) {
    bool ok           = false;
    const quint64 val = m_parser.value(m_opts.benchmarkFramesOpt).toULongLong(&ok);
    if (ok && val > 0)
      frames = val;
  }

  if (m_parser.isSet(m_opts.minFpsOpt)) {
    bool ok          = false;
    const double val = SerialStudio::toDouble(m_parser.value(m_opts.minFpsOpt), &ok);
    if (ok && val > 0.0)
      minFps = val;
  }

  if (m_parser.isSet(m_opts.benchmarkSecondsOpt)) {
    bool ok          = false;
    const double val = SerialStudio::toDouble(m_parser.value(m_opts.benchmarkSecondsOpt), &ok);
    if (ok && val >= 0.0)
      seconds = val;
  }

  QString output;
  if (m_parser.isSet(m_opts.benchmarkOutputOpt))
    output = m_parser.value(m_opts.benchmarkOutputOpt).trimmed();

  int channels = Benchmark::HotpathBenchmark::kDefaultChannels;
  if (m_parser.isSet(m_opts.benchmarkChannelsOpt)) {
    constexpr int kMaxChannels = 4096;
    bool ok                    = false;
    const int val              = m_parser.value(m_opts.benchmarkChannelsOpt).toInt(&ok);
    if (ok && val >= 1)
      channels = qMin(val, kMaxChannels);
  }

  Misc::ModuleManager::composeSession(Misc::ModuleManager::BindMode::Full);
  Misc::ModuleManager::registerApiHandlers();

  const int rc =
    Benchmark::HotpathBenchmark::runAndReport(frames, minFps, seconds, output, channels);
  return rc == EXIT_SUCCESS ? ProcessResult::ExitSuccess : ProcessResult::ExitFailure;
}

/**
 * @brief Tears a headless CLI session down in the pinned order main() uses for the GUI run: the
 *        Sessions wiring, then every frame-consumer worker, then the adopted core modules. These
 *        paths return from CLI::process() before main() reaches its own teardown, so skipping any
 *        step leaves a worker ticking into modules freed at static destruction.
 */
static void teardownHeadlessSession()
{
  Misc::ModuleManager::teardownHeadlessSessionModules();
  Misc::ModuleManager::stopFrameConsumerWorkers();
  Misc::ModuleManager::releaseAnnunciator();
  SessionContext::current().shutdown();
}

#ifdef BUILD_COMMERCIAL
/**
 * @brief Runs the spec-0044 verifier and exits: builds the pinned module order plus the
 *        headless session wiring, since the GUI wiring phase never runs here. Exit code is
 *        binary (0 = reproduced); the verdict lives in the JSON. Sessions modules tear down
 *        before returning, while qApp is still alive.
 */
CLI::ProcessResult CLI::runSessionVerification()
{
  Sessions::Verifier::Options options;
  options.dbPath          = m_parser.value(m_opts.verifySessionOpt).trimmed();
  options.keepRegenerated = m_parser.isSet(m_opts.verifyKeepRegenOpt);

  if (m_parser.isSet(m_opts.verifySessionIdOpt)) {
    bool ok       = false;
    const int val = m_parser.value(m_opts.verifySessionIdOpt).toInt(&ok);
    if (!ok || val < 0) {
      std::fputs("{\"verdict\":\"error\",\"error\":\"invalid --verify-session-id\"}\n", stdout);
      std::fflush(stdout);
      return ProcessResult::ExitFailure;
    }

    options.sessionId = val;
  }

  Misc::ModuleManager::composeSession(Misc::ModuleManager::BindMode::Full);
  Misc::ModuleManager::setupHeadlessSessionConnections();

  Sessions::Verifier verifier(options, SessionContext::current().bus());
  const int code = verifier.run();

  std::fputs(QJsonDocument(verifier.report()).toJson(QJsonDocument::Indented).constData(), stdout);
  std::fflush(stdout);

  teardownHeadlessSession();

  return code == Sessions::Verifier::kExitReproduced ? ProcessResult::ExitSuccess
                                                     : ProcessResult::ExitFailure;
}

/**
 * @brief Runs the spec-0047 regression pass and exits: same headless bootstrap and Sessions
 *        teardown discipline as runSessionVerification(). Exit code is binary (0 = identical);
 *        the drift verdict and report live in the JSON on stdout.
 */
CLI::ProcessResult CLI::runSessionRegression()
{
  Sessions::Verifier::Options options;
  options.mode                 = Sessions::Verifier::Mode::Regress;
  options.dbPath               = m_parser.value(m_opts.regressSessionOpt).trimmed();
  options.candidateProjectPath = m_parser.value(m_opts.regressProjectOpt).trimmed();
  options.keepRegenerated      = m_parser.isSet(m_opts.regressKeepRegenOpt);

  if (options.candidateProjectPath.isEmpty()) {
    std::fputs("{\"verdict\":\"error\",\"errorCode\":\"regress-candidate-unreadable\","
               "\"error\":\"missing --regress-project\",\"hint\":\"Pass the candidate project "
               "file to compare the archived session against.\"}\n",
               stdout);
    std::fflush(stdout);
    return ProcessResult::ExitFailure;
  }

  if (m_parser.isSet(m_opts.regressSessionIdOpt)) {
    bool ok       = false;
    const int val = m_parser.value(m_opts.regressSessionIdOpt).toInt(&ok);
    if (!ok || val < 0) {
      std::fputs("{\"verdict\":\"error\",\"error\":\"invalid --regress-session-id\"}\n", stdout);
      std::fflush(stdout);
      return ProcessResult::ExitFailure;
    }

    options.sessionId = val;
  }

  Misc::ModuleManager::composeSession(Misc::ModuleManager::BindMode::Full);
  Misc::ModuleManager::setupHeadlessSessionConnections();

  Sessions::Verifier verifier(options, SessionContext::current().bus());
  const int code = verifier.run();

  std::fputs(QJsonDocument(verifier.report()).toJson(QJsonDocument::Indented).constData(), stdout);
  std::fflush(stdout);

  teardownHeadlessSession();

  return code == Sessions::Verifier::kExitReproduced ? ProcessResult::ExitSuccess
                                                     : ProcessResult::ExitFailure;
}
#endif

/**
 * @brief Dumps the API command registry to a JSON file for the SDK generator.
 */
CLI::ProcessResult CLI::dumpApiSchema(const QString& path)
{
  Misc::ModuleManager::composeSession(Misc::ModuleManager::BindMode::SchemaOnly);
  Misc::ModuleManager::registerApiHandlers();
  static auto& commandRegistry = API::CommandRegistry::instance();
  const auto& commands         = commandRegistry.commands();

  QJsonArray array;
  for (auto it = commands.constBegin(); it != commands.constEnd(); ++it) {
    const auto& def = it.value();

    QJsonObject entry;
    entry.insert(QStringLiteral("name"), def.name);
    entry.insert(QStringLiteral("description"), def.description);
    entry.insert(QStringLiteral("properties"),
                 def.inputSchema.value(QStringLiteral("properties")).toObject());
    entry.insert(QStringLiteral("required"),
                 def.inputSchema.value(QStringLiteral("required")).toArray());
    if (!def.pathParams.isEmpty()) {
      QJsonArray pathParams;
      for (const auto& policy : def.pathParams) {
        QJsonObject item;
        item.insert(QStringLiteral("name"), policy.name);
        item.insert(QStringLiteral("allowMissing"), policy.allowMissing);
        pathParams.append(item);
      }

      entry.insert(QStringLiteral("x-pathParams"), pathParams);
    }

    array.append(entry);
  }

  QFile file(path);
  const bool opened = file.open(QFile::WriteOnly | QFile::Truncate);
  if (opened) {
    file.write(QJsonDocument(array).toJson(QJsonDocument::Indented));
    file.close();
    qDebug() << "Wrote" << array.size() << "commands to" << path;
  } else
    qWarning() << "Failed to open" << path << "for writing";

  teardownHeadlessSession();
  return opened ? ProcessResult::ExitSuccess : ProcessResult::ExitFailure;
}

#ifdef SS_INAPP_TESTS

/**
 * @brief Runs the in-app self-test suites and maps the aggregate result to an exit code. This runs
 *        before the composition root is built, so the suites see no application singleton.
 */
CLI::ProcessResult CLI::runSelfTests()
{
  const QString suite = m_parser.value(m_opts.selftestSuiteOpt).trimmed();
  const int rc        = SelfTest::Runner::runAndReport(suite);
  return rc == EXIT_SUCCESS ? ProcessResult::ExitSuccess : ProcessResult::ExitFailure;
}

#endif

//---------------------------------------------------------------------------------------------------
// Accessors
//---------------------------------------------------------------------------------------------------

/**
 * @brief Returns true if --fullscreen was passed, or the adopted deployment package asks for it.
 */
bool CLI::fullscreen() const noexcept
{
#ifdef BUILD_COMMERCIAL
  if (m_packageOptionsAdopted)
    return m_packageOptions.fullscreen;
#endif

  return m_parser.isSet(m_opts.fullscreenOpt);
}

/**
 * @brief Returns true if --kiosk was passed in operator runtime mode; outside it the flag is
 *        ignored, since a kiosk around the editing interface would lock the user in with no
 *        disconnect-to-quit way out. A deployment package does not carry it: the launcher decides.
 */
bool CLI::kiosk() const noexcept
{
#ifdef BUILD_COMMERCIAL
  return runtimeMode() && m_parser.isSet(m_opts.kioskOpt);
#else
  return false;
#endif
}

/**
 * @brief Screen name given with --kiosk-screen, or empty; meaningful only in a kiosk, so the
 *        value is dropped outside one.
 */
QString CLI::kioskScreen() const
{
#ifdef BUILD_COMMERCIAL
  return kiosk() ? m_parser.value(m_opts.kioskScreenOpt) : QString();
#else
  return {};
#endif
}

/**
 * @brief Width given with --kiosk-reserve-left; 0 outside a kiosk and for a value that is not a
 *        non-negative whole number, which the shared parser reports on stderr. The placement
 *        rule caps the strip at half the screen, so no upper bound is applied here.
 */
int CLI::kioskReserveLeft() const
{
#ifdef BUILD_COMMERCIAL
  constexpr int kMaxReserve = std::numeric_limits<int>::max();

  int pixels = 0;
  if (!kiosk()
      || !CliSpecParsers::parseIntOption(m_parser,
                                         m_opts.kioskReserveLeftOpt,
                                         0,
                                         kMaxReserve,
                                         QStringLiteral("--kiosk-reserve-left"),
                                         pixels))
    return 0;

  return pixels;
#else
  return 0;
#endif
}

/**
 * @brief Local server name given with --kiosk-control, or empty; no socket opens outside a kiosk.
 */
QString CLI::kioskControl() const
{
#ifdef BUILD_COMMERCIAL
  return kiosk() ? m_parser.value(m_opts.kioskControlOpt) : QString();
#else
  return {};
#endif
}

/**
 * @brief Returns true if --runtime (Pro operator mode) was passed or a deployment package opens.
 */
bool CLI::runtimeMode() const noexcept
{
#ifdef BUILD_COMMERCIAL
  return m_parser.isSet(m_opts.runtimeOpt) || !m_deploymentPath.isEmpty();
#else
  return false;
#endif
}

/**
 * @brief Returns true if the toolbar should be hidden at startup.
 */
bool CLI::hideToolbar() const noexcept
{
#ifdef BUILD_COMMERCIAL
  return runtimeMode() || m_parser.isSet(m_opts.noToolbarOpt) || fullscreen();
#else
  return fullscreen();
#endif
}

/**
 * @brief Returns true if --api-server was passed.
 */
bool CLI::apiServerEnabled() const
{
  return m_parser.isSet(m_opts.apiServerOpt);
}

/**
 * @brief Returns true if --api-external was passed.
 */
bool CLI::apiExternalEnabled() const
{
  return m_parser.isSet(m_opts.apiExternalOpt);
}

/**
 * @brief Returns true if --quick-plot was passed.
 */
bool CLI::quickPlot() const
{
#ifdef BUILD_COMMERCIAL
  if (!deploymentPath().isEmpty())
    return false;
#endif

  return m_parser.isSet(m_opts.quickPlotOpt);
}

/**
 * @brief Returns the --project value, or an empty string when unset.
 */
QString CLI::projectPath() const
{
#ifdef BUILD_COMMERCIAL
  if (!deploymentPath().isEmpty())
    return {};
#endif

  if (m_parser.isSet(m_opts.projectOpt))
    return m_parser.value(m_opts.projectOpt);

  const auto positional = m_parser.positionalArguments();
  return positional.isEmpty() ? QString() : positional.first();
}

//---------------------------------------------------------------------------------------------------
// Project/auto-connect/visualization apply
//---------------------------------------------------------------------------------------------------

/**
 * @brief The adopted deployment package's title, or empty when none was opened.
 */
QString CLI::deploymentTitle() const
{
#ifdef BUILD_COMMERCIAL
  if (m_deployment)
    return m_deployment->title();
#endif

  return {};
}

/**
 * @brief Applies CLI project/quick-plot mode and schedules runtime auto-connect; false when an
 *        adopted deployment package's project could not be loaded.
 */
bool CLI::applyProjectAndAutoConnect(QApplication& app)
{
  forThisRun([this] { applyApiServerOptions(); });

#ifdef BUILD_COMMERCIAL
  if (m_deployment && !m_deployment->loadProject())
    return false;

  if (!m_deployment && !m_sessionDbPath.isEmpty())
    Sessions::DatabaseManager::setDbPathOverride(m_sessionDbPath);
#endif

  const QString project = projectPath();
  if (!project.isEmpty()) {
    static auto& appState = AppState::instance();
    appState.setOperationMode(SerialStudio::ProjectFile);
    static auto& projectModel = DataModel::ProjectModel::instance();
    if (m_parser.isSet(m_opts.profileOpt))
      projectModel.setRequestedWorkspaceProfile(m_parser.value(m_opts.profileOpt));

    if (m_parser.isSet(m_opts.headlessOpt))
      Core::Runtime::setOperatorProject(project);

    projectModel.openJsonFile(project);
  }

  else if (quickPlot()) {
    static auto& appState = AppState::instance();
    appState.setOperationMode(SerialStudio::QuickPlot);
  }

  if (!runtimeMode())
    return true;

  QTimer::singleShot(0, &app, []() {
#ifdef BUILD_COMMERCIAL
    static auto& polar = Licensing::Polar::instance();
    if (!polar.isActivated()) {
      static auto& trial = Licensing::Trial::instance();
      if (!trial.trialEnabled())
        return;
    }
#endif
    static auto& cm = IO::ConnectionManager::instance();
    if (cm.configurationOk() && !cm.isConnected())
      cm.connectDevice();
  });

  return true;
}

/**
 * @brief Returns the API token the operator supplied, from the least exposed source available:
 *        a file, then the environment, then argv. A token on the command line is readable by
 *        every process on the machine for the lifetime of the run (K14).
 */
QString CLI::resolveApiToken() const
{
  if (m_parser.isSet(m_opts.apiTokenFileOpt)) {
    const auto path = m_parser.value(m_opts.apiTokenFileOpt);
    QFile file(path);
    if (!file.open(QFile::ReadOnly | QFile::Text)) {
      qWarning() << "[CLI] --api-token-file could not be read:" << path;
      return {};
    }

    return QString::fromUtf8(file.readAll()).trimmed();
  }

  if (qEnvironmentVariableIsSet("SS_API_TOKEN"))
    return qEnvironmentVariable("SS_API_TOKEN").trimmed();

  if (m_parser.isSet(m_opts.apiTokenOpt))
    return m_parser.value(m_opts.apiTokenOpt);

  return {};
}

/**
 * @brief Applies the API-server flags for this run. The token is pinned before external
 *        connections are opened so a headless machine is provisioned with the operator's
 *        credential rather than a freshly generated one; each flag acts only when it was passed.
 *        The port moves before the server is enabled, so a run beside another instance never
 *        tries the busy default first.
 */
void CLI::applyApiServerOptions()
{
  const auto token   = resolveApiToken();
  const bool hasPort = m_parser.isSet(m_opts.apiPortOpt);
  if (!apiServerEnabled() && !apiExternalEnabled() && token.isEmpty() && !hasPort)
    return;

  static auto& apiServer = API::Server::instance();

  if (!token.isEmpty() && !apiServer.setAuthToken(token))
    qWarning() << "[CLI] API token ignored: expected at least 32 hexadecimal characters";

  if (apiExternalEnabled())
    apiServer.allowExternalConnections();

  if (hasPort) {
    bool ok        = false;
    const int port = m_parser.value(m_opts.apiPortOpt).toInt(&ok);
    if (!ok || port < 1 || port > 65535)
      qWarning() << "[CLI] --api-port needs a port between 1 and 65535; ignoring"
                 << m_parser.value(m_opts.apiPortOpt);
    else
      apiServer.setPort(port);
  }

  if (apiServerEnabled())
    apiServer.setEnabled(true);
}

/**
 * @brief True when --selftest-suite names a suite that needs the composition root; main() runs
 *        those after ModuleManager has built the modules, because CLI::process() is too early.
 */
bool CLI::postRootSelfTestRequested() const
{
#ifdef SS_INAPP_TESTS
  const QString suite = m_parser.value(m_opts.selftestSuiteOpt).trimmed();
  return !suite.isEmpty() && SelfTest::Runner::postRootSuiteNames().contains(suite);
#else
  return false;
#endif
}

/**
 * @brief Runs the post-root suite named by --selftest-suite on the application's @p engine.
 */
CLI::ProcessResult CLI::runPostRootSelfTests(QQmlEngine& engine)
{
#ifdef SS_INAPP_TESTS
  const QString suite = m_parser.value(m_opts.selftestSuiteOpt).trimmed();
  const int rc        = SelfTest::Runner::runPostRootAndReport(suite, engine);
  return rc == EXIT_SUCCESS ? ProcessResult::ExitSuccess : ProcessResult::ExitFailure;
#else
  (void)engine;
  return ProcessResult::ExitFailure;
#endif
}

/**
 * @brief Applies CLI dashboard FPS and point-count options, if set, for this run.
 */
void CLI::applyVisualizationOptions()
{
  forThisRun([this] {
    bool ok = false;
    if (m_parser.isSet(m_opts.fpsOpt)) {
      const auto fps           = m_parser.value(m_opts.fpsOpt).toUInt(&ok);
      static auto& timerEvents = Misc::TimerEvents::instance();
      if (ok)
        timerEvents.setFPS(fps);
    }

    if (m_parser.isSet(m_opts.pointsOpt)) {
      const auto points      = m_parser.value(m_opts.pointsOpt).toUInt(&ok);
      static auto& dashboard = UI::Dashboard::instance();
      if (ok)
        dashboard.setPoints(points);
    }
  });
}

/**
 * @brief Dispatches CLI bus configuration, for this run, to the stateless bus-configuration unit.
 *        The connection manager is resolved here rather than inside that unit: main() calls this
 *        only after the composition root is built, which makes a plain reference safe to hand down.
 */
void CLI::applyBusConfiguration()
{
  static auto& connectionManager = IO::ConnectionManager::instance();
  forThisRun([this] { CliBusConfig::apply(connectionManager, m_parser, m_opts); });
}

//---------------------------------------------------------------------------------------------------
// Commercial: shortcut/runtime/exports
//---------------------------------------------------------------------------------------------------

#ifdef BUILD_COMMERCIAL

/**
 * @brief Confirms the runtime-mode shortcut's project file exists; prompts cleanup if missing.
 */
bool CLI::verifyShortcutProject() const
{
  if (!runtimeMode() || !m_parser.isSet(m_opts.projectOpt))
    return true;

  const QString projectPath = m_parser.value(m_opts.projectOpt);
  if (QFileInfo::exists(projectPath))
    return true;

  const QString shortcutPath =
    m_parser.isSet(m_opts.shortcutPathOpt) ? m_parser.value(m_opts.shortcutPathOpt) : QString();

  QMessageBox box;
  box.setWindowFlag(Qt::WindowStaysOnTopHint, true);
  box.setIcon(QMessageBox::Warning);
  box.setWindowTitle(QObject::tr("Project file not found"));
  box.setText(QObject::tr("The project file referenced by this shortcut "
                          "could not be found:\n\n%1")
                .arg(projectPath));
  box.setInformativeText(QObject::tr("Would you like to delete this shortcut?"));

  QAbstractButton* deleteBtn = nullptr;
  if (!shortcutPath.isEmpty())
    deleteBtn = box.addButton(QObject::tr("Delete Shortcut"), QMessageBox::DestructiveRole);

  box.addButton(QObject::tr("Quit"), QMessageBox::RejectRole);
  box.exec();

  if (deleteBtn != nullptr && box.clickedButton() == deleteBtn) {
    static auto& shortcutGenerator = Misc::ShortcutGenerator::instance();
    shortcutGenerator.deleteShortcut(shortcutPath);
  }

  return false;
}

/**
 * @brief Splits a comma-separated taskbar pin list into a trimmed QStringList.
 */
static QStringList splitTaskbarButtonIds(const QString& raw)
{
  QStringList ids;
  const auto parts = raw.split(QLatin1Char(','), Qt::SkipEmptyParts);
  ids.reserve(parts.size());
  for (const auto& p : parts)
    ids.append(p.trimmed());

  return ids;
}

/**
 * @brief The deployment package to open, resolved once by process().
 */
QString CLI::deploymentPath() const
{
  return m_deploymentPath;
}

/**
 * @brief Names the package the operating system launched the app to open (a double-click on
 *        macOS arrives as a file-open event, not an argument). Set before process().
 */
void CLI::setLaunchedDeployment(const QString& path)
{
  m_launchedDeployment = path;
}

/**
 * @brief Resolves the package to open: --deployment, a positional *.ssdeploy, or the package
 *        the app was launched to open.
 */
QString CLI::resolveDeploymentPath() const
{
  if (m_parser.isSet(m_opts.deploymentOpt))
    return m_parser.value(m_opts.deploymentOpt);

  const auto positional = m_parser.positionalArguments();
  if (!positional.isEmpty()
      && positional.first().endsWith(QStringLiteral(".ssdeploy"), Qt::CaseInsensitive))
    return positional.first();

  return m_launchedDeployment;
}

/**
 * @brief Adopts an opened deployment package: its runtime options replace the command-line ones,
 *        and the project step loads its project instead of a file.
 */
void CLI::attachDeployment(DeploymentSession* session)
{
  SS_ASSERT(session != nullptr && session->isOpen(), return);

  m_deployment            = session;
  m_packageOptions        = session->runtimeOptions();
  m_packageOptionsAdopted = true;
}

/**
 * @brief The operator runtime options in force: the adopted package's, else the command line's.
 */
RuntimeOptions CLI::runtimeOptions() const
{
  if (m_packageOptionsAdopted)
    return m_packageOptions;

  RuntimeOptions options;
  options.fullscreen       = m_parser.isSet(m_opts.fullscreenOpt);
  options.actionsPanel     = m_parser.isSet(m_opts.actionsPanelOpt);
  options.fileTransmission = m_parser.isSet(m_opts.fileTransmissionOpt);
  options.csvExport        = m_parser.isSet(m_opts.csvExportOpt);
  options.mdfExport        = m_parser.isSet(m_opts.mdfExportOpt);
  options.sessionExport    = m_parser.isSet(m_opts.sessionExportOpt) || !m_sessionDbPath.isEmpty();
  options.consoleExport    = m_parser.isSet(m_opts.consoleExportOpt);
  options.taskbarSearch    = !m_parser.isSet(m_opts.noTaskbarSearchOpt);
  options.theme            = m_parser.value(m_opts.themeOpt).trimmed();
  options.taskbarMode      = m_parser.value(m_opts.taskbarModeOpt).toLower();
  options.taskbarButtons   = splitTaskbarButtonIds(m_parser.value(m_opts.taskbarButtonsOpt));
  return options;
}

/**
 * @brief Logs every display or export flag a deployment package overrides; bus and API flags
 *        still apply, so they are not listed.
 */
void CLI::warnIgnoredDeploymentFlags() const
{
  const QList<const QCommandLineOption*> ignored = {&m_opts.projectOpt,
                                                    &m_opts.quickPlotOpt,
                                                    &m_opts.profileOpt,
                                                    &m_opts.fullscreenOpt,
                                                    &m_opts.noToolbarOpt,
                                                    &m_opts.csvExportOpt,
                                                    &m_opts.mdfExportOpt,
                                                    &m_opts.sessionExportOpt,
                                                    &m_opts.sessionDbOpt,
                                                    &m_opts.sessionStorageOpt,
                                                    &m_opts.consoleExportOpt,
                                                    &m_opts.actionsPanelOpt,
                                                    &m_opts.fileTransmissionOpt,
                                                    &m_opts.taskbarModeOpt,
                                                    &m_opts.taskbarButtonsOpt,
                                                    &m_opts.noTaskbarSearchOpt,
                                                    &m_opts.themeOpt};
  for (const auto* option : ignored)
    if (m_parser.isSet(*option))
      qWarning().noquote() << "[CLI] --" + option->names().constLast()
                           << "is ignored: the deployment package decides it";
}

/**
 * @brief Applies taskbar visibility/pinning settings for operator runtime mode.
 */
void CLI::applyOperatorTaskbarSettings(const RuntimeOptions& options)
{
  static auto& tbs = UI::TaskbarSettings::instance();
  tbs.setTaskbarHidden(options.taskbarMode == QStringLiteral("hidden"));
  tbs.setAutohide(options.taskbarMode == QStringLiteral("autohide"));
  tbs.setPinnedButtons(options.taskbarButtons);
  tbs.setSearchEnabled(options.taskbarSearch);
}

/**
 * @brief Activates the theme named by --theme, if any, for this run.
 */
void CLI::applyThemeOverride()
{
  const QString name = runtimeOptions().theme;
  if (name.isEmpty())
    return;

  static auto& tm           = Misc::ThemeManager::instance();
  const QStringList& themes = tm.availableThemes();
  const int byTitle         = tm.themeIndex(name);
  const int idx             = byTitle >= 0 ? byTitle : static_cast<int>(themes.indexOf(name));
  if (idx < 0) {
    qWarning().noquote() << "[CLI] Unknown --theme value:" << name
                         << "-- available themes:" << themes;
    return;
  }

  if (runtimeMode())
    tm.setSettingsPersistent(false);

  if (tm.theme() != idx)
    forThisRun([idx] { tm.setTheme(idx); });
}

/**
 * @brief Configures runtime/operator-mode export, dashboard, and taskbar overrides.
 */
void CLI::applyOperatorRuntimeSettings()
{
  static auto& csvExport        = CSV::Export::instance();
  static auto& mdf4Export       = MDF4::Export::instance();
  static auto& sessionsExport   = Sessions::Export::instance();
  static auto& consoleExport    = Console::Export::instance();
  static auto& dashboard        = UI::Dashboard::instance();
  static auto& taskbarSettings  = UI::TaskbarSettings::instance();
  static auto& themeManager     = Misc::ThemeManager::instance();
  static auto& fileTransmission = IO::FileTransmission::instance();

  csvExport.setSettingsPersistent(false);
  mdf4Export.setSettingsPersistent(false);
  sessionsExport.setSettingsPersistent(false);
  consoleExport.setSettingsPersistent(false);
  dashboard.setSettingsPersistent(false);
  taskbarSettings.setSettingsPersistent(false);
  themeManager.setSettingsPersistent(false);

  const auto options = runtimeOptions();
  csvExport.setExportEnabled(options.csvExport);
  mdf4Export.setExportEnabled(options.mdfExport);
  sessionsExport.setExportEnabled(options.sessionExport);
  consoleExport.setExportEnabled(options.consoleExport);

  dashboard.setTerminalEnabled(false);
  dashboard.setNotificationLogEnabled(false);
  dashboard.setShowActionPanel(options.actionsPanel);
  fileTransmission.setRuntimeAccessAllowed(options.fileTransmission);

  applyOperatorTaskbarSettings(options);
}

/**
 * @brief Enables CSV/MDF4/session/console exporters, for this run, when their CLI flags are set.
 */
void CLI::applyExportToggles()
{
  forThisRun([this] {
    if (m_parser.isSet(m_opts.csvExportOpt)) {
      static auto& csvExport = CSV::Export::instance();
      csvExport.setExportEnabled(true);
    }

    if (m_parser.isSet(m_opts.mdfExportOpt)) {
      static auto& mdf4Export = MDF4::Export::instance();
      mdf4Export.setExportEnabled(true);
    }

    if (m_parser.isSet(m_opts.sessionExportOpt) || !m_sessionDbPath.isEmpty()) {
      static auto& sessionsExport = Sessions::Export::instance();
      sessionsExport.setExportEnabled(true);
    }

    if (m_parser.isSet(m_opts.consoleExportOpt)) {
      static auto& consoleExport = Console::Export::instance();
      consoleExport.setExportEnabled(true);
    }
  });
}

//---------------------------------------------------------------------------------------------------
// Commercial: license activate / deactivate
//---------------------------------------------------------------------------------------------------

/**
 * @brief Activates a license key against the licensing service and exits. The wait is on
 *        requestFinished, not activatedChanged: that signal fires only on a real entitlement
 *        flip, so a rejected key left the command hanging until its own timeout (K1). Quit is
 *        deferred a loop pass because the verdict arrives inside the reply's handler.
 */
int CLI::activateLicense(QApplication& app, const QString& licenseKey)
{
  static auto& ls = Licensing::Polar::instance();

  ls.setLicense(licenseKey);
  if (!ls.canActivate()) {
    qCritical() << "Invalid license key format:" << licenseKey;
    return EXIT_FAILURE;
  }

  int result = EXIT_FAILURE;

  QTimer timeout;
  timeout.setSingleShot(true);
  timeout.setInterval(30'000);

  QObject::connect(
    &ls, &Licensing::Polar::requestFinished, &app, [&](bool ok, const QString& reason) {
      result = (ok && ls.isActivated()) ? EXIT_SUCCESS : EXIT_FAILURE;
      if (result == EXIT_SUCCESS)
        qInfo() << "License activated successfully.";
      else
        qCritical().noquote() << "License activation failed:"
                              << (reason.isEmpty() ? QStringLiteral("unknown error") : reason);

      QTimer::singleShot(0, &app, &QCoreApplication::quit);
    });

  QObject::connect(&timeout, &QTimer::timeout, &app, [&] {
    qCritical() << "License activation timed out.";
    app.quit();
  });

  QTimer::singleShot(0, &ls, &Licensing::Polar::activate);
  timeout.start();

  app.exec();
  return result;
}

/**
 * @brief Deactivates the stored license instance on this machine and exits. Success is the
 *        server's word: the seat is only free when the deactivation was confirmed, so the exit
 *        code follows requestFinished rather than the local activation flag (K1).
 */
int CLI::deactivateLicense(QApplication& app)
{
  static auto& ls = Licensing::Polar::instance();

  if (!ls.isActivated()) {
    qInfo() << "License is not active on this machine; nothing to deactivate.";
    return EXIT_SUCCESS;
  }

  int result = EXIT_FAILURE;

  QTimer timeout;
  timeout.setSingleShot(true);
  timeout.setInterval(30'000);

  QObject::connect(
    &ls, &Licensing::Polar::requestFinished, &app, [&](bool ok, const QString& reason) {
      result = (ok && !ls.isActivated()) ? EXIT_SUCCESS : EXIT_FAILURE;
      if (result == EXIT_SUCCESS)
        qInfo() << "License deactivated successfully.";
      else
        qCritical().noquote() << "License deactivation failed:"
                              << (reason.isEmpty() ? QStringLiteral("unknown error") : reason);

      QTimer::singleShot(0, &app, &QCoreApplication::quit);
    });

  QObject::connect(&timeout, &QTimer::timeout, &app, [&] {
    qCritical() << "License deactivation timed out.";
    app.quit();
  });

  QTimer::singleShot(0, &ls, &Licensing::Polar::deactivate);
  timeout.start();

  app.exec();
  return result;
}

#else

/**
 * @brief GPL build stub: shortcut verification always succeeds.
 */
bool CLI::verifyShortcutProject() const
{
  return true;
}

#endif

}  // namespace Misc

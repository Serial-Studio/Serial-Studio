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

#include <cstdio>
#include <QApplication>
#include <QIcon>
#include <QLoggingCategory>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QStyleFactory>
#include <QTimer>

#if defined(SS_MIMALLOC_ACTIVE)
#  include <mimalloc.h>
#endif

#include "API/HandlerContext.h"
#include "ApiHandlers/DashboardHandler.h"
#include "Core/AppInfo.h"
#include "Core/Services.h"
#include "Core/StartupTrace.h"
#include "IO/ConnectionManager.h"
#include "Misc/CLI.h"
#include "Misc/CrashTracker.h"
#include "Misc/DeploymentSession.h"
#include "Misc/FramePacing.h"
#include "Misc/GraphicsBackend.h"
#include "Misc/HighDpiScaling.h"
#include "Misc/ModuleManager.h"
#include "Misc/Problems/StartupCheckers.h"
#include "Misc/SimdSettings.h"
#include "Platform/AppPlatform.h"
#include "Platform/KioskSession.h"
#include "SessionContext.h"
#include "UI/Widgets/SessionExplorer.h"

/**
 * @brief Configures QApplication name/org/version metadata and global Qt attributes.
 */
static void setupQtApplicationMetadata()
{
  QLoggingCategory::setFilterRules("*font*=false");

  QApplication::setApplicationName(APP_EXECUTABLE);
  QApplication::setOrganizationName(APP_DEVELOPER);
  QApplication::setApplicationVersion(APP_VERSION);
  QApplication::setApplicationDisplayName(APP_NAME);
  QApplication::setOrganizationDomain(APP_SUPPORT_URL);

  QApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
#if !defined(Q_OS_MACOS)
  QApplication::setAttribute(Qt::AA_DontUseNativeMenuBar);
#endif
  QApplication::setAttribute(Qt::AA_DontUseNativeMenuWindows);
}

/**
 * @brief Applies the window icon (non-macOS), the Fusion widget style and the app's own Qt Quick
 *        Controls style; controls that style does not draw fall back to Fusion.
 */
static void configureApplicationStyle(QApplication& app)
{
#if !defined(Q_OS_MAC)
  QIcon appIcon(QStringLiteral(":/logo/icon.svg"));
  if (!appIcon.isNull())
    app.setWindowIcon(appIcon);
#endif

  app.setStyle(QStyleFactory::create("Fusion"));
  QQuickStyle::setStyle(QStringLiteral("SerialStudioStyle"));
  QQuickStyle::setFallbackStyle(QStringLiteral("Fusion"));
}

/**
 * @brief Constructs and initializes the ModuleManager, exposing CLI flags to QML. The kiosk
 *        session (spec 0125) is configured before the QML load, so the first placement already
 *        sees the screen and the reserved strip.
 */
static bool bootstrapModuleManager(Misc::ModuleManager& moduleManager,
                                   const Misc::CLI& cli,
                                   Platform::KioskSession& kioskSession,
                                   bool headless,
                                   const QString& shortcutPath)
{
  moduleManager.setHeadless(headless);
  moduleManager.setEphemeralSession(cli.runtimeMode());
  moduleManager.configureUpdater();
  moduleManager.registerQmlTypes();
#ifdef BUILD_COMMERCIAL
  Widgets::SessionExplorer::registerQmlType();
#endif
  kioskSession.configure(cli.kioskScreen(), cli.kioskReserveLeft(), cli.kioskControl());

  const QString settingsSuffix =
    shortcutPath.isEmpty()
      ? QString()
      : QStringLiteral("_") + Platform::AppPlatform::shortcutIdentityHash(shortcutPath);

  const auto ctx = moduleManager.engine().rootContext();
  ctx->setContextProperty("CLI_START_FULLSCREEN", cli.fullscreen());
  ctx->setContextProperty("CLI_KIOSK", cli.kiosk());
  ctx->setContextProperty("CLI_KIOSK_SESSION", &kioskSession);
  ctx->setContextProperty("CLI_HIDE_TOOLBAR", cli.hideToolbar());
  ctx->setContextProperty("CLI_RUNTIME_MODE", cli.runtimeMode());
  ctx->setContextProperty("CLI_DEPLOYMENT_TITLE", cli.deploymentTitle());
  ctx->setContextProperty("CLI_SETTINGS_SUFFIX", settingsSuffix);

  moduleManager.initializeQmlInterface();
  return headless || !moduleManager.engine().rootObjects().isEmpty();
}

/**
 * @brief Prints a teardown stage marker to stderr when SS_TEARDOWN_TRACE is set, so a CI crash
 *        log brackets the exact shutdown region that died.
 */
static void teardownTrace(const char* stage)
{
  if (!qEnvironmentVariableIsSet("SS_TEARDOWN_TRACE"))
    return;

  fprintf(stderr, "[teardown] %s\n", stage);
  fflush(stderr);
}

/**
 * @brief Tears the session down in the pinned reverse order, with qApp alive and the QML engine
 *        already destroyed (INV-6). Every exit from the session scope runs this, including a
 *        failed UI load: returning early instead left nine modules and a live pipeline thread to
 *        the static SessionContext destructor, after ~QApplication (K4).
 */
static void shutdownSession()
{
  teardownTrace("module-manager-destroyed");
  Misc::ModuleManager::stopFrameConsumerWorkers();
  IO::ConnectionManager::instance().shutdownDrivers();
  teardownTrace("drivers-shut-down");

  qInstallMessageHandler(nullptr);
  Misc::ModuleManager::releaseAnnunciator();
  SessionContext::current().shutdown();
  teardownTrace("session-shutdown-done");
}

/**
 * @brief Ends the startup recording (spec 0137) and lets the Problem Center report a slow start or
 *        a fallback workspace. Runs on the GUI thread; every call after the first does nothing.
 */
static void finishStartup()
{
  if (!Core::StartupTrace::running())
    return;

  Core::StartupTrace::finish();
  Misc::StartupCheckers::startupFinished();
}

/**
 * @brief Ends the startup recording of a launch that drew no frame, at the moment the wait for
 *        one began: the grace period is not startup time.
 */
static void finishStartupWithoutFrame()
{
  if (!Core::StartupTrace::running())
    return;

  Core::StartupTrace::finishAtOpenStep();
  Misc::StartupCheckers::startupFinished();
}

/**
 * @brief Ends the startup recording at the first frame any window presents. The frame signal
 *        comes from the render thread, so it is delivered through the application object. A
 *        launch that draws nothing (headless, a welcome dialog built later) ends on the timer
 *        instead, which fires only once the event loop is answering.
 */
static void armStartupFinish(QApplication& app, bool headless)
{
  constexpr int kFirstFrameGraceMs = 2000;
  if (!Core::StartupTrace::running())
    return;

  Core::StartupTrace::step("first-frame");
  const auto windows = QGuiApplication::allWindows();
  for (auto* window : windows)
    if (auto* quick = qobject_cast<QQuickWindow*>(window))
      QObject::connect(
        quick, &QQuickWindow::frameSwapped, &app, &finishStartup, Qt::SingleShotConnection);

  QTimer::singleShot(headless ? 0 : kFirstFrameGraceMs, &app, &finishStartupWithoutFrame);
}

/**
 * @brief Starts the dashboard pacing figures (spec 0145) on the main window and lets
 *        dashboard.getStatus read them. A headless run has no window to measure and reports so.
 */
static void attachFramePacing(Misc::FramePacing& pacing, bool headless)
{
  QQuickWindow* main_window = nullptr;
  const auto windows        = QGuiApplication::allWindows();
  for (auto* window : windows)
    if (!headless && main_window == nullptr && window->objectName() == QLatin1String("main"))
      main_window = qobject_cast<QQuickWindow*>(window);

  auto& services = Core::services();
  pacing.attach(
    main_window, services.timerEvents, services.bus, API::handlerContext().connectionManager);
  API::Handlers::DashboardHandler::bindFramePacing(&pacing);
}

/**
 * @brief Brings the session up and runs the event loop, returning the process exit status. A UI
 *        that fails to load returns here rather than out of the caller, so the teardown ladder
 *        below runs on both paths.
 */
static int runConfiguredSession(QApplication& app,
                                Misc::CLI& cli,
                                Misc::ModuleManager& moduleManager,
                                Platform::KioskSession& kioskSession,
                                bool headless,
                                const QString& shortcutPath)
{
  Core::StartupTrace::step("qml-interface");
  if (!bootstrapModuleManager(moduleManager, cli, kioskSession, headless, shortcutPath)) {
    qCritical() << "Critical QML error";
    return EXIT_FAILURE;
  }

  Core::StartupTrace::step("session-setup");
  Misc::CrashTracker::instance().setCheckpoint(QStringLiteral("event-loop"));

  if (cli.postRootSelfTestRequested()) {
    const bool ok =
      cli.runPostRootSelfTests(moduleManager.engine()) == Misc::CLI::ProcessResult::ExitSuccess;
    teardownTrace("post-root-selftest-done");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
  }

  if (!cli.applyProjectAndAutoConnect(app))
    return EXIT_FAILURE;

#ifdef BUILD_COMMERCIAL
  if (cli.runtimeMode())
    cli.applyOperatorRuntimeSettings();
  else
    cli.applyExportToggles();
#endif

  cli.applyVisualizationOptions();
  cli.applyBusConfiguration();

  Platform::AppPlatform::installTerminationHandler();
  armStartupFinish(app, headless);

  Misc::FramePacing pacing;
  attachFramePacing(pacing, headless);
  const int status = app.exec();
  API::Handlers::DashboardHandler::bindFramePacing(nullptr);
  pacing.detach();
  teardownTrace("event-loop-exited");
  return status;
}

#if defined(BUILD_COMMERCIAL) && defined(Q_OS_MACOS)
/**
 * @brief The package a Finder double-click launched the app to open, or empty. macOS delivers it
 *        as a file-open event, so a bare launch spins the event loop a few times before any
 *        window is built: the package then opens in this process and no main window flashes.
 */
static QString launchedPackage(QApplication& app, Platform::FileOpenEventFilter& filter)
{
  constexpr int kStartupEventPasses = 3;
  if (app.arguments().size() > 1)
    return {};

  filter.beginStartupCapture();
  for (int i = 0; i < kStartupEventPasses; ++i)
    app.processEvents(QEventLoop::ExcludeUserInputEvents);

  return filter.endStartupCapture();
}
#endif

/**
 * @brief Runs the whole application lifecycle inside one QApplication scope: QApplication reads
 *        argv for its entire lifetime, so main() may free the adjusted argv only after this
 *        returns and ~QApplication has run.
 */
static int runApplication(int argc, char** argv, bool headless, const QString& shortcutPath)
{
  Misc::CrashTracker::instance().setCheckpoint(QStringLiteral("qapplication-construct"));
  Core::StartupTrace::step("qapplication");
  QApplication app(argc, argv);
  const auto traceEnd = qScopeGuard(&Core::StartupTrace::finish);

  Core::StartupTrace::step("core-services");
  Misc::ModuleManager::bootstrapCoreServices();

  Platform::FileOpenEventFilter fileOpenFilter;
  app.installEventFilter(&fileOpenFilter);

  Platform::TrackpadScrollFilter trackpadScrollFilter;
  app.installEventFilter(&trackpadScrollFilter);

  Platform::AppPlatform::registerFileAssociation();
  configureApplicationStyle(app);

  Core::StartupTrace::step("cli");
  Misc::CLI cli;
#if defined(BUILD_COMMERCIAL) && defined(Q_OS_MACOS)
  cli.setLaunchedDeployment(launchedPackage(app, fileOpenFilter));
#endif

  switch (cli.process(app)) {
    case Misc::CLI::ProcessResult::ExitSuccess:
      Core::StartupTrace::cancel();
      return EXIT_SUCCESS;
    case Misc::CLI::ProcessResult::ExitFailure:
      Core::StartupTrace::cancel();
      return EXIT_FAILURE;
    case Misc::CLI::ProcessResult::Continue:
      break;
  }

  Platform::AppPlatform::inhibitIdleSleep();

  Core::StartupTrace::step("resources");
  Q_INIT_RESOURCE(rcc);
  Q_INIT_RESOURCE(translations);

#ifdef BUILD_COMMERCIAL
  Misc::DeploymentSession deployment;
  if (!cli.deploymentPath().isEmpty()) {
    if (!deployment.open(cli.deploymentPath()))
      return EXIT_FAILURE;

    cli.attachDeployment(&deployment);
  }
#endif

  if (!cli.verifyShortcutProject()) {
    Core::StartupTrace::cancel();
    return EXIT_SUCCESS;
  }

#ifdef BUILD_COMMERCIAL
  cli.applyThemeOverride();
#endif

  Misc::CrashTracker::instance().setCheckpoint(QStringLiteral("module-manager-bootstrap"));
  Core::StartupTrace::step("modules");
  int status = EXIT_SUCCESS;
  Platform::KioskSession kioskSession;
  {
    Misc::ModuleManager moduleManager;
    status = runConfiguredSession(app, cli, moduleManager, kioskSession, headless, shortcutPath);
  }

  shutdownSession();
  return status;
}

/**
 * @brief Application entry-point: bootstraps Qt, parses CLI flags, runs the event loop. mimalloc:
 *        purge_delay 250 ms batches purges across frames; page_reclaim_on_free=1 lets the freeing
 *        thread adopt cross-thread-freed pages (workers allocate, GUI/sinks free; parked pages
 *        drove the process high-water); arena_purge_mult=4 returns burst memory within a second.
 */
int main(int argc, char** argv)
{
#if defined(SS_MIMALLOC_ACTIVE)
  mi_option_set(mi_option_purge_delay, 250);
  mi_option_set(mi_option_page_reclaim_on_free, 1);
  mi_option_set(mi_option_arena_purge_mult, 4);
#endif

  setupQtApplicationMetadata();

  const bool cliEarlyExit = Misc::CLI::isCliEarlyExit(argc, argv);
  if (!cliEarlyExit)
    Misc::CrashTracker::instance().markStartup();

  const bool benchmark = Misc::CLI::isBenchmarkRequested(argc, argv);
  const bool headless  = Misc::CLI::argvHasFlag(argc, argv, "--headless");
  if (!cliEarlyExit && !benchmark)
    Core::StartupTrace::begin(Core::StartupTrace::defaultOptions());

  Core::StartupTrace::step("environment");
  if (headless || benchmark)
    argv = Platform::AppPlatform::injectPlatformArg(argc, argv, "offscreen");

  const QString shortcutPath = Misc::CLI::argvValueFor(argc, argv, "--shortcut-path");
  Platform::AppPlatform::prepareEnvironment(argc, argv, shortcutPath);
  Platform::AppPlatform::installCrashDumpWriter();

  Misc::SimdSettings::applyConfiguredLevel(Misc::CLI::argvValueFor(argc, argv, "--simd"));

  Misc::CrashTracker::instance().setCheckpoint(QStringLiteral("graphics-backend-apply"));
  Core::StartupTrace::step("graphics-backend");
  Misc::GraphicsBackend::applyConfiguredBackend();
  Misc::HighDpiScaling::applyConfiguredPolicy();

  const int status = runApplication(argc, argv, headless, shortcutPath);
  teardownTrace("qapplication-destroyed");

  Platform::AppPlatform::releaseAdjustedArgv();
  teardownTrace("argv-released");
  return status;
}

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

#include "SelfTest/SelfTest.h"

#include <cstddef>
#include <cstdlib>
#include <iterator>
#include <QCoreApplication>
#include <QDebug>
#include <QtGlobal>
#include <QVersionNumber>

#include "Core/SSAssert.h"

#ifdef SS_HAVE_CANSUB_PLUGIN
#  include <memory>
#  include <QCanBusDevice>
#  include <QCanBusFactory>
#  include <QDir>
#  include <QJsonObject>
#  include <QLibrary>
#  include <QPluginLoader>
#endif

namespace SelfTest {

namespace detail {

/**
 * @brief One registered suite: the name --selftest-suite matches, and the function that runs it.
 */
struct SuiteEntry {
  const char* name;
  void (*run)(SuiteResult&, const SuiteEnvironment&);
};

}  // namespace detail

static void runSmokeSuite(SuiteResult& result, const SuiteEnvironment& env);

#ifdef SS_HAVE_CANSUB_PLUGIN
static void runPluginsSuite(SuiteResult& result, const SuiteEnvironment& env);
#endif

//---------------------------------------------------------------------------------------------------
// Constants
//---------------------------------------------------------------------------------------------------

/**
 * @brief The pre-root registry. Suites run in declaration order; each one must be self-contained
 *        and must never touch an application singleton. "plugins" exists only in a build that
 *        bundles the CANsub plugin (spec 0130), so asking for it elsewhere fails by name.
 */
static constexpr detail::SuiteEntry kSuites[] = {
  {  "smoke",   &runSmokeSuite},
#ifdef SS_HAVE_CANSUB_PLUGIN
  {"plugins", &runPluginsSuite},
#endif
};

/**
 * @brief The post-root registry: suites that need the composition root and the QML engine, run
 *        from the hook in CLI::process() after ModuleManager has built the modules. Named
 *        explicitly with --selftest-suite; a bare --selftest never reaches them.
 */
static constexpr detail::SuiteEntry kPostRootSuites[] = {
  {"qml", &runQmlInstantiationSuite},
};

//---------------------------------------------------------------------------------------------------
// Suite implementations
//---------------------------------------------------------------------------------------------------

/**
 * @brief Records one boolean check into @p result, naming the expectation when it fails.
 */
static void check(SuiteResult& result, bool ok, const char* what)
{
  SS_ASSERT(what != nullptr, return);
  SS_ASSERT_LOG(result.checks >= 0);

  ++result.checks;
  if (ok)
    return;

  ++result.failures;
  qCritical().noquote() << "[selftest]" << result.name << "FAILED:" << QString::fromLatin1(what);
}

/**
 * @brief Smoke suite: invariants that hold before any application module exists, so the seam can
 *        be proven without reaching a singleton the composition root has not built yet.
 */
static void runSmokeSuite(SuiteResult& result, const SuiteEnvironment& env)
{
  SS_ASSERT_LOG(env.engine == nullptr);
  const auto compiled = QVersionNumber::fromString(QStringLiteral(QT_VERSION_STR));
  const auto running  = QVersionNumber::fromString(QString::fromLatin1(qVersion()));
  SS_ASSERT_LOG(!compiled.isNull());

  check(result, !running.isNull(), "runtime Qt version is readable");
  check(result, compiled.majorVersion() == running.majorVersion(), "Qt major version matches");
  check(result, compiled.minorVersion() == running.minorVersion(), "Qt minor version matches");
  check(result, !QCoreApplication::applicationName().isEmpty(), "application metadata is set");
}

#ifdef SS_HAVE_CANSUB_PLUGIN
/**
 * @brief Returns the bundled CANsub module from the canbus folder of a Qt library path, the same
 *        folders QCanBus searches, or an empty string when none holds it.
 */
static QString findCansubPlugin()
{
  const QStringList roots = QCoreApplication::libraryPaths();
  SS_ASSERT_LOG(!roots.isEmpty());
  SS_ASSERT(roots.size() < 64, return {});

  for (const auto& root : roots) {
    const QDir dir(root + QStringLiteral("/canbus"));
    const auto names = dir.entryList({QStringLiteral("*CANsub-Qt6*")}, QDir::Files);
    for (const auto& name : names)
      if (QLibrary::isLibrary(name))
        return dir.absoluteFilePath(name);
  }

  return {};
}

/**
 * @brief Plugins suite: the bundled CANsub plugin is found, LOADS and creates a device. Reading
 *        the metadata proves only that the file is there; a module with an unresolved dependency
 *        or the wrong architecture fails at the load. No connection is opened.
 */
static void runPluginsSuite(SuiteResult& result, const SuiteEnvironment& env)
{
  SS_ASSERT_LOG(env.engine == nullptr);
  SS_ASSERT_LOG(result.failures == 0);

  const QString path = findCansubPlugin();
  check(result, !path.isEmpty(), "CANsub plugin is in a canbus plugin folder");
  if (path.isEmpty())
    return;

  QPluginLoader loader(path);
  const auto meta = loader.metaData().value(QStringLiteral("MetaData")).toObject();
  check(result,
        meta.value(QStringLiteral("Key")).toString() == QStringLiteral("CANsub"),
        "CANsub plugin metadata carries its key");

  const auto* factory = qobject_cast<QCanBusFactory*>(loader.instance());
  check(result, factory != nullptr, "CANsub plugin loads");
  if (factory == nullptr) {
    qCritical().noquote() << "[selftest]" << result.name << "load error:" << loader.errorString();
    return;
  }

  QString error;
  const std::unique_ptr<QCanBusDevice> device(
    factory->createDevice(QStringLiteral("00000000-usb.local@1"), &error));
  check(result, device != nullptr, "CANsub plugin creates a device");
  if (device == nullptr)
    qCritical().noquote() << "[selftest]" << result.name << "device error:" << error;
}
#endif

//---------------------------------------------------------------------------------------------------
// Runner
//---------------------------------------------------------------------------------------------------

/**
 * @brief Returns the names in one registry, in registration order.
 */
static QStringList namesIn(const detail::SuiteEntry* suites, std::size_t count)
{
  SS_ASSERT(suites != nullptr, return {});
  SS_ASSERT_LOG(count > 0);

  QStringList names;
  names.reserve(static_cast<qsizetype>(count));
  for (std::size_t i = 0; i < count; ++i) {
    SS_ASSERT_LOG(suites[i].name != nullptr);
    if (suites[i].name == nullptr)
      continue;

    names.append(QString::fromLatin1(suites[i].name));
  }

  return names;
}

/**
 * @brief Runs one registry, honoring @p suiteFilter, and returns EXIT_SUCCESS / EXIT_FAILURE.
 */
static int runRegistry(const detail::SuiteEntry* suites,
                       std::size_t count,
                       const QString& suiteFilter,
                       const QStringList& available,
                       const SuiteEnvironment& env)
{
  SS_ASSERT(suites != nullptr, return EXIT_FAILURE);
  SS_ASSERT_LOG(count > 0);

  int suitesRun = 0;
  int checks    = 0;
  int failures  = 0;

  for (std::size_t i = 0; i < count; ++i) {
    const auto& entry = suites[i];
    SS_ASSERT_LOG(entry.run != nullptr);
    if (entry.run == nullptr || entry.name == nullptr)
      continue;

    SuiteResult result{QString::fromLatin1(entry.name), 0, 0};
    if (!suiteFilter.isEmpty() && suiteFilter != result.name)
      continue;

    entry.run(result, env);
    ++suitesRun;
    checks   += result.checks;
    failures += result.failures;

    qInfo().noquote() << QStringLiteral("[selftest] %1: %2 (%3 checks, %4 failures)")
                           .arg(result.name,
                                result.failures == 0 ? QStringLiteral("PASS")
                                                     : QStringLiteral("FAIL"))
                           .arg(result.checks)
                           .arg(result.failures);
  }

  if (suitesRun == 0) {
    qCritical().noquote() << "[selftest] unknown suite:" << suiteFilter
                          << "| available:" << available.join(QStringLiteral(", "));
    return EXIT_FAILURE;
  }

  qInfo().noquote() << QStringLiteral("[selftest] %1 suite(s), %2 checks, %3 failures")
                         .arg(suitesRun)
                         .arg(checks)
                         .arg(failures);

  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

/**
 * @brief Returns every registered pre-root suite name, in registration order.
 */
QStringList Runner::suiteNames()
{
  return namesIn(kSuites, std::size(kSuites));
}

/**
 * @brief Returns every registered post-root suite name, in registration order.
 */
QStringList Runner::postRootSuiteNames()
{
  return namesIn(kPostRootSuites, std::size(kPostRootSuites));
}

/**
 * @brief Runs every pre-root suite, or only the one named by @p suiteFilter, and returns the
 *        aggregate exit status: EXIT_SUCCESS when no check failed, EXIT_FAILURE otherwise.
 */
int Runner::runAndReport(const QString& suiteFilter)
{
  return runRegistry(kSuites, std::size(kSuites), suiteFilter, suiteNames(), {nullptr});
}

/**
 * @brief Runs the post-root suite named by @p suiteFilter on the composition root's @p engine.
 */
int Runner::runPostRootAndReport(const QString& suiteFilter, QQmlEngine& engine)
{
  return runRegistry(
    kPostRootSuites, std::size(kPostRootSuites), suiteFilter, postRootSuiteNames(), {&engine});
}

}  // namespace SelfTest

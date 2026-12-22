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

#include <QCoreApplication>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include "Core/WorkspaceManager.h"

// The workspace manager is a process singleton that reads its folder once, in its constructor, so
// initTestCase() stores an unusable folder before the first instance() and the two tests run in
// declaration order: the second one ends the fallback the first one observes.

/**
 * @brief Covers the workspace fallback (spec 0137): a stored folder that cannot be created is
 *        reported together with the folder used instead, and the stored choice is left alone.
 */
class TstWorkspaceFallback : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();
  void anUnusableFolderIsReportedAndKept();
  void choosingAFolderEndsTheFallback();
  void cleanupTestCase();

private:
  QTemporaryDir m_root;
  QString m_configured;
};

/**
 * @brief Points the settings at a private file and stores a workspace below a regular file, which
 *        no platform can create a folder under.
 */
void TstWorkspaceFallback::initTestCase()
{
  QVERIFY(m_root.isValid());
  QCoreApplication::setOrganizationName(QStringLiteral("SerialStudioTests"));
  QCoreApplication::setApplicationName(QStringLiteral("tst_workspace_fallback"));
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(
    QSettings::IniFormat, QSettings::UserScope, m_root.path() + QStringLiteral("/settings"));

  QFile blocker(m_root.path() + QStringLiteral("/blocker"));
  QVERIFY(blocker.open(QIODevice::WriteOnly));
  blocker.write("not a folder");
  blocker.close();

  m_configured = m_root.path() + QStringLiteral("/blocker/workspace");
  QSettings settings;
  settings.setValue(QStringLiteral("Workspace"), m_configured);
  settings.sync();
  QCOMPARE(settings.status(), QSettings::NoError);
}

/**
 * @brief The manager works from the temporary folder, says so, still names the folder the user
 *        chose, and does not replace that choice in the settings.
 */
void TstWorkspaceFallback::anUnusableFolderIsReportedAndKept()
{
  auto& workspace = Misc::WorkspaceManager::instance();
  QVERIFY(workspace.usingFallback());
  QCOMPARE(workspace.configuredPath(), m_configured);
  QVERIFY(workspace.path() != m_configured);

  const auto temporary = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
  QVERIFY(workspace.path().startsWith(temporary));

  workspace.setTemporaryPath(m_root.path() + QStringLiteral("/redirect"));
  QVERIFY(workspace.usingFallback());
  workspace.clearTemporaryPath();
  QVERIFY(workspace.usingFallback());

  QSettings settings;
  QCOMPARE(settings.value(QStringLiteral("Workspace")).toString(), m_configured);
}

/**
 * @brief Resetting to the default folder is a choice of the user: the fallback is over and the
 *        configured folder is the one in use.
 */
void TstWorkspaceFallback::choosingAFolderEndsTheFallback()
{
  auto& workspace = Misc::WorkspaceManager::instance();
  workspace.reset();

  QVERIFY(!workspace.usingFallback());
  QCOMPARE(workspace.configuredPath(), workspace.path());

  workspace.setTemporaryPath(m_root.path() + QStringLiteral("/redirect"));
  QVERIFY(!workspace.usingFallback());
  workspace.clearTemporaryPath();
  QVERIFY(!workspace.usingFallback());
}

/**
 * @brief Lets the manager's settings reach disk while the temporary root still exists; flushed
 *        at process exit instead, they would rebuild the folder the test just removed.
 */
void TstWorkspaceFallback::cleanupTestCase()
{
  QCoreApplication::sendPostedEvents();
  QCoreApplication::processEvents();
  QVERIFY(m_root.isValid());
}

QTEST_GUILESS_MAIN(TstWorkspaceFallback)

#include "tst_workspace_fallback.moc"

/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * This file is licensed under the Serial Studio Commercial License.
 *
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

#include "Sessions/SessionDbFile.h"

// The --session-db check. A launcher that names the file of one test relies on two answers: a file
// that can hold the recording is accepted without being touched, and any other ends the launch with
// a reason instead of a run that is not recorded.

//--------------------------------------------------------------------------------------------------
// Helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Writes a small SQLite database holding one table of the given name.
 */
[[nodiscard]] static bool writeDatabase(const QString& path, const QString& table)
{
  const QString connection = QStringLiteral("tst_session_db_file");
  bool ok                  = false;
  {
    auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
    db.setDatabaseName(path);
    if (db.open()) {
      QSqlQuery q(db);
      ok = q.exec(QStringLiteral("CREATE TABLE %1 (id INTEGER)").arg(table));
    }

    db.close();
  }

  QSqlDatabase::removeDatabase(connection);
  return ok;
}

/**
 * @brief Writes @p content to @p path.
 */
[[nodiscard]] static bool writeFile(const QString& path, const QByteArray& content)
{
  QFile file(path);
  return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}

/**
 * @brief The whole content of @p path.
 */
[[nodiscard]] static QByteArray readFile(const QString& path)
{
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

//--------------------------------------------------------------------------------------------------
// Test suite
//--------------------------------------------------------------------------------------------------

class SessionDbFileTest : public QObject {
  Q_OBJECT

private slots:
  void aNewFileGetsItsFoldersAndIsNotLeftBehind();
  void anExistingSessionDatabaseIsAcceptedUnchanged();
  void anEmptyFileCountsAsNew();
  void aFileThatIsNoSessionDatabaseIsRefusedUnchanged();
  void aPathThatCannotHoldAFileIsRefused();
  void aRelativePathBecomesAbsolute();
};

/**
 * @brief The missing folders are created, spaces and all; the file is the recorder's to create.
 */
void SessionDbFileTest::aNewFileGetsItsFoldersAndIsNotLeftBehind()
{
  QTemporaryDir dir;
  const QString file = dir.filePath(QStringLiteral("Tests/Engine A/SN-1/job 5.db"));

  QString path;
  QString error;
  QVERIFY2(Sessions::prepareSessionDbFile(file, path, error), qPrintable(error));
  QCOMPARE(path, QDir::cleanPath(file));
  QVERIFY(QFileInfo(path).dir().exists());
  QVERIFY(!QFileInfo::exists(path));
}

/**
 * @brief The second run of a job records into the file of the first.
 */
void SessionDbFileTest::anExistingSessionDatabaseIsAcceptedUnchanged()
{
  QTemporaryDir dir;
  const QString file = dir.filePath(QStringLiteral("job.db"));
  QVERIFY(writeDatabase(file, QStringLiteral("sessions")));
  const QByteArray before = readFile(file);

  QString path;
  QString error;
  QVERIFY2(Sessions::prepareSessionDbFile(file, path, error), qPrintable(error));
  QCOMPARE(readFile(file), before);
}

/**
 * @brief SQLite opens a zero-byte file as a new database, so it must not stop a launch.
 */
void SessionDbFileTest::anEmptyFileCountsAsNew()
{
  QTemporaryDir dir;
  const QString file = dir.filePath(QStringLiteral("job.db"));
  QVERIFY(writeFile(file, QByteArray()));

  QString path;
  QString error;
  QVERIFY2(Sessions::prepareSessionDbFile(file, path, error), qPrintable(error));
  QVERIFY(QFileInfo::exists(path));
}

/**
 * @brief A mistyped path must neither record into someone else's file nor change it.
 */
void SessionDbFileTest::aFileThatIsNoSessionDatabaseIsRefusedUnchanged()
{
  QTemporaryDir dir;
  const QString text  = dir.filePath(QStringLiteral("notes.db"));
  const QString other = dir.filePath(QStringLiteral("other.db"));
  QVERIFY(writeFile(text, QByteArray("not a database")));
  QVERIFY(writeDatabase(other, QStringLiteral("orders")));

  for (const QString& file : {text, other}) {
    const QByteArray before = readFile(file);
    QString path;
    QString error;
    QVERIFY(!Sessions::prepareSessionDbFile(file, path, error));
    QVERIFY(path.isEmpty());
    QVERIFY(!error.isEmpty());
    QCOMPARE(readFile(file), before);
  }
}

/**
 * @brief No name, a folder, a folder that cannot be created and a read-only database are refused.
 */
void SessionDbFileTest::aPathThatCannotHoldAFileIsRefused()
{
  QTemporaryDir dir;
  const QString blocker  = dir.filePath(QStringLiteral("blocker"));
  const QString readOnly = dir.filePath(QStringLiteral("locked.db"));
  QVERIFY(writeFile(blocker, QByteArray("x")));
  QVERIFY(writeDatabase(readOnly, QStringLiteral("sessions")));
  QVERIFY(QFile::setPermissions(readOnly, QFile::ReadOwner | QFile::ReadUser));

  const QStringList refused = {
    QString(), dir.path(), blocker + QStringLiteral("/sub/job.db"), readOnly};
  for (const QString& file : refused) {
    QString path;
    QString error;
    QVERIFY2(!Sessions::prepareSessionDbFile(file, path, error), qPrintable(file));
    QVERIFY(path.isEmpty());
    QVERIFY(!error.isEmpty());
  }

  QVERIFY(QFile::setPermissions(readOnly, QFile::ReadOwner | QFile::WriteOwner));
}

/**
 * @brief The path is fixed at launch: a later change of the working folder must not move it.
 */
void SessionDbFileTest::aRelativePathBecomesAbsolute()
{
  QTemporaryDir dir;
  const QString before = QDir::currentPath();
  QVERIFY(QDir::setCurrent(dir.path()));

  QString path;
  QString error;
  const bool ok = Sessions::prepareSessionDbFile(QStringLiteral("sub/job.db"), path, error);
  QVERIFY(QDir::setCurrent(before));

  QVERIFY2(ok, qPrintable(error));
  QVERIFY(QFileInfo(path).isAbsolute());
  QVERIFY(path.endsWith(QStringLiteral("/sub/job.db")));
}

QTEST_GUILESS_MAIN(SessionDbFileTest)
#include "tst_session_db_file.moc"

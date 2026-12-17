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

#include "Sessions/SessionDbFile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlQuery>

/**
 * @brief True when the existing file at @p path is a session database. Opened read-only: a file
 *        that turns out to be something else must not be modified by the question.
 */
[[nodiscard]] static bool isSessionDatabase(const QString& path)
{
  const QString connection = QStringLiteral("ss_session_db_check");
  bool found               = false;
  {
    auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
    db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
    db.setDatabaseName(path);
    if (db.open()) {
      QSqlQuery q(db);
      found = q.exec(QStringLiteral("SELECT 1 FROM sqlite_master WHERE type = 'table' "
                                    "AND name = 'sessions'"))
           && q.next();
    }

    db.close();
  }

  QSqlDatabase::removeDatabase(connection);
  return found;
}

/**
 * @brief Checks a --session-db argument and creates the missing folders. An empty file counts as
 *        new, the way SQLite treats it; a new file is proven writable by creating and removing it.
 */
bool Sessions::prepareSessionDbFile(const QString& argument, QString& path, QString& error)
{
  if (argument.trimmed().isEmpty()) {
    error = QStringLiteral("no file name was given");
    return false;
  }

  const QFileInfo info(QDir::current().absoluteFilePath(argument));
  const QString file = QDir::cleanPath(info.absoluteFilePath());
  if (info.isDir()) {
    error = QStringLiteral("this is a folder, not a file");
    return false;
  }

  if (!QDir().mkpath(info.absolutePath())) {
    error = QStringLiteral("its folder cannot be created");
    return false;
  }

  const bool existed = info.exists();
  QFile probe(file);
  if (!probe.open(QIODevice::ReadWrite | QIODevice::Append)) {
    error = QStringLiteral("the file cannot be written (%1)").arg(probe.errorString());
    return false;
  }

  const bool hasContent = probe.size() > 0;
  probe.close();
  if (!existed)
    QFile::remove(file);

  if (hasContent && !isSessionDatabase(file)) {
    error = QStringLiteral("the file exists and is not a Historian database");
    return false;
  }

  path = file;
  return true;
}

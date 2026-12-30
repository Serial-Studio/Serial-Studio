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

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

#include "Sessions/Player/ReplayRawWindow.h"

// The raw window read behind replayed pictures (spec 0150). Replay hands the Image View the bytes
// recorded between two frames, and the bytes just before the moment it stops on: the window must
// be exact at both ends, in recorded order, and keep the newest rows when it is cut short.

//--------------------------------------------------------------------------------------------------
// Helpers
//--------------------------------------------------------------------------------------------------

static const QString kConnection = QStringLiteral("tst_session_raw_replay");

/**
 * @brief Opens a fresh database at @p path, with the raw_bytes table when @p withTable.
 */
[[nodiscard]] static QSqlDatabase openDatabase(const QString& path, bool withTable)
{
  auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), kConnection);
  db.setDatabaseName(path);
  if (!db.open() || !withTable)
    return db;

  QSqlQuery q(db);
  (void)q.exec(QStringLiteral("CREATE TABLE raw_bytes ("
                              "raw_id INTEGER PRIMARY KEY AUTOINCREMENT, "
                              "session_id INTEGER NOT NULL, "
                              "timestamp_ns INTEGER NOT NULL, "
                              "device_id INTEGER NOT NULL DEFAULT 0, "
                              "data BLOB NOT NULL)"));
  return db;
}

/**
 * @brief Adds one recorded chunk.
 */
[[nodiscard]] static bool addChunk(
  const QSqlDatabase& db, int sessionId, qint64 timestampNs, int deviceId, const QByteArray& data)
{
  QSqlQuery q(db);
  q.prepare(QStringLiteral("INSERT INTO raw_bytes (session_id, timestamp_ns, device_id, data) "
                           "VALUES (?, ?, ?, ?)"));
  q.addBindValue(sessionId);
  q.addBindValue(timestampNs);
  q.addBindValue(deviceId);
  q.addBindValue(data);
  return q.exec();
}

/**
 * @brief The chunks of a window joined into one text, so a case reads as its expected order.
 */
[[nodiscard]] static QByteArray joined(const std::vector<Sessions::ReplayRawChunk>& chunks)
{
  QByteArray text;
  for (const auto& chunk : chunks)
    text += chunk.data;

  return text;
}

//--------------------------------------------------------------------------------------------------
// Test class
//--------------------------------------------------------------------------------------------------

class SessionRawReplayTest : public QObject {
  Q_OBJECT

private slots:
  void cleanup();
  void aWindowIsOpenAtItsStartAndClosedAtItsEnd();
  void aWindowKeepsItsNewestRowsUnderTheByteCap();
  void anotherSessionsBytesAreLeftOut();
  void anArchiveWithoutTheTableReadsAsEmpty();
};

/**
 * @brief Drops the connection of the case that just ran.
 */
void SessionRawReplayTest::cleanup()
{
  QSqlDatabase::removeDatabase(kConnection);
}

/**
 * @brief Rows stamped exactly at the start belong to the window before; rows at the end belong
 *        to this one. Order is the recorded order, and each chunk keeps its device.
 */
void SessionRawReplayTest::aWindowIsOpenAtItsStartAndClosedAtItsEnd()
{
  QTemporaryDir dir;
  {
    const auto db = openDatabase(dir.filePath(QStringLiteral("a.db")), true);
    QVERIFY(db.isOpen());
    QVERIFY(addChunk(db, 1, 100, 0, "a"));
    QVERIFY(addChunk(db, 1, 200, 1, "b"));
    QVERIFY(addChunk(db, 1, 300, 0, "c"));
    QVERIFY(addChunk(db, 1, 400, 0, "d"));

    const auto window = Sessions::readReplayRawWindow(db, 1, 100, 300, 1024);
    QCOMPARE(joined(window), QByteArray("bc"));
    QCOMPARE(window.size(), std::size_t(2));
    QCOMPARE(window[0].deviceId, 1);
    QCOMPARE(window[1].deviceId, 0);

    QCOMPARE(joined(Sessions::readReplayRawWindow(db, 1, -1, 400, 1024)), QByteArray("abcd"));
    QVERIFY(Sessions::readReplayRawWindow(db, 1, 300, 300, 1024).empty());
    QVERIFY(Sessions::readReplayRawWindow(db, 1, 400, 900, 1024).empty());
  }
}

/**
 * @brief A window cut short by the cap keeps the rows nearest its end, still in recorded order:
 *        the last picture of a moment sits at the end of the bytes before it.
 */
void SessionRawReplayTest::aWindowKeepsItsNewestRowsUnderTheByteCap()
{
  QTemporaryDir dir;
  {
    const auto db = openDatabase(dir.filePath(QStringLiteral("b.db")), true);
    QVERIFY(db.isOpen());
    QVERIFY(addChunk(db, 1, 10, 0, "aaaa"));
    QVERIFY(addChunk(db, 1, 20, 0, "bbbb"));
    QVERIFY(addChunk(db, 1, 30, 0, "cccc"));

    QCOMPARE(joined(Sessions::readReplayRawWindow(db, 1, 0, 30, 8)), QByteArray("bbbbcccc"));
    QCOMPARE(joined(Sessions::readReplayRawWindow(db, 1, 0, 30, 5)), QByteArray("bbbbcccc"));
    QCOMPARE(joined(Sessions::readReplayRawWindow(db, 1, 0, 30, 4)), QByteArray("cccc"));
  }
}

/**
 * @brief One file holds many sessions; a replay reads its own.
 */
void SessionRawReplayTest::anotherSessionsBytesAreLeftOut()
{
  QTemporaryDir dir;
  {
    const auto db = openDatabase(dir.filePath(QStringLiteral("c.db")), true);
    QVERIFY(db.isOpen());
    QVERIFY(addChunk(db, 1, 10, 0, "mine"));
    QVERIFY(addChunk(db, 2, 10, 0, "theirs"));

    QCOMPARE(joined(Sessions::readReplayRawWindow(db, 1, 0, 100, 1024)), QByteArray("mine"));
    QVERIFY(Sessions::readReplayRawWindow(db, 3, 0, 100, 1024).empty());
    QVERIFY(Sessions::readReplayRawWindow(db, -1, 0, 100, 1024).empty());
  }
}

/**
 * @brief An archive recorded before raw bytes were stored replays without pictures, not with an
 *        error.
 */
void SessionRawReplayTest::anArchiveWithoutTheTableReadsAsEmpty()
{
  QTemporaryDir dir;
  {
    const auto db = openDatabase(dir.filePath(QStringLiteral("d.db")), false);
    QVERIFY(db.isOpen());
    QVERIFY(Sessions::readReplayRawWindow(db, 1, 0, 100, 1024).empty());
  }
}

QTEST_GUILESS_MAIN(SessionRawReplayTest)
#include "tst_session_raw_replay.moc"

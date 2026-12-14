/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2026 Alex Spataru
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

#include <QTest>

#include "DataModel/Scripting/ScriptReferenceScan.h"

namespace Scan = DataModel::ScriptReferenceScan;

/**
 * @brief Literal-name scan behind the overview diagram's table and dataset links (spec 0134
 *        AC8): what it finds, what it must not find, and what it cannot find by design.
 */
class TstScriptReferenceScan : public QObject {
  Q_OBJECT

private slots:
  void findsLiteralTablesInBothLanguages();
  void findsDatasetIdsAndAliases();
  void ignoresNamesInsideComments();
  void reportsNothingForVariables();
  void listsEachNameOnce();
  void survivesUnterminatedInput();
};

/**
 * @brief Both quote styles, spacing before the parenthesis and the handle form are found.
 */
void TstScriptReferenceScan::findsLiteralTablesInBothLanguages()
{
  const auto js = Scan::scan(QStringLiteral("function transform(v) { tableSet('state', 'x', v); "
                                            "return tableGet( \"cal\", \"gain\") * v; }"),
                             false);
  QCOMPARE(js.tables, QStringList({QStringLiteral("state"), QStringLiteral("cal")}));

  const auto lua = Scan::scan(QStringLiteral("local h = tableHandle (\"cal\", \"gain\")\n"
                                             "function transform(v) return tableGetH(h) * v end"),
                              true);
  QCOMPARE(lua.tables, QStringList({QStringLiteral("cal")}));
}

/**
 * @brief A number is a dataset id and a string is an alias; they are different lookups.
 */
void TstScriptReferenceScan::findsDatasetIdsAndAliases()
{
  const auto refs = Scan::scan(
    QStringLiteral("return (datasetGetFinal(10) + datasetGetRaw( 11 )) / datasetGetFinal(\"t1\")"),
    true);
  QCOMPARE(refs.datasetIds, QList<int>({10, 11}));
  QCOMPARE(refs.datasetAliases, QStringList({QStringLiteral("t1")}));
  QVERIFY(refs.tables.isEmpty());
}

/**
 * @brief A commented-out call draws no link; a comment marker inside a string hides nothing.
 */
void TstScriptReferenceScan::ignoresNamesInsideComments()
{
  const auto js = Scan::scan(QStringLiteral("// tableGet('old', 'x')\n"
                                            "/* tableGet('older', 'x') */\n"
                                            "var u = 'http://x'; tableGet('live', 'x');"),
                             false);
  QCOMPARE(js.tables, QStringList({QStringLiteral("live")}));

  const auto lua = Scan::scan(QStringLiteral("-- tableGet('old', 'x')\n"
                                             "--[[ tableGet('older', 'x')\n ]]\n"
                                             "local s = '--'; tableGet('live', 'x')"),
                              true);
  QCOMPARE(lua.tables, QStringList({QStringLiteral("live")}));
}

/**
 * @brief A name that reaches the call through a variable is out of reach by design.
 */
void TstScriptReferenceScan::reportsNothingForVariables()
{
  const auto refs = Scan::scan(
    QStringLiteral("const T = 'state'; tableSet(T, 'x', 1); tableGet(msg.table, sig.name); "
                   "datasetGetRaw(id); datasetGetFinal(10 + 1); function tableGet() {}"),
    false);
  QVERIFY(refs.tables.isEmpty());
  QVERIFY(refs.datasetIds.isEmpty());
  QVERIFY(refs.datasetAliases.isEmpty());
}

/**
 * @brief One link per pair however often the script repeats the call.
 */
void TstScriptReferenceScan::listsEachNameOnce()
{
  const auto refs = Scan::scan(
    QStringLiteral("tableGet('a','x'); tableSet('a','y',1); datasetGetRaw(3); datasetGetRaw(3)"),
    false);
  QCOMPARE(refs.tables, QStringList({QStringLiteral("a")}));
  QCOMPARE(refs.datasetIds, QList<int>({3}));
}

/**
 * @brief Half-typed scripts reach the scan on every keystroke.
 */
void TstScriptReferenceScan::survivesUnterminatedInput()
{
  QVERIFY(Scan::scan(QString(), false).tables.isEmpty());
  QVERIFY(Scan::scan(QStringLiteral("tableGet('a"), false).tables.isEmpty());
  QVERIFY(Scan::scan(QStringLiteral("/* tableGet('a','x')"), false).tables.isEmpty());
  QVERIFY(Scan::scan(QStringLiteral("--[[ tableGet('a','x')"), true).tables.isEmpty());
  QCOMPARE(Scan::scan(QStringLiteral("tableGet('a','x') 'open"), true).tables.size(), 1);
}

QTEST_APPLESS_MAIN(TstScriptReferenceScan)

#include "tst_script_reference_scan.moc"

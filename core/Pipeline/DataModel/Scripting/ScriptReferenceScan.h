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

#pragma once

#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

#include "Core/SSAssert.h"

namespace DataModel::ScriptReferenceScan {

/**
 * @brief Tables and datasets a script names with a literal argument (spec 0134). A display
 *        aid for the overview diagram only: a name passed through a variable is not found,
 *        so nothing that decides behaviour may read this.
 */
struct References {
  QStringList tables;
  QStringList datasetAliases;
  QList<int> datasetIds;
};

/**
 * @brief Returns the index just past the string literal that opens at @p start.
 */
[[nodiscard]] inline qsizetype skipString(const QString& source, const qsizetype start)
{
  SS_ASSERT(start >= 0 && start < source.size(), return source.size());
  const QChar quote = source.at(start);
  qsizetype i       = start + 1;
  for (; i < source.size(); ++i) {
    const QChar c = source.at(i);
    if (c == QLatin1Char('\\'))
      ++i;

    else if (c == quote || c == QLatin1Char('\n'))
      return i + 1;
  }

  return source.size();
}

/**
 * @brief Returns the index just past the comment that opens at @p start, or @p start when no
 *        comment opens there. Lua: `--` and `--[[ ]]`; JavaScript: `//` and block comments.
 */
[[nodiscard]] inline qsizetype skipComment(const QString& source,
                                           const qsizetype start,
                                           const bool lua)
{
  SS_ASSERT(start >= 0 && start < source.size(), return source.size());
  const auto rest       = QStringView(source).mid(start);
  const QString line    = lua ? QStringLiteral("--") : QStringLiteral("//");
  const QString open    = lua ? QStringLiteral("--[[") : QStringLiteral("/*");
  const QString close   = lua ? QStringLiteral("]]") : QStringLiteral("*/");
  const bool block      = rest.startsWith(open);
  const bool lineOpened = rest.startsWith(line);
  if (!block && !lineOpened)
    return start;

  const auto end =
    block ? source.indexOf(close, start + open.size()) : source.indexOf(QLatin1Char('\n'), start);
  if (end < 0)
    return source.size();

  return block ? end + close.size() : end;
}

/**
 * @brief Returns @p source with every comment replaced by a space; string literals are kept.
 */
[[nodiscard]] inline QString withoutComments(const QString& source, const bool lua)
{
  QString out;
  out.reserve(source.size());
  qsizetype i = 0;
  while (i < source.size()) {
    const QChar c = source.at(i);
    if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
      const auto end = skipString(source, i);
      out.append(QStringView(source).mid(i, end - i));
      i = end;
      continue;
    }

    const auto end = skipComment(source, i, lua);
    if (end == i)
      out.append(c);

    else
      out.append(QLatin1Char(' '));

    i = end == i ? i + 1 : end;
  }

  SS_ASSERT_LOG(out.size() <= source.size());
  return out;
}

/**
 * @brief Collects the tables named in a table call and the datasets named in a dataset read,
 *        literal arguments only, each listed once in first-seen order.
 */
[[nodiscard]] inline References scan(const QString& source, const bool lua)
{
  static const QRegularExpression s_table(
    QStringLiteral("\\b(?:tableGet|tableSet|tableHandle|tableHandleMany)\\s*\\(\\s*"
                   "([\"'])([^\"'\\\\\\n]*)\\1"));
  static const QRegularExpression s_dataset(
    QStringLiteral("\\b(?:datasetGetRaw|datasetGetFinal)\\s*\\(\\s*"
                   "(?:(\\d+)\\s*\\)|([\"'])([^\"'\\\\\\n]*)\\2\\s*\\))"));
  SS_ASSERT_LOG(s_table.isValid());
  SS_ASSERT_LOG(s_dataset.isValid());

  References refs;
  if (source.isEmpty())
    return refs;

  const QString code = withoutComments(source, lua);
  auto tables        = s_table.globalMatch(code);
  while (tables.hasNext()) {
    const QString name = tables.next().captured(2);
    if (!name.isEmpty() && !refs.tables.contains(name))
      refs.tables.append(name);
  }

  auto datasets = s_dataset.globalMatch(code);
  while (datasets.hasNext()) {
    const auto match    = datasets.next();
    const QString alias = match.captured(3);
    if (!alias.isEmpty() && !refs.datasetAliases.contains(alias))
      refs.datasetAliases.append(alias);

    bool ok      = false;
    const int id = match.captured(1).toInt(&ok);
    if (ok && !refs.datasetIds.contains(id))
      refs.datasetIds.append(id);
  }

  return refs;
}

}  // namespace DataModel::ScriptReferenceScan

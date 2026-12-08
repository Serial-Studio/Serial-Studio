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

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <QByteArrayView>

#include "DataModel/Scripting/LineFormat.h"

/**
 * @brief Whether @p view lies inside @p outer. An empty view points nowhere in particular and is
 *        always in range. std::less_equal, because the view and the buffer may be unrelated
 *        objects and the built-in operators leave that comparison unspecified.
 */
static bool within(QByteArrayView view, const char* outer, qsizetype outerSize)
{
  if (view.isEmpty())
    return true;

  const std::less_equal<const char*> ordered;
  return ordered(outer, view.data()) && ordered(view.data() + view.size(), outer + outerSize);
}

/**
 * @brief Aborts when a tokenization escapes its bounds: the field count stays inside the scratch
 *        array and every view a field carries points into the line or into the used part of the
 *        path arena.
 */
static void checkFields(const DataModel::LineFields& fields, QByteArrayView line)
{
  if (fields.count < 0 || fields.count > DataModel::kMaxLineFields)
    std::abort();

  const char* arena     = fields.pathArena.data();
  const qsizetype bytes = fields.arenaUsed;
  for (qsizetype i = 0; i < fields.count; ++i) {
    const auto& field = fields.items[static_cast<size_t>(i)];
    for (const auto view : {field.token, field.name, field.value, field.unit})
      if (!within(view, line.data(), line.size()) && !within(view, arena, bytes))
        std::abort();
  }
}

/**
 * @brief Drives Quick Plot's line grammar with one device-chosen line (spec 0131 R3): detection,
 *        then every fixed format a saved project can pin. The grammar promises bounded scratch
 *        and views into the caller's bytes, so both are checked, and a detected format must
 *        tokenize the same line to the same field count, which is what lets a saved project
 *        parse exactly what the live lane showed.
 */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  static const auto s_detected = std::make_unique<DataModel::LineFields>();
  static const auto s_replayed = std::make_unique<DataModel::LineFields>();

  const QByteArrayView line(reinterpret_cast<const char*>(data), static_cast<qsizetype>(size));

  DataModel::LineFormat format;
  if (DataModel::detectLineFormat(line, format, *s_detected)) {
    checkFields(*s_detected, line);
    if (DataModel::tokenizeLine(line, format, *s_replayed) != s_detected->count)
      std::abort();
  }

  for (const char separator : {',', ';', '\t', ' ', '\0'}) {
    for (const bool decimal_comma : {false, true}) {
      DataModel::LineFormat fixed;
      fixed.separator    = separator;
      fixed.decimalComma = decimal_comma;
      (void)DataModel::tokenizeLine(line, fixed, *s_replayed);
      checkFields(*s_replayed, line);
    }
  }

  DataModel::LineFormat json;
  json.kind = DataModel::LineFormatKind::Json;
  (void)DataModel::tokenizeLine(line, json, *s_replayed);
  checkFields(*s_replayed, line);

  return 0;
}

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

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <QByteArray>
#include <QByteArrayView>
#include <QJsonObject>
#include <QList>
#include <QString>

#include "DataModel/Scripting/NativeTemplates/NativeTemplate.h"

/**
 * @brief Spans the allocation-free lane may fill, the width FrameBuilder's own scratch has.
 */
static constexpr qsizetype kSpanCapacity = 128;

/**
 * @brief 16-bit FNV-1a fold of a template id, the key the selector bytes are matched against.
 */
static quint16 idKey(const QString& id)
{
  quint32 hash = 2166136261u;
  for (const char byte : id.toUtf8())
    hash = (hash ^ static_cast<quint8>(byte)) * 16777619u;

  return static_cast<quint16>(hash ^ (hash >> 16));
}

/**
 * @brief Picks the template whose id key is nearest the selector. Keyed on the id instead of the
 *        registry position, so adding or reordering templates leaves existing seeds on the
 *        template they were written for.
 */
static const DataModel::INativeTemplate* pickTemplate(quint16 selector)
{
  static const QList<const DataModel::INativeTemplate*> s_templates =
    DataModel::nativeTemplates() + DataModel::wireLatchNativeTemplates();

  const DataModel::INativeTemplate* best = nullptr;
  quint16 best_distance                  = 0xFFFF;
  for (const auto* candidate : s_templates) {
    if (!candidate)
      continue;

    const quint16 distance = idKey(candidate->id()) ^ selector;
    if (best && distance >= best_distance)
      continue;

    best          = candidate;
    best_distance = distance;
  }

  return best;
}

/**
 * @brief Drives every Built-In parser template with a device-chosen frame (spec 0131 R2): two
 *        selector bytes pick the template, the rest is the frame, and it goes through the binary,
 *        the UTF-8 and the allocation-free entry points in turn, twice, so the state a latching
 *        template keeps between frames is exercised as well. Parameters are the template's own
 *        defaults. The span lane must report -1 or a count inside the scratch it was handed.
 *        An empty frame is skipped: the reader never extracts one and the templates assert on it.
 */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  if (size <= 2)
    return 0;

  const quint16 selector = static_cast<quint16>(data[0] | (data[1] << 8));
  const auto* tmpl       = pickTemplate(selector);
  if (!tmpl)
    return 0;

  QString error;
  const auto parser = tmpl->makeParser(DataModel::nativeTemplateDefaults(*tmpl), error);
  if (!parser)
    return 0;

  const QByteArray frame(reinterpret_cast<const char*>(data + 2), static_cast<qsizetype>(size - 2));

  std::array<QByteArrayView, kSpanCapacity> spans;
  for (int pass = 0; pass < 2; ++pass) {
    (void)parser->parseBinary(frame);
    (void)parser->parseUtf8(frame);

    const qsizetype count = parser->parseSpans(frame, spans.data(), kSpanCapacity);
    if (count < -1 || count > kSpanCapacity)
      std::abort();
  }

  parser->reset();
  (void)parser->parseBinary(frame);
  return 0;
}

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
#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "Core/DataModel/Frame.h"

/**
 * @brief Saves @p frame the way the application does and loads the bytes back into @p out.
 *        Through text, not the in-memory object: a NaN is written as null, and comparing objects
 *        that still hold one would never match.
 */
static QByteArray saveAndReload(const DataModel::Frame& frame, DataModel::Frame& out)
{
  const QByteArray saved =
    QJsonDocument(DataModel::serialize(frame)).toJson(QJsonDocument::Compact);
  if (!DataModel::read(out, QJsonDocument::fromJson(saved).object()))
    std::abort();

  return saved;
}

/**
 * @brief Drives the project reader with a file somebody else wrote (spec 0131 R4). A project is
 *        opened from disk, a download, a drop or an API call, so every field of it is untrusted.
 *        Beyond not crashing, whatever the reader accepts must survive the app's own writer: it
 *        has to load again, and from the first save on, saving and loading must change nothing,
 *        or a project would drift a little on every save. The first save is exempt because the
 *        reader normalizes a foreign file (defaults filled in, empty entries dropped). The saves
 *        are separate statements: as operands of one comparison their order is unspecified, and
 *        GCC ran the later one first, on a frame not yet loaded.
 */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  const QByteArray bytes(reinterpret_cast<const char*>(data), static_cast<qsizetype>(size));
  const auto document = QJsonDocument::fromJson(bytes);
  if (!document.isObject())
    return 0;

  DataModel::Frame first;
  if (!DataModel::read(first, document.object()))
    return 0;

  DataModel::Frame second;
  DataModel::Frame third;
  DataModel::Frame fourth;
  (void)saveAndReload(first, second);
  const QByteArray second_save = saveAndReload(second, third);
  const QByteArray third_save  = saveAndReload(third, fourth);
  if (second_save != third_save)
    std::abort();

  return 0;
}

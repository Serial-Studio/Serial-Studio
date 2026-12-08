/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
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

#include <QByteArray>
#include <QList>
#include <QString>

#include "Core/SerialStudio.h"

namespace IO {

/**
 * @brief Largest Fixed Length frame: half the FrameReader's 1 MiB circular buffer, so a whole
 *        frame always fits with room for the next chunk.
 */
inline constexpr int kMaxFixedFrameLength = 512 * 1024;

/**
 * @brief How a No Delimiters reader cuts a chunk into frames (spec 0132). CanFrames walks the
 *        CAN driver's self-describing records, so a parser sees one bus frame per call however
 *        many the adapter delivered in one read.
 */
enum class RecordFraming : quint8 {
  None,
  CanFrames,
};

/**
 * @brief Plain aggregate carrying all FrameReader configuration parameters.
 */
struct FrameConfig {
  QList<QByteArray> startSequences{QByteArray("/*")};
  QList<QByteArray> finishSequences{QByteArray("*/")};
  QString checksumAlgorithm;
  SerialStudio::OperationMode operationMode   = SerialStudio::QuickPlot;
  SerialStudio::FrameDetection frameDetection = SerialStudio::EndDelimiterOnly;
  int fixedFrameLength                        = 0;
  quint8 headerMask                           = 0;
  quint8 headerValue                          = 0;
  quint8 bodyMask                             = 0;
  quint8 bodyValue                            = 0;
  RecordFraming recordFraming                 = RecordFraming::None;
};

}  // namespace IO

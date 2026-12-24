/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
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

#include <atomic>
#include <QString>
#include <vector>

#include "DataModel/Filters/DatasetFilter.h"

namespace DataModel {

struct Frame;
struct Dataset;

/**
 * @brief The frame lane's filters (spec 0133): one FilterChannel per filtered dataset of the
 *        project template, reached through the slot index build() stamps on the dataset, so
 *        an unfiltered dataset costs its caller one integer compare. Pipeline thread only;
 *        every buffer is allocated in build(), never while filtering.
 */
class DatasetFilterBank {
public:
  /**
   * @brief A dataset whose filter is not running, with the text the Problem Center shows.
   */
  struct Problem {
    int uniqueId;
    QString message;
  };

  DatasetFilterBank();
  DatasetFilterBank(DatasetFilterBank&&)                 = delete;
  DatasetFilterBank(const DatasetFilterBank&)            = delete;
  DatasetFilterBank& operator=(DatasetFilterBank&&)      = delete;
  DatasetFilterBank& operator=(const DatasetFilterBank&) = delete;

  [[nodiscard]] bool empty() const noexcept;
  [[nodiscard]] int failedCount() const noexcept;
  [[nodiscard]] std::vector<Problem> problems() const;

  void reset() noexcept;
  void build(Frame& frame);
  void filter(Dataset& dataset, qint64 timestampMs) noexcept;
  void refilter(Dataset& dataset, qint64 timestampMs) noexcept;
  void repeat(Dataset& dataset, qint64 timestampMs) noexcept;
  void repeatReprocessed(Dataset& dataset, qint64 timestampMs) noexcept;

private:
  /**
   * @brief One filtered dataset: its channel, its identity, the last sample it took, the last
   *        value it produced, the stamp of the last reprocess pass that stepped it, whether
   *        it is counted as failed and whether it took no sample since it last started over.
   */
  struct Slot {
    FilterChannel channel;
    qint64 refilteredMs;
    double input;
    double held;
    int uniqueId;
    bool failed;
    bool fresh;
  };

  void restart(Slot& slot) noexcept;
  void step(Slot& slot, qint64 timestampMs) noexcept;
  void write(Dataset& dataset, double input, double output) noexcept;

  std::vector<Slot> m_slots;
  std::vector<Problem> m_refused;
  std::atomic<int> m_failedCount;
};

}  // namespace DataModel

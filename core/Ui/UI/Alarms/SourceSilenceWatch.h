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

#include <QtGlobal>
#include <vector>

namespace UI::Alarms {

/**
 * @brief The no-data rule (spec 0142): a source with a limit is silent once it has delivered
 *        nothing for longer than that limit while the watch runs. Fed delivery counts pulled at
 *        1 Hz; pure C++, no Qt signals, no clock of its own, so the rule is tabulated in a test.
 */
class SourceSilenceWatch {
public:
  struct Limit {
    int sourceId;
    qint64 limitMs;
  };

  struct Count {
    int sourceId;
    quint64 delivered;
  };

  struct Transition {
    int sourceId;
    bool silent;
  };

  SourceSilenceWatch();

  [[nodiscard]] bool empty() const noexcept;
  [[nodiscard]] bool running() const noexcept;
  [[nodiscard]] bool watches(int sourceId) const noexcept;
  [[nodiscard]] bool silent(int sourceId) const noexcept;

  void configure(const std::vector<Limit>& limits, qint64 nowMs);
  void restart(qint64 nowMs) noexcept;
  void stop() noexcept;
  [[nodiscard]] std::vector<Transition> sample(qint64 nowMs, const std::vector<Count>& counts);

private:
  struct Row {
    int sourceId;
    bool seeded;
    bool silent;
    qint64 limitMs;
    qint64 sinceMs;
    quint64 lastCount;
  };

  [[nodiscard]] const Row* find(int sourceId) const noexcept;

  bool m_running;
  std::vector<Row> m_rows;
};

}  // namespace UI::Alarms

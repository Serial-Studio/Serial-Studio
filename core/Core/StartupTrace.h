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
#include <QString>

/**
 * @file StartupTrace.h
 * @brief Where the time of one launch goes (spec 0137): named stages timed from main() to the
 *        first window frame, and a watchdog that saves a report while a start is still stuck.
 *        The state is file-scope, never a singleton, so a stage may be opened from any
 *        constructor, including the ones that run ahead of the pinned construction order. Only
 *        the thread that called begin() records; anywhere else, and once the start has finished,
 *        opening a stage costs one atomic load.
 */

namespace Core::StartupTrace {

/**
 * @brief One recorded stage as a reader sees it: its nesting depth, where it started and how long
 *        it took, in total and without the stages nested inside it.
 */
struct Stage {
  int depth         = 0;
  bool open         = false;
  qint64 selfMs     = 0;
  qint64 offsetMs   = 0;
  qint64 durationMs = 0;
  QString name;
};

/**
 * @brief How the start went: whether it finished, whether it passed the threshold, the stage that
 *        spent the most time outside its nested stages, and the report file if one was written.
 *        The slowest stage is left empty for a start that finished under the threshold.
 */
struct Summary {
  bool slow        = false;
  bool finished    = false;
  qint64 totalMs   = 0;
  qint64 slowestMs = 0;
  QString reportPath;
  QString slowestStage;
};

/**
 * @brief When the watchdog reports and where; a launch takes defaultOptions(), a test names its
 *        own folder and a short threshold.
 */
struct Options {
  bool captureSample = true;
  qint64 thresholdMs = 10000;
  QString reportFolder;
};

/**
 * @brief Opens a stage that lasts as long as the object, nested under whatever stage is open.
 *        The name is kept by pointer, here and in step(): pass a string literal.
 */
class Scope {
public:
  explicit Scope(const char* name) noexcept;
  ~Scope();

  Scope(Scope&&)                 = delete;
  Scope(const Scope&)            = delete;
  Scope& operator=(Scope&&)      = delete;
  Scope& operator=(const Scope&) = delete;

private:
  int m_index;
  int m_generation;
};

[[nodiscard]] Options defaultOptions();
void begin(const Options& options);
void step(const char* name) noexcept;
void finish();
void finishAtOpenStep();
void cancel();
[[nodiscard]] bool running() noexcept;
[[nodiscard]] Summary summary();
[[nodiscard]] QList<Stage> stages();
}  // namespace Core::StartupTrace

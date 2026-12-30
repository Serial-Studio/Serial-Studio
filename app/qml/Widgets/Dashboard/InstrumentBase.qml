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

import QtQuick

//
// The model-agnostic half of an instrument widget (spec 0075 G5): theme chrome stops and tick
// math. Everything that reads the widget's model stays in the instrument that derives from this.
//
Item {
  id: root

  //
  // Dial face base: the theme's instrument rule when it has one, else the widget base
  //
  readonly property var instrumentRule: Cpp_ThemeManager.styles["instrument"]
  readonly property color faceBase: root.instrumentRule && root.instrumentRule.face
                                    ? root.instrumentRule.face
                                    : Cpp_ThemeManager.colors["widget_base"]

  //
  // Theme-aware chrome stops that adapt lighten/darken amounts to widget_base luminance
  //
  readonly property bool darkBg: {
    const c = Cpp_ThemeManager.colors["widget_base"]
    return (0.299 * c.r + 0.587 * c.g + 0.114 * c.b) < 0.5
  }
  readonly property color chromeTop: Qt.lighter(Cpp_ThemeManager.colors["widget_base"], darkBg ? 2.0 : 1.30)
  readonly property color chromeMid: Cpp_ThemeManager.colors["widget_base"]
  readonly property color chromeBot: Qt.darker(Cpp_ThemeManager.colors["widget_base"], darkBg ? 1.05 : 1.18)

  //
  // Most major ticks an instrument draws. The range and the count can come from a device
  // declaration or a project file, so neither tick loop below runs past this.
  //
  readonly property int maxTicks: 100

  //
  // Evenly spaced tick values across the range, endpoints included.
  //
  function evenTickValues(minV, maxV, n) {
    if (!(n >= 2) || !(minV < maxV) || !isFinite(maxV - minV)) return [minV, maxV]
    const count = Math.min(Math.floor(n), root.maxTicks)
    const ticks = []
    const step = (maxV - minV) / (count - 1)
    for (let i = 0; i < count; i++)
      ticks.push(minV + step * i)

    return ticks
  }

  //
  // Ticks snapped to a 1/2/5 decade step. The loop counts steps instead of adding them: a step
  // below the precision of the values would never move a running sum forward.
  //
  function niceTickValues(minV, maxV, target) {
    if (!(minV < maxV) || !(target >= 2)) return [minV, maxV]
    const range = maxV - minV
    const roughStep = range / Math.max(1, target - 1)
    const mag = Math.pow(10, Math.floor(Math.log10(roughStep)))
    const norm = roughStep / mag
    let niceStep
    if (norm < 1.5) niceStep = 1 * mag
    else if (norm < 3) niceStep = 2 * mag
    else if (norm < 7) niceStep = 5 * mag
    else niceStep = 10 * mag
    const startNice = Math.ceil(minV / niceStep) * niceStep
    const endNice = Math.floor(maxV / niceStep) * niceStep
    const steps = Math.floor((endNice - startNice) / niceStep + 0.0001)
    if (!(niceStep > 0) || !(steps >= 0) || steps >= root.maxTicks) return [minV, maxV]
    const ticks = []
    for (let i = 0; i <= steps; i++) {
      const v = startNice + i * niceStep
      const tick = Math.round(v * 1e6) / 1e6
      if (v >= minV - 0.0001 && v <= maxV + 0.0001 && tick !== ticks[ticks.length - 1])
        ticks.push(tick)
    }
    return ticks.length > 0 ? ticks : [minV, maxV]
  }
}

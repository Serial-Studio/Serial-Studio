/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include <QVariant>

#include "Core/DataModel/Frame.h"

class QStandardItemModel;

namespace DataModel {

/**
 * @brief Number of joystick slots the Joystick row offers. The model accepts more
 *        (kMaxJoystickSlot); four is what fits a combo box and a desk.
 */
inline constexpr int kJoystickSlotChoices = 4;

/**
 * @brief Appends an output widget's Joystick rows to its property form (spec 0140 R3): which
 *        joystick, which input, and the options that input takes. A text field gets none, and
 *        an unbound control shows the Joystick row alone. Lives beside EditorForms because that
 *        translation unit is at its length limit.
 */
void appendOutputJoystickRows(QStandardItemModel* model, const OutputWidget& widget);

/**
 * @brief What the Standard layout's axes or buttons are called on screen, in input order, for
 *        the form's list and for the Joysticks window (spec 0148 R7, R10). A, B, X and Y name
 *        positions here, since the letters printed on a pad differ from maker to maker.
 */
[[nodiscard]] QStringList joystickStandardTitles(JoystickInput input);

/**
 * @brief True when @p parameter is one of the Joystick rows.
 */
[[nodiscard]] bool isOutputJoystickField(int parameter);

/**
 * @brief True when changing @p parameter changes which Joystick rows the form shows, so the
 *        form has to be rebuilt.
 */
[[nodiscard]] bool outputJoystickFieldReshapesForm(int parameter);

/**
 * @brief Applies one Joystick row's @p value to @p widget and normalizes the binding. Pure
 *        field mutation: the caller commits the control through the project model, which is
 *        what puts the edit in the undo history.
 */
void applyOutputJoystickField(int parameter, const QVariant& value, OutputWidget& widget);

}  // namespace DataModel

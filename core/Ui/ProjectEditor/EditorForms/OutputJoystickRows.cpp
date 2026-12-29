/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include "ProjectEditor/EditorForms/OutputJoystickRows.h"

#include <QCoreApplication>
#include <QStandardItemModel>

#include "Core/IconRegistry.h"
#include "Core/SerialStudio.h"
#include "Core/Services.h"
#include "Core/SSAssert.h"
#include "ProjectEditor/ProjectEditor.h"
#include "ProjectEditor/ProjectEditorItemIds.h"

using enum DataModel::ProjectEditor::CustomRoles;
using enum DataModel::ProjectEditor::EditorWidget;

//--------------------------------------------------------------------------------------------------
// Row builders
//--------------------------------------------------------------------------------------------------

/**
 * @brief Translates @p text in the Project Editor's context, where every form string lives.
 */
[[nodiscard]] static QString editorTr(const char* text)
{
  return QCoreApplication::translate("DataModel::ProjectEditor", text);
}

/**
 * @brief Appends one editable row of the given widget kind.
 */
static void appendJoystickRow(QStandardItemModel* model,
                              const int widgetType,
                              const QVariant& value,
                              const int parameter,
                              const QString& name,
                              const QString& description)
{
  SS_ASSERT(model != nullptr, return);
  SS_ASSERT_LOG(!name.isEmpty());

  auto* item = new QStandardItem();
  item->setEditable(true);
  item->setData(true, Active);
  item->setData(widgetType, WidgetType);
  item->setData(value, EditableValue);
  item->setData(parameter, ParameterType);
  item->setData(name, ParameterName);
  item->setData(description, ParameterDescription);
  model->appendRow(item);
}

/**
 * @brief Appends a combo-box row whose value is an index into @p choices.
 */
static void appendComboRow(QStandardItemModel* model,
                           const QStringList& choices,
                           const int index,
                           const int parameter,
                           const QString& name,
                           const QString& description)
{
  SS_ASSERT(model != nullptr, return);
  SS_ASSERT_LOG(!choices.isEmpty());

  auto* item = new QStandardItem();
  item->setEditable(true);
  item->setData(true, Active);
  item->setData(ComboBox, WidgetType);
  item->setData(choices, ComboBoxData);
  item->setData(qBound(0, index, static_cast<int>(choices.size()) - 1), EditableValue);
  item->setData(parameter, ParameterType);
  item->setData(name, ParameterName);
  item->setData(description, ParameterDescription);
  model->appendRow(item);
}

/**
 * @brief Appends a whole-number row bounded to @p low .. @p high.
 */
static void appendIntRow(QStandardItemModel* model,
                         const int value,
                         const int low,
                         const int high,
                         const int parameter,
                         const QString& name,
                         const QString& description)
{
  SS_ASSERT(model != nullptr, return);
  SS_ASSERT_LOG(low <= high);

  auto* item = new QStandardItem();
  item->setEditable(true);
  item->setData(true, Active);
  item->setData(IntField, WidgetType);
  item->setData(low, MinValue);
  item->setData(high, MaxValue);
  item->setData(qBound(low, value, high), EditableValue);
  item->setData(parameter, ParameterType);
  item->setData(name, ParameterName);
  item->setData(description, ParameterDescription);
  model->appendRow(item);
}

/**
 * @brief True when the control takes an axis binding: it has a range for the stick to move in.
 */
[[nodiscard]] static bool takesAxis(const DataModel::OutputWidget& widget)
{
  SS_ASSERT_LOG(widget.type <= DataModel::OutputWidgetType::Knob);
  return widget.type == DataModel::OutputWidgetType::Slider
      || widget.type == DataModel::OutputWidgetType::Knob;
}

/**
 * @brief True when Hold means something for the control: it has a latch to hold, and it is not
 *        an emergency stop, which a joystick button may engage but never release.
 */
[[nodiscard]] static bool takesHold(const DataModel::OutputWidget& widget)
{
  SS_ASSERT_LOG(widget.type <= DataModel::OutputWidgetType::Knob);
  if (widget.style == DataModel::OutputWidgetStyle::EmergencyStop)
    return false;

  return widget.type == DataModel::OutputWidgetType::Toggle
      || (widget.type == DataModel::OutputWidgetType::Button && widget.checkable);
}

/**
 * @brief Appends the row that says which input drives the control: a list of names for a
 *        Standard binding, a number for a Device one, where only the device knows what its
 *        numbers are.
 */
static void appendInputRow(QStandardItemModel* model,
                           const DataModel::JoystickBinding& b,
                           const QString& name,
                           const QString& description)
{
  SS_ASSERT(model != nullptr, return);
  SS_ASSERT_LOG(b.input != DataModel::JoystickInput::None);

  if (b.layout == DataModel::JoystickLayout::Standard) {
    appendComboRow(model,
                   DataModel::joystickStandardTitles(b.input),
                   b.index,
                   kOutputWidget_JoystickIndex,
                   name,
                   editorTr("The stick, trigger or button, by what it is on a standard gamepad"));
    return;
  }

  appendIntRow(model,
               b.index,
               0,
               DataModel::kMaxJoystickInputIndex,
               kOutputWidget_JoystickIndex,
               name,
               description);
}

/**
 * @brief Appends the rows of an axis binding: which axis, how it moves the value, and how the
 *        stick is read. A Standard axis has no Rests At row: a stick rests at its centre and a
 *        trigger at one end, and the binding already knows which it is.
 */
static void appendAxisRows(QStandardItemModel* model, const DataModel::JoystickBinding& b)
{
  SS_ASSERT(model != nullptr, return);
  SS_ASSERT_LOG(b.input == DataModel::JoystickInput::Axis);

  const bool rate = b.mode == DataModel::JoystickAxisMode::Rate;
  appendInputRow(model,
                 b,
                 editorTr("Axis"),
                 editorTr("Axis number, as the Joysticks window shows it when you move the stick"));
  appendComboRow(model,
                 {editorTr("Position"), editorTr("Rate")},
                 static_cast<int>(b.mode),
                 kOutputWidget_JoystickMode,
                 editorTr("Mode"),
                 editorTr("Position follows the stick across Min to Max. Rate moves the value "
                          "while the stick is pushed and holds it when the stick is released."));
  if (b.layout == DataModel::JoystickLayout::Device)
    appendComboRow(model,
                   {editorTr("Center (stick)"), editorTr("One End (trigger)")},
                   static_cast<int>(b.rest),
                   kOutputWidget_JoystickRest,
                   editorTr("Rests At"),
                   editorTr("Where the axis sits when nobody touches it"));

  appendJoystickRow(model,
                    CheckBox,
                    b.invert,
                    kOutputWidget_JoystickInvert,
                    editorTr("Invert"),
                    editorTr("Reverses the direction of the axis"));
  appendIntRow(model,
               qRound(b.deadzone * 100.0),
               0,
               qRound(DataModel::kMaxJoystickDeadzone * 100.0),
               kOutputWidget_JoystickDeadzone,
               editorTr("Dead Zone (%)"),
               editorTr("Travel around the rest position that is ignored, so a stick that "
                        "does not return exactly to rest sends nothing"));
  if (rate)
    appendJoystickRow(model,
                      FloatField,
                      b.speed,
                      kOutputWidget_JoystickSpeed,
                      editorTr("Speed"),
                      editorTr("How fast the value moves with the stick fully pushed, in units per "
                               "second"));
}

/**
 * @brief Appends the rows of a button or hat binding. Hold is offered only where there is a
 *        latch for it to hold.
 */
static void appendButtonRows(QStandardItemModel* model, const DataModel::OutputWidget& widget)
{
  SS_ASSERT(model != nullptr, return);
  SS_ASSERT_LOG(widget.joystick.input != DataModel::JoystickInput::Axis);

  const auto& b      = widget.joystick;
  const bool device  = b.layout == DataModel::JoystickLayout::Device;
  const bool hat     = b.input == DataModel::JoystickInput::Hat;
  const int inputRow = hat ? 1 + static_cast<int>(b.direction) : 0;
  if (device)
    appendComboRow(model,
                   {editorTr("Button"),
                    editorTr("Hat Up"),
                    editorTr("Hat Right"),
                    editorTr("Hat Down"),
                    editorTr("Hat Left")},
                   inputRow,
                   kOutputWidget_JoystickInput,
                   editorTr("Input"),
                   editorTr("A button, or one direction of a hat (D-pad)"));

  appendInputRow(model,
                 b,
                 device ? editorTr("Number") : editorTr("Button"),
                 editorTr("Button or hat number, as the Joysticks window shows it when you "
                          "press it"));
  if (takesHold(widget))
    appendJoystickRow(
      model,
      CheckBox,
      b.hold,
      kOutputWidget_JoystickHold,
      editorTr("Hold"),
      editorTr("On while the button is held and off when it is released, instead of "
               "switching on each press"));
}

//--------------------------------------------------------------------------------------------------
// Standard layout titles
//--------------------------------------------------------------------------------------------------

/**
 * @brief The Standard layout's buttons, in input order.
 */
[[nodiscard]] static QStringList standardButtonTitles()
{
  QStringList titles{editorTr("A (Bottom)"),
                     editorTr("B (Right)"),
                     editorTr("X (Left)"),
                     editorTr("Y (Top)"),
                     editorTr("Back"),
                     editorTr("Guide"),
                     editorTr("Start"),
                     editorTr("Left Stick Click"),
                     editorTr("Right Stick Click"),
                     editorTr("Left Shoulder"),
                     editorTr("Right Shoulder"),
                     editorTr("D-pad Up"),
                     editorTr("D-pad Down"),
                     editorTr("D-pad Left"),
                     editorTr("D-pad Right"),
                     editorTr("Extra 1"),
                     editorTr("Right Paddle 1"),
                     editorTr("Left Paddle 1"),
                     editorTr("Right Paddle 2"),
                     editorTr("Left Paddle 2"),
                     editorTr("Touchpad"),
                     editorTr("Extra 2"),
                     editorTr("Extra 3"),
                     editorTr("Extra 4"),
                     editorTr("Extra 5"),
                     editorTr("Extra 6")};

  SS_ASSERT_LOG(titles.size() == DataModel::kJoystickStandardButtons);
  SS_ASSERT_LOG(!titles.constFirst().isEmpty());
  return titles;
}

/**
 * @brief The titles of the Standard layout's axes or buttons; empty for a hat, which the
 *        layout does not have.
 */
QStringList DataModel::joystickStandardTitles(const JoystickInput input)
{
  SS_ASSERT_LOG(input <= JoystickInput::Hat);
  SS_ASSERT_LOG(input != JoystickInput::None);

  if (input == JoystickInput::Button)
    return standardButtonTitles();

  if (input != JoystickInput::Axis)
    return QStringList();

  return {editorTr("Left Stick X"),
          editorTr("Left Stick Y"),
          editorTr("Right Stick X"),
          editorTr("Right Stick Y"),
          editorTr("Left Trigger"),
          editorTr("Right Trigger")};
}

//--------------------------------------------------------------------------------------------------
// Rows
//--------------------------------------------------------------------------------------------------

/**
 * @brief Appends the Joystick section. An unbound control shows the Joystick row alone, so the
 *        form stays short for the many controls nobody drives with a stick.
 */
void DataModel::appendOutputJoystickRows(QStandardItemModel* model, const OutputWidget& widget)
{
  SS_ASSERT(model != nullptr, return);
  SS_ASSERT_LOG(widget.type <= OutputWidgetType::Knob);

  if (widget.type == OutputWidgetType::TextField)
    return;

  auto& registry = Core::services().iconRegistry;
  auto* header   = new QStandardItem();
  header->setData(true, Active);
  header->setData(SectionHeader, WidgetType);
  header->setData(editorTr("Joystick"), PlaceholderValue);
  header->setData(registry.icon(QStringLiteral("editor"), QStringLiteral("output-range"), 16),
                  ParameterIcon);
  model->appendRow(header);

  const auto& b    = widget.joystick;
  const bool bound = joystickBound(b);
  QStringList choices{editorTr("None")};
  const int shown = qMax(kJoystickSlotChoices, bound ? b.slot + 1 : 0);
  for (int i = 1; i <= shown; ++i)
    choices.append(editorTr("Joystick %1").arg(i));

  appendComboRow(model,
                 choices,
                 bound ? b.slot + 1 : 0,
                 kOutputWidget_JoystickSlot,
                 editorTr("Joystick"),
                 editorTr("The joystick that drives this control. Joysticks are numbered in "
                          "the Joysticks window."));
  if (!bound)
    return;

  appendComboRow(model,
                 {editorTr("This Joystick Only"), editorTr("Standard Gamepad")},
                 static_cast<int>(b.layout),
                 kOutputWidget_JoystickLayout,
                 editorTr("Layout"),
                 editorTr("Standard Gamepad names the stick or button, so the binding works "
                          "with any gamepad on any computer. This Joystick Only uses the "
                          "numbers of one joystick on this operating system."));
  if (takesAxis(widget))
    appendAxisRows(model, b);
  else
    appendButtonRows(model, widget);
}

//--------------------------------------------------------------------------------------------------
// Commit
//--------------------------------------------------------------------------------------------------

/**
 * @brief True for the ids of the Joystick rows, which are contiguous in OutputWidgetItem.
 */
bool DataModel::isOutputJoystickField(const int parameter)
{
  return parameter >= kOutputWidget_JoystickSlot && parameter <= kOutputWidget_JoystickHold;
}

/**
 * @brief Choosing a joystick shows or hides the binding's rows, the layout swaps numbers for
 *        names, and the mode shows or hides Speed.
 */
bool DataModel::outputJoystickFieldReshapesForm(const int parameter)
{
  return parameter == kOutputWidget_JoystickSlot || parameter == kOutputWidget_JoystickLayout
      || parameter == kOutputWidget_JoystickMode;
}

/**
 * @brief Switches a binding to @p layout. The input number starts over at the first input,
 *        because a number of one layout says nothing about the other, and so does where that
 *        axis rested; a hat becomes a button, since the Standard layout has no hat.
 */
static void applyLayoutChoice(const DataModel::JoystickLayout layout, DataModel::JoystickBinding& b)
{
  SS_ASSERT_LOG(layout <= DataModel::JoystickLayout::Standard);
  SS_ASSERT_LOG(b.input != DataModel::JoystickInput::None);

  if (b.layout == layout)
    return;

  b.layout = layout;
  b.index  = 0;
  b.rest   = DataModel::JoystickAxisRest::Centre;
  if (b.input == DataModel::JoystickInput::Hat)
    b.input = DataModel::JoystickInput::Button;
}

/**
 * @brief Applies one row. Picking a joystick on an unbound control binds the input kind the
 *        control takes; picking None clears the whole binding, options included.
 */
void DataModel::applyOutputJoystickField(const int parameter,
                                         const QVariant& value,
                                         OutputWidget& widget)
{
  SS_ASSERT(isOutputJoystickField(parameter), return);
  SS_ASSERT_LOG(widget.type <= OutputWidgetType::Knob);

  auto& b = widget.joystick;
  switch (parameter) {
    case kOutputWidget_JoystickSlot:
      if (value.toInt() <= 0) {
        b = JoystickBinding();
        break;
      }

      if (!joystickBound(b))
        b.input = takesAxis(widget) ? JoystickInput::Axis : JoystickInput::Button;

      b.slot = value.toInt() - 1;
      break;
    case kOutputWidget_JoystickLayout:
      applyLayoutChoice(value.toInt() == 1 ? JoystickLayout::Standard : JoystickLayout::Device, b);
      break;
    case kOutputWidget_JoystickInput:
      b.input     = value.toInt() <= 0 ? JoystickInput::Button : JoystickInput::Hat;
      b.direction = static_cast<JoystickHatDirection>(qBound(0, value.toInt() - 1, 3));
      break;
    case kOutputWidget_JoystickIndex:
      b.index = value.toInt();
      break;
    case kOutputWidget_JoystickMode:
      b.mode = value.toInt() == 1 ? JoystickAxisMode::Rate : JoystickAxisMode::Position;
      break;
    case kOutputWidget_JoystickRest:
      b.rest = value.toInt() == 1 ? JoystickAxisRest::End : JoystickAxisRest::Centre;
      break;
    case kOutputWidget_JoystickInvert:
      b.invert = value.toBool();
      break;
    case kOutputWidget_JoystickDeadzone:
      b.deadzone = value.toInt() * 0.01;
      break;
    case kOutputWidget_JoystickSpeed:
      b.speed = SerialStudio::toDouble(value);
      break;
    default:
      b.hold = value.toBool();
      break;
  }

  normalize(b);
  if (!joystickBindingFits(b, widget.type))
    b = JoystickBinding();
}

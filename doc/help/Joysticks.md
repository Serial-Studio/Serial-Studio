# Joysticks (Pro)

You have a cart with two motors and a dashboard with two sliders, one per motor. Dragging two sliders with one mouse is no way to drive. Plug in a gamepad, bind its left stick to one slider and its right stick to the other, and the sticks move the sliders for you. Whatever a slider sends when you drag it, it sends when the stick moves it.

A joystick drives [output controls](Output-Controls.md): sliders, knobs, buttons and toggles. It works the control on the dashboard and never talks to the device on its own, so the control's range, its transmit function and its send rate all still apply.

To drive your first control:

1. Build the control and check that it works with the mouse. See [Output Controls](Output-Controls.md).
2. Plug in the joystick and click **Joysticks** in the toolbar (or run it from the command palette).
3. In the **Controls** list, click **Learn** next to the control, then move the stick or press the button you want.
4. Connect to your device and turn on **Joystick Control** at the bottom of the window.

Joysticks are a Pro feature. They work with a license or during the 14-day trial that starts at first launch; see [Pro vs Free](Pro-vs-Free.md).

> **Give the device its own timeout.** If Serial Studio is closed by force, the computer sleeps or the cable drops, the last value sent stays with the device. Firmware that moves a motor should stop it when no command has arrived for a short time.

## The Joysticks window

The window has three parts.

**Joysticks** lists every joystick and gamepad that is plugged in. It updates when you plug one in or pull one out.

- The checkbox turns a joystick off. A joystick that is off is ignored completely.
- The list on the right gives the joystick a number, **Joystick 1** to **Joystick 4**. A binding names a number, not a model, so you can swap one gamepad for another without touching the project. Giving a joystick a number that is taken swaps the two.

Both choices are remembered on this computer for that joystick. They survive a restart and a different USB port. Two joysticks of the same model are told apart by the order they were plugged in.

**Live Input** shows the selected joystick: its name, the type of device with its USB vendor and product ids, its joystick number and its **Layout**. Below that is one tile per button, lit while the button is pressed, and one per trigger, filling as you squeeze it. Each stick gets a round plot: the circle is the stick's full travel, the small ring in the middle is the default dead zone, and the dot is where the stick stands now. A stick that rests outside the ring needs a larger dead zone. Press a button to find out what it is called.

**Controls** lists every slider, knob, button and toggle in the project, what drives it, and whether it would respond right now:

| Status | Meaning |
|--------|---------|
| Ready | Bound, joystick present, control on the dashboard. Turn on Joystick Control to drive it. |
| Active | Joystick Control is on and the joystick drives this control. |
| No joystick in slot N | Nothing plugged in has that number, or the joystick is turned off. |
| Not on the dashboard | The control is not showing. Connect, and make sure its Output Panel is on the dashboard. |
| Needs a standard gamepad | The binding names a gamepad input, and the joystick with that number is not a standard gamepad. |
| Made for another joystick | The binding holds one joystick's own input number, and the joystick with that number is a standard gamepad. Use **Learn** again. |

**Learn** binds the control to the next stick you move or button you press. It turns Joystick Control off first, so teaching a button does not fire it; turn control back on when you are done. The button next to it removes the binding. A text field cannot be bound.

## Standard gamepads and other joysticks

Every joystick has one of two layouts, and Live Input shows which.

A **Standard gamepad** is a controller Serial Studio recognizes: Xbox, PlayStation and Nintendo controllers and most pads shaped like them. Its sticks, triggers and buttons are known by name, and a binding saves the name. In the project file a control bound to the D-pad reads `"layout": "standard", "control": "dpup"`. The same project then drives the same physical button on Windows, macOS and Linux, and with a different gamepad in that joystick number. The D-pad is four buttons, and the four face buttons are named by position: **A (Bottom)**, **B (Right)**, **X (Left)** and **Y (Top)**, whatever is printed on them.

Any other device is **This joystick only**: a flight stick, a throttle, a wheel, or a gamepad Serial Studio does not recognize. It has no standard layout, so its axes, buttons and hats are numbered the way its driver numbers them, and a binding saves the number. Those numbers belong to that joystick on that operating system. The project still opens anywhere, but on another computer, or with another joystick, expect to use **Learn** again.

A binding only acts on a joystick of the layout it was made for. A number saved from a flight stick is never tried on a gamepad that happens to have a button with the same number, because the control might be an emergency stop. The control does nothing and its **Status** says why.

If your gamepad shows up as **This joystick only**, the joystick library does not know its layout. It reads extra layouts from the `SDL_GAMECONTROLLERCONFIG` environment variable, in the SDL mapping format, when Serial Studio starts.

## Turning joystick control on

Joysticks move nothing until **Joystick Control** is on. It is off every time Serial Studio starts and it turns itself off whenever the device disconnects, so reconnecting never resumes control by surprise. It can only be turned on while a device is connected.

There are two ways to switch it:

- The **Joystick Control** switch at the top of the Joysticks window.
- **Ctrl+Shift+J**.

A stick that is already pushed over when you turn control on does nothing until it moves. Joysticks keep driving while another window has the focus.

### Turning it on when the project connects

A project you drive with a joystick every time can turn Joystick Control on for you. In the Project Editor, open the project's settings and switch on **Joystick Control on Connect**. The setting is saved in the project file.

From then on, clicking **Connect** turns Joystick Control on, and a notification says so. Before that happens the first time, Serial Studio asks you to confirm the joystick:

1. Connect. A message says Joystick Control is off and offers to open the Joysticks window.
2. Check that the joystick listed there is the one in your hands.
3. Turn on **Joystick Control** yourself, once.

That confirms the joystick for this project on this computer. A line under the switch tells you whether the project still waits for that step.

Serial Studio asks again when a different joystick has the number the project uses. The joystick is known by its name, so another gamepad of the same model counts as the same one, and a gamepad of another model does not. If a different joystick is plugged in while control is on, control turns off and the controls go back to rest.

Some connections never turn control on:

- One started by an API client or by a script. Only your own click on **Connect** counts.
- One in a project with no control bound to a joystick, or with no joystick plugged in.

When the device drops the link and comes back by itself, Serial Studio sends the rest value to each **Position** and **Hold** control and then turns control back on, as long as the same joystick is still there. If you disconnected yourself, the next connect is decided as any other.

## Sticks and triggers

A slider or a knob takes an axis. Its options are on the control's page in the Project Editor, under **Joystick**:

| Option | What it does |
|--------|--------------|
| Joystick | Which joystick number drives the control, or **None**. |
| Layout | **Standard Gamepad** or **This Joystick Only**. Learn sets it from the joystick you used. Changing it by hand starts the binding over at the first input. |
| Axis | For a standard gamepad, the stick axis or trigger by name, from **Left Stick X** to **Right Trigger**. Otherwise the axis number, as Live Input shows it. |
| Mode | **Position** or **Rate**, described below. |
| Rests At | **Center (stick)** for a stick that springs back to the middle, **One End (trigger)** for a trigger that springs back to one end. Not shown for a standard gamepad, where a trigger is already known to be one. |
| Invert | Reverses the direction. |
| Dead Zone (%) | Travel around the rest position that is ignored, 0 to 50. The default is 10. |
| Speed | Rate mode only: how fast the value moves at full stick, in units per second. |

**Position** makes the control follow the stick. A stick covers the control's range from **Min** to **Max**, with the stick's center on the middle of the range. A trigger gives **Min** when released and **Max** when fully pressed. Let go and the control goes back to where the stick rests. Use it for a throttle or a steering angle.

**Rate** makes the stick push the value. Hold the stick over and the value climbs at up to **Speed** units per second; let go and it stays where it is. It stops at **Min** and **Max**. Use it for an arm joint, where the joint should hold its angle when you release the stick.

The dead zone matters most in Rate mode. A worn stick that rests slightly off center would otherwise creep the value all day.

## Buttons and hats

A button or a toggle takes a joystick button, or one direction of a hat (the D-pad). Under **Joystick** on the control's page:

| Option | What it does |
|--------|--------------|
| Joystick | Which joystick number drives the control, or **None**. |
| Layout | **Standard Gamepad** or **This Joystick Only**, as for an axis. |
| Button | Standard gamepad only: the button by name, the four D-pad directions included. |
| Input | This joystick only: **Button**, or **Hat Up**, **Hat Right**, **Hat Down** or **Hat Left**. |
| Number | This joystick only: the button or hat number, as Live Input shows it. |
| Hold | On while the button is held, off when it is released. Offered for a toggle and a latching button. |

What a press does depends on the control:

- A plain Button sends once per press, as a click does.
- A Toggle, or a Button with **Toggle Button** enabled, flips on each press. With **Hold** it is on only while you hold the button.
- An **Emergency Stop** button is engaged by a press and is never released from the joystick. Release it on the dashboard.

## When a joystick goes away

Serial Studio puts a control back to rest when the joystick that was holding it stops driving it. That happens when:

- The joystick is unplugged or turned off in the Joysticks window.
- Joystick Control is turned off, by you or by a disconnect.
- The control leaves the dashboard.
- Serial Studio is closed.

A **Position** control is sent its **Initial Value**. A **Hold** control is switched off. A **Rate** control and a control you flipped with a press keep the value you left them at, since you did not let go of anything. Only controls the joystick has moved since control was turned on are touched.

When a joystick is unplugged while control is on, a notification names it and the controls that were sent to rest.

## Rumble

**Test Rumble** in the Joysticks window shakes the selected joystick for a moment. It works whether or not Joystick Control is on, and does nothing on a joystick that has no rumble motor.

A script or an API client shakes a joystick with the `joysticks.rumble` command, for example when a limit is reached. From a project script:

```javascript
apiCall("joysticks.rumble", { slot: 0, strength: 0.8, durationMs: 250 });
```

`slot` 0 is Joystick 1. The command has these limits:

- It works only while Joystick Control is on, so nothing shakes a joystick you have not switched on.
- `strength` is held between 0 and 1. A strength of 0 stops a rumble that is playing.
- One request lasts at most 2 seconds.
- Each joystick takes one request every 50 ms. A request that comes sooner is dropped, and the reply says `sent: false`.

Turning Joystick Control off stops a rumble a command started.

## What stays the same

A joystick works the control exactly as your hand does:

- A value outside **Min** to **Max** is never sent, and a control with a **Step** sends stepped values.
- Each control sends at most 20 times per second. A fast stick movement is thinned to that rate and the last position is always sent.
- The transmit function runs for every value, so the bytes on the wire are the ones you see when you drag the control.
- The control on the dashboard moves, so you can see what the joystick is doing.

## Troubleshooting

**The joystick is not in the list.** Unplug it and plug it back in with the Joysticks window open. A wireless gamepad has to be paired with the computer first. On Linux, your user needs permission to read input devices.

**The control does not move.** Read its **Status** in the Controls list. Then check that Joystick Control is on and that the joystick's checkbox is ticked.

**The control moves on screen but the device does nothing.** The joystick is doing its part. Test the control with the mouse and see [Output Controls](Output-Controls.md).

**The value creeps in Rate mode.** Raise **Dead Zone (%)**.

**A trigger sits in the middle of the range.** This happens with a joystick that is not a standard gamepad, where Learn cannot always tell a trigger from a stick. Set **Rests At** to **One End (trigger)** on the control's page.

**The status says "Needs a standard gamepad" or "Made for another joystick".** The joystick with that number is not the kind the binding was made for. Give the right joystick that number in the **Joysticks** list, or click **Learn** and bind the control again with the joystick you have.

**The same gamepad is also the device I read data from.** A gamepad read through the [HID driver](Drivers-HID.md) is telemetry. This page is about using one to send commands. Both can be open at once.

## See Also

- [Output Controls](Output-Controls.md): the controls a joystick drives, and their transmit functions.
- [Project Editor](Project-Editor.md): where a control's joystick options live.
- [Operator Deployments](Operator-Deployments.md): operators can open the Joysticks window and turn control on, but cannot change bindings.
- [Pro vs Free](Pro-vs-Free.md): what the license and the trial cover.

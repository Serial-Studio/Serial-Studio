# Actions

## Overview

Say your sketch reads a line from `Serial` and resets itself when it sees `RST`. In a serial monitor you'd type `RST` and press Enter every time. With an action, that command is a button on the dashboard.

```cpp
void loop() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    if (cmd == "RST") resetDevice();
  }
}
```

To make the button, create an action with these fields in the Project Editor:

| Property             | Value           |
|----------------------|-----------------|
| Action Title         | Reset Device    |
| Transmit Data        | `RST`           |
| End-of-Line Sequence | New Line (`\n`) |

The **Reset Device** button sits in a strip above the dashboard widgets. Once you connect it becomes clickable, and a click sends the four bytes `52 53 54 0A` (the letters R, S, T, then a newline), so you no longer type `RST` and Enter on every reset. The steps are under [Creating an action](#creating-an-action).

Actions are available in the free edition. An action belongs to a project file, so you need to open or create a project first (see [Project Editor](Project-Editor.md)). If you want continuous controls such as sliders and knobs, or custom JavaScript transmit functions, see [Output Controls](Output-Controls.md): a Pro feature, available with a license or during the 14-day trial.

## Creating an action

1. Open or create a project, then open the Project Editor (toolbar wrench icon).
2. Click **Action** in the Project Editor toolbar (in the Output section).
3. Select the new action in the project tree. Its properties open in the panel on the right. Rename it in **Action Title**.

## Action properties

### General information

**Action Title** is the label on the dashboard button (for example "Reset Device"). **Action Icon** is picked from the built-in icon set, and the same icon appears in the Project Editor flow diagram.

**Target Device** picks which connected device receives the command. You only see this dropdown when the project has more than one source. It lists the sources by title and defaults to the first one (shown as Device A unless you renamed it). In the flow diagram, an arrow runs from each action to its target.

### Data payload

- **Send as Binary.** Check this and the payload field becomes **Transmit Data (Hex)**, which is read as hexadecimal bytes (for example `FF 01 A3`), with or without spaces. Anything else (a `0x` prefix, commas, an odd digit count) empties the payload.
- **Transmit Data.** The command to send, such as `RST` or `GET_TEMP`. In text mode these escapes are resolved before sending: `\n`, `\r`, `\t`, `\a`, `\b`, `\f`, `\v` and `\\`. Other escapes such as `\x41` go out literally, so if you need arbitrary bytes use **Send as Binary**.
- **Text Encoding.** The character encoding of the payload. The default is UTF-8, and the list also offers UTF-16 LE/BE, Latin-1, System, GBK, GB18030, Big5, Shift-JIS, EUC-JP and EUC-KR. Hidden when **Send as Binary** is on.
- **End-of-Line Sequence.** Characters appended after the payload. Choose New Line if your sketch waits for a line, as with `readStringUntil('\n')`.
- **Checksum.** Default **No Checksum**. Any other choice appends the checksum bytes after the payload and the EOL, and the checksum covers both. It works in text and binary mode.

The bytes go out in this order: payload, EOL, checksum.

| End-of-Line option      | Bytes sent         |
|-------------------------|--------------------|
| None                    | Nothing appended   |
| New Line (`\n`)         | `0x0A`             |
| Carriage Return (`\r`)  | `0x0D`             |
| CRLF (`\r\n`)           | `0x0D 0x0A`        |

In text mode the EOL is encoded with the action's Text Encoding. The byte values above therefore hold for single-byte encodings such as UTF-8 and Latin-1, while a UTF-16 action sends two bytes per character.

The End-of-Line Sequence is greyed out while **Send as Binary** is on, but a sequence you chose earlier is still appended after the hex bytes. Set it to None before you switch to binary, or put the bytes in the hex payload.

### Execution behavior

**Auto-Execute on Connect** sends the action once as soon as the device connects. Use it for initialization commands such as a configuration string. On-connect sends go out in project-tree order.

The on-connect send is separate from the timer (see [Timer behavior](#timer-behavior)). If **Timer Mode** is not Off, Auto-Execute also starts the timer: Start on Trigger and Toggle on Trigger begin repeating without a click, and Repeat N Times starts its series. Auto Start starts the timer without Auto-Execute. Either way, the timer's first send comes one Interval after connect, which means Repeat N Times with Auto-Execute sends Repeat Count + 1 messages in total.

### Timer behavior

An action can repeat on a timer, for periodic polling or keep-alive commands. To set one up, select the action in the Project Editor and set **Timer Mode** (free edition).

| Timer Mode        | Behavior |
|-------------------|----------|
| Off               | Manual trigger only (default). Each click sends the command once. |
| Auto Start        | The timer starts when the device connects and repeats at the interval until the device disconnects. |
| Start on Trigger  | The timer starts on the first click and repeats until the device disconnects or the project's actions are rebuilt by an edit. Later clicks send the command once more without restarting the timer. To get a stop button, use Toggle on Trigger. |
| Toggle on Trigger | Each click starts or stops the repeating timer. Every click, including the one that stops it, also sends the command once. |
| Repeat N Times    | On a click, the first send is immediate, then one per interval until **Repeat Count** sends have gone out. Clicking again restarts the count. |

- **Action Interval (ms).** Milliseconds between repeats. The default is 100, which works out to 10 commands per second and can overflow a small UART buffer. It must be greater than 0, otherwise the action never repeats (the app log shows a warning). Greyed out while Timer Mode is Off.
- **Repeat Count.** Editable only in Repeat N Times mode. Default 3, minimum 1.

Timers keep ticking while the connection is paused. A paused tick sends nothing, but a Repeat N Times series still counts it, so the series can run out with nothing sent. Timers exist only while a device is connected, and editing any action stops every running timer. Auto Start timers come back on the next connect.

## Dashboard appearance

The actions panel is a horizontal strip of buttons across the top of the dashboard, above the widgets, and each button shows the action icon and title. Buttons are greyed out until a device is connected, and while the connection is paused (nothing is sent then). In Toggle on Trigger mode the button shows as checked while its timer runs. No other mode changes the button.

The panel is hidden when the project has no actions or when **Show Actions Panel** is off in **Settings** -> **Layout**. You can still reach your actions with the panel hidden, because they are also listed in the dashboard's start menu and in the Console's send library.

## Examples

### Poll a sensor

Request a reading every 500 ms:

| Property             | Value             |
|----------------------|-------------------|
| Action Title         | Poll Temperature  |
| Transmit Data        | `GET_TEMP`        |
| End-of-Line Sequence | CRLF (`\r\n`)     |
| Timer Mode           | Auto Start        |
| Interval (ms)        | 500               |

### Send bytes on connect

Send a binary packet as soon as the device connects. `AA 01 FF 00 55` is a placeholder here; take the real bytes from your device's datasheet.

| Property                | Value               |
|-------------------------|---------------------|
| Action Title            | Initialize Sensor   |
| Transmit Data (Hex)     | `AA 01 FF 00 55`    |
| Send as Binary          | On                  |
| Auto-Execute on Connect | On                  |

## Common mistakes

### Action button doesn't appear or is greyed out

**Symptom.** You configured the action in the Project Editor but no button shows up, or the button can't be clicked.

**Fix:**

1. If the button is greyed out, connect the device and un-pause the connection. Buttons are clickable only while a connection is active and not paused.
2. If there is no panel at all, open **Settings**, go to the **Layout** tab and turn on **Show Actions Panel**. With that option off, the panel stays hidden even while connected.

### Command not received by the device

**Symptom.** The button appears and can be clicked, but the device doesn't respond.

**Fix:**

1. Open the Console view and confirm the data is being sent.
2. Compare the EOL setting with what the firmware expects. Many embedded parsers need `\n` or `\r\n`.
3. In binary mode, check that the hex is valid: pairs of hex digits, optionally separated by spaces. An odd digit count or any character other than 0-9, A-F and spaces (so no `0x` prefix, no commas) empties the payload. The EOL and checksum are still sent, and the only warning is in the app log.
4. In a multi-source project, check that **Target Device** is set to the device you mean.
5. Is the connection paused? Nothing is sent while it is.

## Tips

- For a request/response protocol, pair a timed action with a [frame parser](Frame-Parser.md). The action sends the request and the parser decodes the reply.

## See also

- [Output Controls](Output-Controls.md): interactive dashboard controls (button, slider, toggle, text field, knob) with custom JavaScript transmit functions; a Pro feature, available with a license or during the 14-day trial.
- [Control Loop (setup / loop)](Control-Loop.md): automates a connected device with `setup()`/`loop()` scripts. It is the automated counterpart to a manual Action.
- [Project Editor](Project-Editor.md): full guide to creating and configuring projects.

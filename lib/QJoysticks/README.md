# QJoysticks

QJoysticks reads joysticks and gamepads for a Qt 6 application and reports them as axes, buttons and POVs, to C++ and to QML. Real devices are read through SDL3, which CMake downloads and embeds statically: there is nothing to install and no SDL binary to ship next to your application.

![The example application showing a gamepad](/examples/JoystickList/screenshot.png)

```c++
#include <QJoysticks.h>

QJoysticks joysticks;

QObject::connect(&joysticks, &QJoysticks::axisChanged,
                 [](int js, int axis, qreal value) {
  qDebug() << "joystick" << js << "axis" << axis << "is at" << value;
});
```

That is a complete reader. The object polls the attached devices from a timer on the thread that owns it, so there is no loop to write and nothing to lock.

## Adding it to a project

QJoysticks builds with CMake 3.22 or later and Qt 6.2 or later, as C++17.

```cmake
add_subdirectory(3rd-party/QJoysticks)
target_link_libraries(MyApp PRIVATE QJoysticks)
```

Built this way it is a static library with no keyboard joystick and no tests. Built on its own it is a shared library with both. The options, and the default each kind of build gets:

| Option | Standalone | As a subproject | Meaning |
|--------|-----------|-----------------|---------|
| `QJOYSTICKS_BUILD_SHARED` | ON | OFF | Shared library instead of static |
| `QJOYSTICKS_SDL` | ON | ON | Build the SDL3 backend, which reads real devices |
| `QJOYSTICKS_FETCH_SDL` | ON | ON | Download SDL3 and embed it. OFF uses an installed SDL3 |
| `QJOYSTICKS_VIRTUAL_JOYSTICK` | ON | OFF | Keyboard joystick (needs Qt Gui) |
| `QJOYSTICKS_BUILD_TESTS` | ON | OFF | Build the unit tests |
| `QJOYSTICKS_BUILD_EXAMPLES` | OFF | OFF | Build the example application |

If your project already defines an `SDL3::SDL3` target, QJoysticks uses it and downloads nothing. The embedded SDL3 is built with joystick input only: no audio, video, GPU or renderer.

Prebuilt shared libraries for Linux (x86_64 and aarch64) and Windows (x64) are attached to each [release](https://github.com/alex-spataru/QJoysticks/releases).

## Gamepads and other joysticks

The library reports a device in one of two ways, and `isGamepad()` says which.

**A gamepad** is a device SDL3 recognizes as one: an Xbox, PlayStation or Switch controller and most pads built like them. Its inputs are numbered by what they are, so the numbers are the same on Windows, macOS and Linux, whichever driver is underneath.

| Axis | Input | Range |
|------|-------|-------|
| 0, 1 | Left stick X, Y | -1 to 1 |
| 2, 3 | Right stick X, Y | -1 to 1 |
| 4 | Left trigger | 0 to 1 |
| 5 | Right trigger | 0 to 1 |

A gamepad always reports 26 buttons, numbered as SDL3 numbers them: the four face buttons, Back, Guide, Start, the two stick clicks, the two shoulders, then the D-pad as four buttons, then the extras (paddles, touchpad). It reports no POV, because the D-pad is those four buttons. Few pads have all 26, so ask before drawing one:

| Function | Answers |
|----------|---------|
| `hasButton(js, button)` | Whether this pad has that button |
| `getButtonLabel(js, button)` | What is printed on a face button (`A`, `Cross`), empty for the rest |
| `getType(js)` | The kind of pad: `xboxone`, `ps5`, `switchpro`, `standard` |
| `QJoysticks::gamepadButtonName(button)` | A name to save in a file: `a`, `dpup`, `leftshoulder` |
| `QJoysticks::gamepadAxisName(axis)` | The same for an axis: `leftx`, `righttrigger` |

Save the name, not the number, when a binding has to survive in a file: the names are SDL's own and will not move.

**Any other joystick** (a flight stick, a throttle, a wheel) reports the axes, buttons and POVs of its driver, unaltered. Nothing is renamed and nothing is dropped, however many axes it has. Those numbers belong to that device on that operating system: button 3 on Windows may be button 5 on Linux.

`getVendor()` and `getProduct()` give the USB ids of either kind, 0 when the device does not say.

A pad SDL3 does not know yet reports as an ordinary joystick. To teach SDL3 about it, set the `SDL_GAMECONTROLLERCONFIG` environment variable to a mapping line in SDL's format before the application starts.

## Reading input

Every change arrives as a signal that names the joystick by its ID:

```c++
void axisChanged(int js, int axis, qreal value);       // -1 to 1, 0 at rest
void buttonChanged(int js, int button, bool pressed);
void povChanged(int js, int pov, int angle);           // degrees, 0 is up, -1 is centered
```

`axisEvent`, `buttonEvent` and `POVEvent` carry the same changes as structs with a pointer to the device, for C++ only. The structs are in [JoysticksCommon.h](/src/QJoysticks/JoysticksCommon.h).

To read the current state, ask: `getAxis(js, axis)`, `getButton(js, button)` and `getPOV(js, pov)`, with `getNumAxes(js)`, `getNumButtons(js)` and `getNumPOVs(js)` for the counts. A number the device does not have reads as 0, `false` or -1. Nothing asserts and nothing throws.

Devices are polled every 10 ms. `setPollInterval()` changes that.

### Joystick IDs

An ID is a position in the device list, starting at 0, in the order the joysticks were attached. It matches `deviceNames()` and `inputDevices()`.

IDs move when a joystick is attached or removed. To follow one device, use something that does not:

| Identifier | From | Stays the same |
|------------|------|----------------|
| Instance ID | `getInstanceId(js)` | While the device is attached |
| GUID | `getGuid(js)` | Every time that model is plugged in |

`joystickAdded` and `joystickRemoved` report both, and `indexOfInstance()` and `indexOfGuid()` turn either back into an ID. `countChanged` fires after every change to the list.

### Rumble and disabled joysticks

`rumble(js, strength, milliseconds)` shakes a joystick that can, at a strength from 0 to 1, and does nothing for one that cannot.

`setBlacklisted(js, true)` disables a joystick: it stays in the list and reports no input. The list of disabled joysticks is kept in memory. Call `setBlacklistPersistent(true)` to keep it in `QSettings` under your application's name.

### When input cannot start

If SDL3 cannot start, `available()` returns `false` and the device list stays empty. The library never ends your application.

## QML

Register the object as a context property and call the same functions:

```c++
QJoysticks joysticks;
engine.rootContext()->setContextProperty("QJoysticks", &joysticks);
```

```qml
Connections {
    target: QJoysticks

    function onButtonChanged(js, button, pressed) {
        console.log("joystick", js, "button", button, pressed ? "down" : "up")
    }
}

ComboBox {
    model: QJoysticks.deviceNames
}
```

`count`, `deviceNames` and `available` are properties. The getters above are callable from QML, and so is `rumble()`. The two static name functions are C++ only.

## The example

[examples/JoystickList](/examples/JoystickList) is one QML file that shows the selected joystick the way the library sees it: its name, kind and USB ids, a tile for each button the pad has under the name printed on it, the two triggers, and a plot for each stick. A joystick that is not a gamepad gets a numbered tile for every axis, button and POV. Build it with:

```
cmake -S . -B build -DQJOYSTICKS_BUILD_EXAMPLES=ON
cmake --build build
```

It turns the keyboard joystick on, so there is something to look at with no device attached.

## The keyboard joystick

With `QJOYSTICKS_VIRTUAL_JOYSTICK` on, the keyboard can stand in for a joystick. It is always the last one in the list.

```c++
joysticks.setVirtualJoystickEnabled(true);
```

| Keys | Input |
|------|-------|
| W, A, S, D | Left stick |
| I, J, K, L | Right stick |
| Q, E | Left trigger |
| U, O | Right trigger |
| Arrow keys | POV |
| 1 to 9 | Buttons 1 to 9 |
| 0 | Button 0, and returns every axis to rest |

The keys are fixed. `enabledChanged(bool)` reports the keyboard joystick being turned on or off. `setVirtualJoystickRange()` limits how far an axis travels (1 is full travel) and `setVirtualJoystickAxisSensibility()` sets how fast it gets there, from 0 to 1. The POV reads like any other: 0 is up and -1 is centered. It reports as an ordinary joystick, not as a gamepad. Without the option, the three functions do nothing.

## Testing without a joystick

Hand a `ScriptedJoysticks` backend to the constructor and drive it from your test. It needs no device, no display and no SDL.

```c++
#include <QJoysticks.h>
#include <QJoysticks/ScriptedJoysticks.h>

auto* backend = new ScriptedJoysticks;
QJoysticks joysticks(backend);

const int stick = backend->attach("Test stick", "0300abcd", 6, 12, 1);
backend->setAxis(stick, 0, 0.5);      // axisChanged(0, 0, 0.5)
backend->setButton(stick, 3, true);   // buttonChanged(0, 3, true)
backend->detach(stick);               // joystickRemoved(...)

const int pad = backend->attachGamepad("Test pad", "0300beef", "xboxone");
```

`attach()` takes the number of axes, buttons and POVs. `attachGamepad()` adds a device in the gamepad layout. Both return the instance ID the other calls take.

The library's own suite runs the same way:

```
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Upgrading from 1.x

- The build is CMake only. The qmake project files and the bundled SDL2 binaries are gone.
- SDL2 is replaced by SDL3. Your code does not include SDL, so nothing changes there.
- `QJoysticks::getInstance()` still works and still keeps its blacklist in `QSettings`. An object you construct yourself keeps it in memory unless you call `setBlacklistPersistent(true)`.
- A centered POV reads -1 from the start. In 1.x it read 0, the same as "up", until it was first moved.
- If SDL cannot start, `available()` returns `false`. In 1.x the library quit your application.
- The keyboard joystick is an option. Without it, the `setVirtualJoystick...` functions do nothing. It needs Qt Gui and no longer Qt Widgets: if your application got Widgets through QJoysticks, link it yourself.
- The bundled controller database is gone: SDL3 ships a current one.
- A gamepad reports in the gamepad layout described above, with its D-pad as four buttons and no POV. Check any gamepad button or axis number you saved under 1.x.
- The keyboard joystick's POV reads 0 for up and -1 when centered, like every other POV. In 1.x it read 360 for up and 0 when centered, and any key that was not an arrow centered it.

## License

QJoysticks is released under the MIT license. See [LICENSE](LICENSE.md).

The repository follows the [REUSE](https://reuse.software) specification: every source file names its copyright holder and license in its header, [REUSE.toml](REUSE.toml) covers the files that cannot, and the license text is in [LICENSES](LICENSES). SDL3 is fetched at build time and stays under its own zlib license.

# QJoysticks library

The QJoysticks library allows your Qt 6 application to read input from real joysticks and gamepads (using SDL3) and, optionally, from a virtual joystick (using the keyboard).

SDL3 is downloaded and built by CMake and embedded statically, with only the parts joystick input needs. There is nothing to install and no SDL binary to ship next to your application.

Online documentation can be found [here](http://frc-utilities.github.io/documentation/qjoysticks/).

![Screenshot](/examples/JoystickList/screenshot.png)

## Integrating QJoysticks with your projects

QJoysticks builds with CMake 3.22 or later and Qt 6.2 or later.

```cmake
add_subdirectory(3rd-party/QJoysticks)
target_link_libraries(MyApp PRIVATE QJoysticks)
```

Built this way, QJoysticks is a static library without the keyboard joystick and without tests. The options:

| Option | Standalone | As a subproject | Meaning |
|--------|-----------|-----------------|---------|
| `QJOYSTICKS_BUILD_SHARED` | ON | OFF | Shared or static library |
| `QJOYSTICKS_SDL` | ON | ON | Build the SDL3 backend |
| `QJOYSTICKS_FETCH_SDL` | ON | ON | Download SDL3 and embed it; OFF uses an installed SDL3 |
| `QJOYSTICKS_VIRTUAL_JOYSTICK` | ON | OFF | Keyboard joystick (needs Qt Widgets) |
| `QJOYSTICKS_BUILD_TESTS` | ON | OFF | Build the unit tests |
| `QJOYSTICKS_BUILD_EXAMPLES` | OFF | OFF | Build the example |

If your project already defines an `SDL3::SDL3` target, QJoysticks uses it.

Prebuilt shared libraries for Linux and Windows are attached to each [release](https://github.com/alex-spataru/QJoysticks/releases).

### Upgrading from 1.x

- The build is CMake only. The qmake project files and the bundled SDL2 binaries are gone.
- SDL2 is replaced by SDL3. Your code does not include SDL, so nothing changes there.
- `QJoysticks::getInstance()` still works. You can now also construct a `QJoysticks` object yourself; one you construct keeps the blacklist in memory unless you call `setBlacklistPersistent(true)`.
- A centered POV now reads `-1` from the start. In 1.x it read `0`, the same as "up", until it was first moved.
- If SDL cannot start, `available()` returns `false`. In 1.x the library quit your application.
- The virtual joystick is an option (`QJOYSTICKS_VIRTUAL_JOYSTICK`). Without it, the `setVirtualJoystick...` functions do nothing.
- The bundled controller database is gone: SDL3 ships a current one. A joystick SDL3 does not know still gets the generic mapping.

## QML compatibility
This library can be used from QML, just register it as a context property when initializing your QML engine (check the [example](#example-project) for more information).

## Example Project
I have created a [simple example](/examples/JoystickList) with QML, in which the user can select a joystick and see live feedback from each joystick axis, button and POV.

## WTFs Section

### 1. What are the joystick IDs and how are they assigned?

Each joystick has a numerical ID, its position in the device list, starting at 0. The ID is assigned in the order the joysticks were attached and matches the lists returned by these functions:

```c++
QStringList joystickNames = joysticks->deviceNames();
QList<QJoystickDevice*> devices = joysticks->inputDevices();
```

IDs move when a joystick is attached or removed. To follow one device, use its instance ID (`getInstanceId()`, stable while it is attached) or its GUID (`getGuid()`, the same every time that model is plugged in). `joystickAdded` and `joystickRemoved` report both.

**NOTE:** The virtual joystick will always be the last joystick to be registered, in other words, it will always have the greatest numerical ID.

### 2. What is the virtual joystick?

The virtual joystick uses your computer keyboard to generate axis, button and POV events. The keyboard mappings are:

| Keyboard Keys       | Joystick Mappings |
|---------------------|-------------------|
| W,A,S,D             | Left Stick        |
| I,J,K,L             | Right Stick       |
| Arrow Keys          | POV hat           |
| Q,E                 | Left Trigger      |
| U,O                 | Right Trigger     |
| 0,1,2,3,4,5,6,7,8,9 | Joystick Buttons  |

**NOTE:** For the moment, I have not implemented support for custom mappings.

The virtual joystick can be enabled or disabled with the following function:

```c++
// Enable the virtual joystick
QJoysticks::getInstance()->setVirtualJoystickEnabled (true);

// Disable the virtual joystick
QJoysticks::getInstance()->setVirtualJoystickEnabled (false);
```

### 3. How are joystick events reported?

The QJosyticks library reports joystick events with the following signals:

```c++
// Only for C++ applications
void POVEvent (const QJoystickPOVEvent& event);
void axisEvent (const QJoystickAxisEvent& event);
void buttonEvent (const QJoystickButtonEvent& event);

// For C++ applications & QML applications
void povChanged (const int js, const int pov, const int angle);
void axisChanged (const int js, const int axis, const double value);
void buttonChanged (const int js, const int button, const bool pressed);
```

For more info regarding the C++ only signals, check this [file](/src/QJoysticks/JoysticksCommon.h).

### 4. How are axis values reported?

This library reports an axis value with a range from -1.0 to 1.0 (with 0.0 being neutral).
You can customize the axis range of the virtual joystick with the following function:

```c++
QJoysticks::getInstance()->setVirtualJoystickRange (0.8);
```

You cannot customize the axis range of the SDL joysticks.

### 5. How do I test my joystick code without a joystick?

Hand a `ScriptedJoysticks` backend to the constructor and drive it from your test:

```c++
#include <QJoysticks.h>
#include <QJoysticks/ScriptedJoysticks.h>

auto* backend = new ScriptedJoysticks;
QJoysticks joysticks(backend);

const int pad = backend->attach("Test pad", "0300abcd", 6, 12, 1);
backend->setAxis(pad, 0, 0.5);       // axisChanged(0, 0, 0.5)
backend->setButton(pad, 3, true);    // buttonChanged(0, 3, true)
backend->detach(pad);                // joystickRemoved(...)
```

## Tests

```
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The suite needs no joystick and no display.

## License
This project is licensed under the MIT license. For more information, check the [LICENSE](LICENSE.md) file.

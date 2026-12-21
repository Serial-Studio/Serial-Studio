# OBD-II Vehicle Telemetry

**What you'll learn:** a request and response protocol on a UART source, where a Control Loop polls an ELM327 adapter and computed datasets feed Gauge, Meter and Bar widgets.

**Prerequisites:** an ELM327-compatible OBD-II adapter and a vehicle. Some features need a paid license.

## Overview

This project reads live engine data from any OBD-II compliant vehicle and shows it on a Serial Studio dashboard. A built-in control loop polls an ELM327-compatible adapter (such as the OBDLink EX) over a serial connection, so there is no companion program to run.

The dashboard shows engine RPM, vehicle speed, coolant temperature, calculated load, intake air temperature, throttle position and adapter battery voltage. RPM and load use Gauge widgets, speed and voltage use Meter, and the remaining three (coolant, intake air temperature, throttle position) use Bar.

All you need besides Serial Studio is a cheap OBD-II adapter.

> Some Serial Studio features need a paid license. See [serial-studio.com](https://serial-studio.com/) for details.

![OBD-II vehicle telemetry in Serial Studio](doc/screenshot.png)

## Telemetry source

The data comes from an ELM327-compatible adapter plugged into the vehicle's diagnostic port and connected to the computer as a serial (UART) device. The project's control loop drives the whole exchange:

- `setup()` initializes the adapter once: reset, echo/linefeed/space off, and automatic protocol detection (`ATSP0`) so the same script works on CAN, ISO and PWM vehicles.
- `loop()` polls six Mode-01 PIDs in round-robin and decodes each reply inline. Every so often it also reads the adapter's own battery-voltage measurement with the `AT RV` command, which has no PID header and is parsed separately.

All six are standard SAE J1979 Mode-01 PIDs, so no vehicle-specific configuration is required. The OBD-II standard does not require a car to support every PID, though. It only guarantees the protocol handshake and the bitmask (PID `00`) that lists which PIDs the car implements. In practice almost every OBD-II car (US 1996+, EU petrol 2001+, EU diesel 2004+) answers the core three: RPM, speed and coolant. Load, intake air temperature and throttle position are widely but not universally supported, and EVs/hybrids and some diesels may omit them. `AT RV` always works because the adapter measures it directly and never asks the vehicle.

| PID     | Quantity            | Formula                  | Availability                          |
|---------|---------------------|--------------------------|---------------------------------------|
| `010C`  | Engine RPM          | `((A * 256) + B) / 4`    | Core, near-universal                  |
| `010D`  | Vehicle speed       | `A` (km/h)               | Core, near-universal                  |
| `0105`  | Coolant temperature | `A - 40` (degrees C)     | Core, near-universal                  |
| `0104`  | Calculated load     | `A * 100 / 255` (%)      | Common, not universal                 |
| `010F`  | Intake air temp     | `A - 40` (degrees C)     | Common; some EVs/diesels omit it      |
| `0111`  | Throttle position   | `A * 100 / 255` (%)      | Common, not universal                 |
| `AT RV` | Battery voltage     | adapter reading (volts)  | Always (measured by the adapter)      |

Any PID the car does not support comes back as `NO DATA`. The script skips that write and the variable keeps its last value (0 if the vehicle has never returned a reply for that PID). The widget therefore still shows a number, with no explicit "no data" indication.

Requests are plain ASCII terminated by a carriage return: the hex PID digits, or the letters `AT` for adapter commands. Every reply ends with the ELM327 `>` prompt. The [ELM327 datasheet](https://cdn.sparkfun.com/assets/learn_tutorials/8/3/ELM327DS.pdf) has the full command set and reply formats.

## How it works

In a normal telemetry stream the device pushes data on its own. An OBD-II adapter only answers when asked, so this example is built on request/response. Three Serial Studio features carry it:

- **`deviceWriteAndWait(data, timeout, until, source?)`** sends a command and blocks the control-loop worker (never the UI) until the adapter's `>` prompt arrives or the timeout elapses, then returns the reply. That makes the fire-and-forget serial link behave like a request/response call. It mirrors `deviceWrite`'s data-first shape; `source` is optional and defaults to 0.
- **The `OBD` Variables table** holds the decoded values. The control loop writes it with `tableSet("OBD", "rpm", value)` after each reply. The variables are declared as `computed`, which is what makes them writable.
- **Computed datasets** drive the gauges. Each gauge is a computed dataset whose transform reads its table variable (`tableGet("OBD", "rpm")`) and returns the value, so nothing needs a frame parser.

The adapter only speaks when polled, so after writing the table the script calls **`dashboardTick()`**. This forces the dashboard to re-run the dataset transforms and render the fresh values. The project's frame parser is a stub that returns an empty frame.

## Project features

- Gauge, Meter and Bar widgets for engine RPM, vehicle speed, coolant temperature, calculated load, intake air temperature, throttle position and adapter battery voltage. Any PID the vehicle does not support leaves its variable, and its widget, at the last value received.
- An in-project control loop does all the request/response polling. There is no external program.
- It works with any OBD-II compliant vehicle through the standard ELM327 command set, and the core RPM/speed/coolant gauges populate on almost every car.
- The serial (UART) source is configured in Serial Studio's project editor at 115200 baud, the OBDLink EX power-up rate. Classic ELM327 clones default to 38400.

## Hardware setup

1. Plug an ELM327-compatible adapter (e.g. OBDLink EX) into the vehicle's OBD-II port.
2. Connect the adapter to your computer so it appears as a serial port.
3. In Serial Studio, open this project, select the adapter's serial port on the OBD-II Adapter source, and connect.
4. Turn the ignition to ON (engine running for live RPM and coolant readings).

## Files

- `OBD-II.ssproj`: the Serial Studio project. It embeds the device, Variables table, gauges, the OBD-II poller control loop, and a stub frame parser.
- `doc/screenshot.png`: dashboard screenshot.

## Reference

- [ELM327 datasheet](https://cdn.sparkfun.com/assets/learn_tutorials/8/3/ELM327DS.pdf): AT command set, OBD command format, reply parsing and serial defaults.

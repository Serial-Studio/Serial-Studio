# RC plane telemetry simulator

**What you'll learn:** a JavaScript-parsed UDP stream that drives Accelerometer, Gyroscope and GPS Map groups from a simulated flight profile.

**Prerequisites:** Python 3.6 or later with no extra packages.

A Python script simulates a small RC plane flying a full flight profile and generates realistic telemetry data for Serial Studio widgets.

![RC plane telemetry simulator](doc/screenshot.png)

## Purpose

Use this example to validate and demo Serial Studio widgets. The data follows a realistic RC plane flight profile with multiple maneuver phases.

## Widgets exercised

| Widget type    | Data                                     |
|----------------|------------------------------------------|
| Gyroscope      | Pitch, Roll, Yaw attitude angles (°)     |
| Accelerometer  | X, Y, Z body-frame acceleration (m/s²)   |
| GPS Map        | Latitude, Longitude, Altitude            |
| Compass        | Heading (0 to 360°)                      |
| Gauge          | Airspeed (km/h)                          |
| Bar            | Throttle (%)                             |
| Time plots     | Altitude, Battery (V), RSSI (%), Motor Temp (°C) |

## Flight profile (~157 seconds)

```
Preflight → Engine Start → Taxi → Takeoff Roll → Liftoff → Climb →
Level Flight → Gentle Turns → Steep Turns → Figure-8 →
Loop → Aileron Roll → Knife Edge → Inverted →
Dive & Pull-up → Zero-G Push → Recovery →
Cruise Home → Approach → Flare → Rollout → Shutdown
```

## Usage

1. Open Serial Studio and load `RC Plane Simulator.ssproj` as the project file.
2. Confirm the I/O source is **Network (UDP)** on local port **9000** (the project file sets this on load).
3. Click **Connect**.

You normally don't run `rc_plane_simulator.py` by hand, because the project includes a control loop that launches it automatically when you connect. Start it yourself only if you want one of the options below. In that case skip the auto-launch and run it before connecting:

```bash
python3 rc_plane_simulator.py
```

### Options

```
python3 rc_plane_simulator.py              # Continuous loop
python3 rc_plane_simulator.py --once       # Single flight
python3 rc_plane_simulator.py --fast       # 50 Hz update rate
python3 rc_plane_simulator.py --port 8000  # Custom UDP port
```

## Frame format

Frames are CSV, sent over UDP to `127.0.0.1` at 20 Hz by default. Each one has a `$` start delimiter and a `;` end delimiter:

```
$pitch,roll,yaw,ax,ay,az,lat,lon,alt,heading,airspeed,throttle,battery,rssi,motor_temp;\n
```

## Requirements

- Python 3.6+ (no external dependencies).

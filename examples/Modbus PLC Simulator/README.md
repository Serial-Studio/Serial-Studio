# Modbus PLC simulator

**What you'll learn:** a Modbus TCP source with a Lua frame parser, a Data Grid dashboard, and a Control Loop that launches the simulator.

**Prerequisites:** Serial Studio Pro and Python 3 with `pymodbus`.

## Overview

A physics-based simulator of a hydraulic test stand gives Serial Studio's Modbus TCP/RTU support something to read. The simulator acts as a Modbus TCP server. The telemetry it produces is realistic industrial data, and it fails and recovers by itself from time to time.

It's a good demo of Serial Studio's Pro Modbus protocol support, because one project covers real-time data acquisition, custom frame parsing, and an industrial dashboard.

> Modbus support needs a Serial Studio Pro license. See [serial-studio.com](https://serial-studio.com/) for details.

![Modbus PLC simulator in Serial Studio](doc/screenshot.png)

## Simulated system

The simulator models a 50HP hydraulic power unit.

### Hardware model

The 50HP VFD-controlled induction motor spins from 0 to 3600 RPM and drives a 45cc/rev 9-piston axial pump, which is modeled with realistic efficiency curves. The control valve is a proportional valve with first-order lag response. Sensors monitor temperature, pressure, flow, vibration, and motor load.

### Physics simulation

The VFD ramps RPM from 0 to 1800 along a 10-second S-curve. Once the ramp settles, a PID loop holds pressure at 1500 PSI. Oil temperature follows a thermodynamic model driven by pump inefficiency and valve throttling. Vibration is scored against ISO 10816 limits. On top of the physics, every measurement carries Ornstein-Uhlenbeck sensor noise.

### Operational phases

The simulator cycles through realistic test sequences:

1. **STARTUP.** VFD soft-start with smooth S-curve acceleration.
2. **RUNNING.** Normal operation with PID pressure control and load cycling.
3. **PRESSURE_TEST.** High-pressure stress test every 60 seconds.
4. **FAILURE.** Random pump cavitation with RPM/pressure instability (~0.02% probability).
5. **SHUTDOWN.** Emergency stop with controlled motor coast-down.
6. **RESTART_WAIT.** E-STOP hold period before automatic restart.

## Modbus register map

The simulator exposes 9 holding registers (function code 0x03) starting at address 0.

| Address | Name            | Range   | Units      | Description |
|---------|-----------------|---------|------------|-------------|
| HR[0]   | E-Stop          | 0-1     |            | Emergency stop status (0 = normal, 1 = e-stop) |
| HR[1]   | Start LED       | 0-1     |            | Motor running indicator (0 = off, 1 = running) |
| HR[2]   | Temperature     | 72-180  | °F         | Hydraulic oil temperature |
| HR[3]   | Pressure        | 0-3000  | PSI        | System pressure (alarm at 2800 PSI) |
| HR[4]   | Motor RPM       | 0-3600  | RPM        | Motor speed |
| HR[5]   | Valve Position  | 0-100   | %          | Control valve opening percentage |
| HR[6]   | Flow Rate       | 0-500   | GPM × 10   | Pump flow rate (divide by 10) |
| HR[7]   | Motor Load      | 0-100   | %          | Motor load percentage |
| HR[8]   | Vibration       | 0-150   | mm/s × 10  | Vibration velocity RMS (divide by 10) |

## Requirements

### Python dependencies

```bash
pip install pymodbus
```

Both pymodbus 3.x and 4.x work. The simulator handles the difference automatically.

### Serial Studio

- Serial Studio Pro (for Modbus support).
- Compatible with both Modbus TCP and Modbus RTU.

## How to run

### 1. Start the PLC simulator

The project's Control Loop launches `plc_simulator.py` automatically once Serial Studio connects. You only need this step to run a modified copy first, before connecting. One example is a copy with the `FAILURE_PROBABILITY` override described in [Observing failure modes](#observing-failure-modes):

```bash
python3 plc_simulator.py
```

**Expected output:**

```
========================================================================
  HYDRAULIC TEST STAND SIMULATOR
========================================================================
  Server: 0.0.0.0:5020  |  Update: 50ms (20Hz)

  Registers (FC03 Holding):
    0:E-Stop  1:Start  2:Temp(°F)  3:PSI  4:RPM  5:Valve(%)
    6:GPM(÷10)  7:Load(%)  8:Vibration(÷10 mm/s)

  Phases: STARTUP -> RUNNING -> PRESSURE_TEST -> (FAILURE -> SHUTDOWN)
  Flags:  E=E-Stop  A=Alarm(>2800PSI)  F=Failure
========================================================================

10:30:00 [STARTUP ] -   R:   0 P:  14 F: 0.0 L: 0 V:0.1 T: 72
10:30:01 [STARTUP ] -   R: 180 P: 110 F: 4.8 L:17 V:1.8 T: 72
...
```

### 2. Configure Serial Studio

1. Open Serial Studio. On the toolbar, click **Open Project**, then pick `Modbus PLC Simulator.ssproj`.
2. Configure the Modbus connection:
   - **Connection:** `Modbus`.
   - **Protocol:** `Modbus TCP`.
   - **Host:** `127.0.0.1` (or the IP address of the machine running the simulator).
   - **Port:** `5020`.
   - **Slave Address:** `1`.
   - **Register Type:** `Holding Registers (0x03)`.
   - **Start Address:** `0`.
   - **Register Count:** `9`.
   - **Poll Interval (ms):** `100` (recommended).
3. Click **Connect** in Serial Studio. The dashboard starts showing live telemetry.

## Visualizations

The included project file (`Modbus PLC Simulator.ssproj`) has these widgets:

| Widget | Shows |
|--------|-------|
| Status LEDs | Emergency Stop and Running indicators |
| Temperature plot | Oil temperature trend (72 to 180 °F) |
| Pressure gauge | System pressure (0 to 3000 PSI) |
| RPM gauge | Motor speed (0 to 3600 RPM) |
| Valve position bar | Control valve opening percentage |
| Flow rate graph | Real-time pump flow monitoring |
| Motor load bar | Motor load percentage |
| Vibration graph | ISO 10816 vibration monitoring |

## Modbus register map CSV

The included `modbus_plc_simulator.csv` file defines the register map in a format that Serial Studio's **Modbus Map Importer** can read directly. With it you can auto-generate a project file from a register map definition and skip configuring the registers by hand.

CSV columns: `address`, `name`, `type`, `dataType`, `units`, `min`, `max`, `scale`, `offset`, `description`.

To import:

1. Open Serial Studio and pick **Modbus** as the Connection.
2. Click **Import Register Map**.
3. Pick `modbus_plc_simulator.csv`.
4. Review the register preview and click **Create Project**.

## Frame parser

Serial Studio's Modbus Map Importer auto-generates a Lua frame parser based on the register map. The parser embedded in this project reads the register payload from each Modbus response (`[slaveAddr, funcCode, byteCount, ...data]`) and decodes the nine 16-bit big-endian holding registers. It then applies the scaling factors: Flow Rate and Vibration are divided by 10. When a frame is too short, it keeps the last known good values.

## Files

- `plc_simulator.py`: physics-based hydraulic test stand simulator with a Modbus TCP server.
- `Modbus PLC Simulator.ssproj`: project file with the dashboard, Modbus connection settings, and the embedded frame parser.
- `modbus_plc_simulator.csv`: register map definition for the Modbus Map Importer.
- `README.md`: this documentation.
- `doc/screenshot.png`: dashboard screenshot.

## Observing failure modes

Failures happen at random, with ~0.02% probability per update. When one starts, the simulator plays out a realistic sequence:

1. **Cavitation detection.** Watch for rapid RPM oscillations (±30 to 50 RPM).
2. **Pressure spike.** Pressure rises toward the relief valve setting (3000 PSI).
3. **High pressure alarm.** Triggers at 2800 PSI.
4. **Vibration spike.** Cavitation pushes vibration above 11 mm/s (unacceptable zone).
5. **E-Stop activation.** Automatic emergency stop after 3 seconds of instability.
6. **Controlled shutdown.** Motor coast-down and pressure bleed.
7. **Auto-restart.** System restarts after a 3-second safety delay.

To force a failure for testing, change the `FAILURE_PROBABILITY` constant in `plc_simulator.py` (set to `0.1` for ~10% chance).

## Technical details

### Update rate

The simulator runs at 20 Hz (50 ms update interval). The recommended Serial Studio poll interval is 100 ms, to avoid overwhelming the interface.

### Network configuration

The server speaks Modbus TCP and binds to 0.0.0.0 (all interfaces) on port 5020 by default. To change the port, edit the `SERVER_PORT` constant.

### Modbus compatibility

The server is fully compliant with the Modbus TCP specification. Any Modbus client can talk to it, Serial Studio or otherwise, and as a standard Modbus TCP server it supports concurrent connections.

## Advanced usage

### Custom register groups

Serial Studio can poll multiple non-contiguous register ranges through register groups. To poll specific registers:

1. Click **Configure Register Groups…** in the Modbus setup pane, then **Add Group** for each additional register range.
2. Set the start address and count for each group.
3. Configure custom frame parsing for mixed data types.

### Integration with real PLCs

You can use this simulator as a template when you connect to a real industrial PLC:

1. Change the register map to match your PLC's register layout.
2. Update the frame parser scaling factors as needed.
3. Adjust polling intervals based on PLC response times.
4. Configure Modbus RTU for serial-connected PLCs (RS-485).

## Troubleshooting

**Problem: Serial Studio shows "Connection Failed".**

- Is the simulator running (`python3 plc_simulator.py`)?
- The firewall has to allow TCP port 5020.
- Double-check the host IP address.

**Problem: No data updates in Serial Studio.**

- A poll interval must be set (100 ms is a good default).
- Register count should be 9 and start address 0.
- Look at the console for frame parser errors.

**Problem: Erratic readings or NaN values.**

- The decoder mode has to be Binary (Direct).
- Check that the frame parser is embedded in the project file.
- Look for Modbus exception responses in the simulator log.

## License

This example is dual-licensed under GPL-3.0 and the Serial Studio Commercial License.

For more about Serial Studio and Modbus integration, see the [Serial Studio documentation](https://github.com/Serial-Studio/Serial-Studio/wiki).

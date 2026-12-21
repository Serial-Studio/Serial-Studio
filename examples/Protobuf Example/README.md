# Protobuf Example for Serial Studio

**What you'll learn:** importing a Protocol Buffers schema, which generates a Lua frame parser and one dashboard group per message, with Data Grid and MultiPlot groups.

**Prerequisites:** Python 3 for the sensor simulator. Works with the free and Pro builds.

Serial Studio can import a Protocol Buffers (`.proto`) schema. The Project
Editor reads the file and produces the following:

![Protobuf example dashboard](doc/screenshot.png)

- A binary source with a **Lua** frame parser. The parser contains one
  dispatch table per top-level message + every submessage occurrence. The
  wire-format decoder is inline, so there is no `libprotobuf` runtime
  dependency.
- One dashboard group per top-level message. Submessages appear as
  subgroups titled after the parent field (`accel`, `gyro`).
- Per-frame auto-detect. Each incoming frame is scored against every
  top-level dispatch table using field-tag + wire-type signatures, and
  the highest-scoring dispatcher decodes the frame. There is no "primary
  message" concept and nothing to configure by hand.
- Group widgets picked from the field types. Uniform numeric channel
  blocks (e.g. three floats) become MultiPlots, and everything else
  becomes a DataGrid. Numeric fields auto-enable the plot history, so
  individual Plot widgets and MultiPlots have something to draw
  immediately.

It works on both GPL and Pro builds.

## Quick Start (no hardware required)

The folder includes `Protobuf Example.ssproj`, the project this walkthrough
produces, already switched to UDP. If you open it directly and click
**Connect**, its control loop launches `sensor_simulator.py` for you, and
you can skip both the import and the manual `python3 sensor_simulator.py`
step. To generate the project yourself, follow the import steps below.

### 1. Import the schema

1. Launch Serial Studio.
2. Open the **Project Editor** (toolbar button, or the wrench icon in the
   device setup panel).
3. In the toolbar, expand the **Import** section and click **Protobuf**.
4. Pick `examples/Protobuf Example/sensor.proto`.
5. Browse the messages in the preview, then click **Create Project**.
6. Save the generated project as `sensor.ssproj`.

### 2. Set the source to UDP

The generated project defaults to UART, but the simulator speaks UDP.
Open the project's source panel and set:

- Bus Type: **Network Socket** (or **Network (TCP/UDP)** in the main Setup Panel)
- Socket Type: **UDP**
- UDP Local Port: `7878`
- Data Conversion Method: **Binary (Direct)**
- Frame detection: **No delimiters**

### 3. Run the simulator

```bash
cd "examples/Protobuf Example"
python3 sensor_simulator.py
```

You should see a live status line like:

```
  Sensor   59B  |  sent    123  (99 sensor + 24 vec3)  |  24.7 Hz  |    5.0s
```

On the dashboard you get three things:

- **Sensor** (DataGrid): `temperature` and `humidity` animate, `status`
  bits flip past thresholds, and `note` carries the running frame counter.
- **accel / gyro** (MultiPlot subgroups under Sensor): three lines each,
  populated by the embedded Vec3 sub-messages inside every Sensor frame.
- **Vec3** (top-level MultiPlot): updates every 5th frame, driven by the
  bare Vec3 frames the simulator interleaves. If this plot moves, the
  auto-detect is routing Vec3 frames to their own dispatcher and not
  mis-decoding them as Sensor.

## How the auto-detect picks a dispatcher

For each frame, the parser walks every top-level dispatch table. For
each field tag in the frame it checks whether the dispatcher knows that
tag AND whether the wire type matches what the schema declares.

The score is matches − mismatches. Unknown tags are ignored, so a small
message isn't penalised for not knowing fields it doesn't have. The
highest-scoring dispatcher decodes the frame, and ties resolve in
declaration order (the message declared first in the `.proto` file
wins).

Field slots written by the winning dispatcher get fresh values. Slots
that belong to other messages keep their last reading, which matches
protobuf's "missing field = no value" semantics.

### Limitation

If two top-level messages share the same first few field tags AND wire
types, the auto-detect can't tell them apart. Wrap such messages in a
discriminator envelope or split them into separate UDP ports.

The example here is intentionally easy. `Sensor` starts with `float`
(wire type 5) at field 1, and so does `Vec3`. But `Sensor` carries six
distinct tags vs. `Vec3`'s three, so the score difference is decisive
once the third tag is seen: `Vec3`'s float `z` against `Sensor`'s
submessage `accel` (wire type 2).

## Files

- `sensor.proto`: proto3 schema with `Vec3` and `Sensor`.
- `sensor_simulator.py`: UDP simulator. It hand-encodes the wire format
  with `struct`, so no third-party Python packages are needed.
- `Protobuf Example.ssproj`: the generated project, preconfigured for
  UDP port `7878`.
- `README.md`: this file.

## See also

- [Protocol Buffers docs](https://protobuf.dev/)
- [Wire format reference](https://protobuf.dev/programming-guides/encoding/)
- [Serial Studio docs](https://serial-studio.com/)

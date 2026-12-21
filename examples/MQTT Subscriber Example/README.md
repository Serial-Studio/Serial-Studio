# HSL Helsinki Public Transit

**What you'll learn:** an MQTT subscriber source with a JavaScript frame parser that filters a public feed to one vehicle, shown on a GPS Map group and a Data Grid.

**Prerequisites:** Serial Studio Pro and an internet connection.

## Overview

Helsinki Regional Transport (HSL) publishes the position of its vehicles on a public MQTT feed. This project subscribes to that feed and follows one vehicle (a bus, tram, or commuter train) in Serial Studio. Around 1,500 vehicles publish position updates roughly once per second, so the JS parser filters the stream down to one target vehicle and converts each `VP` payload into a dashboard row.

There's no hardware to set up. You need Serial Studio and an internet connection.

> The MQTT driver is a Pro feature and requires a Serial Studio Pro license (trial or paid). The free/GPL build does not include it. See [serial-studio.com](https://serial-studio.com/) for details.

![HSL Helsinki Public Transit in Serial Studio](doc/screenshot.png)

## Telemetry source

HSL exposes its high-frequency positioning feed at `mqtt.hsl.fi:1883` under the [HFP v2 specification](https://digitransit.fi/en/developers/apis/4-realtime-api/vehicle-positions/). The broker allows anonymous access, so the project connects without credentials.

| Setting        | Value                              |
|----------------|------------------------------------|
| Host           | `mqtt.hsl.fi`                      |
| Port           | `1883`                             |
| Username       | (empty)                            |
| Password       | (empty)                            |
| Topic filter   | `/hfp/v2/journey/ongoing/vp/#`     |
| Bus Type       | `MQTT Subscriber`                  |

Each MQTT message wraps a Vehicle Position object under the `VP` key:

```json
{
  "VP": {
    "veh": "6314",
    "desi": "550",
    "dir": "1",
    "lat": 60.21472,
    "long": 24.93021,
    "spd": 12.4,
    "hdg": 188,
    "tst": "2026-05-15T07:31:42.000Z"
  }
}
```

## Project features

- A live map widget that tracks the chosen vehicle by latitude and longitude.
- A speed meter. An in-project value transform converts the feed's m/s to km/h.
- A data grid with vehicle ID, route designation, direction, timestamp, speed, and heading.
- The MQTT stream parser is plain JavaScript, with no native code required.

## How the parser works

The MQTT driver delivers a byte stream, not pre-split JSON objects, so the parser has to find the message boundaries itself. It keeps an internal buffer and locates `{` ... `}` pairs while respecting string escapes and nested braces. Each complete `VP` message becomes one dashboard row. A `TARGET_VEHICLE` constant filters the firehose down to a single vehicle:

```js
const TARGET_VEHICLE = "6314";
```

Change this string to track a different bus, tram, or train. Vehicle IDs have the form `NNNN`, and the first digit roughly corresponds to the operator. HSL's published [Vehicle Identifiers documentation](https://digitransit.fi/en/developers/apis/4-realtime-api/vehicle-positions/) has the full mapping.

The speed dataset also has a per-dataset transform that converts the native m/s reading to km/h:

```js
function transform(value) {
  const speedKmh = (value || 0) * 3.6;
  return Math.round(speedKmh * 10) / 10;
}
```

## How to run

1. Open Serial Studio.
2. On the toolbar, click **Open Project**, then pick `HSL Helsinki Public Transit.ssproj`.
3. The MQTT source is preconfigured. Hit **Connect**.

The dashboard opens when the first matching message arrives, with the map zoomed to the vehicle's current location. Expect a wait of a second or two while the broker pushes the next position update for your target vehicle.

## Visualizations

The map widget shows the live position of the target vehicle by latitude and longitude, and the speed meter its instantaneous velocity in km/h. The data grid lists vehicle ID, route designation, direction, timestamp, speed, and heading.

## Files

- `HSL Helsinki Public Transit.ssproj`: Serial Studio project file (pre-configured).
- `README.md`: project documentation.
- `doc/screenshot.png`: visualization screenshot.

## Notes

- HSL's broker is a public best-effort service and may rate-limit or drop noisy clients. The project file carries a pregenerated `clientId`, so if two machines run the same project at once, give one of them a different ID.
- A dashboard that stays empty for more than a few seconds probably means the target vehicle is out of service. Pick another vehicle ID and re-open the project.
- Timestamps in the transit feed are UTC. Helsinki is UTC+2 (UTC+3 with summer time).

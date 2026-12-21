# TinyGPS + Serial Studio example

**What you'll learn:** a GPS Map group fed by latitude, longitude and altitude from an Arduino.

**Prerequisites:** an Arduino, a GY-NEO6MV2 GPS module, the TinyGPS library, and the Arduino IDE. Serial Studio's free features are enough.

## Overview

An Arduino reads location data from a GPS module (GY-NEO6MV2) and Serial Studio shows it on a map. The Arduino sends three values over serial: latitude, longitude and altitude.

![GPS data in Serial Studio](doc/screenshot.png)

Any GPS module that outputs NMEA sentences at 9600 baud works. The sketch comes configured for an Uno or Nano. Switching to a Mega 2560 (or any board with a spare hardware serial port) is a two-line change in the sketch.

## Hardware setup

You need a GY-NEO6MV2 GPS module and an Arduino. As shipped, the sketch reads the GPS through `SoftwareSerial` on an Uno or Nano, so connect the TX pin of the GPS module to Arduino pin 2 (the sketch's software-serial RX pin). The GPS module must run at 9600 baud, which matches the default in the Arduino sketch.

On a Mega 2560 (or any board with a spare hardware serial port), use `Serial1` instead. Connect the GPS module's TX pin to the Mega's `RX1` pin, then swap these two lines in the sketch: uncomment the first and remove the second.

```cpp
//HardwareSerial &gpsSerial = Serial1;
SoftwareSerial gpsSerial(2, 3); // For Arduino UNO/Nano
```

## Step by step

### 1. Arduino sketch (`TinyGPS.ino`)

The sketch needs the **TinyGPS** library. In the Arduino IDE, go to **Sketch > Include Library > Manage Libraries**, search for "TinyGPS", and install it.

Then open `TinyGPS.ino`, wire the GPS module per the hardware setup, and upload.

A frame starts with `$` and ends with `;`, with a `,` between the fields (latitude, longitude, altitude):

```
$latitude,longitude,altitude;
```

### 2. Serial Studio configuration

Serial Studio needs to be configured to parse the GPS data:

1. Download and install Serial Studio from [Serial Studio's website](https://serial-studio.com/), if you haven't already.
2. Launch Serial Studio and load the `TinyGPS.ssproj` file from this project in the Project Editor. It contains everything needed to interpret the Arduino's data.

#### Building from scratch

You can also configure it yourself. Set:

- **Frame start sequence:** `$`.
- **Frame end sequence:** `;`.
- **Data separator:** `,`.

Then click the **GPS Map** button in Serial Studio to create a GPS map widget automatically. The widget uses the latitude and longitude to show the current position, and altitude is logged into the CSV.

![Serial Studio project setup](doc/project-setup.png)

### 3. Viewing GPS data

The bundled `TinyGPS.ssproj` configures a UART source at 115200 baud (matching the Arduino sketch). Pick the Arduino's serial port and connect. The map widget then shows the GPS position in real time. Altitude can be logged to a CSV file for later analysis.

### 4. Declared variant (`TinyGPS_Declared/TinyGPS_Declared.ino`)

The `TinyGPS_Declared` sketch sends the same position, but with no frame delimiters and no project file. The GPS Map group and its latitude, longitude and altitude datasets are declared from the sketch, through the SerialStudio library in `firmware/arduino` in this repository (see [Device Declarations](../../doc/help/Device-Declarations.md)).

Install the SerialStudio and TinyGPS libraries, upload the sketch, set **Operation Mode** to Quick Plot and connect at 115200 baud. The map builds itself on connect, and **Save as Project** keeps it as a project file.

A `#if SS_LIBRARY_VERSION_MAJOR != 1` check in the sketch pins the library major version. You need a Serial Studio release that includes Device Declarations.

### Troubleshooting

- **No data on the map.** The GPS module needs a clear view of the sky to get a satellite fix. If it has one, check that the correct port and baud rate are selected in Serial Studio.
- **Incorrect parsing.** Compare the project settings against the sketch: start sequence `$`, end sequence `;`, separator `,`.

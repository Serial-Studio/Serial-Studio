# MPU6050 + Serial Studio example

**What you'll learn:** an Accelerometer group and a Gyroscope group fed by a comma-separated serial frame from an Arduino.

**Prerequisites:** an Arduino, an MPU6050 module wired over I2C, and the Arduino IDE. Serial Studio's free features are enough.

## Overview

An Arduino reads an MPU6050 accelerometer and gyroscope and Serial Studio plots the motion and orientation data. The sketch takes the processed acceleration, gyroscope and temperature values from the sensor and prints them over serial, where widgets like a g-meter or attitude indicator show them in real time.

![MPU6050 data in Serial Studio](doc/screenshot.png)

Any MPU6050 module connected via I2C works. If your board exposes I2C on pins other than A4 and A5, adjust the wiring to match.

## Hardware setup

You need an MPU6050 sensor module and an Arduino. Wire the sensor's SDA pin to A4 and its SCL pin to A5, which are the default I2C pins on Uno and Nano boards.

At startup the sketch sets the accelerometer range to ±8 g, the gyroscope range to ±500 deg/s, and the low-pass filter bandwidth to 21 Hz.

## Step by step

### 1. Arduino sketch (`MPU6050.ino`)

The sketch depends on the **Adafruit MPU6050** and **Adafruit Unified Sensor** libraries. In the Arduino IDE, go to **Sketch > Include Library > Manage Libraries**, search for "Adafruit MPU6050" and install it, then do the same for "Adafruit Unified Sensor".

With both installed, open the `MPU6050.ino` sketch, connect the MPU6050 sensor, and upload the code to your Arduino.

Each frame starts with `$` and ends with `;`. A comma (`,`) separates the fields inside it (acceleration, gyroscope, temperature):

```
$accel_x,accel_y,accel_z,gyro_x,gyro_y,gyro_z,temperature;
```

`accel_x`, `accel_y` and `accel_z` are in m/s².

`gyro_x`, `gyro_y` and `gyro_z` are in deg/s, an angular rate. The Gyroscope widget expects absolute angles in degrees, so this project feeds the raw rate values in directly, smoothed and wrapped to ±180°, rather than a true integrated orientation. For accurate attitude tracking, apply the **Integrate Rate to Angle** transform to each gyro dataset.

### 2. Serial Studio configuration

Serial Studio needs to know how to parse the incoming sensor data.

1. If you don't have Serial Studio yet, download and install it from [Serial Studio's website](https://serial-studio.github.io/).
2. Launch Serial Studio, set **Operation Mode** to Project File, and select the `MPU6050.ssproj` file from this project. It contains everything needed to interpret the Arduino's data.

#### Building the project from scratch

To configure it yourself, set these in a new project:

- **Frame start sequence:** `$`.
- **Frame end sequence:** `;`.
- **Frame parser:** split each frame on commas:

  ```js
  function parse(frame) {
      return frame.split(',');
  }
  ```

Then add widgets for acceleration, gyroscope and temperature. The bundled project groups the datasets as **Accelerometer** (`Accelerometer X/Y/Z` in m/s²), **Gyroscope** (`Gyro X/Y/Z` in deg/s), and **Temperature** (a bar widget).

![Serial Studio project setup](doc/project-setup.png)

### 3. Viewing MPU6050 data

Pick the Arduino's serial port, set the baud rate to 115200 (the rate the sketch uses) and connect. Motion data shows up in real time on the g-meter, attitude indicator and the other widgets. You can also log temperature to CSV.

### 4. Declared variant (`MPU6050_Declared/MPU6050_Declared.ino`)

The `MPU6050_Declared` sketch sends the same readings, but with no frame delimiters and no project file. It uses the SerialStudio library from `firmware/arduino` in this repository (see [Device Declarations](../../doc/help/Device-Declarations.md)). The same lines that print the values also declare the Accelerometer, Gyroscope and Temperature groups, their units and their widgets.

Install the SerialStudio library, upload the sketch, set **Operation Mode** to Quick Plot and connect at 115200 baud. The dashboard builds itself on connect, and **Save as Project** keeps it as a project file.

A `#if SS_LIBRARY_VERSION_MAJOR != 1` check pins the library major version, so if a future release is incompatible the build stops and the wire format doesn't change under you. You need a Serial Studio release that includes Device Declarations.

### Troubleshooting

- **No data shown.** Check the port and baud rate selected in Serial Studio first, then the MPU6050 wiring.
- **Incorrect parsing.** The project settings need `$` as the start sequence and `;` as the end sequence, and the frame parser has to split on commas.

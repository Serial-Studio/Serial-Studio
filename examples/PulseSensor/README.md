# Pulse sensor (photoplethysmogram) + Serial Studio example

**What you'll learn:** Quick Plot for a filtered analog signal from an Arduino and CSV export for later analysis.

**Prerequisites:** an Arduino, a pulse sensor on pin A0, and the Arduino IDE. Serial Studio's free features are enough.

## Overview

A heart pulse sensor is connected to an Arduino, and Serial Studio plots what it reads. The sketch takes raw data from the sensor and runs it through a low-pass filter to remove high-frequency noise, then through a moving average filter to smooth the signal further. The filtered signal goes out over serial for real-time visualization.

In Serial Studio, **Quick Plot** draws the data the same way the Arduino IDE's Serial Plotter would. You can also export the data to a playable CSV for later analysis.

![Pulse sensor data in Serial Studio](doc/screenshot.png)

Any pulse sensor module connected to an analog pin on an Arduino works. The program uses A0.

### Photoplethysmogram (PPG) background

A photoplethysmogram (PPG) is a signal that measures changes in blood volume in small blood vessels of the skin. A light source (typically an LED) shines on the skin, and a phototransistor measures how much of that light is reflected or passed through. Each heartbeat changes the amount of blood in the skin, and with it how much light is absorbed. On the waveform, every beat shows up as a peak.

Pulse oximeters often use PPG sensors to measure heart rate and estimate blood oxygen. The signal can also tell you about breathing patterns and blood flow. Its exact shape depends on where the sensor sits on the body, since tissue composition and vascular structure affect it.

## Hardware setup

You need a [pulse sensor](https://pulsesensor.com/) and an Arduino. The sensor's signal output goes to A0.

### Connections

Connect the pulse sensor's signal output to A0 on the Arduino, then wire VCC and GND on
the sensor to 5V and GND on the Arduino.

## Step by step

### 1. Arduino sketch (`PulseSensor.ino`)

The sketch reads the raw analog value from the sensor on A0 and passes it through two filtering stages:

1. Low-pass filter to reduce high-frequency noise in the raw readings.
2. Moving-average filter to smooth the filtered signal further.

It prints the final filtered value to serial at 115200 baud, where Serial Studio picks it up.

### 2. Serial Studio configuration

**Using Quick Plot:**

1. If you don't have Serial Studio yet, download and install it from [Serial Studio's website](https://serial-studio.com/).
2. Connect your Arduino to the computer, launch Serial Studio and pick the right serial port. Set the baud rate to 115200 to match the sketch.
3. In the Setup pane, set **Operation Mode** to Quick Plot. It plots all numeric values it receives, line by line, like the Arduino IDE's Serial Plotter.
4. Export a CSV if you want one. Serial Studio can write a playable CSV file even if you haven't created a project, which is handy for offline analysis or sharing.

![Serial Studio Quick Plot](doc/csv.png)

### 3. Viewing filtered pulse data

With the correct serial port picked and the baud rate at 115200, the filtered pulse signal plots in real time. You can save the data straight from Serial Studio for offline analysis.

### Troubleshooting

- **No data in Quick Plot.** Check the pulse sensor's wiring, then check that the serial port and baud rate match.
- **Noise in the plot.** Adjust the low-pass filter coefficient (`lowPassAlpha`) in the sketch.

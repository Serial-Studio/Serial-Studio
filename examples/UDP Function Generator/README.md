# UDP function generator example

**What you'll learn:** a UDP source and Quick Plot, using a program that sends sine, triangle, sawtooth and square waveforms as CSV.

**Prerequisites:** the UDP function generator program included in the folder. Serial Studio's free features are enough.

## Overview

The **UDP function generator** program generates multiple real-time waveforms (sine, triangle, sawtooth, and square) and transmits them over UDP. Its output is CSV-formatted, so Serial Studio can plot the waveforms as they arrive.

Quick Plot is enough to visualize data coming in over UDP, which makes this a handy way to test and analyze waveform generation.

![Serial Studio with UDP function generator](doc/screenshot.png)

### Function generator background

A function generator produces electrical waveforms for testing circuits, analyzing systems, and generating real-time signals. This program simulates one. No physical signal comes out of it: the output goes over a UDP socket.

You can use the waveforms to test UDP-based communication, or to stress-test Serial Studio and find bugs. They also help when you want to visualize signal behavior in an application, or learn and experiment with waveform generation and signal processing.

## Program features

- Four waveform types: sine, triangular, sawtooth, and square.
- You choose the number of waveforms to generate, the frequency, phase, and type of each one, and the transmission interval.
- Optional verbose output prints the real-time data to the console.
- Aliasing protection: the program warns if the frequency is too high for smooth reconstruction.
- `udp_function_generator.c` has the full list of customizable options.

## Getting started

### Requirements

- GCC or any compatible C compiler.
- Linux, macOS, or Windows (the program uses Winsock natively, so MinGW works without WSL).
- [Serial Studio](https://serial-studio.com/) for real-time visualization.

### 1. Compile the program

On UNIX systems:

```bash
gcc -o udp_function_generator udp_function_generator.c -lm
```

On Windows:

```bash
gcc -o udp_function_generator.exe udp_function_generator.c -lws2_32 -lm
```

### 2. Run the program

```bash
./udp_function_generator [-p port] [-i interval] [-n num_functions] [-v]
```

**Command-line options:**

- `-p <port>`: UDP port (default `9000`).
- `-i <interval>`: transmission interval in milliseconds (default `1.0` ms).
- `-n <num_functions>`: number of waveforms to generate, from `1` to `16` (default `1`).
- `-v`: enable verbose output (prints generated data to the console).

**Example:**

```bash
./udp_function_generator -p 9000 -i 5 -n 3 -v
```

### 3. Visualize data in Serial Studio

1. Download and install Serial Studio from the [official site](https://serial-studio.com/), if you haven't already.
2. Configure the connection:
   - Set **Connection** to **Network Socket**.
   - Pick **UDP** as the socket type.
   - Set **Remote Address** to `localhost`.
   - Set both the local and remote ports to match the program's `-p` option (default `9000`).
3. In the Setup pane, select the **Quick Plot** option. It plots numeric values transmitted via UDP in real time.
4. Run the program. The waveforms show up in Serial Studio's real-time plot.

## Step by step

### Waveform configuration

The program prompts you to configure the waveforms when it starts:

1. Enter the waveform type (`sine`, `triangle`, `saw`, or `square`).
2. Enter the frequency in Hertz.
3. Enter the phase in radians.

It validates your input. If a frequency is too high relative to the sampling rate, it warns about aliasing or distortion.

### Data transmission

Waveform data goes out as a comma-separated string over UDP, at the interval you specified. Serial Studio can display it, and so can any UDP client if you'd rather analyze it elsewhere.

### Troubleshooting

- **No waveforms in Serial Studio.** The UDP port has to match between the program and Serial Studio, and the host has to be `localhost`.
- **Distorted waveforms.** Lower the frequency if it's approaching the Nyquist limit. The program issues warnings for frequencies near this threshold. If the frequencies look fine, please open a [bug report](https://github.com/Serial-Studio/Serial-Studio/issues/new?assignees=alex-spataru&labels=bug&projects=&template=bug_report.yml).
- **No data output.** Check that the program is running and that the network configuration is correct.

## Examples

### Example 1: single sine wave

Command:

```bash
./udp_function_generator -p 9000 -i 1 -n 1 -v
```

Configuration:

- Waveform type: `sine`.
- Frequency: `10 Hz`.
- Phase: `0 radians`.

### Example 2: multiple waveforms

Command:

```bash
./udp_function_generator -p 8000 -i 5 -n 3 -v
```

Configuration:

1. Waveform 1: `triangle`, `5 Hz`, `0 radians`.
2. Waveform 2: `saw`, `20 Hz`, `1.5 radians`.
3. Waveform 3: `square`, `50 Hz`, `0 radians`.

Serial Studio shows all three waveforms in real time, with a 5 ms sampling interval.

### Example 3: high-frequency warning

If the frequency exceeds 80% of the Nyquist rate, the program prints a warning:

```plaintext
Warning: Frequency 450.00 Hz approaches the Nyquist rate (500.00 Hz). Consider reducing it below 400.00 Hz to ensure smooth waveform reconstruction.
```

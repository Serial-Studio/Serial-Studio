# Vibration test rig

**What you'll learn:** a Waterfall widget in Campbell mode and two Canvas Widget groups, all driven by one UDP stream with a Lua frame parser.

**Prerequisites:** Serial Studio Pro and Python 3 for the simulator.

A Python script simulates a small electric motor on a test bench. A single accelerometer channel sees rotational imbalance, misalignment, a non-integer bearing-defect harmonic, and broadband noise, while a stereo microphone in the enclosure picks up the airborne sound. The script sweeps the motor's RPM up and down so the **Waterfall** widget renders an order-tracking spectrogram. Two **Canvas** widgets draw an audio VU meter and a live system schematic from the same UDP stream.

## Overview

This example exercises both Pro widgets, Waterfall and Canvas:

- **Waterfall (Campbell mode).** The vibration channel feeds a 512-sample FFT at 1 kHz. The waterfall's Y axis is bound to the RPM dataset, which turns the spectrogram into a Campbell diagram (frequency on X, RPM on Y, amplitude as color). Order lines (1×, 2×, 3×) appear as straight rays through the origin. The bearing harmonic at 5.43× shows up as a diagonal line at a different slope.
- **Canvas (audio VU meter).** A broadcast-style stereo VU with green/yellow/red zones and dB-scale tick labels. Its peak-hold markers hold for 1.4 s before falling away. The whole meter is ~200 lines of JavaScript inside the project file.
- **Canvas (system schematic).** A live diagram of the rig: motor, bracket with accelerometer, and stereo microphones, each stage animated from its own dataset. The motor spins with RPM, the trace follows the vibration channel, and the mics pulse with level. This one takes ~380 lines of JavaScript.

The dashboard also has gauges for motor RPM and RMS vibration, so you can correlate spectrogram features with the sweep position. A rolling-RMS Lua transform on the vibration dataset computes the RMS value.

## Widgets exercised

| Widget                       | Datasets                           | Purpose                                                                |
|------------------------------|------------------------------------|------------------------------------------------------------------------|
| Waterfall (Pro)              | Vibration, with Motor RPM as Y axis | Order-tracking spectrogram (Campbell diagram)                         |
| Canvas (Pro)                 | Mic L, Mic R                       | Stereo VU meter with peak hold                                         |
| Canvas (Pro)                 | Vibration, Motor RPM, Mic L, Mic R | Animated system schematic                                              |
| Gauge                        | Vibration (RMS)                    | Rolling RMS level via a Lua transform                                  |
| Gauge                        | Motor RPM                          | RPM sweep position                                                     |
| Plot                         | Vibration, Mic L, Mic R            | Time-domain traces                                                     |

## Data format

The script emits one CSV frame per millisecond over UDP, terminated by a newline:

```
vibration,rpm,mic_left,mic_right\n
```

| Column     | Units | Range          | Notes                                              |
|------------|-------|----------------|----------------------------------------------------|
| vibration  | g     | -3.0 .. +3.0   | Sum of 1×, 2×, 3× imbalance + 5.43× bearing + noise |
| rpm        | RPM   | 900 .. 4800    | Cosine sweep with the configured period            |
| mic_left   | dB FS | -60 .. +6      | Tracks vibration envelope plus jitter              |
| mic_right  | dB FS | -60 .. +6      | Independent jitter from `mic_left`                 |

## Usage

### 1. Start the simulator

For a quick look you can skip this step and jump to **2. Configure Serial Studio**: the project includes a control loop that launches `vibration_test_rig.py` with its defaults automatically when you connect. To explore the optional arguments below, run the simulator yourself before connecting, so the two don't run at once:

```bash
python3 vibration_test_rig.py
```

**Optional arguments:**

- `--host HOST`. UDP destination (default: `127.0.0.1`).
- `--port PORT`. UDP port (default: `9000`).
- `--rate RATE`. Sample/emission rate in Hz (default: `1000`).
- `--rpm-min N`. Minimum RPM (default: `900`).
- `--rpm-max N`. Maximum RPM (default: `4800`).
- `--sweep-period SEC`. Seconds for one full up + down sweep (default: `18`).
- `--imbalance G`. 1× rotational imbalance amplitude in g (default: `1.4`).
- `--bearing-amp G`. Bearing-defect harmonic amplitude in g (default: `0.45`).
- `--noise G`. Broadband noise amplitude in g (default: `0.08`).

**Examples:**

```bash
# Healthy motor (no bearing fault)
python3 vibration_test_rig.py --bearing-amp 0.0

# Loud bearing defect with a faster sweep so you can see the order line move
python3 vibration_test_rig.py --bearing-amp 1.2 --sweep-period 8

# Quiet rig (subtle harmonics, low noise)
python3 vibration_test_rig.py --imbalance 0.4 --noise 0.02
```

Every two seconds the script logs the frame count and the current RPM/vibration.

### 2. Configure Serial Studio

1. Open Serial Studio (Pro build, since the Canvas and Waterfall widgets are commercial features).
2. Click **Open Project** in the toolbar (or **Select Project File** in the Setup pane) and choose `VibrationTestRig.ssproj`.
3. The Network/UDP source is preconfigured for `127.0.0.1:9000`. Hit **Connect**.

You should see:

- The **Vibration (Campbell)** group renders the Campbell diagram. Order lines from the imbalance harmonics trace out as the RPM sweeps.
- In the **VU Meter** group, two horizontal bars rise and fall. Their peak-hold markers linger for ~1.4 s.
- The **System Schematic** group animates the motor, bracket, and microphones in step with the live data.
- The **Vibration Gauge** and **RPM trend** gauges track the rolling RMS level and the cosine sweep.

## What to play with

- Open the **Project Editor** and pick either Canvas group. The JS source is right there in the editor. Tweak the color zones, the peak-hold time or the motor animation, then close the editor window: the code commits automatically and the widget recompiles.
- Disable the bearing harmonic (`--bearing-amp 0`). The diagonal line in the waterfall disappears and only the rays from the integer harmonics are left.
- Lower `--rate` to 250 Hz. The waterfall still renders cleanly, because the FFT sampling rate is fixed at 1 kHz inside the project. The Canvas widgets' `onFrame()` runs on the dashboard's UI refresh rate (default 60 Hz), so it ticks at the same rate at both 1000 Hz and 250 Hz. Only dropping `--rate` below 60 Hz would slow it down.

## Files

- `vibration_test_rig.py`: the UDP emitter.
- `VibrationTestRig.ssproj`: Serial Studio project with 5 groups, two Canvas scripts, Waterfall in Campbell mode and a Lua CSV parser.

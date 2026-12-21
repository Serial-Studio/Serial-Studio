# Serial Studio audio pipeline validator

**What you'll learn:** how to check the acquisition pipeline end to end by recording audio through the Audio driver and converting the exported CSV back into a playable WAV file.

**Prerequisites:** Serial Studio Pro, Python 3 with `numpy`, and a microphone or other audio source.

## Overview

`csv2wav.py` converts audio data recorded via Serial Studio's Audio driver into playable WAV files. It's for developers who test Serial Studio's data pipeline integrity with audio signals like voice, tones, or music: if the reconstructed `.wav` file sounds like the original, the I/O pipeline works.

You don't need extra hardware. Serial Studio, a microphone or audio source, and this Python script are enough.

> The Audio driver needs a Serial Studio Pro license (a free trial unlocks it too). See [serial-studio.com](https://serial-studio.com/) for details.

![Audio pipeline validator](doc/screenshot.png)

## Audio format

Serial Studio logs audio samples to CSV like this:

```csv
Elapsed (s),Audio Input/Channel 1,Audio Input/Channel 2,...
0.000000,0.000000,0.002541,...
```

The first column, `Elapsed (s)`, is a relative timestamp that the script uses to auto-detect the sample rate. The remaining columns are the audio samples for each channel, and any header ending in `Channel <n>` counts. How many there are (mono, stereo, surround, and so on) depends on how many channels are logged.

## Features

The script converts any Serial Studio CSV into a valid `.wav` file, whether the audio is mono, stereo, or multichannel. It auto-detects the sample rate from the `Elapsed (s)` column (fallback 44,100 Hz), and it removes DC offset and normalizes each channel automatically. Listening to the reconstructed audio is a way to debug Serial Studio pipelines.

There are CLI options for:

- Sample rate override (`--rate`).
- Input sample format (`--in_format`: `float32`, `int16`, `int24`, `int32`, `uint8`).
- TPDF dither before quantization (`--dither`).

## How to use

### 1. Record audio in Serial Studio

- Set the input source (bus type) to Audio.
- Configure the number of channels (1 = mono, 2 = stereo, and so on).
- Enable data logging to a `.csv` file.
- Speak, play music, or record any sound.

### 2. Convert CSV to WAV

```bash
python3 csv2wav.py path/to/audio.csv
```

The output path, sample rate, and format are optional:

```bash
python3 csv2wav.py path/to/audio.csv output.wav --rate 48000 --in_format int16
```

### 3. Listen to the result

Open the generated WAV file in any media player and compare it to your original source (mic recording, test tone, and so on). Clean, accurate playback means the data path works end to end.

## Supported input sample formats

| Format   | Bit depth | Range                       |
|----------|-----------|-----------------------------|
| float32  | 32-bit    | -1.0 to 1.0                 |
| int16    | 16-bit    | -32768 to 32767             |
| int24    | 24-bit    | -8388608 to 8388607         |
| int32    | 32-bit    | -2147483648 to 2147483647   |
| uint8    | 8-bit     | 0 to 255 (biased unsigned)  |

Default is `float32`. The format describes the values stored in the CSV; the output WAV is always 16-bit PCM.

## Example use case

As a developer or tester, you inject an audio signal into Serial Studio using a virtual mic or file playback, and Serial Studio logs the raw data into a CSV file. You then run `csv2wav.py` to convert it back into a WAV and listen to check whether it matches the original audio.

If it sounds correct, the pipeline works. A WAV that's clipped, noisy, or silent means you should check device config, sample rate, or formatting.

## Files

- `csv2wav.py`: the core CSV to WAV conversion script.
- `README.md`: project documentation and usage guide.

## Dependencies

- Python 3.x.
- `numpy` (install via pip).

```bash
pip install numpy
```

## Command-line usage

```bash
python3 csv2wav.py input.csv [output.wav] [--rate <hz>] [--in_format <type>] [--dither]
```

- `input.csv`: CSV file exported from Serial Studio.
- `output.wav`: optional name for the output WAV file.
- `--rate`: optional sample rate in Hz; when omitted it is derived from the `Elapsed (s)` column, falling back to 44100.
- `--in_format`: input format (`float32`, `int16`, `int24`, `int32`, `uint8`).
- `--dither`: apply TPDF dither before int16 quantization.

> [!TIP]
> For advanced resampling, route audio through a [virtual loopback device](https://existential.audio/blackhole/) and set the target frequency with [Serial Studio](https://github.com/Serial-Studio/Serial-Studio). Then run `csv2wav.py` to export at the new frequency. This produces clean downsampling results suitable for slowed and reverb style mixes.

## Troubleshooting

- If the WAV plays silence, check whether your CSV has audio values or only zeros.
- Distortion: the input values may exceed [-1, 1]. Normalize or rescale them properly.
- When the channels come out in the wrong order, check that your audio source is mapped correctly in Serial Studio.

# Moving Average

Replaces each value with the mean of the latest samples. It is the
simplest way to quiet random noise on a reading that changes slowly.

## How It Works

```
output = (x[n] + x[n-1] + ... + x[n-N+1]) / N
```

Every sample in the window counts the same. Noise that is random from
one sample to the next shrinks by about the square root of the window:
a window of 16 cuts it to a quarter. Until the window has filled, the
output is the mean of the samples received so far.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Window (samples) | integer | 8 | 2 to 1025 | How many of the latest samples are averaged. |

## Tuning

Double the window to remove more noise; expect the output to trail a
change by about half the window. A step in the input turns into a ramp
that lasts one window. If spikes are the problem rather than noise, use
**Median** or **Spike Rejection**: a single wild sample drags the mean
for a whole window.

The window is counted in samples, so the same setting smooths over a
shorter time on a faster source. Use **Exponential Smoothing** or
**Low-Pass** to set the smoothing in seconds or hertz instead.

## Notes

A text value passes through untouched and starts the filter over: the
number after it is taken as a first reading. The filter also starts
again from scratch on every connection.

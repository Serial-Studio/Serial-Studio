# Spike Rejection

Replaces outliers with the local median and leaves every other sample
exactly as it arrived. Use it when a sensor glitches now and then and
the rest of the signal must not be smoothed.

## How It Works

This is the Hampel identifier. For each new value, the filter takes the
median of the latest samples and a robust estimate of their spread (the
median absolute deviation, scaled to match a standard deviation). A
value further from the median than the threshold times that spread is
replaced by the median. Anything else passes through unchanged.

The raw value stays in the window even when it is replaced. If the
signal has moved to a new level and stays there, that level becomes
the median after half a window and values pass again.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Window (samples) | odd integer | 7 | 5 to 1025 | Samples a new value is compared against. |
| Threshold (standard deviations) | number | 3 | 0.5 to 100 | How far from the median a value may be before it is replaced. Lower rejects more. |

The window must be odd. Until it has filled, values pass through
unchanged.

## Tuning

Start at a threshold of 3. Lower it if glitches still get through, raise
it if real fast changes are being clipped. Make the window more than
twice the longest glitch.

A signal that sits perfectly still has no spread, so the smallest change
looks like an outlier and is held back for half a window. If the value
is quantized into steps, raise the threshold or use **Median** instead.

## Notes

A text value passes through untouched and starts the filter over: the
number after it is taken as a first reading. The filter also starts
again from scratch on every connection.

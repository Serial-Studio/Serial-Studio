# Median

Replaces each value with the middle one of the latest samples. Short
spikes disappear completely, and a real step stays as sharp as it was.

## How It Works

The latest samples are kept in order of size, and the output is the one
in the middle. A spike never reaches the middle unless it lasts for more
than half the window, so it has no effect on the output at all. A mean
would have been pulled toward it.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Window (samples) | odd integer | 5 | 3 to 1025 | A spike shorter than half the window is removed. |

The window must be odd, so that there is a middle sample.

## Tuning

Make the window just over twice the longest spike you need to remove: a
window of 5 removes spikes of one or two samples. The output trails the
input by half the window. A larger window also flattens narrow real
peaks, so keep it as small as the spikes allow.

A median does little against ordinary random noise. Use it first to
remove spikes and add a smoothing filter in a transform, or choose
**Spike Rejection** when the rest of the signal must stay untouched.

## Notes

A text value passes through untouched and starts the filter over: the
number after it is taken as a first reading. The filter also starts
again from scratch on every connection.

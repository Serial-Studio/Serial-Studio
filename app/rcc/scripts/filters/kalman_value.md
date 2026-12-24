# Kalman (Constant Value)

Estimates a slowly drifting value from noisy readings. It weighs each
new reading against what it already believes, and works out by itself
how much to trust each one.

## How It Works

The filter assumes the true value stays where it is, apart from a slow
random wander. On every reading it does two things:

```
predict:  uncertainty grows by process noise * time since last sample
correct:  estimate moves toward the reading by a gain between 0 and 1
gain   =  uncertainty / (uncertainty + measurement noise)
```

A noisy sensor (large measurement noise) gives a small gain and a
smooth, slow estimate. A value allowed to wander quickly (large process
noise) gives a large gain and a fast, noisier estimate. The gain settles
on its own after a few samples.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Process noise (units² per second) | number | 0.01 | above 0 | How fast the true value may wander. Higher follows changes sooner and lets more noise through. |
| Measurement noise (units²) | number | 1 | above 0 | Variance of the sensor's noise: the square of its standard deviation while the true value is still. |

## Tuning

Measure the sensor first: hold the quantity still, note how much the
reading scatters, and enter the square of that standard deviation as the
measurement noise. Then adjust the process noise alone. Raise it until
the estimate keeps up with real changes; lower it until the noise is
gone. Only the ratio between the two sets the smoothing, so changing
both by the same factor changes nothing.

On a value that ramps steadily this filter always trails behind. Use
**Kalman (Constant Rate)** for those.

## Sample Rate

The filter is tuned in seconds, so it needs to know how fast the value
arrives. Serial Studio measures that from the timestamps of the incoming
values and tunes the filter to match; the value passes through unfiltered
for the first moments of a connection, until the rate is known. If the
rate later changes, the filter is retuned and keeps running. An audio
source reports its rate up front, so there is no wait.

## Notes

A text value passes through untouched and starts the filter over: the
number after it is taken as a first reading. The filter also starts
again from scratch on every connection.

# One Euro

Smooths hard while the value is still and follows fast moves with little
lag. It was designed for pointing and tracking input, and suits any
reading that alternates between resting and moving quickly.

## How It Works

The filter is a low-pass whose cutoff moves with the signal. It measures
how fast the value is changing, smooths that speed, and sets the cutoff
from it:

```
cutoff = minimum cutoff + speed coefficient * |speed|
```

At rest the speed is near zero and the cutoff is the minimum, so jitter
is removed. During a fast move the cutoff rises and the output keeps up.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Minimum cutoff (Hz) | number | 1 | above 0 | Cutoff while the value is still. Lower removes more jitter at rest. |
| Speed coefficient | number | 0.007 | 0 or more | How much the cutoff rises per unit of speed. Higher cuts the lag during fast moves. |
| Speed cutoff (Hz) | number | 1 | above 0 | Cutoff of the low-pass applied to the measured speed. 1 Hz suits most signals. |

## Tuning

Tune in two steps, as the filter's authors recommend. First set the
speed coefficient to 0 and hold the value still: lower the minimum
cutoff until the jitter is gone. Then move the value quickly and raise
the speed coefficient until the lag is acceptable.

The speed is measured in the dataset's units per second, so the right
coefficient depends on the scale of the value: a reading that spans
thousands of units needs a much smaller coefficient than one that spans
a few. Leave the speed cutoff at 1 Hz unless the output stutters at the
start of a move.

## Sample Rate

The filter is tuned in hertz, so it needs to know how fast the value
arrives. Serial Studio measures that from the timestamps of the incoming
values and tunes the filter to match; the value passes through unfiltered
for the first moments of a connection, until the rate is known. If the
rate later changes, the filter is retuned and keeps running. An audio
source reports its rate up front, so there is no wait.

## Notes

A text value passes through untouched and starts the filter over: the
number after it is taken as a first reading. The filter also starts
again from scratch on every connection.

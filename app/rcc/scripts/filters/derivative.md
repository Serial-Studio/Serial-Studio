# Filtered Derivative

Outputs how fast the value is changing, in units per second. A position
becomes a speed, a level becomes a flow, a temperature becomes a heating
rate.

## How It Works

The filter divides the change between two samples by the time between
them, and passes the result through a first-order lag:

```
output = s / (time constant * s + 1) applied to the input
```

A plain difference between samples amplifies noise without limit, since
noise changes a lot from one sample to the next. The time constant caps
that amplification and is what makes the result usable.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Time constant (s) | number | 0.01 | 0.000001 to 1000000 | Smoothing applied to the rate of change. Longer is quieter and slower. |

## Tuning

Start with a time constant of a few sample periods and lengthen it until
the output is quiet enough. The output then trails the true rate of
change by about one time constant.

The dataset now holds a rate, not the original quantity: change its
units, widget range and alarm bands to match. To keep the original value
as well, add a second dataset that reads the same channel and put the
filter on that one.

The first value reports zero, since there is nothing to compare it with.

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

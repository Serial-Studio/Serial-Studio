# Lead-Lag

A first-order compensator from control engineering, with a gain, a lead
time and a lag time. It can delay a signal, advance it, or correct for
the known slowness of a sensor.

## How It Works

```
output = gain * (lead time * s + 1) / (lag time * s + 1) applied to the input
```

The lag time smooths and delays, like **Exponential Smoothing**. The
lead time does the opposite: it reacts to the rate of change and pushes
the output ahead. A steady input always settles at the input times the
gain.

- Lead time 0: a plain first-order lag.
- Lead time above the lag time: the output leads, overshooting a step
  and then settling back.
- Lead time below the lag time: the output lags, with an immediate
  partial jump followed by a slow approach.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Gain | number | 1 | any | Factor applied to a steady input. |
| Lead time (s) | number | 0.1 | 0 to 1000000 | Time constant of the zero. 0 makes a plain first-order lag. |
| Lag time (s) | number | 1 | 0.000001 to 1000000 | Time constant of the pole. |

## Tuning

To correct a slow sensor, set the lead time to the sensor's own time
constant and the lag time to a tenth of it or less: the reading then
responds roughly ten times faster. Lead amplifies noise by the ratio of
lead to lag, so do not push that ratio further than the noise allows.

To model or imitate a slow process, set the lead time to 0 and the lag
time to the time constant of the process.

The first value sets the output to its settled state for that input, so
there is no start-up swing.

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

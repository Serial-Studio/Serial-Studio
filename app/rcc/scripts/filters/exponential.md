# Exponential Smoothing

Follows the input with a first-order lag. Recent samples count the most
and older ones fade away, which gives smooth output with very little
memory and a response set in seconds.

## How It Works

```
output = output + a * (input - output)
a      = 1 - exp(-1 / (sample rate * time constant))
```

After a step in the input, the output covers 63 % of the change in one
time constant, 95 % in three and 99 % in five. This is the same
response as a resistor-capacitor filter.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Time constant (s) | number | 0.1 | 0.000001 to 1000000 | Time the output takes to cover 63 % of a step in the input. |

## Tuning

Pick the time constant from how fast the real quantity can change: about
a fifth of the quickest change you still want to see. A longer time
constant is quieter and slower. The equivalent cutoff frequency is
`1 / (2 * pi * time constant)`, so 0.1 s is about 1.6 Hz.

The first value is taken as it comes, so the output starts on the signal
and not at zero.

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

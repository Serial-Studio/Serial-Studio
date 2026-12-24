# Notch

Removes one frequency and passes the rest. The usual target is mains
hum, 50 Hz or 60 Hz depending on the country, picked up by a sensor
cable.

## How It Works

The filter has a deep, narrow cut centred on the chosen frequency. The
width of the cut is the frequency divided by Q: at 50 Hz with a Q of 30
the removed band is about 1.7 Hz wide. Frequencies outside it, the
constant level included, pass at full size.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Frequency (Hz) | number | 50 | above 0 | Frequency to remove. Must be below half the sample rate. |
| Q | number | 30 | 0.1 to 1000 | Sharpness: the removed band is the frequency divided by Q. Higher is narrower and rings longer. |

## Tuning

Start with a Q of 30. If the interference drifts a little in frequency
and leaks through, lower Q to widen the cut. If the cut takes away too
much of the nearby signal, raise it. A very high Q takes a long time to
settle after the signal changes.

A Q below 1 makes a very wide cut. If that cut would reach half the
sample rate the filter cannot be built: it stays off and the Problem
Center lists the dataset. Raise Q or lower the frequency.

Mains hum often comes with harmonics at two and three times the
frequency. One filter removes one frequency; if harmonics matter, remove
them in the dataset's transform or lower the bandwidth with a
**Low-Pass**.

## Sample Rate

The filter is tuned in hertz, so it needs to know how fast the value
arrives. Serial Studio measures that from the timestamps of the incoming
values and tunes the filter to match; the value passes through unfiltered
for the first moments of a connection, until the rate is known. If the
rate later changes, the filter is retuned and keeps running. An audio
source reports its rate up front, so there is no wait.

## Notes

The first value sets the filter to its settled state for that input, so
turning it on over a steady signal causes no start-up swing. A text
value passes through untouched and starts the filter over: the number
after it is taken as a first reading. The filter also starts again on
every connection.

# High-Pass

Removes a constant offset and slow drift and keeps everything above a
cutoff frequency. Use it to centre a signal on zero, or to look at
vibration without the slow movement underneath it.

## How It Works

Frequencies above the cutoff pass at full size. At the cutoff the signal
is 3 dB down, and below it the signal falls away by 6 dB per octave for
each step of order. A constant value is removed completely: the output
of a steady input settles at zero.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Cutoff (Hz) | number | 10 | above 0 | Frequency where the response is 3 dB down. Must be below half the sample rate. |
| Order | integer | 2 | 1 to 8 | Steepness of the roll-off: each step adds 6 dB per octave and more delay. |

## Tuning

Put the cutoff well below the slowest change you want to keep and above
the drift you want to remove. After a step in the input the output jumps
and then decays back to zero, over roughly `1 / (2 * pi * cutoff)`
seconds; a lower cutoff keeps that tail around for longer.

The output no longer carries the absolute level, so set the widget range
and any alarm bands around zero.

## Sample Rate

The filter is tuned in hertz, so it needs to know how fast the value
arrives. Serial Studio measures that from the timestamps of the incoming
values and tunes the filter to match; the value passes through unfiltered
for the first moments of a connection, until the rate is known. If the
rate later changes, the filter is retuned and keeps running. An audio
source reports its rate up front, so there is no wait.

## Notes

The response is a Butterworth design: the passband is as flat as the
order allows, with no ripple. The filter runs forward in time only, so
it delays the signal, more near the cutoff and more at a higher order.

The first value sets the filter to its settled state for that input, so
turning it on over a steady signal causes no start-up swing. A text
value passes through untouched and starts the filter over: the number
after it is taken as a first reading. The filter also starts again on
every connection.

# Band-Pass

Keeps only the frequencies between two edges and removes both the slow
drift below them and the noise above them. Use it to pick one component
out of a signal, such as a vibration at a known speed.

## How It Works

Between the two edges the signal passes at full size. At each edge it is
3 dB down, and outside the band it falls away by 6 dB per octave for
each step of order, on both sides. A constant value is removed.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Low edge (Hz) | number | 5 | above 0 | Lower 3 dB frequency of the band. |
| High edge (Hz) | number | 50 | above 0 | Upper 3 dB frequency of the band. Must be below half the sample rate. |
| Order | integer | 2 | 1 to 8 | Steepness of the roll-off: each step adds 6 dB per octave and more delay. |

The low edge must be below the high edge.

## Tuning

Leave some room on each side of the frequency you want: a band much
narrower than the signal's own spread cuts into it and rings for a long
time after every change. If the band has to be narrow, keep the order at
1 or 2.

The output swings around zero, so set the widget range and any alarm
bands accordingly.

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

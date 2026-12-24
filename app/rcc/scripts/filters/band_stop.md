# Band-Stop

Removes the frequencies between two edges and passes everything below
and above them. Use it when interference covers a range of frequencies
and the signal on both sides matters.

## How It Works

Below the low edge and above the high edge the signal passes at full
size, constant level included. At each edge it is 3 dB down, and inside
the band it is cut more deeply the higher the order.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Low edge (Hz) | number | 5 | above 0 | Lower 3 dB frequency of the removed band. |
| High edge (Hz) | number | 50 | above 0 | Upper 3 dB frequency of the removed band. Must be below half the sample rate. |
| Order | integer | 2 | 1 to 8 | Steepness of the roll-off: each step adds 6 dB per octave and more delay. |

The low edge must be below the high edge.

## Tuning

Set the edges just outside the interference. To remove a single
frequency such as mains hum, **Notch** does the job with a narrower cut
and less effect on the rest of the signal.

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

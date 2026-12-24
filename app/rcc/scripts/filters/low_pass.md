# Low-Pass

Keeps slow changes and removes everything above a cutoff frequency. This
is the general-purpose noise filter: set the cutoff just above the
fastest change you care about.

## How It Works

Frequencies below the cutoff pass at full size. At the cutoff the signal
is 3 dB down (about 71 % of its size), and above it the signal falls
away by 6 dB per octave for each step of order. An order-2 filter with
a 10 Hz cutoff passes 1 Hz untouched and cuts 100 Hz to about 1 %.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Cutoff (Hz) | number | 10 | above 0 | Frequency where the response is 3 dB down. Must be below half the sample rate. |
| Order | integer | 2 | 1 to 8 | Steepness of the roll-off: each step adds 6 dB per octave and more delay. |

## Tuning

Work out the fastest real change in the signal and put the cutoff a
little above it. Lower the cutoff for a quieter reading, at the price of
a slower one. Raise the order when noise sits close to the cutoff and
has to be cut hard; order 2 is a good start, and above 4 the step
response starts to overshoot and ring noticeably.

A cutoff at or above half the sample rate cannot work. The filter then
stays off, the value passes through, and the Problem Center says so.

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

# Rate Limiter

Stops the value from changing faster than a set slope. A sudden jump in
the input turns into a ramp in the output.

## How It Works

On every sample the output moves toward the input, but by no more than
the allowed slope times the time since the last sample. While the input
changes more slowly than the limit, the output equals the input exactly.
Rising and falling limits are separate.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Rising rate (units per second) | number | 1 | above 0 | Fastest the output may increase. |
| Falling rate (units per second) | number | 1 | above 0 | Fastest the output may decrease. |

## Tuning

Enter the fastest change the real quantity can make. A tank that cannot
fill faster than 2 litres per second gets a rising rate of 2; any jump
quicker than that is a glitch and is ramped away. Set the two rates
differently when the quantity rises and falls at different speeds, such
as a heater that warms quickly and cools slowly.

A rate limiter does not remove small noise: noise smaller than the
allowed step per sample passes straight through. Combine it with a
smoothing step in the transform if both are needed.

The first value is taken as it comes.

## Sample Rate

The filter is tuned in units per second, so it needs to know how fast the value
arrives. Serial Studio measures that from the timestamps of the incoming
values and tunes the filter to match; the value passes through unfiltered
for the first moments of a connection, until the rate is known. If the
rate later changes, the filter is retuned and keeps running. An audio
source reports its rate up front, so there is no wait.

## Notes

A text value passes through untouched and starts the filter over: the
number after it is taken as a first reading. The filter also starts
again from scratch on every connection.

# Deadband

Holds the value until it has changed by more than a threshold, then
jumps to the new value. It stops a display or an alarm from flickering
on noise that is smaller than the threshold.

## How It Works

The filter remembers the last value it let through. A new value replaces
it only when the two differ by more than the threshold; otherwise the
output stays where it was.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Threshold (units) | number | 0.1 | above 0 | Smallest change that is let through. Set it just above the noise. |

## Tuning

Watch the reading while the quantity is still and set the threshold a
little above the largest wobble. Too small and the noise still gets
through; too large and real small changes are hidden.

The output moves in steps, and it can sit up to one threshold away from
the true value. That makes a deadband a good fit for readouts, LEDs and
alarm bands, and a poor one for plots or for values that feed further
calculations.

## Notes

The filter works sample by sample and does not depend on the sample
rate. A text value passes through untouched and starts the filter
over: the number after it is taken as a first reading. The filter also
starts again on every connection.

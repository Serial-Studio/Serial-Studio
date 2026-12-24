# Kalman (Constant Rate)

Estimates a value that moves steadily, and follows a ramp without
falling behind. It suits positions, levels, temperatures and anything
else that keeps going in one direction for a while.

## How It Works

The filter tracks two things: the value and its rate of change. It
assumes the rate stays constant apart from random pushes, predicts where
the value will be at the next sample, and corrects both the value and
the rate from the difference between that prediction and the reading.

Because it carries the rate along, a steady ramp is predicted exactly
and the estimate sits on it. A one-state filter such as **Kalman
(Constant Value)** or **Exponential Smoothing** would trail behind.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Process noise (units² per second³) | number | 1 | above 0 | How hard the rate of change may be pushed around. Higher follows turns sooner and lets more noise through. |
| Measurement noise (units²) | number | 1 | above 0 | Variance of the sensor's noise: the square of its standard deviation while the true value is still. |

## Tuning

Set the measurement noise from the sensor, as the square of the scatter
you see on a still value. Then adjust the process noise: raise it if the
estimate overshoots or is late when the motion changes direction, lower
it if the estimate is still noisy. Useful values span many decades, so
change it by a factor of ten at a time.

After a sudden step the estimate overshoots a little, because the filter
briefly believes the value is still moving. If the signal is mostly
steps, the constant-value filter fits better.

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

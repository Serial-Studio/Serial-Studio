# Savitzky-Golay

Smooths the signal by fitting a polynomial through the latest samples.
Peaks keep their height and width, where a moving average of the same
length would flatten and widen them.

## How It Works

A polynomial of the chosen order is fitted by least squares to the
samples in the window, and the output is the value of that polynomial at
the middle of the window. The fit reduces to one fixed set of weights,
worked out once when the filter is created, so each sample costs one
weighted sum.

Because the output is read at the middle of the window, it trails the
input by `(window - 1) / 2` samples. Until the window has filled, values
pass through unchanged.

## Parameters

| Parameter | Type | Default | Range | Description |
|-----------|------|---------|-------|-------------|
| Window (samples) | odd integer | 11 | 5 to 1025 | Samples the polynomial is fitted to. Longer smooths more and delays more. |
| Polynomial order | integer | 2 | 2 to 5 | Degree of the fitted polynomial. Higher follows sharp peaks more closely and smooths less. |

The window must be odd and the order must be lower than the window.

## Tuning

Set the window to roughly the width of the narrowest peak you want to
keep, in samples. Order 2 or 3 suits most signals; raise it only when
peaks still come out too low. A window much wider than the features
bends them; a window barely wider than the order removes almost no
noise.

Good for spectra, chromatograms, pulse shapes and anything else where
the shape of a peak is the measurement.

## Notes

A text value passes through untouched and starts the filter over: the
number after it is taken as a first reading. The filter also starts
again from scratch on every connection.

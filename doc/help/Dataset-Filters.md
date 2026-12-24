# Dataset filters (Pro)

A load cell read 100 times a second gives a weight that jitters by a few grams on every sample, and the gauge needle shakes with it. A dataset filter steadies the value before it reaches the dashboard, and you don't write any code for it: pick **Low-Pass** from a list, type a cutoff of `5` Hz, and click **Apply**. Noise at 20 Hz then arrives at about 5 % of its size, and the slow change in weight passes untouched.

A **dataset filter** is a signal filter built into Serial Studio that runs on one dataset's value. There are 17 of them, from a moving average to a Kalman filter. You set each one up through a short form with a help page beside it, which you open with the **Filter** button on a dataset's page in the [Project Editor](Project-Editor.md).

Dataset filters are a **Pro feature**. Applying a filter needs a license or an active trial, and so does connecting with a project that contains one. Looking through the list and reading the help pages needs neither. The 14-day trial starts at first launch of the official build. See [Pro vs Free](Pro-vs-Free.md).

To run a project without a license, open the dataset's filter, choose **No Filter**, and click **Apply**. Removing a filter is always free and can be undone.

## Overview

A filter sits after the dataset's [transform](Dataset-Transforms.md) and before everything that reads the value:

```mermaid
flowchart LR
    A["parse(frame)"] --> B["Raw Value"]
    B --> C["Transform"]
    C --> D["Filter"]
    D --> E["Dashboard, alarms, exports"]
```

Plots, widgets, alarm bands, CSV and MDF4 exports, and the API all receive the filtered number. A dataset without a filter is unchanged, and a dataset can have a filter without having a transform.

Each dataset holds at most one filter, and a filter only acts on numbers. A text value passes through as it came and starts the filter over: the number after it is taken as a first reading, so a sensor that reports "Disconnected" and then returns doesn't blend with what it read before. A reading that isn't a number (NaN) passes through too, and leaves the filter's memory as it was.

### Filter or transform

Both can smooth a signal, and the [transform templates](Dataset-Transforms.md#built-in-templates) include several smoothing scripts. They differ in what you have to know.

A transform is a script. Its smoothing is set per sample (an `alpha`, a window length), so the same script behaves differently when the device sends faster or slower, and changing it means editing code.

A filter is compiled code with a form in front of it. You enter frequencies in hertz and times in seconds, and Serial Studio tunes the filter to the rate the value arrives at. A 5 Hz cutoff stays 5 Hz when the device changes speed. Use a transform for calibration and for logic of your own; use a filter when the job is one of the standard ones in the list below.

## Using the filter dialog

1. Open the **Project Editor** and select a dataset in the tree.
2. Click **Filter** in the toolbar, beside **Transform**. Right-clicking the dataset and choosing **Edit Filter** opens the same dialog.
3. Pick a filter in the list on the left. Its parameters appear at the top right, and its help page below them explains what it does, how it works and how to tune it.
4. Enter the parameters. A value the filter can't accept, such as an even window where an odd one is needed, shows a message above the form and disables **Apply** until you correct it.
5. Click **Apply**.

The [Project Overview diagram](Project-Editor.md#project-overview-diagram) draws a small filter block in front of every dataset that has one, after its transform block. Clicking the block opens the dialog for that dataset.

The filter and its parameters are saved in the project file with the dataset. A project file without filters is written exactly as before.

## Available filters

| Family | Filter | Use it to |
|--------|--------|-----------|
| Smoothing | Moving Average | Average the latest samples to reduce random noise. |
| Smoothing | Exponential Smoothing | Follow the input with a first-order lag set by a time constant. |
| Smoothing | Median | Remove short spikes without blurring edges. |
| Smoothing | Savitzky-Golay | Smooth while keeping the height and width of peaks. |
| Smoothing | Spike Rejection | Replace outliers with the local median and leave other samples alone. |
| Frequency | Low-Pass | Keep slow changes and remove everything above a cutoff frequency. |
| Frequency | High-Pass | Remove offset and slow drift and keep everything above a cutoff frequency. |
| Frequency | Band-Pass | Keep only the frequencies between two edges. |
| Frequency | Band-Stop | Remove the frequencies between two edges. |
| Frequency | Notch | Remove one frequency, such as mains hum, and pass the rest. |
| Estimation | Kalman (Constant Value) | Estimate a slowly drifting value from noisy readings. |
| Estimation | Kalman (Constant Rate) | Estimate a value that moves steadily, following ramps without lag. |
| Estimation | One Euro | Smooth hard at rest and follow fast moves with little lag. |
| Control | Rate Limiter | Stop the value from changing faster than a set slope. |
| Control | Deadband | Hold the value until it has changed by more than a threshold. |
| Control | Filtered Derivative | Output the rate of change per second, smoothed by a time constant. |
| Control | Lead-Lag | Apply a first-order compensator with a gain, a lead time and a lag time. |

The low-pass, high-pass, band-pass and band-stop filters are Butterworth designs of order 1 to 8, and window lengths go up to 1025 samples. For the parameters, defaults and ranges of a filter, see its help page inside the dialog.

### Choosing one

For ordinary noise on a slow reading, start with **Low-Pass** at order 2 and put the cutoff a little above the fastest change you want to see. If the trouble is an occasional wild sample, use **Median**, or **Spike Rejection** when the rest of the signal must stay exactly as measured. Mains hum on a sensor cable is a job for **Notch** at 50 or 60 Hz. A value that ramps steadily, such as a position or a tank level, is tracked without lag by **Kalman (Constant Rate)**. To turn a position into a speed, use **Filtered Derivative** and change the dataset's units to match.

## Sample rate

Twelve of the filters are tuned in hertz or in seconds: all of the Frequency and Estimation families, plus Exponential Smoothing, Rate Limiter, Filtered Derivative and Lead-Lag. They have to know how fast the value arrives.

Serial Studio measures that from the timestamps of the incoming values, over quarter-second windows that hold at least eight samples each, and until the first measurement is in, the value passes through unfiltered. If the rate later moves by more than 5 % and stays there for four windows, the filter is retuned to the new rate and keeps running. An audio source reports its rate up front, so its filters run from the first sample.

A frequency has to stay below half the sample rate: a 50 Hz notch can't work on a value that arrives 80 times a second. Two rarer cases are refused the same way: a notch so wide (a Q below 1) that its stop band reaches half the sample rate, and a cutoff less than about a millionth of the sample rate. When that happens the filter stays off, the dataset shows its unfiltered value, and the [Problem Center](Problem-Center.md) reports it under `script.filter`.

The other five filters (Moving Average, Median, Savitzky-Golay, Spike Rejection and Deadband) count in samples and don't depend on the rate, so their window covers less time on a faster source.

## When a filter starts over

Every filter starts from scratch on each connection. Most of them take the first value as their starting point, so the output begins on the signal instead of climbing up from zero. Windowed filters need the window to fill: Savitzky-Golay and Spike Rejection pass values through until it has, and Moving Average and Median work on the samples received so far.

Editing the project while connected rebuilds every filter, which restarts them the same way.

## Problem Center

The [Problem Center](Problem-Center.md) lists a dataset whose filter isn't running under the `script.filter` checker, with a jump to the dataset. There are two causes: the project names a filter this version of Serial Studio doesn't know (a project saved by a newer version), or the parameters can't work, either on their own or at the sample rate measured on the wire. The dataset shows its unfiltered value in the meantime.

## API

Four commands on the [API](API-Reference.md) cover filters:

| Command | Does |
|---------|------|
| `project.dataset.listFilters` | Returns the catalog: `id`, `name`, `description`, `family` and `needsRate` for each filter. |
| `project.dataset.getFilterSchema` | Returns one filter's parameters with their keys, types, defaults and ranges. Takes `filter`. |
| `project.dataset.getFilter` | Returns the `filter` and `filterParams` of a dataset. Takes `groupId` and `datasetId`. |
| `project.dataset.setFilter` | Sets, changes or removes a dataset's filter. Takes `groupId`, `datasetId`, `filter` and an optional `filterParams` object. |

`setFilter` fills in the default for every parameter you leave out and refuses an unknown filter, an unknown parameter, a fraction where a whole number is needed or a combination the filter rejects, with the reason in the error. `project.dataset.update` applies the same checks. An empty `filter` string removes the filter. Setting or changing one needs a license or an active trial; removing one does not.

```json
{"type": "command", "id": "1", "command": "project.dataset.setFilter",
 "params": {"groupId": 0, "datasetId": 2, "filter": "low_pass",
            "filterParams": {"cutoff": 5, "order": 2}}}
```

The same two fields, `filter` and `filterParams`, can be written through `project.dataset.update`; it does not fill in defaults, so a parameter left out there runs at its default without being stored.

## Rules and limitations

- One filter per dataset. To chain two, do the first step in the dataset's transform.
- Every filter runs forward in time only, so it delays the signal. The help page of each filter says by how much.
- Filtered Derivative and High-Pass change what the number means (a rate, or a value centred on zero). Adjust the dataset's units, widget range and alarm bands after applying them.
- The filter runs on the value Serial Studio received. It can't recover detail the device didn't send: a signal sampled too slowly for its own frequencies is already distorted when it arrives.

## See also

- [Dataset Value Transforms](Dataset-Transforms.md): scripts and formulas that run before the filter.
- [Project Editor](Project-Editor.md): where datasets, transforms and filters are configured.
- [Problem Center](Problem-Center.md): where a filter that cannot run is reported.
- [Data Flow](Data-Flow.md): how a value moves from the device to the dashboard.
- [Pro vs Free](Pro-vs-Free.md): what the trial and the license cover.

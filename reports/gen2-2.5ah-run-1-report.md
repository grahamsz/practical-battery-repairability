# Battery discharge report — good 2.5

Source: `data/runs/good-2.5-gen2-run-1.csv` (original download: `run-1 (3).csv`) · Run ID: 1 · Archive: closed. This is the first test; the separate rerun is in `gen2-2.5ah-run-1-rerun-report.md`.
Times are monotonic device microseconds; the export contains no wall-clock timestamp.

## Executive summary

- **Result:** COMPLETE — low group cutoff (group 5)
- **Delivered capacity:** 2.0967 Ah (83.9% of configured 2.50 Ah)
- **Delivered energy:** 106.018 Wh · energy-weighted voltage 50.56 V
- **Elapsed / load-on time:** 62.68 / 49.83 minutes
- **Average while load-on:** 2.525 A, 127.7 W
- **Lowest recorded cell voltage:** 3.000 V
- **Peak resistor sensor temperature:** 80.5 °C

## Run configuration and outcome

| Setting | Value |
|---|---:|
| Firmware | 1.27 |
| Topology | 14S |
| Parallel | 1P |
| Configured capacity | 2.5 Ah |
| Cell cutoff | 3 V |
| Pack cutoff | 42 V |
| Resistor pause threshold | 80 °C |
| Resistor resume threshold | 65 °C |
| Pack temperature limit | 50 °C |
| Current limit | 3.5 A |
| End state / reason | COMPLETE / low group cutoff |
| End detail | 5 |
| Active time / elapsed | 2989.7 s / 3760.8 s |

## Electrical measurements

| Measurement | Samples | First | Mean | Minimum | Maximum | Last |
|---|---:|---:|---:|---:|---:|---:|
| Bus voltage (V) | 37610 | 57.750 | 50.529 | 42.388 | 57.750 | 42.722 |
| Branch current (A) | 37610 | -0.001 | 2.007 | -0.002 | 2.875 | 1.073 |
| Branch power (W) | 37610 | -0.056 | 101.470 | -0.091 | 163.237 | 45.851 |
| INA die temperature (°C) | 37610 | 28.125 | 29.108 | 24.500 | 31.250 | 27.875 |

Bus voltage minimum occurred at 62.68 min; maximum at -0.00 min.

## Cell-group detail

Readings are asynchronous; the latest values are not one simultaneous pack sweep.

| Group | Samples | First (V) | Mean (V) | Last (V) | Change (mV) | Min (V) | Max (V) | Range (mV) |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 1764 | 4.120 | 3.603 | 3.030 | -1090 | 3.030 | 4.120 | 1090 |
| 2 | 1764 | 4.130 | 3.617 | 3.050 | -1080 | 3.050 | 4.130 | 1080 |
| 3 | 1764 | 4.120 | 3.615 | 3.040 | -1080 | 3.040 | 4.120 | 1080 |
| 4 | 1764 | 4.130 | 3.615 | 3.070 | -1060 | 3.070 | 4.130 | 1060 |
| 5 | 1765 | 4.130 | 3.614 | 3.000 | -1130 | 3.000 | 4.130 | 1130 |
| 6 | 1764 | 4.120 | 3.613 | 3.020 | -1100 | 3.020 | 4.120 | 1100 |
| 7 | 1764 | 4.110 | 3.608 | 3.060 | -1050 | 3.060 | 4.110 | 1050 |
| 8 | 1764 | 4.130 | 3.601 | 3.040 | -1090 | 3.040 | 4.130 | 1090 |
| 9 | 1764 | 4.130 | 3.614 | 3.030 | -1100 | 3.030 | 4.130 | 1100 |
| 10 | 1764 | 4.120 | 3.613 | 3.020 | -1100 | 3.020 | 4.120 | 1100 |
| 11 | 1764 | 4.130 | 3.618 | 3.030 | -1100 | 3.030 | 4.130 | 1100 |
| 12 | 1764 | 4.130 | 3.614 | 3.030 | -1100 | 3.030 | 4.130 | 1100 |
| 13 | 1764 | 4.130 | 3.617 | 3.050 | -1080 | 3.050 | 4.130 | 1080 |
| 14 | 1764 | 4.130 | 3.611 | 3.040 | -1090 | 3.040 | 4.130 | 1090 |

Across all recorded group replies, observed range was 3.000–4.130 V.

## Temperatures

| Sensor | Samples | First (°C) | Mean (°C) | Minimum (°C) | Maximum (°C) | Last (°C) |
|---|---:|---:|---:|---:|---:|---:|
| Resistor | 13972 | 17.25 | 68.10 | 17.25 | 80.50 | 62.75 |
| Pack 1 | 886 | 23.33 | 24.21 | 23.33 | 25.56 | 25.56 |
| Pack 2 | 883 | 22.78 | 23.56 | 22.78 | 25.00 | 25.00 |

Logged COOLING summaries: 70. Configured resistor pause/resume thresholds: 80 / 65 °C.
Peak resistor sensor reading was 80.50 °C, 0.50 °C above the configured pause point. Sensor placement, conversion interval and thermal lag can produce overshoot; the setting is not a guaranteed physical maximum.

## Data quality and communication

- INA records: 37,610; valid/fresh: 37,610/37,610; invalid/stale among valid: 0.
- INA acquisition error count in terminal summary: 0; integration gaps: 0; unmeasured time: 0.000 s.
- INA sample interval: median 100.0 ms; longest 106.3 ms; max read duration 11.80 ms.
- Pack-link recovery count: 4; last link fault: group telemetry stale.
- Terminal record: complete; archive status: closed.
- Event records: 897.
- Event types: SPC 881, transport ready 4, kind 12 4, capacity 4, kind 13 4.

## Notable controller transitions

| Elapsed | State | Load | Reason | Ah | Wh |
|---:|---|---:|---|---:|---:|
| 0.00 min | DISCHARGING | 1 | none | 0.0000 | 0.000 |
| 2.00 min | DISCHARGING | 0 | none | 0.0942 | 5.277 |
| 2.03 min | DISCHARGING | 1 | none | 0.0943 | 5.282 |
| 2.12 min | DISCHARGING | 0 | none | 0.0982 | 5.497 |
| 2.28 min | DISCHARGING | 1 | none | 0.0982 | 5.500 |
| 2.37 min | DISCHARGING | 0 | none | 0.1021 | 5.714 |
| 2.53 min | DISCHARGING | 1 | none | 0.1022 | 5.720 |
| 2.62 min | DISCHARGING | 0 | none | 0.1060 | 5.933 |
| 2.78 min | DISCHARGING | 1 | none | 0.1061 | 5.939 |
| 2.87 min | DISCHARGING | 0 | none | 0.1099 | 6.152 |
| 3.03 min | DISCHARGING | 1 | none | 0.1100 | 6.155 |
| 12.00 min | DISCHARGING | 0 | none | 0.5188 | 28.450 |
| 12.03 min | DISCHARGING | 1 | none | 0.5189 | 28.456 |
| 12.12 min | DISCHARGING | 0 | none | 0.5226 | 28.650 |
| 12.28 min | DISCHARGING | 1 | none | 0.5226 | 28.654 |
| 14.72 min | COOLING | 0 | resistor cooling | 0.6303 | 34.364 |
| 18.63 min | DISCHARGING | 1 | none | 0.6304 | 34.370 |
| 24.72 min | DISCHARGING | 0 | none | 0.8956 | 48.193 |
| 24.75 min | DISCHARGING | 1 | none | 0.8957 | 48.194 |
| 24.84 min | DISCHARGING | 0 | none | 0.8992 | 48.376 |
| 25.00 min | DISCHARGING | 1 | none | 0.8993 | 48.378 |
| 29.38 min | COOLING | 0 | resistor cooling | 1.0846 | 57.785 |
| 33.27 min | DISCHARGING | 1 | none | 1.0847 | 57.790 |
| 39.38 min | DISCHARGING | 0 | none | 1.3386 | 70.400 |
| 39.42 min | DISCHARGING | 1 | none | 1.3387 | 70.405 |
| 39.50 min | DISCHARGING | 0 | none | 1.3421 | 70.571 |
| 39.67 min | DISCHARGING | 1 | none | 1.3421 | 70.573 |
| 49.38 min | DISCHARGING | 0 | none | 1.7332 | 89.430 |
| 49.42 min | DISCHARGING | 1 | none | 1.7332 | 89.432 |
| 49.50 min | DISCHARGING | 0 | none | 1.7364 | 89.586 |
| 49.67 min | DISCHARGING | 1 | none | 1.7365 | 89.588 |
| 55.97 min | COOLING | 0 | resistor cooling | 1.9807 | 100.922 |
| 59.53 min | DISCHARGING | 1 | none | 1.9807 | 100.926 |
| 62.68 min | COMPLETE | 0 | low group cutoff | 2.0967 | 106.017 |

## Chart

![Voltage, current, and resistor temperature over the run](gen2-2.5ah-run-1-report.svg)

## Interpretation notes

- Ah and Wh are measured on the shunt's load branch; tester electronics/fan power outside that branch is excluded.
- Energy-weighted voltage is Wh/Ah, not a point measurement. Cell voltages arrive asynchronously.
- A low-group cutoff means the controller stopped on an individual cell-group threshold; it does not establish that every cell's chemical capacity was exhausted.
- Run times are monotonic values relative to the device boot, not local time or a calendar timestamp.

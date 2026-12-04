# Battery discharge report — good 2.5ah new

Source: `data/runs/good-2.5-gen2-run-1-rerun.csv` (original download: `run-1 (5).csv`) · Run ID: 1 · Archive: closed. This is a separate rerun of the pack tested in `gen2-2.5ah-run-1-report.md`.
Times are monotonic device microseconds; the export contains no wall-clock timestamp.

## Executive summary

- **Result:** COMPLETE — low group cutoff (group 5)
- **Delivered capacity:** 2.1965 Ah (87.9% of configured 2.50 Ah)
- **Delivered energy:** 111.331 Wh · energy-weighted voltage 50.69 V
- **Elapsed / load-on time:** 57.31 / 52.15 minutes
- **Average while load-on:** 2.527 A, 128.1 W
- **Lowest recorded cell voltage:** 3.000 V
- **Peak resistor sensor temperature:** 80.0 °C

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
| Active time / elapsed | 3128.9 s / 3438.5 s |

## Electrical measurements

| Measurement | Samples | First | Mean | Minimum | Maximum | Last |
|---|---:|---:|---:|---:|---:|---:|
| Bus voltage (V) | 34387 | 58.103 | 50.742 | 42.334 | 58.103 | 42.334 |
| Branch current (A) | 34387 | -0.001 | 2.299 | -0.001 | 2.890 | 2.121 |
| Branch power (W) | 34387 | -0.057 | 116.549 | -0.084 | 165.036 | 89.795 |
| INA die temperature (°C) | 34387 | 22.375 | 30.609 | 22.375 | 32.625 | 30.375 |

Bus voltage minimum occurred at 57.31 min; maximum at -0.00 min.

## Cell-group detail

Readings are asynchronous; the latest values are not one simultaneous pack sweep.

| Group | Samples | First (V) | Mean (V) | Last (V) | Change (mV) | Min (V) | Max (V) | Range (mV) |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 1603 | 4.150 | 3.617 | 3.010 | -1140 | 3.010 | 4.150 | 1140 |
| 2 | 1603 | 4.150 | 3.629 | 3.040 | -1110 | 3.040 | 4.150 | 1110 |
| 3 | 1603 | 4.150 | 3.628 | 3.020 | -1130 | 3.020 | 4.150 | 1130 |
| 4 | 1603 | 4.160 | 3.629 | 3.060 | -1100 | 3.060 | 4.160 | 1100 |
| 5 | 1603 | 4.150 | 3.631 | 3.000 | -1150 | 3.000 | 4.150 | 1150 |
| 6 | 1602 | 4.150 | 3.631 | 3.020 | -1130 | 3.020 | 4.150 | 1130 |
| 7 | 1602 | 4.140 | 3.624 | 3.060 | -1080 | 3.060 | 4.140 | 1080 |
| 8 | 1602 | 4.150 | 3.619 | 3.040 | -1110 | 3.040 | 4.150 | 1110 |
| 9 | 1602 | 4.150 | 3.634 | 3.040 | -1110 | 3.040 | 4.150 | 1110 |
| 10 | 1602 | 4.150 | 3.631 | 3.020 | -1130 | 3.020 | 4.150 | 1130 |
| 11 | 1602 | 4.160 | 3.634 | 3.030 | -1130 | 3.030 | 4.160 | 1130 |
| 12 | 1602 | 4.150 | 3.629 | 3.020 | -1130 | 3.020 | 4.150 | 1130 |
| 13 | 1602 | 4.160 | 3.631 | 3.040 | -1120 | 3.040 | 4.160 | 1120 |
| 14 | 1602 | 4.150 | 3.625 | 3.030 | -1120 | 3.030 | 4.150 | 1120 |

Across all recorded group replies, observed range was 3.000–4.160 V.

## Temperatures

| Sensor | Samples | First (°C) | Mean (°C) | Minimum (°C) | Maximum (°C) | Last (°C) |
|---|---:|---:|---:|---:|---:|---:|
| Resistor | 12778 | 19.75 | 68.58 | 19.75 | 80.00 | 73.00 |
| Pack 1 | 804 | 22.78 | 25.17 | 22.78 | 27.78 | 27.78 |
| Pack 2 | 805 | 22.78 | 24.51 | 22.78 | 26.67 | 26.67 |

Logged COOLING summaries: 22. Configured resistor pause/resume thresholds: 80 / 65 °C.
Peak resistor sensor reading was 80.00 °C, 0.00 °C above the configured pause point. Sensor placement, conversion interval and thermal lag can produce overshoot; the setting is not a guaranteed physical maximum.

## Data quality and communication

- INA records: 34,387; valid/fresh: 34,387/34,387; invalid/stale among valid: 0.
- INA acquisition error count in terminal summary: 0; integration gaps: 0; unmeasured time: 0.000 s.
- INA sample interval: median 100.0 ms; longest 106.6 ms; max read duration 12.07 ms.
- Pack-link recovery count: 4; last link fault: group telemetry stale.
- Terminal record: complete; archive status: closed.
- Event records: 815.
- Event types: SPC 802, transport ready 4, kind 12 3, capacity 3, kind 13 3.

## Notable controller transitions

| Elapsed | State | Load | Reason | Ah | Wh |
|---:|---|---:|---|---:|---:|
| 0.00 min | DISCHARGING | 1 | none | 0.0000 | 0.000 |
| 2.00 min | DISCHARGING | 0 | none | 0.0945 | 5.306 |
| 2.03 min | DISCHARGING | 1 | none | 0.0946 | 5.312 |
| 2.12 min | DISCHARGING | 0 | none | 0.0984 | 5.524 |
| 2.28 min | DISCHARGING | 1 | none | 0.0985 | 5.531 |
| 2.37 min | DISCHARGING | 0 | none | 0.1024 | 5.748 |
| 2.53 min | DISCHARGING | 1 | none | 0.1024 | 5.750 |
| 2.62 min | DISCHARGING | 0 | none | 0.1063 | 5.968 |
| 2.78 min | DISCHARGING | 1 | none | 0.1063 | 5.970 |
| 2.87 min | DISCHARGING | 0 | none | 0.1102 | 6.187 |
| 3.03 min | DISCHARGING | 1 | none | 0.1103 | 6.190 |
| 12.00 min | DISCHARGING | 0 | none | 0.5205 | 28.644 |
| 12.03 min | DISCHARGING | 1 | none | 0.5206 | 28.650 |
| 12.12 min | DISCHARGING | 0 | none | 0.5243 | 28.848 |
| 12.28 min | DISCHARGING | 1 | none | 0.5243 | 28.850 |
| 18.48 min | COOLING | 0 | resistor cooling | 0.7970 | 43.270 |
| 22.14 min | DISCHARGING | 1 | none | 0.7971 | 43.275 |
| 28.48 min | DISCHARGING | 0 | none | 1.0700 | 57.341 |
| 28.51 min | DISCHARGING | 1 | none | 1.0701 | 57.346 |
| 28.59 min | DISCHARGING | 0 | none | 1.0735 | 57.522 |
| 28.76 min | DISCHARGING | 1 | none | 1.0736 | 57.526 |
| 38.48 min | DISCHARGING | 0 | none | 1.4764 | 77.560 |
| 38.51 min | DISCHARGING | 1 | none | 1.4765 | 77.565 |
| 38.59 min | DISCHARGING | 0 | none | 1.4798 | 77.728 |
| 38.76 min | DISCHARGING | 1 | none | 1.4799 | 77.732 |
| 48.48 min | DISCHARGING | 0 | none | 1.8694 | 96.467 |
| 48.51 min | DISCHARGING | 1 | none | 1.8695 | 96.472 |
| 48.59 min | DISCHARGING | 0 | none | 1.8727 | 96.623 |
| 48.76 min | DISCHARGING | 1 | none | 1.8728 | 96.627 |
| 57.31 min | COMPLETE | 0 | low group cutoff | 2.1964 | 111.329 |

## Chart

![Voltage, current, and resistor temperature over the run](gen2-2.5ah-run-1-rerun-report.svg)

## Interpretation notes

- Ah and Wh are measured on the shunt's load branch; tester electronics/fan power outside that branch is excluded.
- Energy-weighted voltage is Wh/Ah, not a point measurement. Cell voltages arrive asynchronously.
- A low-group cutoff means the controller stopped on an individual cell-group threshold; it does not establish that every cell's chemical capacity was exhausted.
- Run times are monotonic values relative to the device boot, not local time or a calendar timestamp.

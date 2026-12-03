# Battery discharge report — 5ah run 2

Source: `5ah-14s2p-run-1.csv` · Run ID: 1 · Archive: closed
Times are monotonic device microseconds; the export contains no wall-clock timestamp.

## Executive summary

- **Result:** COMPLETE — low group cutoff (group 8)
- **Delivered capacity:** 3.3211 Ah (66.4% of configured 5.00 Ah)
- **Delivered energy:** 166.204 Wh · energy-weighted voltage 50.05 V
- **Elapsed / load-on time:** 85.31 / 79.69 minutes
- **Average while load-on:** 2.501 A, 125.1 W
- **Lowest recorded cell voltage:** 3.000 V
- **Peak resistor sensor temperature:** 80.0 °C

## Run configuration and outcome

| Setting | Value |
|---|---:|
| Firmware | 1.27 |
| Topology | 14S |
| Parallel | 2P |
| Configured capacity | 5 Ah |
| Cell cutoff | 3 V |
| Pack cutoff | 42 V |
| Resistor pause threshold | 80 °C |
| Resistor resume threshold | 65 °C |
| Pack temperature limit | 50 °C |
| Current limit | 3.5 A |
| End state / reason | COMPLETE / low group cutoff |
| End detail | 8 |
| Active time / elapsed | 4781.1 s / 5118.7 s |

## Electrical measurements

| Measurement | Samples | First | Mean | Minimum | Maximum | Last |
|---|---:|---:|---:|---:|---:|---:|
| Bus voltage (V) | 51188 | 57.312 | 50.099 | 44.797 | 57.312 | 44.919 |
| Branch current (A) | 51188 | -0.001 | 2.336 | -0.002 | 2.862 | 1.683 |
| Branch power (W) | 51188 | -0.084 | 116.887 | -0.104 | 161.782 | 75.581 |
| INA die temperature (°C) | 51188 | 20.250 | 27.886 | 20.250 | 29.125 | 28.000 |

Bus voltage minimum occurred at 85.31 min; maximum at -0.00 min.

## Cell-group detail

Readings are asynchronous; the latest values are not one simultaneous pack sweep.

| Group | Samples | First (V) | Mean (V) | Last (V) | Change (mV) | Min (V) | Max (V) | Range (mV) |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 1893 | 4.110 | 3.572 | 3.100 | -1010 | 3.100 | 4.110 | 1010 |
| 2 | 1893 | 4.120 | 3.624 | 3.310 | -810 | 3.310 | 4.120 | 810 |
| 3 | 1893 | 4.090 | 3.605 | 3.220 | -870 | 3.220 | 4.090 | 870 |
| 4 | 1893 | 4.120 | 3.641 | 3.340 | -780 | 3.340 | 4.120 | 780 |
| 5 | 1893 | 4.100 | 3.614 | 3.250 | -850 | 3.250 | 4.100 | 850 |
| 6 | 1893 | 4.090 | 3.602 | 3.230 | -860 | 3.230 | 4.090 | 860 |
| 7 | 1893 | 4.100 | 3.617 | 3.280 | -820 | 3.280 | 4.100 | 820 |
| 8 | 1893 | 4.100 | 3.531 | 3.000 | -1100 | 3.000 | 4.100 | 1100 |
| 9 | 1890 | 4.110 | 3.599 | 3.240 | -870 | 3.240 | 4.110 | 870 |
| 10 | 1889 | 4.100 | 3.593 | 3.200 | -900 | 3.200 | 4.100 | 900 |
| 11 | 1888 | 4.110 | 3.601 | 3.230 | -880 | 3.230 | 4.110 | 880 |
| 12 | 1887 | 4.100 | 3.601 | 3.220 | -880 | 3.220 | 4.100 | 880 |
| 13 | 1887 | 4.080 | 3.588 | 3.250 | -830 | 3.220 | 4.080 | 860 |
| 14 | 1854 | 4.100 | 3.606 | 3.230 | -870 | 3.230 | 4.100 | 870 |

Across all recorded group replies, observed range was 3.000–4.120 V.

## Temperatures

| Sensor | Samples | First (°C) | Mean (°C) | Minimum (°C) | Maximum (°C) | Last (°C) |
|---|---:|---:|---:|---:|---:|---:|
| Resistor | 19011 | 17.25 | 70.64 | 17.25 | 80.00 | 73.25 |
| Pack 1 | 966 | 20.56 | 20.56 | 20.56 | 20.56 | 20.56 |
| Pack 2 | 966 | 20.56 | 20.56 | 20.56 | 20.56 | 20.56 |

Logged COOLING summaries: 23. Configured resistor pause/resume thresholds: 80 / 65 °C.
Peak resistor sensor reading was 80.00 °C, 0.00 °C above the configured pause point. Sensor placement, conversion interval and thermal lag can produce overshoot; the setting is not a guaranteed physical maximum.

## Data quality and communication

- INA records: 51,189; valid/fresh: 51,188/51,188; invalid/stale among valid: 0.
- INA acquisition error count in terminal summary: 1; integration gaps: 2; unmeasured time: 0.200 s.
- INA sample interval: median 100.0 ms; longest 200.0 ms; max read duration 12.09 ms.
- Pack-link recovery count: 65; last link fault: group telemetry stale.
- Terminal record: marked partial; archive status: closed.
- Event records: 1,150.
- Event types: SPC 965, transport ready 65, kind 12 40, capacity 40, kind 13 40.

## Notable controller transitions

| Elapsed | State | Load | Reason | Ah | Wh |
|---:|---|---:|---|---:|---:|
| 0.00 min | DISCHARGING | 1 | none | 0.0000 | 0.000 |
| 2.00 min | DISCHARGING | 0 | none | 0.0927 | 5.104 |
| 2.03 min | DISCHARGING | 1 | none | 0.0927 | 5.106 |
| 2.12 min | DISCHARGING | 0 | none | 0.0965 | 5.313 |
| 2.28 min | DISCHARGING | 1 | none | 0.0966 | 5.315 |
| 2.37 min | DISCHARGING | 0 | none | 0.1004 | 5.522 |
| 2.53 min | DISCHARGING | 1 | none | 0.1004 | 5.525 |
| 2.62 min | DISCHARGING | 0 | none | 0.1042 | 5.731 |
| 2.78 min | DISCHARGING | 1 | none | 0.1042 | 5.735 |
| 2.87 min | DISCHARGING | 0 | none | 0.1080 | 5.940 |
| 3.03 min | DISCHARGING | 1 | none | 0.1080 | 5.942 |
| 12.00 min | DISCHARGING | 0 | none | 0.5065 | 27.106 |
| 12.03 min | DISCHARGING | 1 | none | 0.5066 | 27.109 |
| 12.12 min | DISCHARGING | 0 | none | 0.5102 | 27.296 |
| 12.28 min | DISCHARGING | 1 | none | 0.5102 | 27.299 |
| 22.00 min | DISCHARGING | 0 | none | 0.9289 | 48.947 |
| 22.03 min | DISCHARGING | 1 | none | 0.9289 | 48.949 |
| 22.12 min | DISCHARGING | 0 | none | 0.9324 | 49.129 |
| 22.28 min | DISCHARGING | 1 | none | 0.9325 | 49.133 |
| 27.65 min | COOLING | 0 | resistor cooling | 1.1608 | 60.804 |
| … | … middle transitions omitted … | — | — | — | — |
| 37.77 min | DISCHARGING | 0 | none | 1.4395 | 74.971 |
| 37.93 min | DISCHARGING | 1 | none | 1.4395 | 74.972 |
| 47.65 min | DISCHARGING | 0 | none | 1.8452 | 95.287 |
| 47.68 min | DISCHARGING | 1 | none | 1.8452 | 95.289 |
| 47.77 min | DISCHARGING | 0 | none | 1.8486 | 95.459 |
| 47.93 min | DISCHARGING | 1 | none | 1.8487 | 95.461 |
| 57.65 min | DISCHARGING | 0 | none | 2.2485 | 115.204 |
| 57.68 min | DISCHARGING | 1 | none | 2.2485 | 115.206 |
| 57.77 min | DISCHARGING | 0 | none | 2.2519 | 115.371 |
| 57.93 min | DISCHARGING | 1 | none | 2.2519 | 115.373 |
| 67.65 min | DISCHARGING | 0 | none | 2.6457 | 134.513 |
| 67.68 min | DISCHARGING | 1 | none | 2.6457 | 134.515 |
| 67.77 min | DISCHARGING | 0 | none | 2.6490 | 134.674 |
| 67.93 min | DISCHARGING | 1 | none | 2.6490 | 134.676 |
| 77.65 min | DISCHARGING | 0 | none | 3.0345 | 153.011 |
| 77.68 min | DISCHARGING | 1 | none | 3.0345 | 153.013 |
| 77.77 min | DISCHARGING | 0 | none | 3.0377 | 153.160 |
| 77.93 min | DISCHARGING | 1 | none | 3.0377 | 153.162 |
| 85.31 min | COMPLETE | 0 | low group cutoff | 3.3210 | 166.202 |

## Chart

![Voltage, current, and resistor temperature over the run](5ah-14s2p-second-discharge-report.svg)

## Interpretation notes

- Ah and Wh are measured on the shunt's load branch; tester electronics/fan power outside that branch is excluded.
- Energy-weighted voltage is Wh/Ah, not a point measurement. Cell voltages arrive asynchronously.
- A low-group cutoff means the controller stopped on an individual cell-group threshold; it does not establish that every cell's chemical capacity was exhausted.
- Run times are monotonic values relative to the device boot, not local time or a calendar timestamp.

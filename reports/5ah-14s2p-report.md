# 5 Ah 14S2P pack — first discharge report

Source files in `data/runs/`, in discharge order: `5ah-14s2p-run-51.csv`, `5ah-14s2p-run-85.csv`, `5ah-14s2p-run-93.csv`, `5ah-14s2p-run-246.csv`. The duplicate original download `run-51 (1).csv` was excluded; it is byte-for-byte identical to the original `run-51.csv` export. The owner confirmed these four unique runs continued one discharge from full with no intervening charge. `5ah-14s2p-run-1.csv` is a separate second discharge and is not included in these totals.

## Result

The pack delivered **3.2985 Ah and 164.645 Wh** through the tester load branch before **group 8 reached the 3.00 V cutoff** in run 246. That is **66.0% of the configured 5.00 Ah**. Measured load-on time across the four segments was **79.18 minutes**. Energy divided by charge gives a discharge-weighted pack voltage of **49.91 V**. The pack is 14S2P, so group 8 is a parallel pair; these archives do not identify which cell in the pair limits it.

| Segment | Firmware | Result | Ah | Wh | Load-on time | Measurement note |
|---|---:|---|---:|---:|---:|---|
| 51 | 1.23 | FAULT: INA current/shunt mismatch | 0.1033 | 5.636 | 2.25 min | 0.100 s unmeasured |
| 85 | 1.25 | FAULT: EGO bus busy 20 ms | 0.0243 | 1.320 | 0.53 min | No integration gap |
| 93 | 1.26 | Interrupted archive while cooling | 0.2636 | 14.019 | 5.90 min | Last summary used; no END |
| 246 | 1.27 | COMPLETE: group 8 low-voltage cutoff | 2.9074 | 143.670 | 70.50 min | 0.200 s unmeasured |
| **Total** | | | **3.2985** | **164.645** | **79.18 min** | |

## Cell-group result

At the end of run 246, the last available group voltages were: 1: 3.11, 2: 3.29, 3: 3.20, 4: 3.32, 5: 3.24, 6: 3.19, 7: 3.22, **8: 3.00**, 9: 3.22, 10: 3.17, 11: 3.22, 12: 3.22, 13: 3.23, 14: 3.25 V. These readings are asynchronous, but the controller's terminal reason also names group 8. Group 1 was the next lowest last reading, 0.11 V above group 8.

Run 246 began with group voltages around 3.88–3.93 V, consistent with continuation after the preceding segments. Its resistor sensor reached 83.5 °C; the pack temperature sensors reached 24.4 and 23.3 °C. The earlier interrupted run 93 recorded 86.2 °C at the resistor sensor.

## Data limits

- Run 93 has no END record. Its last SUMMARY (0.2636 Ah, 14.019 Wh) is the best recorded total for that segment. Its archive is marked interrupted.
- Run 93's final cell replies occur around 262 seconds after boot, while its last summary is around 673 seconds. Its 508 pack-link recoveries make its later group voltages unusable for identifying weak pairs.
- Runs 51 and 246 report integration gaps totaling approximately 0.300 seconds. Their effect on the combined Ah/Wh total is small at the recorded current, but it is not exactly zero.
- The tester measures its load branch. Pack electronics and any energy consumed between named runs are outside this summed total. This report depends on the owner's confirmation that no charging occurred between segments.
- A 14S2P group voltage represents two parallel cells. Selecting individual cells for a rebuild requires individual cell tests.

## Combined archive

`data/combined/5ah-14s2p-continuous.csv` appends the four unique CSV exports in order, retaining all source fields and run IDs. It adds `segment`, `source_file`, and cumulative Ah/Wh columns on SUMMARY and END rows. Device timestamps reset between runs; row order, rather than `time_us`, gives the continuous discharge order.

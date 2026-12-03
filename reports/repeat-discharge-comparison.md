# Repeat discharge comparison

These results compare separate discharges of the same named packs. Capacity and energy are measured through the tester load branch. Percent changes use the first discharge as the baseline.

| Pack | First discharge | Second discharge | Change in capacity | Change in energy | Cutoff group |
|---|---:|---:|---:|---:|---:|
| 5 Ah, 14S2P | 3.2985 Ah; 164.645 Wh | 3.3211 Ah; 166.204 Wh | +0.0225 Ah (+0.68%) | +1.559 Wh (+0.95%) | 8 in both |
| Good 2.5 Ah, 14S1P | 2.0967 Ah; 106.018 Wh | 2.1965 Ah; 111.331 Wh | +0.0998 Ah (+4.76%) | +5.313 Wh (+5.01%) | 5 in both |

The 5 Ah results differ by less than 1% in capacity and energy. The good 2.5 Ah second test delivered about 5% more than its first test. Each pack reached the same limiting group in both discharges.

The first 5 Ah discharge is a sum of four consecutive segments ([combined archive](../data/combined/5ah-14s2p-continuous.csv), [report](5ah-14s2p-report.md)); it includes faulted and interrupted segments, and its total depends on the recorded continuity between segments. The second discharge is one [run](../data/runs/5ah-14s2p-run-1.csv) ([report](5ah-14s2p-second-discharge-report.md)). The good 2.5 Ah tests are two separate runs: [first](../data/runs/good-2.5-gen2-run-1.csv) ([report](gen2-2.5ah-run-1-report.md)) and [second](../data/runs/good-2.5-gen2-run-1-rerun.csv) ([report](gen2-2.5ah-run-1-rerun-report.md)). Both completed at the configured 3.00 V group cutoff.

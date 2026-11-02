# Full-discharge runs — firmware 1.14

This build adds named EGO 14S discharge runs, DS18B20 resistor protection, and a persistent CSV archive. No hardware has been flashed or validated by the software tests.

## Wiring and mounting

Use one externally powered DS18B20 on GPIO2 (DQ), 3.3 V (VDD), and GND. Fit a 4.7 kΩ pull-up from DQ to 3.3 V, or keep the existing breakout and extend the sensor's three connections. With the usual TO-92 package's flat face toward you and legs pointing down: GND, DQ, VDD from left to right. Verify the component marking before connecting it.

Bond the flat face to the resistor's smooth aluminum side near its center using electrically insulating thermal adhesive. Insulate each leg and provide cable strain relief. This measures case temperature, not the internal resistance element. Keep the fan powered during cooling; do not switch it off with the resistor's LEN-controlled branch. GPIO2 is newly allocated in Config.h. No fan driver/pin is assumed.

The driver checks ROM family/CRC, scratchpad CRC/configuration, completed conversion, and temperature range. It uses 10-bit conversions (0.25°C steps) approximately four times per second. It does not use parasite power or write the sensor EEPROM. Missing, invalid or more-than-2-second-old readings prevent/stop a discharge.

## Run workflow

1. Flash the matching application **and partition table**, using the existing tools/upload.py procedure with USB-only board power. Application-only upload does not install the new archive partition. Do not erase the whole chip: that destroys saved runs.
   Command: `python3 tools/upload.py --port /dev/ttyACM0` (replace the port if needed). `--check` verifies files without accessing the device.
2. Connect the pack and sensor, power the fan, open the local dashboard and wait for READY.
3. Enter a test identifier (1–32 characters; letters/digits, spaces, dots, underscores and hyphens; first character must be a letter/digit). Click Start discharge. The header is written durably before the controller can turn the load on. Reusing a name creates a different run.
4. The named-run panel reports measured Ah, Wh and elapsed time across all cooling intervals. Stop or button 2 ends the run, including while cooling; it cancels automatic resume.
5. At two minutes and every ten minutes thereafter, the run performs four brief load pulses. Each pulse is five seconds ON followed by ten seconds OFF; CSV pulse markers label recovery windows for cell groups 1–4, 5–8, 9–12 and 13–14 in turn. New EGO queries pause around each load transition and throughout the load-on pulse, then resume in its load-off window; a timed-out query is retried against the same group. INA voltage/current sampling and thermal/pack protection continue throughout. Cell/pack freshness enforcement allows the pulse plus up to four seconds for a resumed scan (at most nine seconds). Pulses are aborted into normal cooling if the resistor reaches 80°C, and they do not reset or exclude cumulative Ah/Wh.
6. After saving, download CSV from Saved runs. Runs survive reset, browser closure and power loss. Download is restricted while another test is running/saving. A reboot never restarts a load automatically.
7. New session stops the current run and clears live charts/arming; it does not erase saved runs. A forced reset during final integration marks that saved result partial.

Legacy BENCH remains a 10-second, unarchived supply diagnostic. Its physical/Serial/web start also requires a healthy, cool load sensor; it stops on a sensor/thermal fault and does not automatically resume. EGO starts from physical/Serial controls are rejected with a message to use a named dashboard run. Physical/Serial STOP still works.

## Approved control rules

- At a measured 80°C, turn the resistor OFF. Keep the same named run active. Resume only strictly below 65°C, after at least 60 seconds OFF, with fresh pack data, fresh INA readings, verified OFF current, healthy sensor and all current limits satisfied.
- Keep the load active through missing pack replies or EGO bus-busy timeouts for no more than 60 seconds from the last complete healthy cell/temperature scan. On a fresh transport epoch, probe with the read-only pack configuration query; a valid reply permits scanning to resume at the first unanswered cell, then wrap through the remaining groups to complete a fresh scan. The probe itself does not extend the deadline. A fresh START/ADJUST handshake is also accepted. Only a fresh complete cell/temperature scan restores pack health. Never associate ambiguous late voltage replies with a later cell query. Retries/partial replies do not extend the deadline. Pack recovery does not reinitialize the INA238 or interrupt its acquisition.
- Observed AA40 return-to-status traffic during a session or active run stops immediately, including during the communication grace period. This preserves the reference implementation's conservative pack-stop behavior; the protocol does not provide a documented universal shutdown-bit decoder. Verify actual pack shutdown behavior on hardware.
- Stop at total voltage <=42.0 V from the INA238, received cell voltage <=3.0 V (or the configured tighter cutoff), or received pack temperature >=50°C (or the configured tighter limit).
- Current, reverse-current, INA validity/freshness, failed-switch-off, RMT hardware/heartbeat and logging faults remain immediate stops. Only missing pack telemetry gets the grace period. Faults/cutoffs/user STOP cannot resume automatically.
- The existing four-hour cumulative active-load limit remains. Cooling time is not active-load time. A run ending from duration/storage limits is not a completed full-capacity discharge.

80°C is a measured trip point, not a guaranteed maximum physical temperature. Thermal lag, sensor accuracy and residual heat can produce overshoot. A strict physical 80°C ceiling requires a lower experimentally validated setting.

## Persistence and capacity

The `runs` data partition occupies 0x310000–0xFFFFFF (12.9375 MiB) on the configured 16 MiB flash. The application/NVS offsets remain unchanged. Startup verifies the partition fits the actual flash and scans existing records; scanning a large archive can take time with the load held OFF. There is no automatic format, erase or overwrite. Unknown/non-erased regions are not overwritten.

The versioned append-only journal stores compact typed binary records for raw INA acquisitions, each received cell/temperature update, protocol events, pulse markers and periodic/transition run summaries with sequence numbers, original monotonic timestamps and CRCs. CSV text is generated from these records only when downloaded; it is never stored in flash. A separate bounded queue feeds a low-priority writer. Records are accumulated in RAM and committed with one partition write at 32 records, a full 4 KiB batch, or five seconds, whichever comes first; a run-end commit flushes pending records and the terminal record. Routine summaries are stored every 10 seconds, with state/reason/recovery transitions stored immediately. A full queue, exhausted space or write failure stops the run; the final record has reserved capacity. A failed physical write may leave an interrupted run rather than a terminal record. After power loss, only complete CRC-checked records are exposed; a torn suffix is discarded. The last saved summary may precede the last retained raw reading.

Capacity depends on actual reply rate. At 10 INA records/s, about 8 cell records/s, 4 resistor readings/s, 2 pack readings/s and 0.1 routine summaries/s, binary storage is roughly 0.9 kB/s (about 4 hours in an empty partition, less with older runs). Typical writes are batched to multi-kilobyte chunks; at the estimated rate this is roughly one flash write every 4–5 seconds, not a forced one-second flush. Faster pack replies and extra events use space faster. **Full-rate storage for an arbitrarily large pack or multiple full runs is not guaranteed by the onboard flash.** The dashboard reports total used/free space, largest contiguous free extent and allocated space per run. Any saved recording, including an interrupted one, can be permanently deleted from the dashboard after confirmation; its flash sectors are erased and reused by later recordings. Storage exhaustion stops and marks the run partial rather than silently dropping data or deleting prior tests. Up to 64 runs can be indexed.

Flash writes can delay tasks and RMT interrupts in the installed Arduino SDK. Short writes are used, with no erases during discharge. Real INA/RMT timing under recording must still be bench-tested; placing the writer on another core does not eliminate flash stalls.

## CSV format

Each download is a rectangular, wide CSV with one row per stored binary record. Shared columns hold test ID, run ID, sequence, monotonic timestamp and record type; record-specific fields occupy named columns, with other cells blank. This avoids repeating the metadata once per field and keeps each acquisition/event to one row. `time_us` is the original monotonic microsecond timestamp since that boot, not wall-clock time; initial pack readings can predate BEGIN. BEGIN includes firmware, topology, nominal capacity and control thresholds. INA includes signed current/power, shunt voltage, register power, die temperature, flags, validity, read duration/error detail. CELL includes group, voltage, matched current and age/validity. TEMPERATURE identifies pack1, pack2 or resistor. PULSE marks phase, pulse number, load state and targeted cell-group cohort. SUMMARY/END includes measured Ah/Wh, active/elapsed endpoints, gaps, read errors, state, load command and reason. EVENT includes protocol kind/value/detail/generation/request time. ARCHIVE states whether the run ended cleanly or was interrupted. Missing numeric data is blank. CSV is generated from stored records at download, rather than storing bulky repeated text in flash.

`/api/ego-trace` keeps monotonic `atUs` and adds `atUtc` plus `clockSynced` after Wi-Fi SNTP obtains time. UTC values are estimated from the current synchronized wall clock and monotonic event age; they are null before synchronization. This is diagnostic trace metadata and does not gate testing or alter the monotonic CSV timestamps.

Measured capacity covers the shunt's load branch. Board/buck/fan current bypassing that shunt is not included. The existing whole-pack estimate is separate and uncalibrated; do not label it measured full-pack capacity. Integration uses acquisition times, includes cooling intervals, clips start/end boundaries and never bridges a missing INA interval longer than 250 ms.

## Validation

`python3 tools/test.py` exercises the actual controller, meter, archive, CSV field mapping, JSON serializer, DS18B20 decoder and dashboard logic. The ESP32-S3 build also checks that control/protocol/archive buffers and task stacks are in internal SRAM. These are software checks, not a completed discharge test. Before a full pack run, verify sensor mounting/temperature against a reference, repeated cooling/resume, physical STOP while cooling, 60-second loss/recovery, real pack status shutdown, low-voltage cutoff, recording under Wi-Fi traffic, and power-loss CSV recovery on the hardware.

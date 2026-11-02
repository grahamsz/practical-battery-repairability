V1.27 UPDATE

A configuration probe during link recovery no longer refreshes the pack-data
grace deadline. It permits scanning to resume, but only a fresh complete cell
and temperature sweep marks pack telemetry healthy again.

V1.26 UPDATE

EGO TX busy timeouts during full-run recovery use the existing fixed 60-second
pack-data grace. The INA and pack-voltage protections continue; retries do not
extend the deadline.

V1.25 UPDATE

INA current/shunt mismatch settling now covers both load-on and load-off edges,
including diagnostic pulses. A transient mismatch within two INA conversion
intervals is excluded from shutdown but remains an accounting gap; steady-state
mismatches and independent current/voltage protections are unchanged.

V1.24 UPDATE

Full-run diagnostic pulses now pause new EGO requests while the load is pulsed;
the INA238 continues sampling. EGO scanning resumes during the pulse-off window,
with a bounded cell-freshness grace for the pulse and scan restart. A missed or
malformed cell reply retries the same query twice before a link restart. Full-run
link recovery treats EGO bus-busy timeouts like other pack communication loss
within the same fixed 60-second grace, and probes with the read-only pack configuration query after each
fresh transport reset. A valid reply confirms communication and resumes the scan;
an unsolicited START/ADJUST handshake is also accepted. Up to three timed attempts
fit within the existing 60-second pack-data grace and independent INA protections.
The read-only /api/ego-trace endpoint adds UTC timestamps after asynchronous
NTP synchronization; monotonic atUs remains available and unchanged.

V1.23 UPDATE

Pack communication and INA acquisition start before the saved-recording scan.
Archive initialization in setup only creates the queue and mutex; the archive
worker performs the complete read-only scan on core 0 after EGO is initialized.
Recording, deletion and downloads remain unavailable until scanning finishes.
The dashboard reports scanning and retries the recording list automatically.
The binary recording format and full-sector used/free checks are unchanged.
This targets the startup delay regression; pack-powered validation is required.
The verified working 1.11 image is retained in rollback/v1.11-batched.

V1.22 UPDATE

TX/TX_DONE trace entries include the GPIO output route, output enable and
open-drain state. TX_DONE also reports GPIO interrupt edges observed during
the transmit window. This tests whether the requested waveform reaches the
MCU pin; it does not measure voltage at the battery side of the level shifter.

GET /api/ego-trace returns the last 12 received waveforms, submitted transmit
waveforms, TX completions and protocol fault. The RAM ring freezes on the
first stopRun fault and survives automatic link recovery until reboot. TX
entries describe submitted waveforms, not measured electrical output. Capture
and formatting happen in tasks, not in the RMT callbacks. It does not write
flash or change protocol timing/acceptance rules.

GET /api/diagnostics exposes read-only EGO transport counters, GPIO/RMT state,
last decoded frame bytes and retained link-fault time/detail over Wi-Fi. It
allows pack-powered diagnosis without connecting USB. Detail 300 identifies
ADJUST timeout; 200 topology; 201 capacity; 100/101 temperatures; 1..14 cells.
The transport snapshot includes its own timestamp and generation so stale or
cross-generation observations are distinguishable. This release adds
diagnostics; it does not change the EGO protocol or its timeout policy.
See FULL_DISCHARGE.md for the current named-run, DS18B20, flash archive and CSV behavior.
INA current/shunt mismatch after load transitions now uses a two-conversion settling grace (about 101 ms) to account for averaged INA238 outputs; current, reverse-current and pack-voltage cutoffs remain immediate. The dashboard marks every load ON/OFF transition in retained session history on each chart; other INA faults still hard-latch immediately.
The historical V1.10 notes below are retained for context and are superseded where they differ.

BATTERY TESTER V1.10 — STANDARD LILYGO T-DISPLAY S3 + INA238
Revision 2026-10-13 — INA scheduling, 100kHz I2C and clearer read faults

STATUS
S3 firmware builds with the pinned Arduino-ESP32 3.3.0 / IDF 5.5 toolchain.
The user reports successful bench discharge and, after changing R_EGO5 from
470 ohms to 1k, working EGO communications on this PCB. V1.3 testing also exposed stop/restart,
post-OFF polling and accounting-warning bugs addressed here. V1.10 has NOT been
flashed or hardware-validated by this agent. WiFi/RMT concurrency, recovery and
discharge accuracy still need hardware checks.
See VALIDATION.txt for the checks actually run. No hardware test is claimed
from a compile or host simulation.

V1.10 INA ACQUISITION FOLLOW-UP
The user reported INA238 I2C read failed / stale after the hotspot build; the
exact hardware cause is not yet established. V1.9 changed network credentials,
not the INA driver. V1.10 moves the INA task to core 1 at priority 10 (below
EGO 20 and control 23), away from the high-priority WiFi task on core 0. I2C now
uses the brief's standard-mode 100kHz fallback instead of 400kHz. Sampling is
still 10Hz, with a 20ms transfer timeout and the same 20ms whole-read budget.
These changes reduce two possible contributors; they are not a proven diagnosis
or a verified hardware fix. Pixel_2079 and its existing password are retained.

A successful sequence taking over 20ms used to say "I2C read failed". It now
reports "INA238 read took too long" and remains invalid. Actual transfer faults
record the register and Wire stage/result. The web fault banner shows reading
age, attempt duration and available transfer details; Serial REPORT exposes the
same diagnostics. Wire requestFrom only returns a byte count, so a zero-length
read cannot by itself distinguish NACK, timeout or another driver error.

Load ON remains unavailable during INA faults. All failure/shutdown, freshness,
conversion-ready, configuration, overflow and reverse-current checks remain
active. Healthy subsequent readings do not auto-clear a latched INA fault.
Use New session/RESET to reinitialize and obtain fresh observation, then issue
an explicit Load ON only when READY. If a fault persists, report the new banner
text/details; the build alone cannot establish that the physical bus is healthy.

Task-placement reference: https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-guides/performance/speed.html
INA238 standard/fast I2C modes: https://www.ti.com/lit/ds/symlink/ina238.pdf

V1.9 WIFI DEFAULT
The configured WiFi network is now Pixel_2079, using the existing home-network
password. Enable the phone hotspot in 2.4GHz/compatibility mode for this S3.
Once connected, use the IP shown on the tester's LCD to open the dashboard.
Connection to this hotspot has not been tested from this build environment.

V1.8 FASTER TIMEOUT RECOVERY
The controller now begins re-arming pack monitoring 250ms after a recoverable
link fault, instead of 2 seconds. Subsequent consecutive failed recoveries
wait 500ms and 1 second (previously 4 and 8 seconds); the three-attempt limit
is unchanged. The 250ms first delay preserves the existing load-OFF settling
interval. Fresh, healthy INA readings and near-zero OFF current are required.
A fresh START_/ADJUST handshake and three unloaded sweeps still precede READY;
these waits depend on the pack, so 250ms is not a full recovery-time guarantee.
The 425ms reply timeout, 20ms busy timeout and 200ms TX watchdog are unchanged.
No timed-out query is retried or skipped. Monitoring recovery never turns on
the load; that still requires a new explicit action after READY.

V1.7 CELL CHART CHANGES
All charts, including the series-group plot, mark the latest recorded load ON
in lime and OFF in white. Times come from the controller's monotonic command
transition timestamps, not browser clicks or inferred current. Only the latest
of each is marked; they are hidden when outside the selected time window.

Visual jitter is reduced to ±0.0005V (±0.5mV), one tenth of V1.6. Pseudo-random
offsets are stable per group/reply time and applied only after any smoothing.
The optional "Smooth small changes" filter is enabled by default for the group
chart. It uses a time-based exponential average (3-second time constant) for
small changes, but passes jumps of 20mV or more directly through, including
when the raw voltage is that far from the filtered level. Load transitions
and missing/long-gap data reset the filter; larger steps use straight chart
segments. It cannot add temporal resolution to the sequential EGO readings.
Small changes can lag by a few seconds; large steps are not delayed by the
filter. This is a visual aid for the roughly 10mV-resolution group data.

Uncheck both "Visual jitter" and "Smooth small changes" to plot original sample
values. Only the browser's plotted Y coordinates change. Cards, min/max/spread,
rebound/resistance, stored history, JSON/CSV, accounting and safety checks keep
the original readings. Missing values remain gaps. Jitter is not added sensor
resolution or actual pack noise.

V1.5 DISPLAY CHANGES
Current/power readouts and chart traces are floored at 0A/0W for presentation,
including the estimated pack A/W. The LCD has the same current/power display
floor. This is not a sensor offset correction: signed samples, HTTP JSON and
history, CSV/REPORT, integration and reverse-current protection are unchanged.
Missing readings remain unavailable, rather than becoming zero. Positive
failed-switch-off current remains visible. Raw current is also available in
the dashboard current-note hover detail.

Charts use bounded monotone cubic curves through the plotted values at the
original sample times, without extra peaks/negative undershoot. That geometric
interpolation adds no filter delay; V1.7 separately offers the group filter
described above, which does slightly delay small changes.
Missing/stale points and long data gaps stay disconnected; load-command state
changes use straight segments. Temperatures retain their signed values.

The dashboard uses dark grid-backed panels, angular accents and cyan/lime/
magenta traces. Michroma headings and Quicksand body text load optionally from
Google Fonts, asynchronously, with local-font fallbacks. Controls/acquisition
work without internet. CSP permits only Google's stylesheet/font endpoints in
addition to the local dashboard; no external JavaScript/chart library is used.
Actual Google font downloads and visual rendering could not be verified here.

QUICK START / WIFI DASHBOARD
1. Upload the supplied firmware with the LilyGO powered by USB only and the
   PCB/pack-derived 5V disconnected. Then use the pack-powered configuration.
2. WiFi is enabled. The supplied local WifiCredentials.h configures the network
   requested by the user. Keep this file with the sketch when compiling.
   The credentials are also present in the provisioned binary/private archive.
   The S3 joins a 2.4GHz WPA2/WPA3-compatible network as a station; there is no
   fallback access point or cloud dependency. No association wait blocks tests.
3. Read the IP address at the bottom of any LCD page. On a device on the same
   LAN, open http://<that-IP>/ . The DHCP hostname is battery-tester; use the IP
   rather than assuming an mDNS .local address. Serial also logs the URL.
4. Wake the standalone EGO pack and wait through the fresh handshake and three
   unloaded sweeps to READY. Click Load ON, use Serial START, or hold button 2
   for one second then release. Every path rechecks the same prerequisites.
5. Load OFF works in every state and uses the controller's urgent STOP latch,
   independently of the ordinary command queue. Physical button 2 remains the
   local stop if the network/browser is unavailable. Network delivery can have
   latency; it is not an independent hardware stop.
6. Normal Load OFF preserves the diagnostic session, Ah/Wh and charts. Groups
   and temperatures continue polling. After 250ms settling and three complete
   fresh unloaded sweeps, READY permits another explicit Load ON. The sweep
   spanning OFF is visible but excluded from the new baseline. A repeated OFF
   does not restart observation. No automatic load restart occurs.
7. Cutoff keeps monitoring rebound but blocks another START until New session.
   Communication faults may automatically re-establish pack monitoring as below.
   Other faults remain latched. New session commands LOW first and clears
   totals/history/metadata, then requires a fresh handshake and observation.
   A failed-off switch fault survives reset. BENCH selection remains local/Serial.

The LCD has three compact pages: overview, 14 groups, temperatures/network.
Technical RMT counters/registers remain available through Serial REPORT.
Button 1 short press cycles pages. A three-second hold/release while OFF
changes between EGO and the existing ten-second BENCH profile.

The web UI includes topology, nominal Ah, minimum group/spread, actual load
command, run time, measured voltage/current/power, session Wh/Ah and live charts.
There is no fabricated battery model, serial number, state of charge or capacity.
Pack channels come from the preserved EGO decoder. Board temperature is the
INA238 die temperature, not the MOSFET or heatsink. Load temperature is explicitly
NOT FITTED and has no invented trace. Missing/stale sensors become unavailable;
old group values are visibly dimmed. Actual current is retained after LEN OFF.

Snapshots refresh approximately twice/second; RAM history records approximately
once/second, retains four hours, and loads at most 600 points per HTTP response.
Older history is reduced for display when necessary; the controller still
integrates every healthy 10Hz INA sample. Refreshing/reconnecting the browser
recovers retained history and never changes load state or clears totals.
Charts use device monotonic time, not NTP. Temperature channels refresh at the
EGO protocol's cadence. Manual OFF and EGO cutoff keep queries running. After
communication faults, automatic fresh-handshake recovery is attempted with the
load OFF. Other faults halt queries; old temperatures become unavailable after
ten seconds. INA always continues measuring, including after an OFF command.
The series-group chart uses per-group reply timestamps, marks the latest ON/OFF,
and retains session history across load toggles and automatic link recovery.
Cards show rebound relative to each last loaded reading and its before-OFF age
(in the hover detail). Loaded resistance is retained with its age; it is not
recomputed using near-zero OFF current. The next START clears old resistance.
Reply timing remains sequential and cannot resolve millisecond sag/rebound.
A lost WiFi connection never starts/stops the load or halts local acquisition.
The page clearly marks frozen readings and disables START on a stale connection.

SESSION ACCOUNTING
Session delivered Ah and Wh accumulate positive measured load-branch current
and power from the first healthy sample after boot/New session/profile change.
Accounting continues while the commanded load is OFF, including residual current
or a failed switch, and survives browser closure/reconnects. New session, Serial
RESET, profile changes and reboot clear it. No results are saved in flash.
Signed measured current remains available in the raw API/CSV; returned energy is not subtracted from
the positive delivered totals. Zero crossings are integrated piecewise.
Actual read failures and sample gaps above 250ms mark session results PARTIAL.
The warning shows gap count, unmeasured seconds and any read-error cause; a
fresh current snapshot does not erase a real earlier gap. Missing intervals
are excluded rather than zero-filled or extrapolated. Coverage reports only
integrated intervals. One benign poll before conversion-ready is not a new
sample and does not itself mark totals partial: the next actual sample must
still arrive within the 250ms integration bound. Two consecutive not-ready
polls still fault. Scheduling is rephased after initialization and missed
periods skip catch-up reads, preventing startup reads only 40ms apart.
Raw signed current and VBUS times signed current are retained in API/CSV and
control data. V1.5 floors the displayed A/W values at zero only; the reported
-0.002A idle offset has NOT been calibrated away.
Separate per-run totals retain the original exact-LEN-transition clipping and
endpoint uncertainty. Session values are in the web API and Serial REPORT;
existing INA CSV Ah/Wh columns remain per-run values (see CSV_FORMAT.txt).
The shunt excludes buck/ESP consumption. These values measure the branch, not
all energy leaving the pack; they do not establish full-charge battery capacity.

ESTIMATED TESTER OVERHEAD
The shunt excludes the buck/LilyGO branch. The dashboard separately adds an
UNCALIBRATED model for screen, WiFi, CPU, LDO, PCB logic and buck losses:
  cfg::EST_BOARD_5V_W = 1.0 W at the 5V rail (assumed 200mA)
  cfg::EST_BUCK_EFFICIENCY = 0.80 (assumed overall efficiency incl. losses)
  overhead_W = board_5V_W / efficiency = 1.25 W
  overhead_A = overhead_W / measured_bus_V (~0.02345A at 53.3V)
These are rough starting assumptions, not published measurements of this PCB.
Espressif specifies mode-dependent RF currents; LCD/CPU/workload and the actual
buck circuit determine the average. Replace Config.h assumptions with measured
5V input power and conversion efficiency when available. Do not add buck IQ
again: efficiency already includes converter losses.

Estimated instantaneous pack A/W = signed measured branch A/W + overhead.
Estimated session Ah/Wh = positive measured branch delivery + integrated
estimated overhead. Both remain separately labelled, graphed and available in
JSON. Dashed traces show whole-pack estimates; solid traces show measurements.
Overhead accumulates while LEN is OFF too, independent of the browser, over the
same valid bounded sample intervals. Estimated current uses actual bus voltage;
this is not a fixed-current offset. Missing intervals are not invented. No
usable bus voltage (<6V/outside buck range) leaves the estimate unavailable and
its affected accounting incomplete, without changing measured branch results.
The model assumes the tester is powered from the battery/supply under test.
Set cfg::ESTIMATE_OVERHEAD=false if it is independently powered. No automatic
power-source detection is claimed. Battery BMS self-consumption is not modeled.
Neither the INA calibration nor any load-current safety threshold uses these
estimates. The ordinary measured session cards and CSV values remain unchanged.

AUTOMATIC PACK-LINK RECOVERY
A query timeout, busy bus, lost session, stale group/temperature data or a
capture overflow/drop first switches LEN LOW. After 250ms, then 500ms and 1s
on consecutive failures, the controller can re-arm pack MONITORING. Independent
INA readings must be fresh and healthy with near-zero OFF current. It creates
a new transport generation, clears old metadata/groups/temperatures/baselines,
resets capture epochs through the preserved transport, then waits for a NEW
START_/ADJUST handshake and three fresh unloaded sweeps. It never retries/skips
a timed-out voltage query or assigns its late reply to another group. The pack
may need its wake button pressed again; firmware does not invent a wake command.

Session Ah/Wh, history, cumulative load time and the stopped run are retained.
Old queued START requests and old-generation events are rejected. After READY,
only a new explicit local/Serial/web action may enable LEN. Three consecutive
failed recovery attempts latch FAULT until explicit reset. Completing fresh
observation resets that consecutive-attempt budget; the recovery count and last
link error remain in the API/REPORT for the user session.

INA/safety/topology faults, failed-off switches, critical-delivery loss and hard
RMT driver/rearm/watchdog failures are NOT auto-cleared. Hard driver shutdown
still requires a board reset. A cutoff cannot be bypassed by communication
recovery; if communication also fails after cutoff, start a new session to
reconnect. This is monitored-session recovery, not automatic discharge resume.

NETWORK IMPLEMENTATION
The firmware uses bundled IDF esp_wifi, esp_netif and esp_http_server, with
no added Arduino libraries. Protocol/control state stays in internal SRAM.
Chart ring/batch/JSON buffers use PSRAM, isolated from acquisition. The HTTP
server and network work run at low priority on core 0 with bounded requests,
queues and socket timeouts. WiFi failure is nonessential; local testing remains
available. PSRAM/server allocation failure disables web service, not safety.

Load ON is an empty POST with a per-boot same-origin token and session generation.
The controller rejects old-generation or queued requests older than one second.
The UI waits for controller acknowledgement and never retries START automatically.
STOP and New session use urgent latches; neither writes LEN from an HTTP task.
GET requests cannot control the load. No CORS access is enabled. Controls are
available to devices on the trusted local network; no internet/cloud service,
remote port forwarding, OTA, filesystem logging or web provisioning is used.

WiFi configuration uses WIFI_STORAGE_RAM with driver NVS persistence disabled.
Initial radio startup/possible PHY calibration is completed in setup with LEN
LOW, before the RMT task starts. The radio is not stopped/reinitialized for
reconnects. No application flash writes occur during a diagnostic/test session.
The prebuilt RMT driver's cache-safety flags remain disabled. Hardware stress
checks with WiFi transfers are still required; no zero-error guarantee is made.

Dashboard source: web/dashboard.html; generated embedded asset: Dashboard.h.
After editing the page, run python3 tools/embed_web.py before Arduino IDE build.
tools/build.py regenerates it automatically. Only the optional Google Fonts
stylesheet/font assets are external; page logic/charts are embedded locally.
API: GET /api/state, GET /api/history?after=<sequence>; POST /api/start,
/api/stop, /api/reset. Mutations require X-Control-Token from the current state;
START also requires X-Session. A 202 response means requested/queued, not proof
of conduction or disconnection. Check subsequent measured current and state.

BENCH SUPPLY QUICK START (NO BATTERY / NO EGO COMMUNICATIONS)
The original EGO profile deliberately stays WAIT_PACK when only the INA is
reporting. Flash this updated sketch to use the separate BENCH profile.

1. Leave all battery adapters/packs disconnected. Start with a 12V bench
   supply connected to the PCB's pack-input terminals, with correct polarity.
   The PCB buck still powers the LilyGO through its 5V header. With the normal
   20-ohm resistor the ideal load is 0.60A / 7.2W at 12V; supply current also
   includes the buck/display consumption, which the INA shunt does not see.
   Set the supply's current limit to allow that load plus board consumption.
   Use a resistor/heatsink rated for the test. Do not simultaneously power the
   LilyGO from USB and the PCB buck. Disconnect PCB power before USB upload.
2. After boot, release both buttons. While the load is OFF, hold button 1
   (GPIO0 / BOOT) for at least THREE seconds, then release. The header changes
   from EGO to BENCH. Do not hold BOOT while resetting or powering up.
3. Wait about one second for BENCH READY OFF. It requires ten consecutive fresh
   unloaded INA238 samples spanning at least 0.9s, voltage within 6..15V by
   default, and acknowledgement that EGO transport has paused. All pack data
   is cleared; there are no invented cells or pack temperatures.
4. Release button 2 (GPIO14), hold it for at least ONE second, then release
   to turn LEN ON. The header shows BENCH DISCHARGING ON. The display shows
   actual V/A/W, software Ah/Wh and the remaining ten-second run time.
5. Press button 2 to stop immediately, or let the TEN-SECOND timer stop it.
   Current remains measured after OFF. An INA fault, stale reading, voltage
   limit violation, current >3.5A, gross reverse current or load not conducting
   also stops the run. Current >0.10A after 250ms OFF latches the persistent
   "load failed to switch off" fault.
6. After a manual STOP, healthy unloaded sampling automatically returns to
   READY; perform a new hold/release to START. After the ten-second timer or
   a fault, hold button 2 for one second and release to REARM. Wait for fresh
   checks and READY, then perform a separate hold/release to START.
   Rearming itself never turns the load on. A failed-switch-off latch prevents
   rearming. Hold button 1 three seconds and release while OFF to return to
   EGO and require a fresh pack handshake. Board reset always boots EGO/OFF.

Serial equivalent: PROFILE BENCH, wait for READY, then START; STOP is always
accepted. RESET retains the selected profile and reacquires fresh readings;
after RESET another START is required. PROFILE EGO returns to pack mode.
If your supply is above 15V, change cfg::BENCH_DEFAULT_MAX_V in Config.h and
rebuild, or issue SET BENCHVOLTS <upper-voltage> while OFF (allowed 10..65V;
RAM only). This explicitly changes only the bench voltage ceiling, clears
arming and starts fresh observation. Select a ceiling above the intended
supply setting; the 3.5A current ceiling and ten-second timer remain active.
Serial use still requires an electrically valid power arrangement; firmware
does not add USB backfeed protection. The buttons require no USB connection.

BENCH is only for a controlled supply with NO pack attached. It deliberately
has no EGO cell-cutoff or pack-temperature checks. It does not automatically
replace EGO mode when communications fail. EGO retains its full prerequisites.
No external load temperature sensor is fitted in either profile. Shut down
the bench supply after testing; LEN OFF does not switch off the buck.

SOURCE AND BUILD
Open sketch_sep06b.ino in Arduino IDE; keep all root .h/.cpp files alongside it.
reference/ contains the unchanged known-working C3 V8 source discovered in the
original sketch. Its SHA256 is:
39fa7d2b786f363ec80b3825abef243ab0b4ec2304c47a1c952e7d41a70046e6
The marked codec section in EgoCodec.h is byte-for-byte identical to V8.

Exact compiled dependencies:
  Arduino-ESP32: 3.3.0
  ESP-IDF: 5.5.0; IDF_VER v5.5-1-gb66b5448e0
  esp32-arduino-libs: idf-release_v5.5-b66b5448-v1
  Display: ESP-IDF bundled esp_lcd / ST7789, same IDF build above
  Wire: bundled with Arduino-ESP32 3.3.0
  Xtensa tools: esp-x32 2411
  esptool: 5.0.0
WiFi/HTTP: bundled ESP-IDF 5.5.0 esp_wifi / esp_netif / esp_http_server.
No external Arduino libraries, LVGL, TFT_eSPI or legacy RMT driver.

Board settings:
  ESP32S3 Dev Module (standard T-Display S3, NOT AMOLED/Pro/Long)
  CPU 240 MHz; flash 16 MB; QIO 80 MHz; PSRAM OPI (board has 8 MB)
  USB mode Hardware CDC and JTAG; USB CDC On Boot Enabled
  USB MSC/DFU disabled; Arduino runs core 1; events core 0
  Custom partitions.csv supplied: single factory app, no OTA/filesystem
  Do not change to Arduino 2.x or IDF 6.

Arduino CLI equivalent (CLI not installed/tested in this workspace):
  arduino-cli compile --fqbn 'esp32:esp32:esp32s3:FlashSize=16M,FlashMode=qio,PSRAM=opi,USBMode=hwcdc,CDCOnBoot=cdc,LoopCore=1,EventsCore=0,CPUFreq=240' .
The sketch's partitions.csv overrides the default partition file.

The build that ACTUALLY RAN used tools/build.py with the installed 3.3.0
platform recipes, flags, complete Arduino core, Wire, linker and esptool:
  python3 tools/build.py
  python3 tools/test.py
Artifacts default to /tmp/battery-tester-s3-build. The build script does not
install packages, access a network, or write to the Arduino installation.
Its core/Wire object cache is valid only for the exact fixed settings in the
script; remove the output directory if changing compiler flags.
Arduino's QIO option uses a QIO bootloader and DIO image headers; the script
matches that recipe. Do not substitute an arbitrary OPI-flash bootloader.

firmware/ contains the final compiled application, bootloader and partitions.
These have not been flashed. If using esptool, offsets are bootloader 0x0,
partitions 0x8000, application 0x10000. Prefer Arduino IDE upload initially.
Disconnect pack-derived 5V before powering/flashing by USB.
To upload the already-built images from a terminal with USB access:
  python3 tools/upload.py --port /dev/ttyACM0
Use the actual board port if it differs. The script checks all three image
SHA256 values, uses the installed esptool 5.0.0 and requires an ESP32-S3 target.
It does not erase all flash or use --force. --check verifies images and prints
the command without opening USB. No USB serial device is currently accessible
to this agent; upload must run in a terminal with device access or Arduino IDE.

H1 WIRING (H1 IS A WIRING HEADER, NOT A LILYGO SOCKET)
Physical pin 1 must be identified from the PCB footprint. This table does
not imply a viewing angle. PCB export/netlist files were not present here;
the mapping follows the user's reviewed implementation brief.

 H1   PCB signal          Standard T-Display S3 connection
  1   +5V                 5V/VBUS INPUT from LM5164 buck
  2   +3.3V               3V/3V3 OUTPUT from LilyGO to PCB logic
  3   LEN (old GPIO4)     GPIO11, HIGH load ON / LOW load OFF
  4   Makita DATA         GPIO12, input / no internal pulls
  5   Makita EN           GPIO13, input / no internal pulls
  6   EGO (old GPIO7)     GPIO10, bidirectional open-drain RMT
  7   SDA                 GPIO18, INA238 SDA
  8   SCL                 GPIO17, INA238 SCL
  9   NC                  disconnected
 10   GND                 GND

GPIO15 POWER_ON is set HIGH after LEN LOW; it enables the peripheral/3V rail.
GPIO38 is backlight, GPIO0 page button, GPIO14 start/stop button, active LOW.
LCD owns 5/6/7/8/9 and 39/40/41/42/45/46/47/48. GPIO4 remains the onboard
single-cell battery ADC and is unused. Native USB owns 19/20. Leave 16/21 for
touch and 43/44 for optional UART. No SD shield: it conflicts with 11/12/13.
No flash/PSRAM pins are used for external I/O.

Q1 wiring: gate 3.3V, source GPIO10, drain EGO DATA; 10k to 3.3V
and R_EGO5 now 1k to 5V (user-validated replacement for the original 470 ohms). No software-driven 5V,
extra divider or added pull-up. Active EGO use requires a standalone pack,
with no OEM tool/charger attached. Passive charger monitoring is not a mode
in this project; the fixed DATA pull-up must be physically disconnected for
such monitoring. Use one battery adapter/platform at a time.

Power the LilyGO via 5V/VBUS, NEVER its JST LiPo connector. USB power and
pack-derived 5V remain mutually exclusive until backfeed protection has been
verified electrically. Firmware cannot remove a backfeed path. Serial output
can be unavailable during a pack-powered test; testing operates without USB.
The LM5164 cannot be switched off by this firmware. Disconnect the pack after
the test even when LEN is LOW.

EGO PACK OPERATING
1. Verify wiring and safe resistor/heatsink construction. LEN first goes LOW
   in setup, and never restores ON after reset. Before setup runs, GPIO is
   governed by reset/boot hardware; verify LOW on the assembled PCB with an
   instrument. Software alone cannot guarantee the reset interval.
2. Power from one source. Connect a standalone EGO 14S pack. No load is applied
   merely by connecting it. Wake it with its own button when WAIT_PACK shows.
3. START_ -> ADJUST -> valid ADJUST reply -> topology, nominal CAP and both
   pack temperatures -> three complete unloaded sweeps. READY takes several
   seconds. Any required-query failure latches OFF; there are no retries.
4. Release button 2 after arming; hold it for at least one second, then release
   to START. Prerequisites are rechecked immediately before LEN HIGH. A held
   button at boot/arming cannot start the test. Serial START uses the same
   prerequisites and is refused while button 2 is physically held. Web START
   follows the same path and additionally rejects expired/session-old requests.
5. A short button-1 press cycles overview / all groups / temperatures-network.
   A three-second hold/release while OFF explicitly
   changes profile.
   During discharge any button-2 LOW immediately requests OFF; start debounce
   is approximately 30ms. Serial STOP bypasses the ordinary command queue.
6. Newly received group <=3.00V ends as COMPLETE with its number and keeps
   monitoring. User STOP returns to OBSERVE, then READY after fresh unloaded
   sweeps. Abnormal failures are FAULT; recoverable communications faults may
   re-arm monitoring. Every subsequent Load ON still requires explicit action.
7. Serial RESET in EGO, PROFILE EGO, or a board reset starts fresh observation and
   requires another pack handshake and a new explicit START. Web New session
   requests the same reset. A new test can also use the board reset button. Results are RAM-only: REPORT before
   RESET if you need them. Hard RMT driver shutdown requires a board reset.
8. A measured current >0.10A after 250ms OFF settling reports LOAD FAILED TO
   SWITCH OFF, keeps the measured current visible, and persists across serial
   RESET. Physically disconnect and repair the circuit. Software cannot turn
   off a shorted Q2. Board power/reset clears RAM; it does not repair a switch.

Default EGO test policies are in Config.h: group cutoff 3.00V; group ages <=3s;
pack temperatures <=10s old and <50C; current <=3.5A; reverse current below
-0.10A is a fault; INA age <=500ms; maximum cumulative load-ON time 4h per
user session. Toggling OFF/ON or automatic link recovery cannot reset the bound. Every failed I2C operation
raises a fault immediately. Two consecutive polls without conversion-ready
fault. Old conversions never refresh the valid sample timestamp. A software
integration gap >250ms also faults and makes the result incomplete. After
1s ON settling, current below 0.10A faults as LOAD NOT CONDUCTING.

HELP, REPORT, START, STOP, RESET, RAW ON, RAW OFF are line-oriented commands.
PROFILE MAKITA / MAKITA explicitly says not implemented and commands OFF;
there is no guessed Makita enable polarity or protocol.
Optional SET commands, only while OFF, tighten the EGO test defaults and force
fresh observation (no flash save):
  SET CUTOFF 3.10   (allowed 3.00..4.20 V)
  SET TEMP 45      (5..50 C)
  SET CURRENT 3.0  (0.2..3.5 A)
  SET HOURS 2      (0.01..4 h)
SET CURRENT applies to both profiles. SET HOURS bounds EGO tests; BENCH also
has its separate fixed ten-second timer. SET CUTOFF/TEMP apply to EGO only.
SET BENCHVOLTS selects the bench supply voltage ceiling as described above.
Broader current/temperature/cell policies require a deliberate source change
and validation.
cfg::I2C_HZ defaults to 100000. There is no hidden runtime fallback or retry
that masks an I2C error during a test.

INA238 MEASUREMENTS
Manufacturer 0x5449 and DEVICE_ID >>4 ==0x238 are required. CONFIG 0x0000,
SHUNT_CAL 0x0FA0, ADC_CONFIG 0xFB6A; DIAG_ALRT 0x8000 enables latched status
so reading diagnostics clears conversion-ready. ALERT is unwired and is NOT
an independent load cutoff. Configuration is read back on every sample.
Wire timeout is 20ms, clock 100kHz, sample interval 100ms; continuous bus,
shunt and die conversions with 16 averages take about 50.496ms.

INA238-specific scaling (ADCRANGE=0):
  CURRENT_LSB = 16/32768 A; SHUNT_CAL = 819.2e6 * LSB * 0.010 = 4000
  VSHUNT: signed 16-bit, 5uV/count; CURRENT: signed 16-bit, CURRENT_LSB/count
  VBUS: positive 16-bit, 3.125mV/count
  DIETEMP: signed bits 15..4, 0.125C/count; lower four bits discarded
  POWER: unsigned 24-bit, 0.2 * CURRENT_LSB W/count
Registers 0x09/0x0A are not read: INA238 has no ENERGY/CHARGE registers.
MEMSTAT, MATHOF, saturation, conversion-ready and current versus shunt/R are
checked. Signed reverse current is preserved in acquisition/safety/API data.
The display floors A/W values at zero. Raw branch power uses signed VBUS*current;
INA238's own POWER register is unsigned and is
retained separately as a diagnostic cross-check. A -2mA reading corresponds
to about -20uV at the 0.010-ohm shunt; the board draw bypasses that shunt and
cannot be used as a zero-current calibration reference.

Discharged Ah = integral(measured A * dt)/3600.
Branch Wh = integral(VBUS * measured A * dt)/3600.
Trapezoids use actual monotonic sample times. Only bounded valid sample pairs
are integrated, clipped to exact recorded LEN transition times. No zero-fill
or extrapolation across missing samples. Stop immediately writes LEN LOW;
a later valid sample finishes the last interpolated interval. A missing final
sample leaves totals incomplete after 500ms. Covered microseconds are logged.
The 50.5ms ADC window and 100ms polling limit endpoint accuracy; interpolation
does not reconstruct a perfect switching transient. Both totals are software
estimates even when no gaps occurred. Additional integrals of VSHUNT/R and
INA POWER provide scaling cross-checks, not independent sensors/accumulators.

VBUS is upstream of the shunt. Positive current is discharge with IN+ upstream.
Only the load branch is measured: buck/ESP consumption bypasses the shunt.
Branch energy includes shunt, Q2 and wiring losses; it is neither pure resistor
heat nor total pack energy. This is a switched resistor, not constant current.
With 20 ohms at 58.8V the ideal starting current/power are 2.94A/172.9W; use
measured current as pack voltage falls. INA die temperature is not load,
MOSFET, heatsink or pack temperature. External load temperature is NOT FITTED.

EGO, SAG AND CAPACITY INTERPRETATION
Initial queries are SPC, CAP, TEMP0, TEMP1, then groups 1..14 continuously.
After every two complete sweeps, TEMP0/TEMP1 and topology are refreshed. The
extra topology check detects changes as well as unsolicited changed SPC.
Read-only flash queries are omitted from normal testing. Temperatures retain
V8's Fahrenheit decoding and convert using (F-32)*5/9. CAP/100 is nominal Ah
per parallel cell; nominal pack Ah = CAP/100 * parallel, kept separate from
measured discharged Ah.

Each group reply carries its own timestamp. A working sweep never overwrites
the last complete sweep until all 14 replies arrive. Baseline is the mean of
three unloaded complete sweeps; REPORT retains all 42 baseline timestamps.
Sag/R excludes the sweep crossing START and every sweep whose first reply
is within the 1s settling interval. Current is the nearest valid INA sample
within 150ms with a nearby stable neighbor; a change >0.15A between neighbors,
a missing sample or current <0.30A invalidates the resistance estimate. R =
(unloaded group V - loaded group V) / matched A. The current age is displayed
and logged. Negative sag can remain visible; it is not silently clamped.

This is seconds-scale apparent SERIES-GROUP resistance, not instantaneous
ESR. ~10mV voltage granularity, polarization, drift and sequential protocol
sampling limit the result. The 14 readings are not simultaneous and cannot
resolve fast sag. For parallel packs these are groups, not individual cells.
Shared pack Ah is not multiplied by 14 or evidence of each group's separate
full capacity. Starting partly charged measures discharged Ah, not full-charge
capacity. Cell-sum minus terminal voltage is displayed diagnostically with no
invented simultaneous-sampling cutoff.

TASKS, DATA AND FAILURE HANDLING
Core 1: TestController priority 23, EgoTransport priority 20, InaMonitor priority 10.
Core 0: Console priority 3, Display/HTTP priority 2,
Network/history priority 1. The WiFi driver runs on core 0.
RMT initialization/ISR allocation occur inside the core-1 transport task.
Only the controller writes LEN after the initial setup LOW. Emergency STOP,
RESET and fault latches are independent of the 8-entry ordinary command queue.
The HIGH write atomically rechecks pending emergency flags. Control normally
wakes every <=5ms; watchdog timeout is 2s. Watchdog reset is backup, not an
independent hardware load interlock. Acquisition and safety do not wait for
LCD, Serial, networking or a complete sweep.

Internal SRAM holds static stacks, queues, protocol buffers, ISR context,
control model and snapshots (verified by linker addresses). Critical event
queue depth is 32; capture queue depth 6. Their loss faults. Nonessential log
queue depth is 48; loss is counted/reported separately without stopping a
healthy acquisition. Locks protect only short copies/flags, never LCD/I2C/USB.
EGO diagnostics use a separate short-lock snapshot, not the critical event
queue. Decoding statistics are collected only in the transport task. The GPIO
ISR still only timestamps activity; it does not format, count frames or draw.
Serial output uses availableForWrite with zero TX timeout and chunked writes.
LCD uses the IDF ST7789/I80 driver, landscape 320x170, bounded DMA strip waits,
approximately 4Hz refresh. N/A/NAN means unavailable; !/STALE marks old groups.
The header always identifies EGO/BENCH, and CSV records carry the profile.
BENCH shows supply readings and its profile explicitly; pack-only values
remain unavailable. The bottom line shows the dashboard IP address.

Changing profile first commands LOW and clears queued ordinary commands,
metadata, history, totals and button arming. EGO transport finishes an already
submitted waveform at released HIGH, disables reception, drops old captures
and acknowledges the new generation before BENCH can become READY. It sends
no new queries in BENCH. Returning to EGO rearms RX and requires START_/ADJUST
again. No DATA pinMode/direction change is used for a normal profile switch.

RMT retains RX-first/TX-second, io_loop_back/io_od_mode, idle HIGH priming,
96 symbols per direction without DMA, 1MHz timing, 73-bit hardware commands,
1000ns hardware filter and V8's 80us decoder rejection. No GPIO direction
calls touch DATA after attachment except deliberate hard-fault shutdown.
TX-done rearms RX, captured symbols are copied before reuse, and epochs reject
queued pre-boundary captures. Only one query is outstanding; response deadline
is 425ms from TX completion, pending/busy deadline 20ms, TX watchdog 200ms.
A timeout cannot skip into another group. A query timeout retries that same
query at most twice; a fresh-session recovery follows if those attempts fail.
Invalid CRC/timing frames cannot update values; counts remain visible. During a
diagnostic pulse, new EGO queries pause and resume in the load-off window while
INA238 acquisition continues. START_/AA40 inside a session is
session loss. No claim of guaranteed error-free capture under arbitrary load.

The installed core has CONFIG_RMT_ISR_IRAM_SAFE and
CONFIG_RMT_RECV_FUNC_IN_IRAM disabled. ISR annotations alone do not change
that. No application flash writes, NVS saves, filesystem logging or OTA occur
during an active session. WiFi is enabled with user-authorized web load control.
SNTP runs asynchronously for trace datestamps only; it does not gate startup or
load control. Startup PHY calibration precedes RMT initialization.
Hardware WiFi-stress validation has NOT been performed.

V1 has no external load temperature sensor or independent load watchdog.
This firmware does not make the bench apparatus unattended-safe.

SOURCES
Known-working transport: reference/EgoRmtSinglePin_V8_reference.ino
Board: https://github.com/Xinyuan-LilyGO/T-Display-S3
Pins: https://github.com/Xinyuan-LilyGO/T-Display-S3/blob/main/examples/factory/pin_config.h
Display setup: https://github.com/Xinyuan-LilyGO/T-Display-S3/blob/main/examples/factory/factory.ino
RMT: https://docs.espressif.com/projects/esp-idf/en/v5.3.2/esp32s3/api-reference/peripherals/rmt.html
RMT callback path reviewed: https://github.com/espressif/esp-idf/blob/v5.5/components/esp_driver_rmt/src/rmt_rx.c
S3 diagnostic register fields: installed IDF 5.5 hal/rmt_ll.h and soc/rmt_struct.h
Overhead model references (not exact PCB consumption measurements):
https://documentation.espressif.com/esp32_s3_datasheet_en.pdf
https://www.ti.com/lit/ds/symlink/lm5164.pdf
INA238 (SLYS025B, May 2025): https://www.ti.com/lit/gpn/ina238
USB CDC: https://docs.espressif.com/projects/arduino-esp32/en/latest/api/usb_cdc.html

Optional fonts:
https://fonts.google.com/specimen/Michroma
https://fonts.google.com/specimen/Quicksand
https://developers.google.com/fonts/docs/css2

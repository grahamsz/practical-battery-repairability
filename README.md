# Practical Battery Repairability

This repository contains the Battery Bench diagnostic firmware, reporting code, experiment exports, and the CTD Social Impact Practicum paper. Battery Bench is the name of the tester; the repository covers the broader investigation of practical repairability.

## Layout

- `firmware/BatteryBench/`: Arduino ESP32-S3 sketch and custom partition table.
- `firmware/web/`: dashboard source embedded into `Dashboard.h` by `tools/embed_web.py`.
- `analysis/`: CSV report generator.
- `data/runs/`: unmodified run exports and their manifest.
- `reports/`: selected generated reports.
- `writeup/`: MLA practicum paper and bibliography.
- `hardware/`: space for electronics and editable CAD sources.
- `docs/`: existing firmware and CSV documentation.

## Build

CI installs Arduino-ESP32 3.3.12 and compiles the ESP32-S3 sketch. For a local build, copy `firmware/BatteryBench/WifiCredentials.example.h` to `WifiCredentials.h`, set your local network credentials, run `python3 tools/embed_web.py`, then run the `arduino-cli compile` command in `.github/workflows/build.yml`. The local credential file is ignored by Git. Firmware output in CI is a compile artifact, not a hardware-validated release.

The LaTeX job builds `writeup/main.tex` and uploads the PDF as a workflow artifact. The paper template follows the practicum guide's MLA, double-spacing, title-page, and page-number requirements.

The earlier `docs/README.txt` describes the original workspace and build, including Arduino-ESP32 3.3.0. Its path-specific build instructions have not yet been migrated; use this README and the CI workflow for this repository layout.

## Data

Original CSV exports are kept unchanged. The manifest ties a test ID and pack to each export; generated Markdown and SVG reports can be regenerated with `python3 analysis/report_run.py data/runs/<file>.csv -o reports/<report>.md`. A combined 5 Ah discharge report is in `reports/`.

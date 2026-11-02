#!/usr/bin/env python3
"""Generate a detailed Markdown and SVG report from a saved discharge CSV.

Supports both the V1.11 long-form export and the compact wide-row export.
Uses only the Python standard library.
"""
import argparse
import csv
import html
import math
from collections import Counter
from pathlib import Path
import statistics


EVENT_NAMES = {
    0: "transport ready", 1: "handshake", 2: "session", 3: "SPC",
    4: "capacity", 5: "pack temperature", 6: "cell reply", 7: "INA",
    8: "fault", 9: "raw protocol", 10: "transport paused", 11: "load temperature",
}


class Stats:
    def __init__(self):
        self.n = 0
        self.total = 0.0
        self.minimum = math.inf
        self.maximum = -math.inf
        self.first = None
        self.last = None
        self.min_at = self.max_at = None

    def add(self, value, at):
        try:
            x = float(value)
        except (TypeError, ValueError):
            return
        if not math.isfinite(x):
            return
        self.n += 1
        self.total += x
        if self.first is None:
            self.first = (at, x)
        self.last = (at, x)
        if x < self.minimum:
            self.minimum, self.min_at = x, at
        if x > self.maximum:
            self.maximum, self.max_at = x, at

    @property
    def mean(self):
        return self.total / self.n if self.n else None


def number(fields, key, default=None):
    try:
        value = float(fields[key])
        return value if math.isfinite(value) else default
    except (KeyError, TypeError, ValueError):
        return default


def grouped_records(path):
    """Yield one normalized record at a time from either supported CSV shape."""
    with path.open(newline="", encoding="utf-8-sig") as stream:
        reader = csv.DictReader(stream)
        if not reader.fieldnames:
            raise ValueError("CSV is empty")
        long_form = "field" in reader.fieldnames and "value" in reader.fieldnames
        if long_form:
            current_key = None
            current = None
            for row in reader:
                key = (row.get("record", ""), row.get("sequence", ""))
                if key != current_key:
                    if current is not None:
                        yield current
                    current_key = key
                    current = {
                        "record": key[0], "sequence": key[1],
                        "time_us": row.get("time_us", ""),
                        "test_id": row.get("test_id", ""),
                        "run_id": row.get("run_id", ""), "fields": {},
                    }
                current["fields"][row.get("field", "")] = row.get("value", "")
            if current is not None:
                yield current
        else:
            required = {"record", "sequence", "time_us"}
            if not required.issubset(reader.fieldnames):
                raise ValueError("CSV is neither supported long-form nor wide-row format")
            for row in reader:
                reserved = {"record", "sequence", "time_us", "test_id", "run_id"}
                fields = {k: v for k, v in row.items() if k not in reserved and v not in (None, "")}
                if row.get("record") == "ARCHIVE" and fields.get("archive_status"):
                    fields["status"] = fields["archive_status"]
                yield {"record": row.get("record", ""), "sequence": row.get("sequence", ""),
                       "time_us": row.get("time_us", ""), "test_id": row.get("test_id", ""),
                       "run_id": row.get("run_id", ""), "fields": fields}


def svg_chart(samples, start_us, end_us, path):
    width, height = 1100, 690
    left, right = 92, 28
    panel_h, gap, top = 180, 30, 42
    plots = [
        ("Pack voltage (V)", 1, "#1676b8"),
        ("Branch current (A)", 2, "#27833b"),
        ("Resistor temperature (°C)", 3, "#d05a25"),
    ]
    duration = max(1, end_us - start_us)
    content = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">',
               '<rect width="100%" height="100%" fill="white"/>',
               '<style>text{font:13px sans-serif;fill:#263238}.title{font-size:17px;font-weight:bold}</style>',
               '<text x="24" y="25" class="title">Discharge profile · elapsed time from run start</text>']
    for panel, (label, index, color) in enumerate(plots):
        y0 = top + panel * (panel_h + gap)
        valid = [(t, row[index]) for t, row in samples if row[index] is not None]
        if not valid:
            content.append(f'<text x="{left}" y="{y0 + 35}">{html.escape(label)}: no samples</text>')
            continue
        lo = min(v for _, v in valid)
        hi = max(v for _, v in valid)
        pad = max((hi - lo) * .08, .2 if index == 3 else .05)
        lo -= pad
        hi += pad
        if index == 2:
            lo = min(0.0, lo)
        plot_w = width - left - right
        plot_h = panel_h - 38
        content.append(f'<text x="24" y="{y0 + 16}" class="title">{html.escape(label)}</text>')
        for j in range(5):
            y = y0 + 28 + plot_h * j / 4
            value = hi - (hi - lo) * j / 4
            content.append(f'<line x1="{left}" y1="{y:.1f}" x2="{width-right}" y2="{y:.1f}" stroke="#dce2e6"/>')
            content.append(f'<text x="{left-8}" y="{y+4:.1f}" text-anchor="end">{value:.2f}</text>')
        points = []
        # Downsample for a compact, readable SVG while preserving the full CSV.
        stride = max(1, len(valid) // 1800)
        selected = valid[::stride]
        if selected[-1] != valid[-1]:
            selected.append(valid[-1])
        for t, value in selected:
            x = left + (t - start_us) / duration * plot_w
            y = y0 + 28 + (hi - value) / (hi - lo) * plot_h
            points.append(f"{x:.1f},{y:.1f}")
        content.append(f'<polyline fill="none" stroke="{color}" stroke-width="1.6" points="{" ".join(points)}"/>')
        for j in range(5):
            x = left + plot_w * j / 4
            minutes = duration * j / 4 / 60_000_000
            content.append(f'<text x="{x:.1f}" y="{y0+panel_h-2}" text-anchor="middle">{minutes:.1f} min</text>')
    content.append("</svg>")
    path.write_text("\n".join(content), encoding="utf-8")


def generate(input_path, output_path):
    input_path = Path(input_path)
    output_path = Path(output_path)
    begin = end = None
    archive_status = "unknown"
    counts = Counter()
    summaries = []
    event_kinds = Counter()
    event_faults = Counter()
    metrics = {k: Stats() for k in ("voltage_V", "current_A", "power_W", "die_C", "read_us")}
    cells = {i: Stats() for i in range(1, 15)}
    temperatures = {k: Stats() for k in ("resistor_C", "pack1_C", "pack2_C")}
    ina_times = []
    samples = []
    run_start = run_end = None
    test_id = run_id = ""
    valid_ina = fresh_ina = 0
    invalid_ina = 0
    max_read_us = 0

    for rec in grouped_records(input_path):
        kind = rec["record"]
        fields = rec["fields"]
        counts[kind] += 1
        try:
            at = int(rec["time_us"])
        except (TypeError, ValueError):
            at = 0
        test_id = rec.get("test_id") or test_id
        run_id = rec.get("run_id") or run_id
        if kind == "BEGIN":
            begin = fields.copy()
            continue
        if kind in ("SUMMARY", "END"):
            summary = fields.copy()
            summary["time_us"] = at
            summaries.append(summary)
            if kind == "END":
                end = summary
            continue
        if kind == "ARCHIVE":
            archive_status = fields.get("status", fields.get("archive_status", archive_status))
            continue
        if kind == "INA":
            is_valid = fields.get("valid", "0").lower() in ("1", "true")
            is_fresh = fields.get("fresh", "0").lower() in ("1", "true")
            if is_valid:
                valid_ina += 1
                if is_fresh:
                    fresh_ina += 1
                else:
                    invalid_ina += 1
                for name in ("voltage_V", "current_A", "power_W", "die_C", "read_us"):
                    value = number(fields, name)
                    if value is not None:
                        metrics[name].add(value, at)
                read_us = number(fields, "read_us", 0)
                max_read_us = max(max_read_us, int(read_us or 0))
                ina_times.append(at)
                # Chart slots are [reserved, voltage, current, resistor temp].
                samples.append((at, [None, number(fields, "voltage_V"), number(fields, "current_A"), None]))
        elif kind == "CELL":
            idx = int(number(fields, "group", 0) or 0)
            if idx in cells and fields.get("valid", "1").lower() in ("1", "true"):
                cells[idx].add(fields.get("voltage_V"), at)
        elif kind == "TEMPERATURE":
            for name in temperatures:
                if name in fields:
                    temperatures[name].add(fields[name], at)
                    if name == "resistor_C":
                        samples.append((at, [None, None, None, number(fields, name)]))
                    break
        elif kind == "EVENT":
            event_kinds[EVENT_NAMES.get(int(number(fields, "kind", -1)), f"kind {fields.get('kind', '?')}")] += 1
            fault = fields.get("fault", "none")
            if fault and fault.lower() != "none":
                event_faults[fault] += 1

    if not begin:
        raise ValueError("No BEGIN record found in the CSV")
    if end is None:
        end = summaries[-1] if summaries else {}
    try:
        run_start = int(number(end, "started_us", 0) or 0)
        run_end = int(number(end, "ended_us", 0) or 0)
    except (TypeError, ValueError):
        run_start = run_end = 0
    if not run_start:
        run_start = metrics["voltage_V"].first[0] if metrics["voltage_V"].first else 0
    if not run_end:
        run_end = max((m.last[0] for m in metrics.values() if m.last), default=run_start)
    elapsed = max(0, run_end - run_start)
    active_us = int(number(end, "active_us", 0) or 0)
    ah = number(end, "Ah", 0) or 0
    wh = number(end, "Wh", 0) or 0
    nominal = number(begin, "nominal_Ah")
    capacity_pct = 100 * ah / nominal if nominal else None
    active_hours = active_us / 3_600_000_000 if active_us else 0
    avg_active_a = ah / active_hours if active_hours else None
    avg_active_w = wh / active_hours if active_hours else None
    implied_v = wh / ah if ah else None
    reason = end.get("reason", "unknown")
    state = end.get("state", "unknown")
    try:
        cutoff_group = int(float(end.get("detail", "0")))
    except ValueError:
        cutoff_group = 0
    recoveries = int(number(end, "recovery_count", 0) or 0)
    max_resistor = temperatures["resistor_C"].maximum
    max_pack_temp = max((temperatures[k].maximum for k in ("pack1_C", "pack2_C") if temperatures[k].n), default=None)
    cooling_count = sum(1 for s in summaries if s.get("state") == "COOLING")
    load_transitions = []
    prev = None
    for s in summaries:
        current = (s.get("state", ""), s.get("load", ""))
        if prev != current:
            load_transitions.append(s)
            prev = current

    report = []
    def line(*lines):
        report.extend(lines or ("",))
    line(f"# Battery discharge report — {test_id or input_path.stem}")
    line()
    line(f"Source: `{input_path.name}` · Run ID: {run_id or 'unknown'} · Archive: {archive_status}")
    line("Times are monotonic device microseconds; the export contains no wall-clock timestamp.")
    line()
    line("## Executive summary")
    line()
    line(f"- **Result:** {state} — {reason}" + (f" (group {cutoff_group})" if cutoff_group else ""))
    line(f"- **Delivered capacity:** {ah:.4f} Ah" + (f" ({capacity_pct:.1f}% of configured {nominal:.2f} Ah)" if capacity_pct is not None else ""))
    line(f"- **Delivered energy:** {wh:.3f} Wh" + (f" · energy-weighted voltage {implied_v:.2f} V" if implied_v is not None else ""))
    line(f"- **Elapsed / load-on time:** {elapsed/60_000_000:.2f} / {active_us/60_000_000:.2f} minutes")
    line(f"- **Average while load-on:** {avg_active_a:.3f} A, {avg_active_w:.1f} W" if avg_active_a is not None and avg_active_w is not None else "- **Average while load-on:** unavailable")
    line(f"- **Lowest recorded cell voltage:** {min((s.minimum for s in cells.values() if s.n), default=float('nan')):.3f} V")
    line(f"- **Peak resistor sensor temperature:** {max_resistor:.1f} °C" if temperatures["resistor_C"].n else "- **Peak resistor sensor temperature:** no readings")
    line()
    line("## Run configuration and outcome")
    line()
    line("| Setting | Value |", "|---|---:|")
    for label, key, unit in (("Firmware", "firmware", ""), ("Topology", "series", "S"), ("Parallel", "parallel", "P"),
                             ("Configured capacity", "nominal_Ah", " Ah"), ("Cell cutoff", "cell_cutoff_V", " V"),
                             ("Pack cutoff", "pack_cutoff_V", " V"), ("Resistor pause threshold", "pause_C", " °C"),
                             ("Resistor resume threshold", "resume_C", " °C"), ("Pack temperature limit", "pack_limit_C", " °C"),
                             ("Current limit", "current_limit_A", " A")):
        val = begin.get(key, "—")
        if key in ("series", "parallel") and val != "—":
            val = f"{val}{unit}"
        elif unit and val != "—":
            val = f"{val}{unit}"
        line(f"| {label} | {val} |")
    line(f"| End state / reason | {state} / {reason} |")
    line(f"| End detail | {end.get('detail', '—')} |")
    line(f"| Active time / elapsed | {active_us/1e6:.1f} s / {elapsed/1e6:.1f} s |")
    line()
    line("## Electrical measurements")
    line()
    line("| Measurement | Samples | First | Mean | Minimum | Maximum | Last |", "|---|---:|---:|---:|---:|---:|---:|")
    labels = (("Bus voltage", "voltage_V", "V"), ("Branch current", "current_A", "A"),
              ("Branch power", "power_W", "W"), ("INA die temperature", "die_C", "°C"))
    def fnum(x, digits=3):
        return "—" if x is None else f"{x:.{digits}f}"
    for label, key, unit in labels:
        m = metrics[key]
        vals = [m.first[1] if m.first else None, m.mean, m.minimum if m.n else None,
                m.maximum if m.n else None, m.last[1] if m.last else None]
        line(f"| {label} ({unit}) | {m.n} | " + " | ".join(fnum(v) for v in vals) + " |")
    if metrics["voltage_V"].n:
        m = metrics["voltage_V"]
        line()
        line(f"Bus voltage minimum occurred at {(m.min_at-run_start)/60_000_000:.2f} min; maximum at {(m.max_at-run_start)/60_000_000:.2f} min.")
    line()
    line("## Cell-group detail")
    line()
    line("Readings are asynchronous; the latest values are not one simultaneous pack sweep.")
    line()
    line("| Group | Samples | First (V) | Mean (V) | Last (V) | Change (mV) | Min (V) | Max (V) | Range (mV) |", "|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for idx, m in cells.items():
        if not m.n:
            line(f"| {idx} | 0 | — | — | — | — | — | — | — |")
            continue
        first, last = m.first[1], m.last[1]
        line(f"| {idx} | {m.n} | {first:.3f} | {m.mean:.3f} | {last:.3f} | {(last-first)*1000:+.0f} | {m.minimum:.3f} | {m.maximum:.3f} | {(m.maximum-m.minimum)*1000:.0f} |")
    overall_min = min((m.minimum for m in cells.values() if m.n), default=None)
    overall_max = max((m.maximum for m in cells.values() if m.n), default=None)
    line()
    line(f"Across all recorded group replies, observed range was {overall_min:.3f}–{overall_max:.3f} V." if overall_min is not None else "No valid cell-group readings were recorded.")
    line()
    line("## Temperatures")
    line()
    line("| Sensor | Samples | First (°C) | Mean (°C) | Minimum (°C) | Maximum (°C) | Last (°C) |", "|---|---:|---:|---:|---:|---:|---:|")
    for label, key in (("Resistor", "resistor_C"), ("Pack 1", "pack1_C"), ("Pack 2", "pack2_C")):
        m = temperatures[key]
        vals = [m.first[1] if m.first else None, m.mean, m.minimum if m.n else None,
                m.maximum if m.n else None, m.last[1] if m.last else None]
        line(f"| {label} | {m.n} | " + " | ".join(fnum(v, 2) for v in vals) + " |")
    line(f"\nLogged COOLING summaries: {cooling_count}. Configured resistor pause/resume thresholds: {begin.get('pause_C', '—')} / {begin.get('resume_C', '—')} °C.")
    if temperatures["resistor_C"].n and max_resistor >= (number(begin, "pause_C", math.inf) or math.inf):
        line(f"Peak resistor sensor reading was {max_resistor:.2f} °C, {max_resistor-number(begin, 'pause_C'):.2f} °C above the configured pause point. Sensor placement, conversion interval and thermal lag can produce overshoot; the setting is not a guaranteed physical maximum.")
    line()
    line("## Data quality and communication")
    line()
    line(f"- INA records: {counts['INA']:,}; valid/fresh: {valid_ina:,}/{fresh_ina:,}; invalid/stale among valid: {invalid_ina:,}.")
    line(f"- INA acquisition error count in terminal summary: {end.get('read_errors', '—')}; integration gaps: {end.get('gaps', '—')}; unmeasured time: {number(end, 'missing_us', 0)/1e6:.3f} s.")
    if len(ina_times) > 1:
        intervals = [(b-a)/1e6 for a,b in zip(ina_times, ina_times[1:]) if b >= a]
        line(f"- INA sample interval: median {statistics.median(intervals)*1000:.1f} ms; longest {max(intervals)*1000:.1f} ms; max read duration {max_read_us/1000:.2f} ms.")
    line(f"- Pack-link recovery count: {recoveries}; last link fault: {end.get('last_link_fault', '—')}.")
    line(f"- Terminal record: {'complete' if end.get('incomplete', '1') in ('0','false','False') else 'marked partial'}; archive status: {archive_status}.")
    line(f"- Event records: {counts['EVENT']:,}.")
    if event_kinds:
        line("- Event types: " + ", ".join(f"{name} {count:,}" for name, count in event_kinds.most_common()) + ".")
    if event_faults:
        line("- Event fault labels: " + ", ".join(f"{name} {count}" for name, count in event_faults.most_common()) + ".")
    line()
    line("## Notable controller transitions")
    line()
    line("| Elapsed | State | Load | Reason | Ah | Wh |", "|---:|---|---:|---|---:|---:|")
    shown = []
    for s in load_transitions:
        at = int(number(s, "time_us", 0) or 0)
        elapsed_s = (at-run_start)/1e6
        shown.append((elapsed_s, s))
    if len(shown) > 40:
        shown = shown[:20] + [(float("nan"), {"state":"… middle transitions omitted …"})] + shown[-19:]
    for elapsed_s, s in shown:
        if math.isnan(elapsed_s):
            line(f"| … | {s['state']} | — | — | — | — |")
        else:
            line(f"| {elapsed_s/60:.2f} min | {s.get('state','—')} | {s.get('load','—')} | {s.get('reason','none')} | {fnum(number(s,'Ah'),4)} | {fnum(number(s,'Wh'),3)} |")
    line()
    line("## Chart")
    line()
    svg_path = output_path.with_suffix(".svg")
    svg_chart(samples, run_start, run_end, svg_path)
    line(f"![Voltage, current, and resistor temperature over the run]({svg_path.name})")
    line()
    line("## Interpretation notes")
    line()
    line("- Ah and Wh are measured on the shunt's load branch; tester electronics/fan power outside that branch is excluded.")
    line("- Energy-weighted voltage is Wh/Ah, not a point measurement. Cell voltages arrive asynchronously.")
    line("- A low-group cutoff means the controller stopped on an individual cell-group threshold; it does not establish that every cell's chemical capacity was exhausted.")
    line("- Run times are monotonic values relative to the device boot, not local time or a calendar timestamp.")
    line()
    output_path.write_text("\n".join(report), encoding="utf-8")
    return output_path, svg_path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path, help="saved discharge CSV")
    parser.add_argument("-o", "--output", type=Path, help="Markdown output path (default: beside CSV)")
    args = parser.parse_args()
    output = args.output or args.csv.with_name(args.csv.stem + "-report.md")
    md, svg = generate(args.csv, output)
    print(f"Wrote {md}")
    print(f"Wrote {svg}")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
from pathlib import Path

root = Path(__file__).resolve().parents[1]
html = (root / "firmware/web/dashboard.html").read_text()
assert ')DASHBOARD"' not in html
(root / "firmware/BatteryBench/Dashboard.h").write_text(
    '#pragma once\n// Generated from firmware/web/dashboard.html.\n'
    'static const char DASHBOARD_HTML[] = R"DASHBOARD(' + html + ')DASHBOARD";\n'
)

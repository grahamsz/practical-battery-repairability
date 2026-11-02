import csv
import importlib.util
from pathlib import Path
import tempfile

root = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("report_run", root / "tools/report_run.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

records = [
    ("BEGIN", 0, 100, {"firmware": "1.11", "series": "14", "parallel": "1", "nominal_Ah": "2.5", "cell_cutoff_V": "3", "pack_cutoff_V": "42", "pause_C": "80", "resume_C": "65", "pack_limit_C": "50", "current_limit_A": "3.5"}),
    ("INA", 1, 110, {"voltage_V": "54.0", "current_A": "2.0", "power_W": "108", "die_C": "30", "read_us": "5000", "valid": "1", "fresh": "1"}),
    ("CELL", 2, 120, {"group": "14", "voltage_V": "2.97", "valid": "1"}),
    ("TEMPERATURE", 3, 130, {"resistor_C": "80.5"}),
    ("SUMMARY", 4, 190, {"state": "COMPLETE", "load": "0", "reason": "low group cutoff", "Ah": "0.001", "Wh": "0.05", "time_us": "190"}),
    ("END", 5, 200, {"state": "COMPLETE", "load": "0", "reason": "low group cutoff", "detail": "14", "Ah": "0.001", "Wh": "0.05", "active_us": "100", "started_us": "100", "ended_us": "200", "missing_us": "0", "gaps": "0", "read_errors": "0", "recovery_count": "0", "incomplete": "0", "last_link_fault": "none"}),
    ("ARCHIVE", 0, 0, {"status": "closed"}),
]

with tempfile.TemporaryDirectory() as temp:
    temp = Path(temp)
    long_csv = temp / "long.csv"
    with long_csv.open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["test_id", "run_id", "sequence", "time_us", "record", "field", "value"])
        for kind, sequence, at, values in records:
            for field, value in values.items():
                writer.writerow(["unit-test", "1", sequence, at, kind, field, value])

    wide_csv = temp / "wide.csv"
    data = []
    all_fields = set()
    for kind, sequence, at, values in records:
        mapped = {"archive_status" if kind == "ARCHIVE" and k == "status" else k: v for k, v in values.items()}
        data.append({"record": kind, "sequence": sequence, "time_us": at, "test_id": "unit-test", "run_id": "1", **mapped})
        all_fields.update(mapped)
    headers = ["test_id", "run_id", "sequence", "time_us", "record", *sorted(all_fields)]
    with wide_csv.open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=headers)
        writer.writeheader()
        writer.writerows(data)

    for source in (long_csv, wide_csv):
        output = temp / (source.stem + "-report.md")
        md, svg = module.generate(source, output)
        report = md.read_text()
        assert "COMPLETE — low group cutoff (group 14)" in report
        assert "0.0010 Ah" in report
        assert "80.50 °C" in report
        assert "| 14 | 1 | 2.970 |" in report
        assert svg.is_file() and "<svg" in svg.read_text()

print("PASS: discharge report handles legacy long-form and compact wide CSV, including cutoff, cell and temperature results")

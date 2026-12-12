"""Exercise the real C02 command on the pinned public sample and single edits."""
import csv
import io
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SAMPLE = (ROOT / "c02-public.txt").read_text()
COMMAND = [sys.executable, str(ROOT / "check.py"), "-", "--c02", "--origin", "synthetic",
           "--session", "c01-example", "--build", "b2a9e127b0948b35b4e7b62cfe600f456849dbdf"]


def omit(marker):
    return "\n".join(line for line in SAMPLE.splitlines() if marker not in line)


def duplicate(marker, old="", new=""):
    line = next(line for line in SAMPLE.splitlines() if marker in line)
    return SAMPLE + "\n" + (line.replace(old, new) if old else line) + "\n"


cases = [
    ("public", SAMPLE, dict(chain="matched", copy="complete", motion="zero-fallback",
                            clone="unused-retired", ticket="layer-absent", display_attempt="unattempted")),
    ("wrong-slot", SAMPLE.replace("old_slot=0", "old_slot=1"), dict(chain="wrong-link", copy="unobserved", motion="unobserved")),
    ("duplicate", duplicate("C01_CLONE"), dict(chain="duplicate", copy="unobserved")),
    ("conflict", duplicate("C01_CLONE", "copy_fence=1", "copy_fence=0"), dict(chain="conflict", copy="unobserved")),
    ("ticket-missing", omit("C01_TICKET"), dict(ticket="unobserved", copy="complete")),
    ("clone-missing", omit("C01_CLONE"), dict(copy="unobserved", motion="unobserved", ticket="layer-absent")),
    ("identity-missing", SAMPLE.replace("old_stage_uid=30 ", ""), dict(chain="unobserved", copy="unobserved")),
    ("converter-refused", omit("C01_CLONE").replace("submitted=1", "submitted=0"), dict(converter_submit="not-submitted", copy="unobserved")),
    ("ticket-wrong", SAMPLE.replace("serial=5 present_uid=33 swapchain", "serial=5 present_uid=34 swapchain"), dict(ticket="wrong-link", copy="complete")),
    ("explicit-replacement", SAMPLE.replace("swapchain=0", "swapchain=8").replace("before_acquire=0 requery_acquire=0", "before_acquire=9 requery_acquire=10").replace("before_status=layer_absent requery_status=not_attempted", "before_status=ok requery_status=ok"), dict(ticket="expired-replaced")),
]

for name, data, expected in cases:
    output = subprocess.check_output(COMMAND, input=data, text=True)
    row, = csv.DictReader(io.StringIO(output), delimiter="\t")
    expected.update(layer_release="unobserved", final_gpu_use="unobserved",
                    generated_present="unobserved", visible="unobserved")
    for column, value in expected.items():
        if row[column] != value:
            raise AssertionError((name, column, row[column], value))
    print(name, "PASS")

"""Run small synthetic C05 observations through check.py's CLI."""
import csv
import io
import json
import subprocess
import sys
from pathlib import Path

frame = [1, 7, 2, 5, 1, 32, 33]
pre = dict(frame=frame, draw=3, rt=[20, 2], format="RGBA8", coords=[0, 0, 8, 8],
           copy_complete=True, roi="00" * 64, control="00" * 64)
post = dict(pre, roi="01" * 64)
resource = [31, 4]
write = dict(frame=frame, resource=resource, source="independent-ui-draw", draw=3, completion=27)
read = dict(frame=frame, resource=resource, after_completion=27, copy_complete=True)
ui = dict(resource=resource, write=write, read=read)
U = "unobserved"
cases = [
    ("local", dict(after=post), ("matched","observed","local-change",U)),
    ("fullscreen-alpha", dict(after=dict(post, control="01"*64)), ("matched","observed","both-changed",U)),
    ("stale-slot", dict(after=dict(post, frame=[1,7,2,8,1,40,41])), ("wrong-link","unattributed",U,U)),
    ("stale-resource", dict(after=dict(post, rt=[20,3])), ("wrong-link","unattributed",U,U)),
    ("missing", dict(after=None), (U,"missing-sample",U,U)),
    ("busy", dict(before=None,skip="busy"), (U,"skipped-busy",U,U)),
    ("unobserved", dict(before=None), (U,U,U,U)),
    ("pending", dict(after=dict(post,copy_complete=False)), ("matched","read-unobserved",U,U)),
    ("write-only", dict(after=post,ui=dict(ui,read={})), ("matched","observed","local-change",U)),
    ("read-only", dict(after=post,ui=dict(ui,write={})), ("matched","observed","local-change",U)),
    ("ui-proof", dict(after=post,ui=ui), ("matched","observed","local-change","confirmed-synthetic")),
]
records = []
for name, changes, expected in cases:
    record = dict(case=name, frame=frame, scope=["fixture","test"], before=pre)
    records.append(json.dumps(dict(record, **changes)))
command = [sys.executable, str(Path(__file__).with_name("check.py")), "-", "--c05",
           "--session", "fixture", "--build", "test", "--origin", "synthetic"]
out = subprocess.check_output(command, input="\n".join(records), text=True)
rows = list(csv.DictReader(io.StringIO(out), delimiter="\t"))
assert len(rows) == len(cases)
for row, (name, _, expected) in zip(rows, cases):
    actual = tuple(row[k] for k in ("link","sample","candidate","independent_ui"))
    if row["case"] != name or actual != expected:
        raise AssertionError((name, expected, row))
print(out, end="")

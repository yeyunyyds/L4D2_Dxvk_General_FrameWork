"""Synthetic controls. Each row invokes check.py through its CLI."""
import copy
import json
from pathlib import Path
import subprocess
import sys

H = "a" * 64
def side(pid):
    proc = dict(pid=pid, created="fixture-time-" + str(pid))
    return dict(process=proc, echo=dict(proc,launch_id="launch-A"), expected_module_sha256=H,
                disk_sha256=H, loaded_module_sha256=H, requested=True, effective=True)

base = dict(version="c18-v1",origin="synthetic",launch_id="launch-A",f7=side(3),host=side(9))
base["f7"].update(counts=dict(attempted=1,sent=1,failed=0),sent_receipt=dict(epoch=7,serial=4),
                  first=dict(stage="send",raw=0,epoch=7,serial=4))
base["host"].update(receive=dict(epoch=7,serial=4,result="received"),window="opened")

# Edits and independent expected columns. None removes an observation.
cases = [
    ("same-launch",{},dict(launch="matched",receive="received")),
    ("other-launch",{"host.echo.launch_id":"launch-B"},dict(launch="launch-mismatch",receive="unobserved")),
    ("pid-reused",{"host.process.created":"later"},dict(launch="pid-reused",receive="unobserved")),
    ("disk-only",{"host.loaded_module_sha256":None},dict(modules=["matched","unobserved"])),
    ("config-unknown",{"host.effective":None},dict(config=["enabled","unobserved"])),
    ("config-ineffective",{"host.effective":False},dict(config=["enabled","not-effective"])),
    ("no-send-evidence",{"f7.counts":None,"f7.first":None,"f7.sent_receipt":None},dict(send="unobserved",first="unobserved",receive="unobserved")),
    ("not-called",{"f7.counts":{"attempted":0,"sent":0,"failed":0},"f7.first":None,"f7.sent_receipt":None},dict(send="not-called")),
    ("activation-failed",{"f7.counts":{"attempted":0,"sent":0,"failed":0},"f7.first":{"stage":"activation-failed","raw":None},"f7.sent_receipt":None},dict(send="activation-failed")),
    ("all-failed",{"f7.counts":{"attempted":3,"sent":0,"failed":3},"f7.first":{"stage":"send","raw":-7,"epoch":7,"serial":4},"f7.sent_receipt":None,"host.receive":None},dict(send="all-returned-failure",first={"stage":"send","raw":-7,"epoch":7,"serial":4},receive="unobserved")),
    ("no-receive",{"host.receive":None},dict(send="sent",receive="missing-receipt")),
    ("different-sequence",{"host.receive.serial":5},dict(receive="other-sequence")),
    ("explicit-refusal",{"host.receive.result":"rejected"},dict(receive="rejected")),
    ("window-closed",{"host.window":"never-opened"},dict(receive="received",window="never-opened")),
    ("historical-shape",{"f7.echo":None,"host.echo":None},dict(launch="unobserved",receive="unobserved",window="unobserved")),
]
for name, edits, expected in cases:
    record=copy.deepcopy(base)
    for path, value in edits.items():
        obj=record
        parts=path.split(".")
        for part in parts[:-1]:
            obj=obj[part]
        if value is None:
            obj.pop(parts[-1])
        else:
            obj[parts[-1]]=value
    out=subprocess.check_output([sys.executable,str(Path(__file__).with_name("check.py")),"-"],
                                input=json.dumps(record),text=True)
    result=json.loads(out)
    if any(result[k]!=v for k,v in expected.items()):
        raise AssertionError((name,expected,result))
    print(name,json.dumps(expected,sort_keys=True))

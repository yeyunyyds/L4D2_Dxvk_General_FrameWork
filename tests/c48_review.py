# SPDX-License-Identifier: MIT
from pathlib import Path
import sys, tempfile, zipfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"scripts"))
from c48_review import review, lines
key="generation=2 epoch=4 serial=7 uid=33"
client="run=00000000000012ac packet=00000000000007f2"
f=["LDGF_C48_F7 "+client,"LDGF_F7_INTERNAL_STATS sent=34 failed=0"]
s=["LDGF_C48_STUDIO "+client,"BRIDGE sent=9 failed=0"]
host=["LDGF_C48_CONFIG enabled=1 pixels=576 submit=0",
      "LDGF_C48_RX kind=studio packet=00000000000007f2",
      "LDGF_C48_RX kind=f7 packet=00000000000007f2",
      f"LDGF_C48_WINDOW {key} acquire=3 open=1 exact=1 bound=1 event_scope=1 event=1 submit=0",
      f"LDGF_C48_PRIVATE {key} acquire=3 after_present=1 accepted=1 submit=0",
      f"LDGF_C48_PIXELS {key} format=44 reference=1 sampled=576 raw_changed=64 gpu_changed=64 rgba_mismatch=0 invalid=0 hud_certified=0",
      f"LDGF_C48_REPROJECT {key} centers=2 invalid=0 above_half_px=1 mesh=0"]
for i in range(1,5):
    cap=384 if i in (1,4) else 0
    host.append(f"LDGF_C48_ABBA generation=2 window={i} samples=384 capture={cap} bypass={384-cap} lost=0 clean_counts=1")
    host.append("LDGF_C43_PACE generation=2 host_fps=150.00 p99_us=8000")
r=review(host,f,s)
assert r["packet_overlap_and_client_stamp"] and r["host_enabled"] and r["abba_copy_counts_clean"]
assert r["host_only"]==dict(windows=1,before_event_pending=1,private_after_present=1,grid_unverified=1,same_pixels=576,rgb_changed=64,centers=2,above_half_px=1)
assert review(host+[f"LDGF_C48_GRID {key} finite=576 invalid=0 z_edge=10 moving=6 depth_certified=0"],f,s)["host_only"]["grid_moving"]==6
assert not review(host,f,[s[0].replace("12ac","14ac")])["packet_overlap_and_client_stamp"]
assert not review(host,[],[])["packet_overlap_and_client_stamp"]
def changed(i,a,b):
    h=list(host);h[i]=h[i].replace(a,b)
    return review(h,f,s)
assert changed(4,"acquire=3","acquire=2")["host_only"]["wrong_identity_or_state"]==1
assert changed(5,"serial=7","serial=8")["host_only"]["incomplete"]==2
assert changed(5,"reference=1","reference=0")["host_only"]["no_reference"]==1
assert changed(5,"rgba_mismatch=0","rgba_mismatch=1")["host_only"]["pixel_error"]==1
assert changed(4,"submit=0","submit=1")["unexpected_submit_or_missing_flag"]==1
assert not changed(7,"capture=384","capture=320")["abba_copy_counts_clean"]
assert review(host+[host[3]],f,s)["invalid_or_duplicate"]==1
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)/"evidence.zip"
    with zipfile.ZipFile(path,"w") as z:z.writestr("host.log","\r\n".join(host))
    assert review(lines(path),f,s)==r
    with zipfile.ZipFile(path,"a") as z:z.writestr("other.log","x")
    try:list(lines(path))
    except ValueError:pass
    else:raise AssertionError("mixed sessions")
print("C48_REVIEW_PASS mixed=blocked stale=blocked missing=unknown private_only=1")

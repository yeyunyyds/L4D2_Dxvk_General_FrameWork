"""Summarize Schema 8 native camera and D3D9 surface evidence; no game access."""
import argparse
import collections
import hashlib
import json
import math
from pathlib import Path
import re
import zipfile
LIMIT=128*1024*1024
def read(path):
    if path.suffix.lower()==".zip":
        with zipfile.ZipFile(path) as z:
            f=[x for x in z.infolist() if x.filename.lower().endswith(".log")]
            if len(f)!=1 or f[0].file_size>LIMIT: raise ValueError("one bounded log required")
            return z.read(f[0])
    if path.stat().st_size>LIMIT: raise ValueError("log too large")
    return path.read_bytes()
def values(s): return tuple(float(x) for x in s.rstrip(",").split(","))
def analyze(raw):
    rows=[];schema=None
    for line in raw.decode("ascii","replace").splitlines():
        if line.startswith("LDGF_STUDIO_OBSERVER "):
            m=re.search(r"\bschema=(\d+)",line)
            if m:schema=int(m.group(1))
        if line.startswith("NATIVE_SCENE "):
            d=dict(re.findall(r"(\w+)=([^ ]*)",line))
            for k in ("view","kind","call","camera","device_status","epoch","dxvk"):d[k]=int(d[k])
            for k in ("clip","world_view","screen","depth_desc","target_desc","viewport","fixed_view","fixed_proj"):
                d[k]=values(d[k])
            rows.append(d)
    views=collections.defaultdict(list)
    for d in rows:views[d["view"]].append(d)
    camera=collections.Counter(d["camera"] for d in rows)
    device=collections.Counter(d["device_status"] for d in rows)
    valid=[d for d in rows if d["camera"]==4 and len(d["clip"])==16 and all(map(math.isfinite,d["clip"]))]
    depth=[d for d in rows if d["device_status"]==3 and d["depth_hr"]=="00000000" and d["depth"]!="00000000"]
    same_size=[d for d in depth if d["target_hr"]=="00000000" and d["depth_desc"][:2]==d["target_desc"][:2] and d["viewport_hr"]=="00000000" and d["viewport"][2:4]==d["target_desc"][:2]]
    changes=[]
    texture=[d for d in depth if d.get("depth_container_hr")=="00000000" and d.get("depth_texture")!="00000000"]
    present=[d for d in rows if d.get("present_count_hr")=="00000000"]
    constant_rows=[d for d in rows if d.get("constants_hr")=="00000000" and d.get("vs_constants")]
    for v,rs in sorted(views.items()):
        matrices={d["clip"] for d in rs if d["camera"]==4}
        ids={d["depth"] for d in rs if d["depth_hr"]=="00000000"}
        changes.append({"view":v,"samples":len(rs),"distinct_clip":len(matrices),"distinct_depth":len(ids)})
    return {"schema":schema,"sha256":hashlib.sha256(raw).hexdigest(),"native_rows":len(rows),"views":len(views),
            "camera_status":dict(camera),"device_status":dict(device),"finite_camera_rows":len(valid),"depth_rows":len(depth),"same_extent_rows":len(same_size),
            "depth_formats":dict(collections.Counter(str(int(d["depth_desc"][2])) for d in depth)),
            "texture_backed_depth_rows":len(texture),"present_count_rows":len(present),
            "distinct_present_counts":len({(d["epoch"],d.get("swapchain"),d.get("present_count")) for d in present}),
            "vertex_constant_rows":len(constant_rows),
            "view_changes":changes,"scope":"metadata and candidate matrices only; no depth pixels or accepted Present identity"}
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--log",type=Path,required=True);p.add_argument("--out",type=Path,default=Path("ldgf-native-scene.json"))
    a=p.parse_args();result=analyze(read(a.log));a.out.write_text(json.dumps(result,indent=2),encoding="utf-8");print(json.dumps({k:v for k,v in result.items() if k!="view_changes"}))
    if result["schema"]!=8 or not result["native_rows"]:raise SystemExit(1)
if __name__=="__main__":main()

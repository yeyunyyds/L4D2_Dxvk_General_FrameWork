"""Read one C16 JSONL package and its relative ROI blobs (Python standard library)."""
import argparse
from fractions import Fraction
from collections import defaultdict
import hashlib
import json
import math
from pathlib import Path
import struct

KEY = "build session device generation epoch serial stage_uid present_uid roi_id".split()
STAGES = ("f7_hdr", "final")
FORMATS = {("R16G16B16A16_SFLOAT", "RGBA"): (8, "<4e"),
           ("B8G8R8A8_UNORM", "BGRA"): (4, "<4B")}


def ints(value, size):
    return isinstance(value, list) and len(value) == size and all(type(x) is int for x in value)


def pixel_bound(origin, extent, uv, round_to):
    # The exporter computes uv as integer_offset/extent. Invert that canonical
    # float representation exactly, even when a float multiply returns a value
    # one ULP off-grid. For other floats retain their directional rounding.
    scaled = Fraction(uv) * extent
    nearest = round(scaled)
    if uv == nearest / extent:
        return origin + nearest
    return origin + round_to(scaled)


def geometry(r):
    size, vp, rect, uv = (r.get(k) for k in ("size", "viewport", "rect", "roi_uv"))
    if not ints(size, 2) or not ints(vp, 4) or not ints(rect, 4):
        raise ValueError("missing geometry")
    if not isinstance(uv, list) or len(uv) != 4 or not all(type(x) in (float, int) and math.isfinite(x) for x in uv):
        raise ValueError("invalid normalized bounds")
    width, height = size
    x, y, w, h = vp
    if min(width,height,w,h) <= 0 or r.get("origin") not in ("top-left","bottom-left"):
        raise ValueError("invalid viewport or origin")
    u0,v0,u1,v1 = uv
    if u1 <= u0 or v1 <= v0:
        raise ValueError("empty ROI")
    # Normalized coordinates are top-left relative to viewport; pixel rectangles
    # and viewport offsets use the declared image origin.
    if r["origin"] == "bottom-left":
        y = height-y-h
    left, top = max(0,x,pixel_bound(x,w,u0,math.floor)), max(0,y,pixel_bound(y,h,v0,math.floor))
    right, bottom = min(width,x+w,pixel_bound(x,w,u1,math.ceil)), min(height,y+h,pixel_bound(y,h,v1,math.ceil))
    expected = [left,top if r["origin"] == "top-left" else height-bottom,right-left,bottom-top]
    if rect != expected or not (0 < right-left <= 8 and 0 < bottom-top <= 8):
        raise ValueError("rect/mapping mismatch")
    # Compare effective viewport coverage after clipping, including pixel rounding.
    return tuple(Fraction(n,d) for n,d in ((left-x,w),(top-y,h),(right-x,w),(bottom-y,h)))


def decode(r, root):
    if r.get("skip_reason") or any(r.get(k) in (None,"","unknown") for k in
            ("resource_generation","capture_event","complete_event","source","present_result")):
        raise ValueError("missing completion/provenance or skipped")
    if r["present_result"] != "success":
        raise ValueError("source Present unconfirmed")
    fmt = FORMATS.get((r.get("format"),r.get("channels")))
    if not fmt:
        raise ValueError("unsupported byte format")
    bpp, layout = fmt
    if not ints(r.get("rect"),4):
        raise ValueError("missing byte dimensions")
    w,h = r["rect"][2:]
    stride = r.get("stride")
    if not (0<w<=8 and 0<h<=8 and type(stride) is int and w*bpp<=stride<=65536):
        raise ValueError("invalid byte dimensions/stride")
    ref = r.get("raw")
    if not isinstance(ref,str) or not ref:
        raise ValueError("missing raw reference")
    path = (root/ref).resolve()
    if root not in path.parents or not path.is_file() or path.stat().st_size != stride*h:
        raise ValueError("invalid ROI blob path/length")
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != r.get("sha256"):
        raise ValueError("hash mismatch")
    pixels = []
    for y in range(h):
        for x in range(w):
            offset_y = h-1-y if r.get("origin") == "bottom-left" else y
            p = struct.unpack_from(layout,data,offset_y*stride+x*bpp)
            if bpp == 4:
                p = tuple(p[i]/255 for i in (2,1,0,3))
            if not all(math.isfinite(v) for v in p):
                raise ValueError("nonfinite pixel")
            pixels.append(p)
    return {"first_rgba":pixels[0],"last_rgba":pixels[-1],"count":len(pixels),
            "transfer":r.get("transfer","unknown")}


def audit(path):
    groups = defaultdict(lambda: defaultdict(list))
    for n,line in enumerate(path.read_text(encoding="utf-8-sig").splitlines(),1):
        if not line.strip():
            continue
        r = json.loads(line)
        key = tuple(r.get(k) for k in KEY)
        valid = (r.get("version") == "c16-v1" and r.get("stage") in STAGES and
                 all(type(v) in (str,int) and v not in ("","unknown") for v in key))
        if not valid:
            yield {"line":n,"identity":"unobserved","space":"unobserved","encoding":"unobserved"}
            continue
        groups[key][r["stage"]].append(r)
    for key, group in groups.items():
        row = dict(zip(KEY,key),identity="paired",space="unobserved",encoding="unobserved",
                   game_tonemap="unobserved",stages={})
        if any(len(v)>1 for v in group.values()):
            row["identity"]="duplicate"
            yield row
            continue
        if len(group)!=2:
            row["identity"]="missing-side"
        coverage = []
        decoded = []
        for stage, (r,) in group.items():
            info = {"source":r.get("source"),"skip":r.get("skip_reason")}
            row["stages"][stage]=info
            try:
                if not r.get("skip_reason"):
                    coverage.append((r["roi_uv"],geometry(r)))
            except (ValueError, KeyError) as err:
                info["geometry_error"]=str(err)
            try:
                info.update(decode(r,path.parent.resolve()))
                decoded.append(info["transfer"])
            except (ValueError,OSError) as err:
                info["encoding_error"]=str(err)
        if len(coverage)==2:
            row["space"]="comparable" if coverage[0]==coverage[1] else "different-coverage"
        if len(decoded)==2:
            row["encoding"]="interpretable" if all(t in ("linear","srgb") for t in decoded) else "bytes-only"
        yield row


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest",type=Path)
    for result in audit(parser.parse_args().manifest):
        print(json.dumps(result,allow_nan=False))

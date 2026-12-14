"""Known-coordinate synthetic C16 controls; exercise the public CLI."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def main():
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        rows=[]
        for stage in ("f7_hdr","final"):
            hdr=stage=="f7_hdr"
            # Top-left normalized bounds extend past right edge. The effective
            # viewport interval is [3/4,1] x [1/4,1/2] at both resolutions.
            w=h=2 if hdr else 4
            stride=w*(8 if hdr else 4)+8
            data=bytearray([0xDD])*(stride*h)
            for y in range(h):
                for x in range(w):
                    if hdr:
                        struct.pack_into("<4e",data,y*stride+x*8,2+x,0.5,y,1)
                    else:
                        struct.pack_into("<4B",data,(h-1-y)*stride+x*4,30+y,20,10+x,255)
            name=stage+".bin"
            (root/name).write_bytes(data)
            rows.append(dict(version="c16-v1",stage=stage,build="fixture",session="synthetic",
                device=1,generation=4,epoch=2,serial=9,stage_uid=31,present_uid=40,roi_id=1,
                source="synthetic",resource_generation=3,capture_event=11,complete_event=13,
                present_result="success",size=[20,20] if hdr else [40,40],
                viewport=[2,4,8,8] if hdr else [4,16,16,16],origin="top-left" if hdr else "bottom-left",
                roi_uv=[0.75,0.25,1.25,0.5],rect=[8,6,2,2] if hdr else [16,24,4,4],
                format="R16G16B16A16_SFLOAT" if hdr else "B8G8R8A8_UNORM",
                channels="RGBA" if hdr else "BGRA",transfer="linear" if hdr else "srgb",
                stride=stride,raw=name,sha256=hashlib.sha256(data).hexdigest(),skip_reason=None))

        def run(*items):
            manifest=root/"rows.jsonl"
            manifest.write_text("".join(json.dumps(item)+"\n" for item in items))
            out=subprocess.check_output([sys.executable,str(Path(__file__).with_name("check.py")),
                                         str(manifest)],text=True)
            return [json.loads(line) for line in out.splitlines()]

        first,last=rows
        pair,=run(first,last)
        assert (pair["identity"],pair["space"],pair["encoding"])==("paired","comparable","interpretable")
        assert pair["stages"]["f7_hdr"]["first_rgba"]==[2,.5,0,1]
        assert pair["stages"]["f7_hdr"]["last_rgba"]==[3,.5,1,1]
        assert pair["stages"]["final"]["first_rgba"]==[10/255,20/255,30/255,1]
        assert pair["stages"]["final"]["last_rgba"]==[13/255,20/255,33/255,1]
        assert run(first)[0]["identity"]=="missing-side"
        mismatch=run(first,dict(last,serial=10))
        assert len(mismatch)==2 and all(r["identity"]=="missing-side" for r in mismatch)
        assert run(first,first,last)[0]["identity"]=="duplicate"
        unknown,=run(first,dict(last,transfer="unknown"))
        assert unknown["encoding"]=="bytes-only" and unknown["game_tonemap"]=="unobserved"
        assert run(first,dict(last,rect=[15,24,4,4]))[0]["space"]=="unobserved"
        assert run(first,dict(last,sha256="0"*64))[0]["encoding"]=="unobserved"
        skipped,=run(first,dict(last,skip_reason="busy",raw=None))
        assert skipped["stages"]["final"]["skip"]=="busy" and skipped["encoding"]=="unobserved"
        print("PASS: mapping, clipping, origin, padded rows, float16, BGRA, missing side, "
              "cross-frame, duplicate, unknown transfer, invalid rect/hash and skip")


if __name__=="__main__":
    main()

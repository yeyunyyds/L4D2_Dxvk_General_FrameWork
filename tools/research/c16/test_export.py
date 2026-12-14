"""Portable mailbox fixtures. All sample pixels are synthetic."""
import hashlib
import json
from pathlib import Path
import struct
import tempfile
from export import BASE, HEADER, PAGE, export


def page():
    data = bytearray(PAGE)
    HEADER.pack_into(data,0,1,1,2,7,30,31,4)
    for i in (0,1):
        off = HEADER.size+i*552
        struct.pack_into("<10I",data,off,1,64,64,97 if not i else 44,32+i,0,0,64,64,1)
        for j in range(64):
            if i:
                struct.pack_into("<4B",data,off+40+j*4,11,22,j,255)
            else:
                struct.pack_into("<4e",data,off+40+j*8,2+j/64,0.5,0,1)
    return data


def run():
    with tempfile.TemporaryDirectory() as d:
        dest=Path(d)
        for label,kind in (("both",0),("pending",1),("failed",2),("wrong-format",3)):
            data=page()
            if kind==1: struct.pack_into("<I",data,584,0)
            if kind==2: struct.pack_into("<i",data,0,-1)
            if kind==3: struct.pack_into("<I",data,584+12,97)
            export(data,dest/label,BASE,"fixture-v1","synthetic")
            rows=list(map(json.loads,(dest/label/"manifest.jsonl").read_text().splitlines()))
            assert [r["stage"] for r in rows]==["f7_hdr","final"]
            for i,r in enumerate(rows):
                expected=kind==0 or (i==0 and kind in (1,3))
                assert bool(r["raw"])==expected
                if expected:
                    b=(dest/label/r["raw"]).read_bytes()
                    assert len(b)==8*r["stride"] and hashlib.sha256(b).hexdigest()==r["sha256"]
    print("PASS complete pair, pending side, failed Present, wrong format, bounds and hashes")


if __name__=="__main__":
    run()

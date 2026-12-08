#!/usr/bin/env python3
"""Fail-closed, offline PE32/RTTI preflight for user-supplied L4D2 DLLs.

The code has no executable loading, DLL injection, signature scan of a live
process, or network access. No game DLLs are committed to this repository.
RTTI/vtable resolution proves only a *particular binary's interface entry*,
not entity handles, bone palette provenance, visibility or native phase.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

KNOWN = {
    "client": {
        "sha256": "4d01ed9fb856d57ce549b8587c386f361083ee581b001295fac0eff4c835d52d",
        "timestamp": 0x6afcccab,
        "vtable_rva": 0x577bf4,
        "draw_models_rva": 0x144ac0,
        "interface_offset": 12,
    },
    "studiorender": {
        "sha256": "a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14",
    },
    "engine": {
        "sha256": "d451800729322f25bfc65d58a408edb4f4243a8ea8c26fabccbba4bc7ecc1db3",
    },
}

class UntrustedBinary(ValueError):
    pass

class PE32:
    def __init__(self, raw):
        self.raw = raw
        if len(raw) < 0x100 or raw[:2] != b"MZ":
            raise UntrustedBinary("not DOS MZ")
        pe = struct.unpack_from("<I", raw, 0x3c)[0]
        if pe > len(raw) - 0x100 or raw[pe:pe+4] != b"PE\0\0":
            raise UntrustedBinary("not PE32")
        machine, count, timestamp, _, _, optional_size, _ = struct.unpack_from("<HHIIIHH",raw,pe+4)
        if machine != 0x14c or count == 0 or count > 96:
            raise UntrustedBinary("unsupported machine/sections")
        opt = pe + 24
        if optional_size < 96 or struct.unpack_from("<H",raw,opt)[0] != 0x10b:
            raise UntrustedBinary("not PE32 optional header")
        self.base=struct.unpack_from("<I",raw,opt+28)[0]
        self.timestamp=timestamp
        self.sections=[]
        start=opt+optional_size
        if start+40*count>len(raw):
            raise UntrustedBinary("invalid section table")
        for i in range(count):
            pos=start+40*i
            name=raw[pos:pos+8].split(b"\0")[0].decode("ascii",errors="ignore")
            virtual_size,rva,size,offset=struct.unpack_from("<IIII",raw,pos+8)
            if size and (offset+size>len(raw) or offset<start+40*count):
                raise UntrustedBinary("section outside image")
            self.sections.append((name,rva,size,offset))
        if not any(s[0]==".text" for s in self.sections) or not any(s[0]==".rdata" for s in self.sections):
            raise UntrustedBinary("no code/RTTI section")
    def offset(self,rva):
        for _,va,size,offset in self.sections:
            if va<=rva<va+size:
                return offset+rva-va
        return None
    def u32(self,rva):
        o=self.offset(rva)
        if o is None or o+4>len(self.raw):
            raise UntrustedBinary("unmapped pointer")
        return struct.unpack_from("<I",self.raw,o)[0]
    def section(self,name):
        for n,rva,size,offset in self.sections:
            if n==name:
                return rva,self.raw[offset:offset+size]
        raise UntrustedBinary("missing "+name)
    def matches(self,name,pattern):
        start,content=self.section(name);found=[];offset=0
        while True:
            offset=content.find(pattern,offset)
            if offset<0:break
            found.append(start+offset);offset+=1
        return found
    def refs(self,name,absolute):
        return self.matches(name,struct.pack("<I",absolute))
    def in_text(self,rva):
        start,content=self.section(".text")
        return start<=rva<start+len(content)

def exactly_one(items,description):
    if len(items)!=1:
        raise UntrustedBinary(f"{description}: found {len(items)}")
    return items[0]

def resolve_draw_models(pe):
    # MSVC x86 RTTI TypeDescriptor is two pointer fields followed by name.\n    # For the actual pinned client(6).dll this descriptor is in .data,\n    # while COLs and interface vftables are in .rdata.
    name=exactly_one(pe.matches(".data",b".?AVCModelRenderSystem@@\0"),"CModelRenderSystem RTTI")
    type_va=pe.base+name-8
    candidate=[]
    for ref in pe.refs(".rdata",type_va):
        # RTTI CompleteObjectLocator: signature, offset, cdOffset,
        # pTypeDescriptor, pClassHierarchyDescriptor; TD pointer at +12.
        col=ref-12
        try:
            if pe.u32(col)!=0 or pe.u32(col+12)!=type_va or not pe.u32(col+16):
                continue
            offset=pe.u32(col+4)
            for ptr in pe.refs(".rdata",pe.base+col):
                vt=ptr+4
                functions=[pe.u32(vt+4*i)-pe.base for i in range(4)]
                if all(pe.in_text(x) for x in functions) and len(set(functions))==4:
                    candidate.append((vt,offset,functions))
        except UntrustedBinary:
            continue
    # MSVC exposes a primary CAutoGameSystem vftable (subobject offset 0)
    # AND a secondary IModelRenderSystem vftable (offset 12) for this
    # multiply-inherited class. Filter on the actual source debug-label
    # reference inside the first method, rather than guessing which is it.
    label=exactly_one(pe.matches(".rdata",b"CModelRenderSystem::DrawModels\0"),"DrawModels label")
    refs=pe.refs(".text",pe.base+label)
    candidates=[c for c in candidate if c[1]==12 and c[2][0]<c[2][1] and
                any(c[2][0]<=r<c[2][1] for r in refs)]
    vt,subobject,functions=exactly_one(candidates,"model system DrawModels secondary vtable")
    return {"interface_vtable_rva":vt,"interface_subobject_offset":subobject,
            "draw_models_rva":functions[0],
            "subsequent_methods_rva":functions[1:],
            "draw_models_label_refs_rva":refs}

def attest(role,path):
    raw=Path(path).read_bytes()
    sha=hashlib.sha256(raw).hexdigest()
    if sha!=KNOWN[role]["sha256"]:
        raise UntrustedBinary(f"{role}: SHA-256 mismatch, refusing offsets")
    pe=PE32(raw)
    out={"role":role,"sha256":sha,"machine":"PE32-i386","timestamp":pe.timestamp,
         "verified_static_entry":False}
    if role=="client":
        evidence=resolve_draw_models(pe)
        exp=KNOWN["client"]
        if pe.timestamp!=exp["timestamp"] or evidence["interface_vtable_rva"]!=exp["vtable_rva"] or \
           evidence["draw_models_rva"]!=exp["draw_models_rva"] or \
           evidence["interface_subobject_offset"]!=exp["interface_offset"]:
            raise UntrustedBinary("pinned client RTTI/entry changed")
        out.update(evidence)
        out["verified_static_entry"]=True
    elif role=="studiorender":
        for marker in (b"DrawModelArray2\0",b"CStudioRenderContext::DrawModelArray\0",
                       b"studio_queue_mode\0"):
            if not pe.matches(".rdata",marker):
                raise UntrustedBinary("pinned Studio source marker missing")
        if not pe.matches(".data",b".?AVCStudioRenderContext@@\0"):
            raise UntrustedBinary("pinned Studio RTTI descriptor missing")
        out["verified_static_markers"]=True
    else:
        if b"Release\\engine.pdb\0" not in raw:
            raise UntrustedBinary("pinned engine debug marker missing")
        out["verified_static_markers"]=True
    # Deliberately never promote these to true from static file inspection.
    out["live_entity_chain_verified"]=False
    out["real_palette_provenance_verified"]=False
    out["native_world_depth_visibility_verified"]=False
    out["runtime_queue_and_phase_verified"]=False
    return out

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--client",type=Path,required=True)
    parser.add_argument("--studiorender",type=Path)
    parser.add_argument("--engine",type=Path)
    args=parser.parse_args()
    try:
        result=[attest("client",args.client)]
        if args.studiorender:result.append(attest("studiorender",args.studiorender))
        if args.engine:result.append(attest("engine",args.engine))
    except (UntrustedBinary,OSError) as exc:
        parser.exit(1,f"native-model preflight REJECTED: {exc}\n")
    print(json.dumps({"schema":1,"scope":"offline-version-and-entry-only",
                      "modules":result},indent=2,sort_keys=True))

if __name__=="__main__":
    main()

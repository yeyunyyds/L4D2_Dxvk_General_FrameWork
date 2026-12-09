"""Stage a complete *research-only* LDGF dual-plugin experiment from CI artifacts.

The three inputs are extracted artifact directories. No game files are touched,
no download is attempted and no official Bridge binaries are substituted.
"""
import argparse
import hashlib
import json
import pathlib
import shutil

PARTS=(
    ("bridge","bin/dxvk_d3d9.dll","bin/dxvk_d3d9.dll",0x14c),
    ("bridge","bin/.l4d2bridge/L4D2Bridge64.exe","bin/.l4d2bridge/L4D2Bridge64.exe",0x8664),
    ("producer","bin/neko/plugins/LDGFStudioObserver.dll","bin/neko/plugins/LDGFStudioObserver.dll",0x14c),
    ("host","HostPlugins/LDBHostExtension.dll","bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll",0x8664),
)
def pe_machine(raw):
    if len(raw)<512 or raw[:2]!=b"MZ":
        return None
    offset=int.from_bytes(raw[0x3c:0x40],"little")
    if offset<64 or offset+6>len(raw) or raw[offset:offset+4]!=bytes([80,69,0,0]):
        return None
    return int.from_bytes(raw[offset+4:offset+6],"little")
def assemble(bridge,producer,host,output):
    roots={"bridge":pathlib.Path(bridge),"producer":pathlib.Path(producer),"host":pathlib.Path(host)}
    output=pathlib.Path(output)
    if output.exists():
        raise ValueError("Refusing to replace existing destination: "+str(output))
    manifest=[]
    for role,source_rel,target_rel,machine in PARTS:
        src=roots[role]/source_rel
        if not src.is_file():
            raise ValueError(f"Missing {role} binary: {src}")
        raw=src.read_bytes()
        if pe_machine(raw)!=machine:
            raise ValueError(f"Invalid PE architecture/header ({role}): {src}")
        manifest.append((src,target_rel,len(raw),hashlib.sha256(raw).hexdigest()))
    output.mkdir(parents=True)
    for src,target,_,_ in manifest:
        dst=output/target
        dst.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(src,dst)
    digest={
        "research_only":True,
        "base":"custom LDB v1.3.6-derived @84784fada8eebb864a4a63d4cbc8df3e4a1dc2ee",
        "official_ldb_unchanged":True,
        "gpu_motion_enabled":False,
        "fsr3_enabled":False,
        "requires_manual_config":"server.plugins = True in the matched experimental bridge.conf",
        "needs_existing_backend":"Compatible x64 DXVK backend and game configuration are not included",
        "files":[{"path":target,"bytes":length,"sha256":sha} for _,target,length,sha in manifest]
    }
    (output/"LDGF-EXPERIMENT-MANIFEST.json").write_text(json.dumps(digest,indent=2)+"\n",encoding="utf-8")
    (output/"README-EXPERIMENT.txt").write_text(
        "LDGF local offline diagnostic only. No auto-install. Back up the game and existing Bridge first.\n"
        "This folder is NOT a complete LDB distribution: retain the matching existing DXVK and config.\n"
        "All four binaries must be installed together; do not mix with official LDB Client or Host.\n"
        "On the separate experiment config, explicitly set server.plugins = True and restart all processes.\n"
        "Do not enable GPU snapshot, FSR3 or extra native hooks. Run offline/non-VAC only.\n"
        "Expected Host logs: LDB_HOST_EXTENSION V1 active, LDGF_FRAME_ENVELOPE,\n"
        "LDGF_POSE_EHANDLE with camera_envelope_associated=1 when supported.\n"
        "If those lines are missing, save Bridge Client/Host logs and HostPlugins/LDGFHost.log.\n"
        "Analyze: python scripts/analyze_ldgf_handoff.py path/to/LDGFHost.log\n"
        "Restore your original matched Bridge files to roll back; never hot-unload either plugin.\n",
        encoding="utf-8")
    return digest

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--bridge",type=pathlib.Path,required=True)
    p.add_argument("--producer",type=pathlib.Path,required=True)
    p.add_argument("--host",type=pathlib.Path,required=True)
    p.add_argument("--output",type=pathlib.Path,required=True)
    a=p.parse_args()
    result=assemble(a.bridge,a.producer,a.host,a.output)
    print(json.dumps(result,indent=2))

if __name__=="__main__":
    main()

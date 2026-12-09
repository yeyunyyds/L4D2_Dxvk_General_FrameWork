"""Verify a pinned, separate LDGF-specific LDB plugin adapter checkout.

No installs, release modification, or networking. The official LDB Host does
not expose this API; never mix plugin-capable Client and official Host binaries.
"""
import argparse
import hashlib
import json
import pathlib
import subprocess

ROOT=pathlib.Path(__file__).resolve().parents[1]
LOCK=ROOT/"integration/ldb/host-extension-adapter.lock.json"

def git_blob(path):
    data=path.read_bytes()
    return hashlib.sha1(b"blob "+str(len(data)).encode()+bytes([0])+data).hexdigest()

def verify(lock, source=None, root=ROOT):
    if lock.get("schema")!=1:
        raise ValueError("unknown adapter lock schema")
    if not isinstance(lock.get("commit"),str) or len(lock["commit"])!=40:
        raise ValueError("missing pinned adapter commit")
    for pair in lock["shared_headers"]:
        if git_blob(root/pair["ldgf"])!=pair["git_blob"]:
            raise ValueError("LDGF ABI drift: "+pair["ldgf"])
    if source is None:
        return "local contract matched; external checkout not checked"
    source=pathlib.Path(source)
    if not (source/".git").exists():
        raise ValueError("adapter source must be a Git checkout")
    head=subprocess.check_output(["git","-C",str(source),"rev-parse","HEAD"],text=True).strip()
    if head!=lock["commit"]:
        raise ValueError(f"wrong adapter commit: {head}")
    dirty=subprocess.check_output(["git","-C",str(source),"status","--porcelain"],text=True).strip()
    if dirty:
        raise ValueError("adapter checkout is dirty")
    for pair in lock["shared_headers"]:
        if git_blob(source/pair["adapter"])!=pair["git_blob"]:
            raise ValueError("adapter ABI drift: "+pair["adapter"])
    patch=source/lock["patch"]["path"]
    if git_blob(patch)!=lock["patch"]["git_blob"]:
        raise ValueError("adapter patch blob mismatch")
    content=patch.read_text(encoding="utf-8")
    for token in lock["required_patch_tokens"]:
        if token not in content and token not in (source/"config/bridge.conf").read_text(encoding="utf-8"):
            raise ValueError("adapter patch missing capability: "+token)
    return "pinned custom adapter and shared ABI matched"

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--source",type=pathlib.Path,help="optional existing pinned LDB adapter Git checkout")
    args=p.parse_args()
    lock=json.loads(LOCK.read_text(encoding="utf-8"))
    print(verify(lock,args.source))

if __name__=="__main__":
    main()

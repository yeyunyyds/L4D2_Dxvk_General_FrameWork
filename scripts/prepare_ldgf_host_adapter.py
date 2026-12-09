"""Checkout the exact existing LDGF-custom LDB adapter without modifying LDB main.

Network is used only to fetch the pinned repository commit when needed.
No build, installation, packaging, or runtime hooks are performed.
"""
import argparse
import json
import pathlib
import subprocess
from verify_ldgf_host_adapter import LOCK,ROOT,verify

def run(*args, cwd=None):
    subprocess.run(list(args),cwd=cwd,check=True)

def prepare(destination):
    lock=json.loads(LOCK.read_text(encoding="utf-8"))
    destination=destination.resolve()
    if destination.exists():
        if not (destination/".git").exists():
            raise RuntimeError(f"Refusing existing non-Git destination: {destination}")
        # Don't alter an existing checkout, even if its ref is stale.
        print(verify(lock,source=destination))
        return destination
    destination.parent.mkdir(parents=True,exist_ok=True)
    run("git","clone","--no-checkout","--filter=blob:none",lock["repository"],str(destination))
    run("git","-C",str(destination),"fetch","--depth=1","origin",lock["commit"])
    run("git","-C",str(destination),"checkout","--detach",lock["commit"])
    print(verify(lock,source=destination))
    return destination

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output",type=pathlib.Path,
                        default=ROOT/".research/ldgf-v136-host-extension")
    args=parser.parse_args()
    try:
        print("Prepared:",prepare(args.output))
        print("Next: in the pinned adapter checkout, run scripts/prepare_bridge.py")
        print("Then build with its documented Windows MSVC build procedure.")
        print("Do not mix official LDB Client/Host binaries with custom adapter builds.")
    except (OSError,RuntimeError,ValueError,subprocess.CalledProcessError) as exc:
        parser.exit(1,f"{exc}\n")

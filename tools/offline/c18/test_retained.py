"""Offline differential regression for M's retained C18 summary; no launch or polling."""
import argparse
import copy
import importlib.util
import json
from pathlib import Path
import re

KEYS = ("stage","epoch","serial","returned","hr")


def identity(obs):
    f7 = obs["endpoints"]["f7"]
    values = (obs["launch"], f7["pid"], f7["created_ft"], f7.get("module_sha256"))
    if (not f7.get("instance_verified") or not f7.get("build_match")
            or f7.get("launch") != obs["launch"] or not all(values)
            or not re.fullmatch("[0-9a-fA-F]{64}", values[-1])):
        return None
    return values


def receipt(value):
    if not isinstance(value,dict) or any(k not in value for k in KEYS):
        return None
    if not all(value.get(k) for k in KEYS[:-1]):
        return None
    hr = value["hr"]
    if value["returned"] == "1" and not re.fullmatch("[0-9a-fA-F]{8}",hr or ""):
        return None
    if value["returned"] not in ("0","1") or (value["returned"]=="0" and hr is not None):
        return None
    return tuple(value[k] for k in KEYS[:-1]) + (hr.lower() if hr else None,)


def oracle(polls):
    seen, conflicts = {}, set()
    for obs in polls:
        owner = identity(obs)
        if owner is None:
            continue
        data = obs if obs["linked"] else obs.get("producer_only",{})
        for kind in ("first","first_failure"):
            value = receipt(data.get(kind))
            if value is None:
                continue
            key = (owner,kind)
            if key in seen and seen[key] != value:
                conflicts.add(kind)
            seen[key] = value
    return sorted(conflicts)


def local(obs):
    obs["producer_only"] = {k:obs[k] for k in ("first","first_failure","counts","state")}
    obs.update(linked=False,first=None,first_failure=None,counts=None,host_received=None,
               window=None,state="unlinked")
    obs["endpoints"]["host"] = {"instance_verified":False}
    return obs


def cases(base):
    a = copy.deepcopy(base)
    a.update(first=dict(a["first"],stage="type8_submit",hr="00000000"),
             first_failure=None,counts={"attempted":1,"sent":1,"failed":0},
             state="sent_host_unknown",host_received=False)
    b=copy.deepcopy(a)
    b.update(host_received=True,state="sent_host_received")
    failed=copy.deepcopy(base["first_failure"])
    for name in ("cross-scope-first","failure-only","cross-scope-failure","rx-enrichment",
                 "host-disappears","pid-reuse","different-module","missing-hr","missing-module"):
        left,right=copy.deepcopy(a),copy.deepcopy(b)
        if name in ("cross-scope-first","pid-reuse","different-module","missing-hr","missing-module"):
            right["first"]["serial"]="10"
        if name == "pid-reuse":
            right["endpoints"]["f7"]["created_ft"]="9999"
        if name == "different-module":
            right["endpoints"]["f7"]["module_sha256"]="3"*64
        if name == "missing-module":
            right["endpoints"]["f7"].pop("module_sha256")
        if name == "missing-hr":
            right["first"].pop("hr")
        if name in ("failure-only","cross-scope-failure"):
            for item, serial in ((left,"10"),(right,"11")):
                item["first_failure"]=dict(failed,serial=serial)
                item["counts"]=dict(attempted=2,sent=1,failed=1)
        if name in ("cross-scope-first","cross-scope-failure","rx-enrichment","host-disappears"):
            local(left)
        polls=[left,right]
        if name=="host-disappears":
            polls.append(local(copy.deepcopy(a)))
        yield name,polls


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("producer",type=Path,help="M checkout's tools/research/c18 directory")
    p.add_argument("--sample",type=Path,required=True,help="1237f935 sample.json")
    p.add_argument("--draft",action="store_true",help="display differences without failing the regression")
    args=p.parse_args()
    spec=importlib.util.spec_from_file_location("c18_m_summary",args.producer/"summary.py")
    m=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    differences=[]
    for name,polls in cases(json.loads(args.sample.read_text())):
        expected=oracle(polls)
        wanted={"cross-scope-first":["first"],"failure-only":["first_failure"],
                "cross-scope-failure":["first_failure"]}.get(name,[])
        if expected != wanted:
            raise AssertionError((name,expected,wanted))
        before=copy.deepcopy(polls)
        kept={}
        for ix,obs in enumerate(polls,1):
            m.retain_verified(kept,obs,ix)
        actual=any(kept.get(k) is True for k in ("conflicting_first","conflicting_first_failure"))
        if name=="rx-enrichment":
            assert kept["paired"]["host_received"] is True
        if polls != before:
            raise AssertionError("retention mutated a live poll")
        if name=="host-disappears":
            assert polls[-1]["linked"] is False and polls[-1]["host_received"] is None
            assert kept["paired"]["poll"]==2 and kept["paired"]["host_received"] is True
        if actual != bool(expected):
            differences.append(name)
        print(name,"oracle="+str(expected),"M_flag="+str(actual),"live_linked="+str(polls[-1]["linked"]))
    print("differences:",", ".join(differences) or "none")
    if differences and not args.draft:
        raise SystemExit(1)


if __name__=="__main__":
    main()

"""Offline LDGF geometry evidence. Python 3.10+, no game process access."""
import argparse
import collections
import hashlib
import json
import math
from pathlib import Path, PurePosixPath
import re
import struct
import zipfile
import zlib

LIMIT = 128 * 1024 * 1024

def require(condition, message):
    if not condition:
        raise ValueError(message)

def unpack(fmt, data, off):
    fmt = "<" + fmt
    size = struct.calcsize(fmt)
    require(0 <= off <= len(data) - size, "range")
    return struct.unpack_from(fmt, data, off)

def uint(data, off):
    return unpack("I", data, off)[0]

def span(data, off, count, stride, cap=2_000_000):
    require(0 <= count <= cap and 0 <= off <= len(data)
            and count * stride <= len(data)-off, "array range")
    return range(off, off + count * stride, stride)

def safe_name(name):
    name = name.replace("\\", "/").strip().lower()
    if not name.startswith("models/"):
        name = "models/" + name
    require(name.endswith(".mdl") and all(x not in ("", ".", "..")
            for x in name.split("/")) and ":" not in name and "\x00" not in name,
            "model path")
    return name

def model_candidates(name):
    # Necola coexistence aliases: search the exact name AND the original
    # basename. Never accept a candidate on name alone.
    name = safe_name(name)
    original = re.sub(r"_ncl[0-9]+(?=\.mdl$)", "", name)
    return (name,) if original == name else (name, original)

def model_files(name):
    return name,name[:-4]+".vvd",name[:-4]+".dx90.vtx"

def read_log(path, evidence=None):
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as z:
            files = [x for x in z.infolist() if x.filename.lower().endswith(".log")]
            require(len(files) == 1 and files[0].file_size <= LIMIT, "one bounded log expected")
            raw = z.read(files[0])
    else:
        require(path.stat().st_size <= LIMIT, "log too large")
        raw = path.read_bytes()
    assets, samples = {}, collections.defaultdict(list)
    periodic_names, periodic_rows = {}, []
    runtime_headers = {}
    if evidence is not None:
        evidence.update({"sha256":hashlib.sha256(raw).hexdigest(),"observer_schema":None,"periodic_palette_rows":0,"cohort_rows":0,"cohort_full_palette_rows":0})
    for line in raw.decode("ascii", "replace").splitlines():
        if evidence is not None:
            if line.startswith("LDGF_STUDIO_OBSERVER "):
                match=re.search(r"\bschema=(\d+)",line)
                if match: evidence["observer_schema"]=int(match.group(1))
            if line.startswith("COHORT "): evidence["cohort_rows"]+=1
        if not line.startswith(("RESOURCE ", "SAMPLE ", "COHORT ")):
            continue
        kv = dict(re.findall(r"(\w+)=([^ ]*)", line))
        if line.startswith("RESOURCE ") and kv.get("header_bytes") == "240":
            h = bytes.fromhex(kv["header"])
            if len(h) != 240 or h[:4] != b"IDST":
                continue
            try:
                name = safe_name(h[12:76].split(b"\0", 1)[0].decode("ascii"))
                ck = uint(h, 8)
                require(ck == int(kv["checksum"], 16), "log checksum")
                assets[(name, ck)] = uint(h, 156)
                if evidence is not None:
                    # RESOURCE is a bounded 240-byte memory snapshot.
                    # Version and bone-count are observations, NOT loaded
                    # whole-file fingerprints or proof of mount precedence.
                    fingerprint=(name,ck)
                    record=runtime_headers.setdefault(fingerprint,{
                        "name":name,"checksum":"%08x"%ck,
                        "mdl_versions":set(),"bone_counts":set(),
                        "header_sha256":set(),"resource_rows":0})
                    record["mdl_versions"].add(uint(h,4))
                    record["bone_counts"].add(uint(h,156))
                    record["header_sha256"].add(hashlib.sha256(h).hexdigest())
                    versionless=bytearray(h)
                    versionless[4:8]=b"\\0"*4
                    record.setdefault("versionless_header_sha256",set()).add(
                        hashlib.sha256(versionless).hexdigest())
                    versionless[156:160]=b"\\0"*4
                    record.setdefault("version_and_bone_countless_header_sha256",set()).add(
                        hashlib.sha256(versionless).hexdigest())
                    record["resource_rows"]+=1
                key=(kv.get('kind'),kv.get('index'),ck)
                if key in periodic_names and periodic_names[key]!=name:
                    periodic_names[key]=None
                else:
                    periodic_names[key]=name
            except (ValueError, UnicodeError, KeyError):
                continue
        elif kv.get("status") == "5":
            if line.startswith("COHORT "):
                if not int(kv.get("matrix_count","0")):
                    continue
                try:
                    name=safe_name(bytes.fromhex(kv["name_hex"]).split(b"\0",1)[0].decode("ascii"))
                    ck=int(kv["checksum"],16)
                    bones=int(kv["bones"])
                    require(1<=bones<=256 and int(kv["matrix_count"])==bones,"cohort count")
                    assets[(name,ck)]=bones
                except (ValueError,UnicodeError,KeyError):
                    continue
                kv["instance_word"]=kv.get("handle_word","0")
                kv["cohort"]="1"
                samples[(name,ck)].append(kv)
            else:
                periodic_rows.append(kv)
            if evidence is not None:
                evidence["cohort_full_palette_rows" if kv.get("cohort")=="1" else "periodic_palette_rows"]+=1
    # RESOURCE rows follow SAMPLE rows. Resolve by the exact kind/index and
    # checksum after scanning; never distribute one palette to every alias.
    unmatched=0
    for kv in periodic_rows:
        ck=int(kv["checksum"],16)
        name=periodic_names.get((kv.get("kind"),kv.get("index"),ck))
        if name is None:
            unmatched+=1
            continue
        samples[(name,ck)].append(kv)
    if evidence is not None:
        evidence["periodic_unmatched_resource_rows"]=unmatched
        evidence["runtime_resource_headers"]=[
            {"name":record["name"],"checksum":record["checksum"],
             "mdl_versions":sorted(record["mdl_versions"]),
             "bone_counts":sorted(record["bone_counts"]),
             "header_sha256":sorted(record["header_sha256"]),
             "versionless_header_sha256":sorted(record["versionless_header_sha256"]),
             "version_and_bone_countless_header_sha256":sorted(
                 record["version_and_bone_countless_header_sha256"]),
             "resource_rows":record["resource_rows"],
             "whole_file_identity_verified":False}
            for _,record in sorted(runtime_headers.items())]
    return assets, samples

class Vpk:
    def __init__(self, path, wanted):
        self.path, self.entries = path, {}
        with path.open("rb") as f:
            prefix = f.read(12)
            magic, version, n = unpack("III", prefix, 0)
            require(magic == 0x55aa1234 and version in (1, 2) and 0 < n <= LIMIT, "VPK header")
            self.start = 12 if version == 1 else 28
            f.seek(self.start)
            tree = f.read(n)
            require(len(tree) == n, "VPK tree truncated")
        self.start += n
        i = 0
        def string():
            nonlocal i
            end = tree.find(b"\0", i)
            require(end >= 0, "VPK unterminated string")
            value = tree[i:end].decode("utf-8", "replace")
            i = end + 1
            return value
        while True:
            ext = string()
            if not ext:
                break
            while True:
                folder = string()
                if not folder:
                    break
                while True:
                    name = string()
                    if not name:
                        break
                    crc, pre, arch, offset, size, term = unpack("IHHIIH", tree, i)
                    i += 18
                    require(term == 0xffff and i + pre <= len(tree), "VPK entry")
                    full = ((folder + "/") if folder != " " else "") + name + "." + ext
                    full = full.replace("\\", "/").lower()
                    if full in wanted:
                        self.entries[full] = (crc, tree[i:i+pre], arch, offset, size)
                    i += pre
    def read(self, name):
        crc, pre, arch, off, size = self.entries[name]
        require(size + len(pre) <= LIMIT, "asset too large")
        if arch == 0x7fff:
            path, off = self.path, self.start + off
        else:
            require(self.path.stem.endswith("_dir"), "external archive without directory index")
            path = self.path.with_name(self.path.stem[:-4] + "_%03d.vpk" % arch)
        if size:
            with path.open("rb") as f:
                f.seek(off)
                raw = f.read(size)
            require(len(raw) == size, "archive truncated")
        else:
            raw = b""
        data = pre + raw
        require(zlib.crc32(data) & 0xffffffff == crc, "VPK CRC")
        return data

class Loose:
    def __init__(self, root, wanted):
        self.path = root
        self.entries = {x: root.joinpath(*PurePosixPath(x).parts)
                        for x in wanted if root.joinpath(*PurePosixPath(x).parts).is_file()}
    def read(self, name):
        p = self.entries[name]
        require(p.stat().st_size <= LIMIT, "asset too large")
        return p.read_bytes()

def sources(root, wanted):
    # Local search only, not a claim about engine mount precedence.
    roots = [root] + sorted(p for p in root.iterdir() if p.is_dir()
                            and p.name.lower().startswith(("left4dead2", "update")))
    errors, result = [], []
    for d in roots:
        q = Loose(d, wanted)
        if q.entries:
            result.append(q)
        paths = list(d.glob("*.vpk"))
        addons = d / "addons"
        if addons.is_dir():
            paths += list(addons.rglob("*.vpk"))
            for child in addons.iterdir():
                if child.is_dir():
                    q = Loose(child, wanted)
                    if q.entries:
                        result.append(q)
        for p in sorted(set(paths)):
            if re.search(r"_\d{3}\.vpk$", p.name, re.I):
                continue
            try:
                q = Vpk(p, wanted)
                if q.entries:
                    result.append(q)
            except (OSError, ValueError) as e:
                errors.append({"file": str(p), "error": str(e)})
    return result, errors

def vvd_vertices(vvd, ck):
    require(vvd[:4] == b"IDSV" and uint(vvd, 4) == 4 and uint(vvd, 8) == ck, "VVD identity")
    lods, n = uint(vvd, 12), uint(vvd, 16)
    require(1 <= lods <= 8 and 0 < n <= 2_000_000, "VVD count")
    fixups, fixoff, start, tangent = unpack("4I", vvd, 48)
    span(vvd, start, n, 48)
    require(not tangent or start + n*48 <= tangent <= len(vvd), "VVD vertex extent")
    if not fixups:
        return range(n), start
    order = []
    for p in span(vvd, fixoff, fixups, 12, 2_000_000):
        lod, first, count = unpack("3I", vvd, p)
        require(lod < lods and first <= n and count <= n-first and len(order)+count <= n,
                "VVD fixup")
        order.extend(range(first, first+count))
    require(len(order) == n and len(set(order)) == n, "LOD0 fixup coverage")
    return order, start

def geometry(mdl, vvd, vtx, ck, mesh=None):
    require(mdl[:4] == b"IDST" and uint(mdl, 8) == ck, "MDL identity")
    # Layout offsets below are only validated for MDL v49.
    # Diagnose other versions without reinterpreting bytes as v49.
    require(uint(mdl, 4) == 49, "unsupported MDL version")
    length, bones, boneoff = uint(mdl, 76), uint(mdl, 156), uint(mdl, 160)
    require(240 <= length <= len(mdl) and 1 <= bones <= 256, "MDL header")
    mdl = mdl[:length]
    bind = []
    for p in span(mdl, boneoff, bones, 216, 256):
        mat = unpack("12f", mdl, p+96)
        require(all(math.isfinite(x) for x in mat), "bind matrix")
        bind.append(mat)
    order, start = vvd_vertices(vvd, ck)
    require(uint(vtx, 0) == 7 and uint(vtx, 16) == ck, "VTX identity")
    lods, parts, bodyoff = uint(vtx, 20), uint(vtx, 28), uint(vtx, 32)
    mdlparts, mdlbodyoff = unpack("2I", mdl, 232)
    require(1 <= lods <= 8 and 0 < parts == mdlparts <= 1024, "bodypart count")
    vertex_bones, variants = {}, []
    weight_stats = {"vertices":0,"strict_rejected":0,"max_sum_error":0.0,"max_adjustment":0.0,"min_weight":1.0,"max_weight":0.0}
    def vertex(index):
        require(0 <= index < len(order), "vertex index")
        if index not in vertex_bones:
            p = start + order[index]*48
            weights = unpack("3f", vvd, p)
            a,b,c,n = unpack("4B", vvd, p+12)
            pos = unpack("3f", vvd, p+16)
            require(1 <= n <= 3 and all(math.isfinite(x) and -0.0001 <= x <= 1.0001
                    for x in weights[:n]) and abs(sum(weights[:n])-1) < .02
                    and all(math.isfinite(x) for x in pos), "vertex weights/position")
            used = [(j,w) for j,w in zip((a,b,c)[:n], weights[:n]) if w>1e-7]
            require(used and all(j < bones for j,w in used), "bone index")
            vertex_bones[index] = {j for j,w in used}
            total = sum(w for j,w in used)
            strict = all(0 <= w <= 1 for w in weights[:n]) and abs(sum(weights[:n])-1)<=1e-4 and abs(total-1)<=1e-4
            weight_stats["vertices"] += 1
            weight_stats["strict_rejected"] += int(not strict)
            weight_stats["max_sum_error"] = max(weight_stats["max_sum_error"],abs(sum(weights[:n])-1))
            weight_stats["min_weight"] = min(weight_stats["min_weight"],*weights[:n])
            weight_stats["max_weight"] = max(weight_stats["max_weight"],*weights[:n])
            adjusted = [w/total if w>1e-7 else 0 for w in weights[:n]]
            weight_stats["max_adjustment"] = max(weight_stats["max_adjustment"],*(abs(a-b) for a,b in zip(adjusted,weights[:n])))
            if mesh is not None:
                joints = [j for j,w in used]
                ws = [w for j,w in used]
                total = sum(ws)
                require(total > 0, "cache active weights")
                mesh["remap"][index] = len(mesh["vertices"])
                mesh["vertices"].append((*pos, *(joints+[0]*(4-len(joints))),
                                         *([w/total for w in ws]+[0]*(4-len(ws)))))
        return vertex_bones[index]
    # Source v7 packed layout, LOD0 only. Fail closed on unknown variants.
    for bp,(mp,vp) in enumerate(zip(span(mdl,mdlbodyoff,parts,16,1024),
                                   span(vtx,bodyoff,parts,8,1024))):
        nm, bodybase, mo = unpack("3I",mdl,mp+4)
        vm, vo = unpack("2I",vtx,vp)
        require(nm == vm and 0 < nm <= 1024 and bodybase > 0, "submodel count/base")
        for mi,(m,v) in enumerate(zip(span(mdl,mp+mo,nm,148,1024),span(vtx,vp+vo,vm,8,1024))):
            meshes, mso, mv, vi = unpack("4I",mdl,m+72)
            nlo, lo = unpack("2I",vtx,v)
            require(1 <= nlo <= lods and vi%48 == 0, "model layout")
            l = v+lo
            vn, vmo = unpack("2I",vtx,l)
            require(vn == meshes and meshes <= 4096, "mesh count")
            used, triangles, groups, flexed = set(), 0, 0, 0
            first_index = len(mesh['indices']) if mesh is not None else 0
            special = False
            for mm, vv in zip(span(mdl,m+mso,meshes,116,4096),span(vtx,l+vmo,vn,9,4096)):
                nv, offset = unpack("2I",mdl,mm+8)
                special |= bool(unpack('B',vtx,vv+8)[0] & 3) or bool(uint(mdl,mm+16))
                require(offset <= mv and nv <= mv-offset, "mesh vertex range")
                ng, go = unpack("2I",vtx,vv)
                for g in span(vtx,vv+go,ng,25,4096):
                    gn, gvo, ni, io, ns, so = unpack("6I",vtx,g)
                    flags = unpack("B",vtx,g+24)[0]
                    group_vertices = []
                    for q in span(vtx,g+gvo,gn,9):
                        original = unpack("H",vtx,q+4)[0]
                        require(original < nv, "origMeshVertID")
                        group_vertices.append(vi//48 + offset + original)
                    indices = [unpack("H",vtx,q)[0] for q in span(vtx,g+io,ni,2)]
                    require(all(i < gn for i in indices), "stripgroup index")
                    for q in span(vtx,g+so,ns,27,65536):
                        sn, si, sv, svi = unpack("4I",vtx,q)
                        sf = unpack("B",vtx,q+18)[0]
                        require(si <= ni and sn <= ni-si and svi <= gn and sv <= gn-svi, "strip extent")
                        ix = indices[si:si+sn]
                        if sf == 1:
                            require(sn%3 == 0,"triangle list length")
                            tris = (ix[j:j+3] for j in range(0,sn,3))
                        elif sf == 2:
                            tris = (ix[j:j+3] if j%2==0 else [ix[j+1],ix[j],ix[j+2]] for j in range(max(0,sn-2)))
                        else:
                            raise ValueError("unsupported strip flags")
                        for tri in tris:
                            if len(set(tri)) != 3:
                                continue
                            triangles += 1
                            for k in tri:
                                used.update(vertex(group_vertices[k]))
                                if mesh is not None:
                                    require(len(mesh['indices']) < 12_000_000, 'cache index cap')
                                    mesh['indices'].append(mesh['remap'][group_vertices[k]])
                    groups += 1
                    flexed += bool(flags & 5)
            if mesh is not None:
                mesh['ranges'].append((bp,mi,bodybase,nm,first_index,len(mesh['indices'])-first_index,int(bool(flexed or special))))
            variants.append({"bodypart":bp,"submodel":mi,"base":bodybase,"submodels":nm,
                             "triangles":triangles,"groups":groups,"flex_groups":flexed,
                             "used_bones":sorted(used)})
    return {"bones":bones,"vvd_lod0_vertices":len(order),"referenced_vertices":len(vertex_bones),
            "lods":lods,"variants":variants,"weight_stats":weight_stats}, bind


def cache_weights_eligible(stats):
    # Preserve previous strict acceptance. Otherwise admit only roundoff-sized
    # deviations, with finite and bounded normalization confirmed independently.
    if not stats["strict_rejected"]:
        return True
    eps=1e-6
    keys=("min_weight","max_weight","max_sum_error","max_adjustment")
    if not all(math.isfinite(stats[k]) for k in keys):
        return False
    return (-eps <= stats["min_weight"] <= stats["max_weight"] <= 1+eps
            and 0 <= stats["max_sum_error"] <= eps
            and 0 <= stats["max_adjustment"] <= eps)

def encode_cache(ck, hashes, mesh, bind):
    # Little endian: header 124, affine 48, vertex 44, range 28 bytes.
    nv, ni, nr = map(len,(mesh["vertices"],mesh["indices"],mesh["ranges"]))
    require(0<nv<=2_000_000 and 0<ni<=12_000_000 and 0<nr<=65536, "cache counts")
    require(len(hashes)==3 and all(len(h)==64 for h in hashes), "cache revision")
    payload = bytearray(struct.pack("<4s6I",b"LDG1",1,ck,len(bind),nv,ni,nr))
    payload.extend(b"".join(bytes.fromhex(h) for h in hashes))
    for a in bind: payload.extend(struct.pack("<12f",*a))
    for v in mesh["vertices"]: payload.extend(struct.pack("<3f4I4f",*v))
    for r in mesh["ranges"]: payload.extend(struct.pack("<7I",*r))
    for i in mesh["indices"]: payload.extend(struct.pack("<I",i))
    require(len(payload)<=LIMIT, "cache byte cap")
    return payload

def new_mesh():
    return {"vertices":[],"indices":[],"ranges":[],"remap":{}}

def singular(m):
    a,b,c,_,d,e,f,_,g,h,i,_ = m
    return abs(a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g)) < 1e-6

def pose_checks(samples, geo, bind):
    # Only LOD0: selected bodypart submodel, and only actually referenced bones.
    tested, invalid_used, converted, other_lod = 0,0,0,0
    for s in samples:
        if s.get("cohort")=="1":
            continue
        if int(s["lod"]) != 0:
            other_lod += 1
            continue
        if int(s["matrix_count"]) != geo["bones"]:
            continue
        raw = [float(x) for x in s["matrix"].rstrip(",").split(",")]
        if len(raw) != 12*geo["bones"] or not all(map(math.isfinite,raw)):
            continue
        body = int(s["body"])
        used = set()
        for v in geo["variants"]:
            if body//v["base"]%v["submodels"] == v["submodel"]:
                used.update(v["used_bones"])
        if not used:
            continue
        tested += 1
        for j in used:
            m = raw[j*12:j*12+12]
            if s["kind"] == "0":
                n = bind[j]
                m = [sum(m[row*4+k]*n[k*4+col] for k in range(3)) +
                     (m[row*4+3] if col == 3 else 0) for row in range(3) for col in range(4)]
                converted += 1
            if not all(map(math.isfinite,m)) or singular(m):
                invalid_used += 1
    return {"lod0_samples":tested,"skipped_other_lod":other_lod,
            "single_bind_compositions":converted,"singular_or_nonfinite_used_bones":invalid_used}

def replay_poses(samples, mesh, bind, adjacent_only=False, partial_geometry=False):
    """Sparse CPU oracle, world displacement only; no adjacent-frame claim."""
    groups = collections.defaultdict(list)
    for s in samples:
        if (s.get("cohort")=="1") != adjacent_only:
            continue
        if s.get("kind") not in ("0","2") or int(s["lod"]) or not int(s.get("entity","0"),16):
            continue
        if int(s["matrix_count"]) != len(bind):
            continue
        if s["kind"]=="2" and not int(s.get("instance_word","0"),16):
            continue
        key=tuple(s.get(k,"") for k in ("kind","entity","instance_word","checksum","header","hardware","lod","body","skin"))
        raw=[float(x) for x in s["matrix"].rstrip(",").split(",")]
        if len(raw)!=12*len(bind) or not all(map(math.isfinite,raw)):
            continue
        palette=[]
        for j,n in enumerate(bind):
            m=raw[j*12:j*12+12]
            if s["kind"]=="0":
                m=[sum(m[row*4+k]*n[k*4+col] for k in range(3))+
                   (m[row*4+3] if col==3 else 0) for row in range(3) for col in range(4)]
            palette.append(m)
        groups[key].append((int(s.get("view","0")),int(s["tick"]),palette))
    def skin(v,palette):
        xyz=v[:3]
        return tuple(sum(w*(sum(palette[j][row*4+k]*xyz[k] for k in range(3))+palette[j][row*4+3])
                         for j,w in zip(v[3:7],v[7:11]) if w)
                     for row in range(3))
    result={"pairs":0,"adjacent_view_pairs":0,"tested_vertices":0,
            "moving_vertices":0,"nonfinite_vertices":0,"max_world_displacement":0.0,
            "skipped_special_pairs":0,"partial_geometry_pairs":0}
    for key,seq in groups.items():
        if adjacent_only:
            per_view = {}
            for view,tick,palette in seq:
                if view not in per_view:
                    per_view[view]=(view,tick,palette)
                elif per_view[view] is not None and per_view[view][2]!=palette:
                    per_view[view]=None
            seq=[x for _,x in sorted(per_view.items()) if x is not None]
        else:
            seq.sort(key=lambda p:p[1])
        body=int(key[7])
        ranges=[r for r in mesh["ranges"] if body//r[2]%r[3]==r[1] and r[5]]
        if not ranges:
            continue
        eligible_pairs=[(prev,cur) for prev,cur in zip(seq,seq[1:])
                        if (cur[0]-prev[0]==1 if adjacent_only else
                            cur[1]>prev[1] and cur[0]>prev[0])]
        special=any(r[6] for r in ranges)
        if special:
            if not partial_geometry:
                result["skipped_special_pairs"]+=len(eligible_pairs)
                continue
            ranges=[r for r in ranges if not r[6]]
            if not ranges:
                result["skipped_special_pairs"]+=len(eligible_pairs)
                continue
        count=sum(r[5] for r in ranges)
        step=max(1,(count+127)//128)
        selected=set()
        for r in ranges:
            for i in range(r[4],r[4]+r[5],step):
                selected.add(mesh["indices"][i])
                if len(selected)>=128:
                    break
            if len(selected)>=128:
                break
        for prev,cur in eligible_pairs:
            result["pairs"]+=1
            result["partial_geometry_pairs"]+=int(special)
            result["adjacent_view_pairs"]+=int(cur[0]-prev[0]==1)
            for i in selected:
                v=mesh["vertices"][i]
                a,b=skin(v,prev[2]),skin(v,cur[2])
                d=math.dist(a,b)
                result["tested_vertices"]+=1
                if not math.isfinite(d):
                    result["nonfinite_vertices"]+=1
                else:
                    result["moving_vertices"]+=int(d>1e-5)
                    result["max_world_displacement"]=max(result["max_world_displacement"],d)
    return result

def run(game, log, cache_dir=None):
    if cache_dir is not None:
        cache_dir.mkdir(parents=True,exist_ok=True)
    evidence = {}
    assets, samples = read_log(log,evidence)
    require(assets, "no RESOURCE rows in log")
    return run_assets(game, assets, samples, evidence, cache_dir)

def mdl_revision_probe(m, v, x, expected_checksum):
    """Bounded header-only diagnosis, not proof of compatible Studio layout."""
    def field(blob, offset):
        return uint(blob, offset) if len(blob) >= offset + 4 else None
    versionless_sha = None
    version_and_bone_countless_sha = None
    if len(m)>=240:
        header=bytearray(m[:240])
        header[4:8]=b"\\0"*4
        versionless_sha=hashlib.sha256(header).hexdigest()
        header[156:160]=b"\\0"*4
        version_and_bone_countless_sha=hashlib.sha256(header).hexdigest()
    return {
        "mdl_magic": m[:4].hex(),
        "mdl_version": field(m, 4),
        "mdl_checksum": field(m, 8),
        "expected_checksum": expected_checksum,
        "mdl_actual_bytes": len(m),
        "mdl_declared_bytes_hint": field(m, 76),
        "mdl_bones_header_hint": field(m, 156),
        "mdl_versionless_first240_sha256":versionless_sha,
        "mdl_version_and_bonesless_first240_sha256":version_and_bone_countless_sha,
        "vvd_version_hint": field(v, 4),
        "vvd_checksum_hint": field(v, 8),
        "vtx_version_hint": field(x, 0),
        "vtx_checksum_hint": field(x, 16),
        "v49_geometry_compatible": field(m, 4) == 49,
        "live_asset_revision_verified": False,
    }

def probe_v53_legacy_layout(mdl, vvd, vtx, ck, observed_bones):
    """Read-only v53-v49 layout hypothesis; never an asset admission.

    Distinguishes actual legacy-field traversal from Observer bone-count
    agreement. The version is patched only in a temporary in-memory copy.
    """
    report={"actual_mdl_version":53,"hypothesis":"v49 offset/layout equivalence",
            "legacy_layout_probe_only":True,"geometry_eligible":False,
            "live_resource_verified":False,"observed_bones":observed_bones,
            "legacy_layout_walk":"rejected",
            "legacy_layout_without_bone_agreement":"not_attempted"}
    try:
        require(mdl[:4]==b"IDST" and uint(mdl,4)==53 and uint(mdl,8)==ck,
                "v53 header identity")
        legacy_bones=uint(mdl,156)
        report["legacy_header_bones_hint"]=legacy_bones
        report["legacy_header_bones_match_observer"]=(legacy_bones==observed_bones)
        # These are candidate offset matches, not a validated v53 schema.
        report["nearby_observed_bones_offset_hints"]=[
            p for p in range(144,min(len(mdl)-3,196),4)
            if uint(mdl,p)==observed_bones]
        require(vvd[:4]==b"IDSV" and uint(vvd,8)==ck,"v53 VVD identity")
        require(uint(vtx,16)==ck,"v53 VTX identity")
        probe=bytearray(mdl)
        struct.pack_into("<I",probe,4,49)
        # Evaluate the binary layout even if the legacy bone field
        # disagrees. A failed geometry walk is independent evidence of
        # structural incompatibility; a pass is still not validation.
        try:
            geo, _ = geometry(probe,vvd,vtx,ck)
            report.update({"legacy_layout_without_bone_agreement":"passed",
                "referenced_vertices_hint":geo["referenced_vertices"],
                "lods_hint":geo["lods"],
                "variant_count_hint":len(geo["variants"])})
        except (ValueError,KeyError,IndexError,struct.error) as exc:
            report.update({"legacy_layout_without_bone_agreement":"rejected",
                "layout_rejection_reason":str(exc)})
        require(legacy_bones==observed_bones,"v53 bone field mismatch")
        require(report["legacy_layout_without_bone_agreement"]=="passed",
                report.get("layout_rejection_reason","v53 layout rejected"))
        report.update({"legacy_layout_walk":"passed",
            "reason":"compatibility hypothesis only; independent v53 field proofs missing"})
    except (ValueError,KeyError,IndexError,struct.error) as exc:
        report.update({"legacy_layout_walk":"rejected","reason":str(exc)})
    return report

def run_assets(game, assets, samples, evidence, cache_dir=None):
    if cache_dir is not None:
        cache_dir.mkdir(parents=True,exist_ok=True)
    require(assets, "no exact model requests")
    names = set()
    for name,ck in assets:
        for candidate in model_candidates(name):
            names.update(model_files(candidate))
    src, scan_errors = sources(game,names)
    result = []
    for (name,ck),bones in sorted(assets.items()):
        item = {"name":name,"checksum":"%08x"%ck,"observed_bones":bones,"attempts":[],
                "lookup_candidates":list(model_candidates(name))}
        seen = {}
        export_source = {}
        for candidate in model_candidates(name):
            files = model_files(candidate)
            for s in src:
                if not all(p in s.entries for p in files):
                    continue
                try:
                    m = v = x = None
                    m,v,x = (s.read(p) for p in files)
                    if m[:4] != b"IDST" or uint(m,8) != ck:
                        continue
                    hashes = tuple(hashlib.sha256(t).hexdigest() for t in (m,v,x))
                    if hashes in seen:
                        continue
                    geo,bind = geometry(m,v,x,ck)
                    require(geo["bones"] == bones,"live/file bone count")
                    export_source[hashes] = (s,files)
                    seen[hashes] = {"source":s.path.name,"asset_name":candidate,"sha256":list(hashes),"geometry":geo,
                                    "pose_checks":pose_checks(samples[(name,ck)],geo,bind)}
                except (OSError, ValueError, KeyError, struct.error) as e:
                    detail={"source":s.path.name,"asset_name":candidate,"error":str(e)}
                    if isinstance(m, bytes) and isinstance(v, bytes) and isinstance(x, bytes):
                        if str(e) in ("unsupported MDL version","MDL identity"):
                            detail["header_probe"]=mdl_revision_probe(m,v,x,ck)
                            if detail["header_probe"]["mdl_version"]==53 and str(e)=="unsupported MDL version":
                                detail["v53_legacy_layout_probe"]=probe_v53_legacy_layout(m,v,x,ck,bones)
                    item["attempts"].append(detail)
        item["matches"] = list(seen.values())
        item["status"] = "validated_lod0" if len(seen)==1 else "ambiguous" if seen else "unresolved"
        if cache_dir is not None and len(seen)==1:
            hashes = next(iter(seen))
            try:
                s,files = export_source[hashes]
                m,v,x = (s.read(p) for p in files)
                require(tuple(hashlib.sha256(t).hexdigest() for t in (m,v,x))==hashes, "asset changed")
                mesh = new_mesh()
                geo,bind = geometry(m,v,x,ck,mesh)
                item["world_replay"] = replay_poses(samples[(name,ck)],mesh,bind)
                item["adjacent_world_replay"] = replay_poses(samples[(name,ck)],mesh,bind,adjacent_only=True)
                if item["adjacent_world_replay"]["skipped_special_pairs"]:
                    item["partial_adjacent_world_replay"] = replay_poses(samples[(name,ck)],mesh,bind,adjacent_only=True,partial_geometry=True)
                item["replay_uses_adjusted_weights"] = bool(geo["weight_stats"]["strict_rejected"])
                # Only admit newly normalized weights within roundoff bounds.
                require(cache_weights_eligible(geo["weight_stats"]), "cache weights: diagnostic normalization only")
                blob = encode_cache(ck,hashes,mesh,bind)
                digest = hashlib.sha256(blob).hexdigest()
                target = cache_dir / (digest+".ldg")
                temp = target.with_suffix(".tmp")
                temp.write_bytes(blob);temp.replace(target)
                item["cache"] = {"file":target.name,"sha256":digest,"bytes":len(blob),
                                 "vertices":len(mesh["vertices"]),"indices":len(mesh["indices"]),
                                 "ranges":len(mesh["ranges"])}
            except (OSError, ValueError, KeyError, struct.error) as e:
                item["cache_error"] = str(e)
        result.append(item)
        print(item["status"],item["checksum"],name,flush=True)
    return {"schema":1,"log_evidence":evidence,"scope":"local same-source MDL/VVD/DX90.VTX, packed v7, LOD0 only; no GPU or mount precedence validation",
            "summary":dict(collections.Counter(x["status"] for x in result)),
            "scan_errors":scan_errors,"models":result}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--game", required=True, type=Path, help="Left 4 Dead 2 root")
    p.add_argument("--log", required=True, type=Path, help="schema 6/7 observer log or zip")
    p.add_argument("--out", type=Path, default=Path("ldgf-geometry-evidence.json"))
    p.add_argument("--cache-dir",type=Path,help="optional local derived geometry cache (do not distribute game assets)")
    a = p.parse_args()
    report = run(a.game.resolve(),a.log,a.cache_dir)
    a.out.write_text(json.dumps(report,indent=2),encoding="utf-8")
    print(json.dumps(report["summary"]), "report:", a.out)
if __name__ == "__main__":
    main()

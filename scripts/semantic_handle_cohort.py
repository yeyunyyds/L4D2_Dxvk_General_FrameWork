"""Offline, fail-closed Schema 13/14/15 Studio cohort evidence. No game access."""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import re
import zipfile

LIMIT = 128 * 1024 * 1024

def read_lines(path):
    path = Path(path)
    if path.suffix.lower() == '.zip':
        with zipfile.ZipFile(path) as arc:
            found = [x for x in arc.infolist() if x.filename.lower().endswith('.log')]
            if len(found) != 1 or found[0].file_size > LIMIT:
                raise ValueError('expected one bounded log')
            raw = arc.read(found[0])
    else:
        if path.stat().st_size > LIMIT:
            raise ValueError('oversized log')
        raw = path.read_bytes()
    if len(raw) > LIMIT:
        raise ValueError('oversized data')
    return raw.decode('ascii', errors='replace').splitlines()

def fields(line):
    return dict(re.findall(r'(?:^| )(\w+)=([^ ]*)', line))

def numeric(t, name, base=10):
    return int(t[name], base)

def vec(text, count):
    values = text.rstrip(',').split(',')
    if len(values) != count:
        raise ValueError('incomplete palette')
    numbers = tuple(float(v) for v in values)
    if not all(math.isfinite(x) and abs(x) <= 1.e8 for x in numbers):
        raise ValueError('invalid palette values')
    return numbers

def palette_motion(old, new, bones):
    """Unprojected palette-space motion; not world/pixel or native-frame proof."""
    translations = []
    moved = 0
    largest_element = 0.0
    for bone in range(bones):
        offset = bone * 12
        before, after = old[offset:offset+12], new[offset:offset+12]
        delta = max(abs(x-y) for x, y in zip(before, after))
        largest_element = max(largest_element, delta)
        moved += delta > 1.e-5
        translations.append(math.dist(
            (before[3], before[7], before[11]),
            (after[3], after[7], after[11])))
    return {"changed_bones":moved,
            "max_palette_translation_delta":max(translations),
            "max_palette_element_delta":largest_element}


def analyze(lines, kind=2):
    headers = [l for l in lines if l.startswith('LDGF_STUDIO_OBSERVER ')]
    if len(headers) != 1:
        raise ValueError('requires exactly one Schema 13/14/15 header')
    schema = fields(headers[0]).get('schema')
    if schema not in ('13','14','15') or kind not in (0,2) or (kind==0 and schema not in ('14','15')):
        raise ValueError('unsupported schema or record kind')
    views = {}
    for line in lines:
        if not line.startswith('COHORT_VIEW '):
            continue
        kv = fields(line)
        try:
            view, tid, tick = (numeric(kv, k) for k in ('view', 'thread', 'tick'))
        except (ValueError, KeyError) as exc:
            raise ValueError('invalid view metadata') from exc
        if view <= 0 or tid <= 0 or view in views:
            raise ValueError('duplicate or invalid cohort view')
        views[view] = (tid, tick)
    status = Counter()
    accepted = 0
    duplicates = 0
    invalid = 0
    byview = defaultdict(dict)
    ambiguous = set()
    observed_handles = set()
    for line in lines:
        if not line.startswith('COHORT '):
            continue
        kv = fields(line.split(' matrix=', 1)[0])
        if kv.get('kind') != str(kind):
            continue
        status[kv.get('handle_status', '?')] += 1
        if kv.get('status') != '5' or kv.get('handle_status') != '6':
            continue
        try:
            view = numeric(kv, 'view')
            raw = numeric(kv, 'ref_handle', 16)
            entry = numeric(kv, 'ref_entry')
            serial = numeric(kv, 'ref_serial')
            klass = numeric(kv, 'client_class')
            bones = numeric(kv, 'bones')
            count = numeric(kv, 'matrix_count')
            tail = line.split(' root=', 1)[1]
            root, matrix = tail.split(' matrix=', 1)
            root = vec(root.split(' tick=', 1)[0], 12)
            palette = vec(matrix, bones * 12)
            sig = tuple(kv[k] for k in ('client_class', 'checksum', 'header', 'hardware',
                                         'lod', 'body', 'skin', 'bones', 'name_hex'))
            lod, body, skin = (int(kv[k]) for k in ('lod', 'body', 'skin'))
            model_bytes = bytes.fromhex(kv['name_hex'])
            if (not model_bytes or len(model_bytes) > 64 or not 0 <= lod <= 8 or
                not 0 <= body <= 0x7fffffff or not 0 <= skin <= 65535):
                invalid += 1
                continue
            if (view not in views or raw == 0xffffffff or raw > 0xffffffff or raw & 0xfff == 0 or
                raw & 0xfff != entry or raw >> 12 != serial or klass <= 0 or
                bones <= 0 or bones > 256 or count != bones):
                invalid += 1
                continue
        except (KeyError, ValueError, IndexError):
            invalid += 1
            continue
        accepted += 1
        observed_handles.add(raw)
        if raw in byview[view]:
            duplicates += 1
            ambiguous.add((view, raw))
        else:
            byview[view][raw] = (sig, root, palette)
    for view, raw in ambiguous:
        byview[view].pop(raw, None)
    matches = changes = root_moving = conflicts = 0
    ranked = []
    skipped_ambiguous_interval = 0
    matched_handles = set()
    for view, snap in byview.items():
        nxt = byview.get(view+1)
        if not nxt or view+1 not in views or views[view][0] != views[view+1][0] or views[view][1] > views[view+1][1]:
            continue
        for raw in snap.keys() & nxt.keys():
            a, b = snap[raw], nxt[raw]
            if a[0] != b[0]:
                conflicts += 1
                continue
            matches += 1
            matched_handles.add(raw)
            changed = a[2] != b[2]
            changes += changed
            root_moving += math.dist((a[1][3], a[1][7], a[1][11]),
                                     (b[1][3], b[1][7], b[1][11])) > 1.e-4
            if changed:
                # GetTickCount may return the same millisecond for two
                # RenderView scopes; long stalls are not a typical FG pair.
                # Preserve identity counts above, but refuse either timing
                # ambiguity as a visual-motion candidate.
                interval_ms = views[view+1][1] - views[view][1]
                if not 1 <= interval_ms <= 100:
                    skipped_ambiguous_interval += 1
                    continue
                sig = a[0]
                try:
                    name = bytes.fromhex(sig[8]).split(bytes([0]), 1)[0].decode("ascii")
                except (ValueError, UnicodeError):
                    name = "<invalid-name>"
                motion = palette_motion(a[2], b[2], int(sig[7]))
                ranked.append({"view_start":view, "view_end":view+1,
                               "view_interval_ms":interval_ms, "handle":f"{raw:08x}", "model":name,
                               "checksum":sig[1], "lod":int(sig[4]),
                               "body":int(sig[5]), "skin":int(sig[6]),
                               "bones":int(sig[7]), **motion})
    # A larger palette delta is only a candidate-search hint, not screen
    # motion. Prefer usable LOD0 pairs without silently substituting LODs.
    ranked.sort(key=lambda r:(-r["max_palette_translation_delta"],
                              -r["changed_bones"], r["view_start"], r["handle"]))
    lod0 = [row for row in ranked if row["lod"] == 0]
    other_lods = [row for row in ranked if row["lod"] != 0]
    return {
        'schema': int(schema),
        'kind': kind,
        'scope': 'consecutive_RenderView_observation_not_accepted_Present',
        'cohort_view_count': len(views),
        'array2_records': sum(status.values()),
        'handle_status': dict(sorted(status.items())),
        'valid_handle_records': accepted,
        'distinct_valid_handles': len(observed_handles),
        'ambiguous_same_view_handles': duplicates,
        'invalid_status6_rows': invalid,
        'adjacent_view_identity_pairs': matches,
        'adjacent_pair_distinct_handles': len(matched_handles),
        'adjacent_full_palette_changed': changes,
        'adjacent_root_translation_changed': root_moving,
        'adjacent_model_revision_conflicts': conflicts,
        'changed_pairs_with_unqualified_view_interval': skipped_ambiguous_interval,
        'unprojected_motion_candidates_lod0': lod0[:12],
        'unprojected_motion_candidates_other_lod': other_lods[:6],
        'unprojected_motion_scope': 'palette-space candidate priority only; no projected model pixels',
        'source_model_assets_verified': False,
        'depth_visibility_verified': False,
        'native_present_verified': False,
    }

def main():
    p = argparse.ArgumentParser()
    p.add_argument('path', type=Path)
    p.add_argument('--kind', type=int, choices=(0,2), default=2,
                   help='single-model (0, Schema14) or grouped Array2 (2)')
    args = p.parse_args()
    print(json.dumps(analyze(read_lines(args.path), kind=args.kind), indent=2, sort_keys=True))

if __name__ == '__main__':
    main()

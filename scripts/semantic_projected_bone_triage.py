"""Fail-closed Schema15 camera-projected *bone-origin* motion triage.

Ranks adjacent RenderView observations to select actual model-pixel experiments.
Bone origins are NOT skin surface pixels; no Present, native depth or FG claim.
Only stdlib; requires no game process access and installs no hooks.
"""
import argparse
from collections import Counter
import json
import math
from pathlib import Path
import re
import zipfile

LIMIT = 80 * 1024 * 1024
PAIR_GAP_MS = 100
UINT32_MODULUS = 1 << 32
ROTATION_HINT_DEGREES = 2.0  # diagnostic only; never qualifies rendered pixels


def tick_gap(previous, current):
    """Unsigned GetTickCount elapsed milliseconds, including 32-bit rollover."""
    if not (0 <= previous < UINT32_MODULUS and 0 <= current < UINT32_MODULUS):
        raise ValueError('invalid GetTickCount domain')
    return (current - previous) % UINT32_MODULUS
FIELDS = re.compile(r'(?:^|\s)(\w+)=([^ ]*)')


def fields(line):
    return dict(FIELDS.findall(line.split(' matrix=', 1)[0]))


def parse_vec(s, n):
    xs = s.rstrip(',').split(',')
    if len(xs) != n:
        raise ValueError('wrong vector length')
    v = tuple(float(x) for x in xs)
    if not all(math.isfinite(x) and abs(x) <= 1e8 for x in v):
        raise ValueError('invalid vector')
    return v


def read_observer(path):
    if path.stat().st_size > LIMIT:
        raise ValueError('observer archive too large')
    if path.suffix.lower() == '.zip':
        with zipfile.ZipFile(path) as z:
            matches = [x for x in z.infolist() if x.filename.lower().endswith('.log')]
            if len(matches) != 1 or matches[0].file_size > LIMIT:
                raise ValueError('one bounded observer log required')
            raw = z.read(matches[0])
    else:
        raw = path.read_bytes()
    if len(raw) > LIMIT:
        raise ValueError('observer log exceeds limit')
    return raw.decode('ascii', 'replace').splitlines()


def load_manifest(path):
    with zipfile.ZipFile(path) as z:
        f = z.getinfo('LDGFModels/index.tsv')
        if f.file_size > 256 * 1024:
            raise ValueError('manifest size exceeded')
        lines = z.read(f).decode('ascii').splitlines()
        if not lines or lines[0] != 'LDGF_MODELS_1':
            raise ValueError('unexpected model index')
        rows, ambiguous = set(), set()
        for line in lines[1:257]:
            parts = line.split('\t')
            if len(parts) != 5:
                continue
            name, ck, bones, digest, rev = parts
            if not (re.fullmatch(r'models/[a-z0-9_./-]+\.mdl', name) and
                    re.fullmatch(r'[a-f0-9]{8}', ck) and
                    re.fullmatch(r'[a-f0-9]{64}', digest) and
                    re.fullmatch(r'[a-f0-9]{192}', rev)):
                continue
            key = (name, ck, int(bones))
            if key in rows:
                ambiguous.add(key)
            rows.add(key)
        return rows - ambiguous


def project(origin, clip, wh):
    x, y, z = origin
    a = (x, y, z, 1.0)
    q = [sum(clip[i * 4 + j] * a[j] for j in range(4)) for i in range(4)]
    if not all(map(math.isfinite, q)) or q[3] <= 1e-5:
        return None
    px, py, pz = (q[i] / q[3] for i in range(3))
    if not (-1 <= px <= 1 and -1 <= py <= 1 and 0 <= pz <= 1):
        return None
    return ((px + 1) * wh[0] * .5, (1 - py) * wh[1] * .5)


def rotation_basis_delta_degrees(previous, current):
    """Largest normalized basis-direction change; not a rigid-angle proof.

    Scale/shear and non-orthogonal bone matrices make this a diagnostic hint,
    not a measured surface displacement. Degenerate matrices fail closed.
    """
    changes = []
    for axis in range(3):
        before = tuple(previous[4 * row + axis] for row in range(3))
        after = tuple(current[4 * row + axis] for row in range(3))
        l0, l1 = math.hypot(*before), math.hypot(*after)
        if not (1e-5 <= l0 <= 1e5 and 1e-5 <= l1 <= 1e5):
            return None
        dot = sum(x * y for x, y in zip(before, after)) / (l0 * l1)
        changes.append(math.degrees(math.acos(max(-1., min(1., dot)))))
    return max(changes)


def percentile95(values):
    s = sorted(values)
    if not s:
        return 0.0
    x = .95 * (len(s) - 1)
    a = int(x)
    b = min(a + 1, len(s) - 1)
    return s[a] + (s[b] - s[a]) * (x - a)


def analyze(lines, manifest=None):
    headers = [s for s in lines if s.startswith('LDGF_STUDIO_OBSERVER ')]
    if len(headers) != 1 or fields(headers[0]).get('schema') != '15':
        raise ValueError('exactly one Schema15 log required')
    views, cameras, records = {}, {}, {}
    conflicts = set()
    seen_camera_views, seen_pose_keys = set(), set()
    reasons = Counter()
    for line in lines:
        if line.startswith('COHORT_VIEW '):
            try:
                d = fields(line)
                v, t, tick = (int(d[k]) for k in ('view', 'thread', 'tick'))
                if v <= 0 or t <= 0 or not 0 <= tick < UINT32_MODULUS or v in views:
                    raise ValueError('ambiguous view')
                views[v] = (t, tick)
            except (ValueError, KeyError) as e:
                raise ValueError('invalid view metadata') from e
        elif line.startswith('NATIVE_SCENE '):
            d = fields(line)
            if not (d.get('kind') == '0' and d.get('call') == '1' and d.get('camera') == '4'):
                continue
            # A malformed second observation must not leave an earlier
            # apparently valid camera eligible for motion qualification.
            try:
                suspect_view = int(d['view'])
                if suspect_view in seen_camera_views:
                    conflicts.add(('camera', suspect_view))
                seen_camera_views.add(suspect_view)
            except (KeyError, ValueError):
                pass
            try:
                v = int(d['view'])
                wh = tuple(int(x) for x in d['screen'].split(','))
                clip = parse_vec(d['clip'], 16)
                if len(wh) != 2 or not 64 <= wh[0] <= 8192 or not 64 <= wh[1] <= 8192:
                    raise ValueError('invalid screen')
                if v in cameras:
                    conflicts.add(('camera', v))
                cameras[v] = (clip, wh, int(d['thread']))
            except (ValueError, KeyError):
                reasons['invalid_camera'] += 1
        elif line.startswith('COHORT '):
            d = fields(line)
            if d.get('kind') != '0' or d.get('status') != '5' or d.get('handle_status') != '6':
                continue
            # Treat any extra claimed pose for the same verified view/handle
            # as ambiguous even when its matrix later fails validation.
            try:
                suspect_key = (int(d['view']), int(d['ref_handle'], 16))
                if suspect_key in seen_pose_keys:
                    conflicts.add(('pose', *suspect_key))
                seen_pose_keys.add(suspect_key)
            except (KeyError, ValueError):
                pass
            try:
                v = int(d['view'])
                raw = int(d['ref_handle'], 16)
                count = int(d['bones'])
                lod = int(d['lod'])
                if not (0 < raw < 0xffffffff and (raw & 4095) == int(d['ref_entry']) and
                        (raw >> 12) == int(d['ref_serial']) and
                        1 <= count <= 256 and 0 <= lod <= 8 and
                        int(d['matrix_count']) == count):
                    raise ValueError('unverified handle/palette')
                name = bytes.fromhex(d['name_hex']).split(b'\0', 1)[0].decode('ascii').lower()
                if not name.startswith('models/'):
                    name = 'models/' + name
                if not re.fullmatch(r'models/[a-z0-9_./-]+\.mdl', name) or '..' in name:
                    raise ValueError('invalid name')
                m = parse_vec(line.split(' matrix=', 1)[1], count * 12)
                revision = (name, d['checksum'], count, lod, d['body'], d['skin'], d['header'], d['hardware'])
                key = (v, raw)
                if key in records:
                    conflicts.add(('pose', v, raw))
                records[key] = (revision, m)
            except (ValueError, KeyError, IndexError, UnicodeError):
                reasons['invalid_pose'] += 1
    for key in list(records):
        if ('pose', *key) in conflicts:
            del records[key]
    output = []
    for (v, raw), (revision, now) in records.items():
        other = records.get((v - 1, raw))
        if not other or other[0] != revision:
            continue
        if v not in views or v - 1 not in views or views[v][0] != views[v - 1][0]:
            reasons['view_thread_gap'] += 1
            continue
        dt = tick_gap(views[v - 1][1], views[v][1])
        if not 1 <= dt <= PAIR_GAP_MS:
            reasons['view_time_gap'] += 1
            continue
        if ('camera', v) in conflicts or ('camera', v - 1) in conflicts:
            reasons['camera_ambiguous'] += 1
            continue
        if v not in cameras or v - 1 not in cameras:
            reasons['camera_missing'] += 1
            continue
        old_clip, old_wh, old_thread = cameras[v - 1]
        now_clip, now_wh, now_thread = cameras[v]
        if old_wh != now_wh or old_thread != views[v][0] or now_thread != views[v][0]:
            reasons['camera_mismatch'] += 1
            continue
        name, ck, bones, lod, *_ = revision
        if lod:
            reasons['nonzero_lod'] += 1
            continue
        if manifest is not None and (name, ck, bones) not in manifest:
            reasons['cache_manifest_miss'] += 1
            continue
        deltas = []
        rotational_hints = []
        invalid_basis_bones = 0
        old = other[1]
        for i in range(bones):
            angle = rotation_basis_delta_degrees(old[12*i:12*i+12],
                                                 now[12*i:12*i+12])
            if angle is None:
                invalid_basis_bones += 1
            else:
                rotational_hints.append(angle)
            p0 = (old[12*i+3], old[12*i+7], old[12*i+11])
            p1 = (now[12*i+3], now[12*i+7], now[12*i+11])
            # Three projections: current point/camera, old camera/current
            # point, and old camera/old point. Only latter two differ in bone.
            c = project(p1, now_clip, now_wh)
            a = project(p1, old_clip, old_wh)
            b = project(p0, old_clip, old_wh)
            if c and a and b:
                deltas.append(math.dist(a, b))
        if not deltas:
            reasons['bones_offscreen'] += 1
            continue
        p95 = percentile95(deltas)
        rotation_p95 = percentile95(rotational_hints)
        rotation_candidate = (invalid_basis_bones == 0 and
                              len(rotational_hints) == bones and
                              rotation_p95 >= ROTATION_HINT_DEGREES)
        above = sum(z >= .5 for z in deltas)
        output.append({'model': name, 'checksum': ck, 'handle': f'{raw:08x}',
                       'previous_view': v-1, 'current_view': v, 'view_interval_ms': dt,
                       'native_screen': list(now_wh), 'visible_bone_origins': len(deltas),
                       'bone_origin_motion_p95_px': round(p95, 6),
                       'bone_origins_above_half_px': above,
                       'basis_direction_change_p95_degrees': round(rotation_p95, 6),
                       'rotation_diagnostic_candidate': rotation_candidate,
                       'invalid_basis_bones': invalid_basis_bones,
                       'bone_origin_fraction_above_half_px': round(above/len(deltas), 6),
                       'candidate_for_surface_pixel_replay': p95 >= .5 and above >= 1})
    # Keep the old visible-origin ranking first. Rotation-only hints must
    # stay discoverable even when all bone origins remain stationary.
    output.sort(key=lambda x: (-int(x['candidate_for_surface_pixel_replay']),
                               -int(x['rotation_diagnostic_candidate']),
                               -x['bone_origin_motion_p95_px'],
                               -x['basis_direction_change_p95_degrees'],
                               x['current_view'], x['handle']))
    return {'scope': 'Schema15 bone origins and basis-direction diagnostic; not model surface pixels',
            'native_present_verified': False, 'world_depth_verified': False,
            'model_surface_pixel_improvement_verified': False,
            'views': len(views), 'camera_views': len(cameras),
            'matching_view_model_pairs_screen_qualified': len(output),
            'positive_bone_origin_candidates': sum(r['candidate_for_surface_pixel_replay'] for r in output),
            'rotation_only_diagnostic_candidates': sum(
                r['rotation_diagnostic_candidate'] and
                not r['candidate_for_surface_pixel_replay'] for r in output),
            'skips': dict(sorted(reasons.items())), 'candidates': output[:20]}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('log', type=Path)
    p.add_argument('--model-bundle', type=Path, help='Optional exact HostPlugins.zip index')
    p.add_argument('--output', type=Path, help='Optional JSON report path')
    a = p.parse_args()
    manifest = load_manifest(a.model_bundle) if a.model_bundle else None
    result = analyze(read_observer(a.log), manifest)
    raw = json.dumps(result, ensure_ascii=False, indent=2) + '\n'
    if a.output:
        a.output.write_text(raw, encoding='utf-8')
    print(raw)


if __name__ == '__main__':
    main()

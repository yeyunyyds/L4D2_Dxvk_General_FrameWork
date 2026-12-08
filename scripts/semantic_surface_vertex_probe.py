"""P6 offline projected LDG1 vertices. No raster, occlusion, Present or FG claim."""
import hashlib
import math
import struct
from semantic_projected_bone_triage import percentile95, project

LIMIT = 128 * 1024 * 1024

def load_ldg1(raw, sha256, checksum, bones, revision_hashes):
    """Validate cache digest, exact revision, packed layout and index bounds."""
    if not (124 <= len(raw) <= LIMIT and
            hashlib.sha256(raw).hexdigest() == sha256 and
            len(revision_hashes) == 3 and
            all(isinstance(h, str) and len(h) == 64 for h in revision_hashes)):
        raise ValueError('cache identity or bounds mismatch')
    magic, version, ck, nb, nv, ni, nr = struct.unpack_from('<4s6I', raw)
    if (magic != b'LDG1' or version != 1 or ck != checksum or nb != bones or
            not 1 <= nb <= 256 or not 1 <= nv <= 2000000 or
            not 1 <= ni <= 12000000 or not 1 <= nr <= 65536 or
            len(raw) != 124 + 48*nb + 44*nv + 4*ni + 28*nr):
        raise ValueError('cache geometry mismatch')
    try:
        expected = b''.join(bytes.fromhex(h) for h in revision_hashes)
    except ValueError as exc:
        raise ValueError('invalid source revision hashes') from exc
    if raw[28:124] != expected:
        raise ValueError('source asset revision mismatch')
    vo = 124 + 48*nb
    ro = vo + 44*nv
    io = ro + 28*nr
    ranges = []
    for bp, model, base, models, first, count, special in struct.iter_unpack(
            '<7I', raw[ro:io]):
        if not (base >= 1 and 1 <= models <= 1024 and model < models and
                first <= ni and count <= ni-first and count % 3 == 0 and
                special in (0, 1)):
            raise ValueError('invalid model range')
        ranges.append((bp, model, base, models, first, count, special))
    indices = struct.unpack_from('<' + 'I'*ni, raw, io)
    if any(i >= nv for i in indices):
        raise ValueError('invalid triangle index')
    inverse_bind = tuple(struct.unpack_from('<12f', raw, 124+48*j)
                         for j in range(nb))
    if not all(math.isfinite(v) for m in inverse_bind for v in m):
        raise ValueError('invalid inverse bind matrix')
    return raw, vo, ranges, indices, inverse_bind

def compose(a, b):
    """Row-major 3x4 affine product, matching semantic_geometry_probe."""
    return tuple(sum(a[4*r+k]*b[4*k+c] for k in range(3)) +
                 (a[4*r+3] if c == 3 else 0.)
                 for r in range(3) for c in range(4))

def transform(matrix, vertex):
    x,y,z = vertex
    return tuple(sum(matrix[4*r+k]*v for k,v in enumerate((x,y,z,1)))
                 for r in range(3))

def skin(vertex, palette):
    xyz, joints, weights = vertex[:3], vertex[3:7], vertex[7:11]
    if (not all(math.isfinite(x) for x in (*xyz,*weights)) or
            any(x < 0 or x > 1 for x in weights) or
            abs(sum(weights)-1) > 1e-4):
        raise ValueError('invalid vertex weights')
    out = [0.,0.,0.]
    for joint, weight in zip(joints, weights):
        if not weight: continue
        if joint >= len(palette):
            raise ValueError('vertex bone out of range')
        point = transform(palette[joint], xyz)
        for j in range(3): out[j] += weight * point[j]
    return out

def replay_vertices(cache, old_palette, new_palette, old_clip, new_clip,
                    screen, body, max_vertices=20000):
    """Probe sampled skinned vertices, never visible triangle pixels.

    Inputs are already independently verified adjacent same-entity Schema15
    kind=0 BoneToWorld poses at exact source camera/LOD/body.
    """
    raw, offset, ranges, indices, inverse_bind = cache
    if (len(old_palette) != len(inverse_bind) or
            len(new_palette) != len(inverse_bind) or
            any(len(m) != 12 or not all(map(math.isfinite,m))
                for m in (*old_palette,*new_palette)) or
            len(old_clip) != 16 or len(new_clip) != 16 or
            len(screen) != 2 or min(screen) <= 0 or
            not 1 <= max_vertices <= 100000 or
            not isinstance(body, int) or body < 0):
        raise ValueError('invalid replay parameters')
    old_palette = tuple(compose(m,b) for m,b in zip(old_palette,inverse_bind))
    new_palette = tuple(compose(m,b) for m,b in zip(new_palette,inverse_bind))
    selected = set()
    excluded_special = 0
    for bp, model, base, models, first, count, special in ranges:
        if body // base % models != model: continue
        if special:
            excluded_special += 1
            continue
        selected.update(indices[first:first+count])
    if not selected: raise ValueError('no exact supported opaque body geometry')
    ordered = sorted(selected)
    if len(ordered) > max_vertices:
        ordered = ([ordered[i*(len(ordered)-1)//(max_vertices-1)]
                   for i in range(max_vertices)] if max_vertices > 1
                   else [ordered[0]])
    deltas=[]
    for index in ordered:
        vertex = struct.unpack_from('<3f4I4f', raw, offset+index*44)
        previous = skin(vertex,old_palette)
        current = skin(vertex,new_palette)
        if (project(current,new_clip,screen) and
                (a:=project(current,old_clip,screen)) and
                (b:=project(previous,old_clip,screen))):
            deltas.append(math.dist(a,b))
    p95=percentile95(deltas)
    return {
        'input_kind':'verified_LDG1_vertex_projection_only',
        'selected_unique_vertices':len(selected),
        'sampled_vertices':len(ordered),
        'projectable_vertices':len(deltas),
        'projected_pose_residual_p95_native_px':round(p95,6),
        'projected_vertices_above_half_px':sum(v>=.5 for v in deltas),
        'excluded_special_ranges':excluded_special,
        'geometry_is_partial':bool(excluded_special),
        'rotation_surface_followup_hint':p95>=.5 and len(deltas)>=20,
        'triangle_pixel_coverage_verified':False,
        'world_depth_visibility_verified':False,
        'native_present_verified':False,
        'generated_fg_quality_improvement_verified':False,
        'promotion_allowed':False,
    }

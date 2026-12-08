"""P7 strict offline Schema15 -> LDG1 projected-vertex triage (no game hooks).

This deliberately consumes only pairs admitted by the existing Schema15
qualifier. Vertex projections are hints, not rendered visible pixels.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile

from semantic_projected_bone_triage import analyze, fields, parse_vec, read_observer
from semantic_surface_vertex_probe import load_ldg1, replay_vertices

MAX_BUNDLE_BYTES = 96 * 1024 * 1024
MAX_MODEL_BYTES = 32 * 1024 * 1024
INDEX_BYTES = 256 * 1024
NAME = re.compile(r'models/[a-z0-9_./-]+\\.mdl\\Z')
HEX8 = re.compile(r'[a-f0-9]{8}\\Z')
HEX64 = re.compile(r'[a-f0-9]{64}\\Z')

def model_index(bundle):
    """Index exact source revisions; reject duplicate/ambiguous identifiers."""
    try:
        info = bundle.getinfo('LDGFModels/index.tsv')
    except KeyError as exc:
        raise ValueError('missing LDGFModels index') from exc
    if info.file_size > INDEX_BYTES:
        raise ValueError('oversized model index')
    lines = bundle.read(info).decode('ascii').splitlines()
    if not lines or lines[0] != 'LDGF_MODELS_1':
        raise ValueError('invalid model index version')
    entries, ambiguous = {}, set()
    for line in lines[1:257]:
        row = line.split('\\t')
        if len(row) != 5:
            raise ValueError('malformed model index row')
        name, ck, bones_text, digest, revisions = row
        if not (NAME.fullmatch(name) and '..' not in name and
                HEX8.fullmatch(ck) and HEX64.fullmatch(digest) and
                re.fullmatch(r'[a-f0-9]{192}', revisions)):
            raise ValueError('invalid model identity')
        bones = int(bones_text)
        if not 1 <= bones <= 256:
            raise ValueError('invalid model bone count')
        key = (name, ck, bones)
        if key in entries:
            ambiguous.add(key)
        entries[key] = (digest, tuple(revisions[k:k+64]
                                      for k in (0,64,128)))
    for key in ambiguous:
        entries.pop(key, None)
    if len(lines) > 257:
        raise ValueError('model index exceeds entry cap')
    return entries, len(ambiguous)

def evidence_rows(lines):
    """Lookup only; accepted evidence membership is decided by analyze()."""
    poses, cameras = {}, {}
    for line in lines:
        if line.startswith('COHORT '):
            d = fields(line)
            if d.get('kind') != '0' or d.get('status') != '5' or d.get('handle_status') != '6':
                continue
            try:
                key = (int(d['view']), int(d['ref_handle'], 16))
                bones = int(d['bones'])
                matrix = parse_vec(line.split(' matrix=', 1)[1], bones*12)
                poses[key] = (d, tuple(matrix[i*12:i*12+12]
                                        for i in range(bones)))
            except (KeyError, ValueError, IndexError):
                continue
        if line.startswith('NATIVE_SCENE '):
            d = fields(line)
            if (d.get('kind'),d.get('call'),d.get('camera')) != ('0','1','4'):
                continue
            try:
                cameras[int(d['view'])] = (
                    parse_vec(d['clip'], 16),
                    tuple(int(v) for v in d['screen'].split(',')))
            except (KeyError, ValueError):
                continue
    return poses,cameras

def execute(lines, bundle, limit=12, max_vertices=20000):
    if not 1 <= limit <= 20:
        raise ValueError('candidate limit out of range')
    if not 1 <= max_vertices <= 100000:
        raise ValueError('vertex limit out of range')
    if sum(i.file_size for i in bundle.infolist()) > MAX_BUNDLE_BYTES:
        raise ValueError('model bundle exceeds total uncompressed cap')
    index, ambiguous = model_index(bundle)
    qualifier = analyze(lines, set(index))
    poses, cameras = evidence_rows(lines)
    results, skipped = [], {}
    candidates = qualifier['candidates'][:limit]
    model_cache = {}
    for item in candidates:
        key = (item['model'], item['checksum'],
               None)
        v0, v1 = item['previous_view'], item['current_view']
        handle = int(item['handle'],16)
        prev = poses.get((v0,handle))
        now = poses.get((v1,handle))
        if not prev or not now or v0 not in cameras or v1 not in cameras:
            raise ValueError('qualified evidence not retrievable')
        old, new = prev
        bones = len(old[1])
        model_key = (item['model'],item['checksum'],bones)
        if model_key not in index or old[0]['body'] != new[0]['body']:
            raise ValueError('qualified model identity mismatch')
        digest, revisions = index[model_key]
        if digest not in model_cache:
            filename = 'LDGFModels/' + digest + '.ldg'
            try:
                info = bundle.getinfo(filename)
            except KeyError:
                skipped['missing_cache'] = skipped.get('missing_cache',0)+1
                continue
            if not 124 <= info.file_size <= MAX_MODEL_BYTES:
                skipped['oversized_cache'] = skipped.get('oversized_cache',0)+1
                continue
            raw = bundle.read(info)
            model_cache[digest] = load_ldg1(raw, digest,
                                            int(item['checksum'],16),
                                            bones, revisions)
        try:
            outcome = replay_vertices(model_cache[digest], old[1], new[1],
                                      cameras[v0][0],cameras[v1][0],
                                      cameras[v1][1],int(new[0]['body']),
                                      max_vertices=max_vertices)
        except ValueError:
            skipped['unsupported_or_invalid_geometry'] = (
                skipped.get('unsupported_or_invalid_geometry',0)+1)
            continue
        results.append({'model':item['model'],'handle':item['handle'],
                        'previous_view':v0,'current_view':v1,
                        'source_cache_sha256':digest,
                        'rotation_diagnostic_candidate':item['rotation_diagnostic_candidate'],
                        'bone_origin_motion_p95_px':item['bone_origin_motion_p95_px'],
                        **outcome})
    results.sort(key=lambda r:(-r['projected_pose_residual_p95_native_px'],
                               r['current_view'],r['handle']))
    return {'scope':'verified Schema15 pair + exact LDG1 projected vertices only',
            'qualified_pairs_before_limit':qualifier['matching_view_model_pairs_screen_qualified'],
            'candidate_pairs_examined':len(candidates),
            'processed_pairs':len(results),'ambiguous_index_keys':ambiguous,
            'skipped':skipped,'results':results,
            'triangle_pixel_coverage_verified':False,
            'native_present_verified':False,
            'world_depth_visibility_verified':False,
            'generated_fg_quality_improvement_verified':False,
            'promotion_allowed':False}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--observer',type=Path,required=True)
    p.add_argument('--model-bundle',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('--limit',type=int,default=12)
    p.add_argument('--max-vertices',type=int,default=20000)
    args=p.parse_args()
    lines=read_observer(args.observer)
    with zipfile.ZipFile(args.model_bundle) as bundle:
        report=execute(lines,bundle,args.limit,args.max_vertices)
    args.output.write_text(json.dumps(report,indent=2)+'\\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k!='results'},indent=2))

if __name__ == '__main__':
    main()

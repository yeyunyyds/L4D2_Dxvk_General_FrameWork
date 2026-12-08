"""Fail-closed qualification of measured model-motion pixel evidence.

This is NOT a claim that a generated frame beats legacy FG. Even a
clearly moving model still needs certified original frame/depth/asset
lifetime and actual matched-source generated-pixel A/B comparison.
"""
import argparse
import json
import math
from pathlib import Path

REQUIRED_FALSE=("certified_original_present","certified_world_depth_pixels",
                "certified_generated_frame_improvement_over_legacy_fg")

def finite_nonnegative(x):
    return isinstance(x,(float,int)) and not isinstance(x,bool) and math.isfinite(x) and x>=0

def evaluate(data):
    if not isinstance(data,dict) or data.get('input_kind')!='real_local_derived_model_geometry_and_Schema15_pose':
        raise ValueError('not an authenticated local model-pose evidence report')
    for key in ('selected_triangles','rasterized_triangles','visible_self_depth_pixels',
                'bone_contribution_p95_at_native_resolution_px','above_half_native_pixel_fraction'):
        if not finite_nonnegative(data.get(key)):raise ValueError('invalid '+key)
    if any(data.get(key) is not False for key in REQUIRED_FALSE):
        raise ValueError('offline evidence must never assert native Present, world depth or FG quality')
    tris=int(data['rasterized_triangles'])
    area=int(data['visible_self_depth_pixels'])
    if tris>data['selected_triangles'] or not tris or not area:raise ValueError('empty or contradictory projected geometry')
    p95=float(data['bone_contribution_p95_at_native_resolution_px'])
    fraction=float(data['above_half_native_pixel_fraction'])
    if fraction>1:raise ValueError('pixel fraction out of range')
    candidate=p95>=.5 and fraction>=.05 and area>=100
    return {'visual_motion_candidate':candidate,
            'reason':'potentially_visible_bone_pixels' if candidate else 'subpixel_or_insufficient_coverage',
            'p95_bone_residual_full_resolution_px':p95,
            'pixels_with_self_depth_only':area,
            'source_present_verified':False,'world_depth_visibility_verified':False,
            'legacy_fg_quality_win_verified':False,'promotion_allowed':False}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('report',type=Path)
    args=p.parse_args()
    if args.report.stat().st_size>256*1024:raise ValueError('oversized report')
    print(json.dumps(evaluate(json.loads(args.report.read_text())),indent=2,sort_keys=True))

if __name__=='__main__':main()

"""Create isolated ablation variants from the frozen project-owned depth shader.
No changes to the Host shader or runtime artifacts.
"""
import argparse
import pathlib

def replace(s,a,b):
    if s.count(a)!=1:
        raise ValueError("unexpected frozen shader anchor: "+a)
    return s.replace(a,b)

def variants(s):
    # Compare-only is not part of the normal capture workload.
    begin=s.index(" if(p.flags.y==1u){")
    end=s.index(" bool valid=",begin)
    regular=s[:begin]+s[end:]
    stats=regular.index(" // Sample just 1/256")
    no_stats=regular[:stats]+"}\n"
    depth_only=no_stats[:no_stats.index(" vec2 pixel=")]+"}\n"
    motion_only=replace(no_stats," imageStore(depthOut,q,vec4(valid?z:1.0));\n","")
    sparse=replace(regular,"ivec2(gl_GlobalInvocationID.xy),size=imageSize(depthOut)","ivec2(gl_GlobalInvocationID.xy)*16+ivec2(8),size=imageSize(depthOut)")
    sparse=replace(sparse," imageStore(depthOut,q,vec4(valid?z:1.0));\n","")
    sparse=replace(sparse," imageStore(motionOut,q,vec4(vel,matched?1.0:0.0,projected?1.0:0.0));\n","")
    return {"baseline":s,"no_stats":no_stats,"depth_only":depth_only,"motion_only":motion_only,"sparse_stats":sparse}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--source",type=pathlib.Path,required=True)
    p.add_argument("--out",type=pathlib.Path,required=True)
    a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    for name,shader in variants(a.source.read_text(encoding="utf-8")).items():
        (a.out/(name+".comp")).write_text(shader,encoding="utf-8")

if __name__=="__main__":main()

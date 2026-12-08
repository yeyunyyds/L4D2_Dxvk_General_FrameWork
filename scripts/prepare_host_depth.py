"""Generate pinned interop declarations and SPIR-V array for Host probe."""
import argparse, pathlib, struct, sys
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parent))
from build_host_capture import generate_interop
p=argparse.ArgumentParser();p.add_argument("--dxvk",type=pathlib.Path,required=True);p.add_argument("--spv",type=pathlib.Path,required=True);p.add_argument("--fsr-spv",type=pathlib.Path);p.add_argument("--overlay-spv",type=pathlib.Path);p.add_argument("--out",type=pathlib.Path,required=True);a=p.parse_args()
a.out.mkdir(parents=True,exist_ok=True)
generate_interop(a.dxvk,a.out/"dxvk_interop.h")
b=a.spv.read_bytes()
if len(b)%4 or len(b)<20 or b[:4]!=b"\x03\x02\x23\x07":raise RuntimeError("bad SPIR-V")
words=struct.unpack("<"+"I"*(len(b)//4),b)
(a.out/"host_depth_spirv.h").write_text("#pragma once\n#include <cstdint>\nstatic constexpr uint32_t hostDepthSpirv[]={"+",".join(hex(w) for w in words)+"};\n")


if a.fsr_spv:
    fsr_bytes=a.fsr_spv.read_bytes()
    if len(fsr_bytes)<20 or len(fsr_bytes)%4 or fsr_bytes[:4]!=b"\x03\x02\x23\x07":
        raise RuntimeError("invalid FSR input SPIR-V")
    fsr_words=struct.unpack("<"+"I"*(len(fsr_bytes)//4),fsr_bytes)
    (a.out/"host_fsr_inputs_spirv.h").write_text(
        "#pragma once\n#include <cstdint>\n"
        "static constexpr uint32_t hostFsrInputsSpirv[]={"
        +",".join(hex(w) for w in fsr_words)+"};\n")

if a.overlay_spv:
    overlay_bytes=a.overlay_spv.read_bytes()
    if len(overlay_bytes)<20 or len(overlay_bytes)%4 or overlay_bytes[:4]!=b"\x03\x02\x23\x07":
        raise RuntimeError("invalid overlay SPIR-V")
    overlay_words=struct.unpack("<"+"I"*(len(overlay_bytes)//4),overlay_bytes)
    (a.out/"host_fsr_overlay_spirv.h").write_text(
        "#pragma once\n#include <cstdint>\n"
        "static constexpr uint32_t hostFsrOverlaySpirv[]={"
        +",".join(hex(w) for w in overlay_words)+"};\n")

// SPDX-License-Identifier: MIT
#pragma once
// Two distinct real D3D9 colors (before first plausible UI draw vs
// final backbuffer before Present), anchored to one source serial.
// A source-color difference is NOT by itself an authenticated UI layer.
#include "../../integration/host_extension/f7_prehud_witness.h"
#include <cstdint>
namespace ldgf_c03_dual_color {
enum class Decision:std::uint8_t{
 Missing,IncompleteCopies,BadOriginalPresent,IncompleteGpuCopies,WrongHostPhaseOrder,
 SourceMismatch,NonAdjacent,PrivatePairedColorsOnly
};
struct Source{
 std::uint32_t generation=0,epoch=0,width=0,height=0,format=0;
 std::uint32_t stageUid=0,alphaUid=0,beforeUid=0,presentUid=0;
 std::uint64_t serial=0;
 bool preAlphaCopied=false,finalCopied=false,presentConfirmed=false;
 bool gpuCopiesComplete=false; // D3D9 EVENT query, not StretchRect's HRESULT
};
inline Decision assess(const Source& old,const Source& now)noexcept{
 if(!old.generation||!now.generation||!old.epoch||!now.epoch||
    !old.serial||!now.serial||!old.width||!now.width||
    !old.height||!now.height||
    !ldgf_bridge::f7DisplayColor(old.format)||
    !ldgf_bridge::f7DisplayColor(now.format))return Decision::Missing;
 if(!old.preAlphaCopied||!old.finalCopied||
    !now.preAlphaCopied||!now.finalCopied)
   return Decision::IncompleteCopies;
 if(!old.presentConfirmed||!now.presentConfirmed)
   return Decision::BadOriginalPresent;
 if(!old.gpuCopiesComplete||!now.gpuCopiesComplete)
   return Decision::IncompleteGpuCopies;
 if(!(old.stageUid<old.alphaUid&&old.alphaUid<old.beforeUid&&
      old.beforeUid==old.presentUid&&
      now.stageUid<now.alphaUid&&now.alphaUid<now.beforeUid&&
      now.beforeUid==now.presentUid&&
      old.presentUid<now.stageUid))
   return Decision::WrongHostPhaseOrder;
 if(old.generation!=now.generation||old.epoch!=now.epoch||
    old.width!=now.width||old.height!=now.height||
    old.format!=now.format)return Decision::SourceMismatch;
 if(now.serial<=old.serial||now.serial-old.serial!=1)
   return Decision::NonAdjacent;
 return Decision::PrivatePairedColorsOnly;
}
} // namespace ldgf_c03_dual_color

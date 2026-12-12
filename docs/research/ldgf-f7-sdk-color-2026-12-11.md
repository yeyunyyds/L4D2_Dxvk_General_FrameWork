# F7 native scene HDR16F -> independent RGBA8 GPU inputs
Research-only continuation of the validated independent GPU consumer.

## Field milestone grounded in LDGFHost(20261212-001100).log

The user-supplied native Host log has 24/24 ordered F7 Stage->Primary Present
matches and three private fenced HDR16F+D24 copies. Two R32F/RG32F conversion
pairs passed 940/940 and 960/960 nonclear D24 depth comparisons, with
556 and 960 nonzero motion samples respectively. Source-view detachment
was confirmed for both Converter owners. Both source snapshot owners
were retired before GPU consumer serials 4 and 5. The consumer submitted
and fenced four native depth/motion image reads per Present (38400
bytes), yielding two matching fingerprints at each Present, 1900
nonclear sampled depth values, 1516 nonzero motion samples, and zero
invalid motion. The later receipt retired the two converter owners
to zero. No GPU copy or consumer quarantine/refusal appears in this log.

This proves source-detached GPU producer->downstream consumer continuity
for sampled depth-motion. It does NOT prove full-image flow quality,
a real pre-HUD/main-world boundary, official FSR3 SDK work, or Present
replacement. The uploaded log does not contain an ordinary Destroy event.

## Implementation for the next single combined field test

The prior native consumer received R32F depth and RG32F camera-only
motion with original scene HDR16F color still locked in a source owner.
This branch adds the first GPU-only FSR SDK *color format candidate*:

- Requires two real, fenced and source-returned F7 private HDR16F colors
  at the same Vulkan device/queue and extent. No game backbuffer or
  present image is reinterpreted as the HDR scene image.
- Checks Vulkan blit-source support for R16G16B16A16_SFLOAT and
  blit-destination support for R8G8B8A8_UNORM. Otherwise fails closed.
- Creates two dedicated RGBA8 private images per converter and uses
  vkCmdBlitImage on the verified DXVK queue to convert prior and current
  scene colors, separately fenced. Restores source image layout to
  SHADER_READ_ONLY_OPTIMAL. The original input snapshots may retire.
- The independent Vulkan consumer, across source serials 4 and 5,
  reads four depth/motion images and four scene RGBA8 images, all
  from the two retained converter owners, with a single 64,000-byte
  bounded tile readback for each later Present.
- Existing 19,200-byte depth+motion per-pair producer fingerprints must
  match on both later Presents. The consumer also records four color
  fingerprints on serial 4 and requires all four unchanged on serial 5.
  It rejects wholly-black sampled color data; this is a research
  diagnostic not a validity guarantee for all possible black scenes.
- Consumer submissions and fences complete before any output owner is
  freed. Reset/Destroy/timeout remain fail-closed.

## What this DOES and DOES NOT establish

This branch establishes a real Vulkan GPU scene color input of the RGBA8
format the existing official SDK Components require, with lifetime
independent from original D3D9 source images.

**This does not produce visually correct tone-mapped color.** A Vulkan
HDR16F -> RGBA8 transfer blit saturates values outside UNORM range; it
does not implement L4D2 postprocessing, gamma mapping, sky overlays,
viewmodels, or native world/pre-HUD semantic verification. The full
FSR3 pipeline must still implement an actual matching color boundary
and independently owned UI/protection resources, camera calibration,
official FFX SDK recording, GPU consumer lease, and output presentation.

The present research build NEVER calls SDK dispatch, never swaps a frame,
never borrows user-visible Present content, and remains isolated to an
`-insecure` offline pilot. No leaked game source references are added.

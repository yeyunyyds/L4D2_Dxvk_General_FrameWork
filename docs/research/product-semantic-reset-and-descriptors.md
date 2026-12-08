# Custom FG descriptor and Reset regression fixes

7ce0e94 CI 47974238710: real DXVK/llvmpipe original and generated pixel
checks PASSED for frames 0–3 in all three modes (legacy shader, rebuilt
source shader, source direct). These include actual midpoint texture
motion, HUD and weapon pixels; the prior full-screen foreground mask is
corrected. All three stopped at frame 4 with
D3DERR_INVALIDCALL (0x8876086c) from Reset.

The linked test fixture skipped the existing production beforeReset()
callback, which releases D3DPOOL_DEFAULT HUD/VM snapshots held by FG.
Call the existing beforeReset before device->Reset, and retain the
post-reset invalidation callback.

Independent Vulkan validation also identified storage descriptors retaining
SHADER_READ_ONLY_OPTIMAL from the preceding submission despite their
images being transitioned to GENERAL immediately before dispatch:
VUID-VkWriteDescriptorSet-descriptorType-04152 and
VUID-vkCmdDispatch-imageLayout-00344. State GENERAL in storage image
descriptors; keep sampled layouts unchanged. No new barriers or resource
allocations. The provider and custom pipelines use the same validated
descriptor declaration fix; no FSR3 SDK changes.

Do not claim 8-frame/Reset or validation-layer success before rerunning
the strict real-backbuffer fixture. No additional Hook, installable
binary or model-raster research.

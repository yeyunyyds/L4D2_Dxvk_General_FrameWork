# F7 Color/Depth native metadata gate (read-only)

User field log LDGFHost(9): 24/24 F7->Present pairs,
F7 color and depth interop metadata both available, same_depth=1,
same_color=0, same_extent=1, same_formats=0. Camera events
observed three offset 256x256 viewports (ViewportBounds reason 3).

New bounded LDGF_F7_IMAGE_META schema=2 logs D3D surface
format/extent/MSAA/quality and native Vulkan format/extent/samples/
usage/flags/tiling/layout for color and depth at F7 and Present.
It never logs raw VkImage, COM pointers or private source data.

LDGF_F7_COPY_PREFLIGHT is a DESCRIPTOR-ONLY result. It can refuse
missing transfer-source usage, multisampling, absent D3D descriptions,
surface extent mismatch, unsupported depth formats, and invalid layouts.
Even with metadata_candidate=1, gpu_copy_submitted=0 ALWAYS:
a producer-supplied stage marker and borrowed VkImage identity do not
certify GPU-write completion, DXVK queue order, content, or ownership.

Before an actual single-frame GPU copy can run, Host must have an
authenticated command-stream boundary plus an executable GPU lease/
queue/barrier protocol. Do not turn on the existing synchronous GPU
snapshot merely because F7/Present metadata matches. FSR3 remains OFF.

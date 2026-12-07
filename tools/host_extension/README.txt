LDGF LDB integration diagnostic — not frame generation.
Requires matching LDB 1.3.6 host-extension Client+Host build with ordered messages, x64 Host, server.plugins=True.
Copy LDBHostExtension.dll into HostPlugins beside L4D2Bridge64.exe.
Install matching Observer 0.2.0 in bin/neko/plugins. Do not install the standalone experimental DXVK x86.
Local/offline only. Send LDGFHost.log (beside Host plugin), LDGF-Studio-Observer.log and LDB session logs.
Host plugin records bounded camera and pose receipt, exact dispatcher UID, Present/Reset lifecycle, and bound depth description. No image copy, generated frames, or stable engine-frame claim. No public release.

Schema 2: replace only Host DLL, keep matching LDB and Observer 0.2.0. Stock DXVK 2.6.1 interop. First two sampled adjacent views only, at most 12 attempts, up to six candidate ordinals per view. GPU copies single-sample depth into private sampled image, converts full-size R32F depth and computes RGBA32F camera-only motion with prior same-ordinal camera. Only 32-byte GPU statistics mapped to CPU, not scene pixels. Each diagnostic attempt waits, restores layout and retires resources; may visibly hitch briefly, never production per-frame path. Logs LDGF_GPU / LDGF_GPU_REFUSED. No generated frames, no verified world-depth/occlusion or model motion yet. Send both logs. Do not change DXVK or LDB.

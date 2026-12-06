LDGF offline model motion replay (Windows x64)
Extract anywhere. Requires Python 3.10+ and a working Vulkan driver.
No game running, no DLL installation, no LDB. Existing LDG1 cache, Schema 7
log and matching geometry report are required. Example PowerShell:
python .\semantic_motion_replay.py --log ".\LDGF-Studio-Observer.log" --report ".\ldgf-geometry-evidence.json" --cache ".\ldgf-cache"
Supply actual paths. Selects up to six moving infected/survivor model pairs.
Outputs ldgf-motion-replay/replay-summary.json and per-model motion.ppm,
self-depth.ppm and report.json. PPM opens in many image editors.
Red/green encode signed x/y motion, blue indicates depth-qualified motion;
amber is current coverage without trusted history; dark is uncovered.
Fixed diagnostic orthographic view, CPU model-only self-depth, no materials,
no native scene occlusion, no Present identity. Special ranges excluded.
Validation layers optional (--validate) and not required on local drivers.
Send only replay-summary.json and image outputs if desired, not cache assets.

# 8-frame custom FG runtime accepted, verifier syntax corrected

1636616 CI 47974694993: the real Wine/DXVK/llvmpipe linked legacy,
source-specialized and direct-camera programs all ran to completion.
Each run showed 8 original frame checks and 6 generated midpoint frame
checks passed (14 actual backbuffer observations), original UI/near and
dynamic-texture pixels correct, and one successful Reset to a new extent.
Frame 1–3 and 5–7 generation completed without reported fg_error.
No actual Vulkan VUID validation errors were emitted after correcting
storage descriptor layouts. The direct-camera log also showed eligible
activation after Reset and fallback on bad capture/previous history.
**The CI job was still red** because the new Python verifier had invalid
source text at its validation-layer assertion: a stray backslash before
Python string delimiters. The generated fixture outputs themselves had
completed and pixel-oracle checks passed.

Repair the Python syntax and add py_compile at the start of the
resident-integration job, before tool installs or expensive backbuffer
runs. Keep all acceptance conditions unchanged, including explicit
validation-layer insertion, VUID rejection, frame counts, source/direct
mode gate, Reset and pixel oracles. Rerun the same CI to get final
machine-checked proof. No native game test, no new downloads or hooks,
no FSR3 changes.

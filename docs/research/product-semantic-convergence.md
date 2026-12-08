# Product research convergence — hardware gate
Baseline d61824c CI 47960124902 all seven jobs passed. Headless Vulkan llvmpipe
320x240 results (median ms), no-history/history:
baseline 0.4771/0.6472, no_stats 0.4528/0.6308, depth_only 0.2190/0.2102,
motion_only 0.4174/0.6074, sparse_stats 0.0543/0.0670.
Both sparse statistics comparisons exactly equal, 300 samples each. These timings
do not support declaring atomics the cause of the installed game's ~63 ms GPU
interval. They are software-driver measurements on synthetic inputs. A hardware
test with validation off is needed before choosing any further optimization.

Historical product evidence (main 3c28eeb): research/frame-generation-mask-sources-validation.json
records three software backbuffer fixtures with verified UI/near pixels and HDR
before/after color masks, including depth clear and rebind cases. The counterfactual
that ORs raw depth into a valid color mask caused full-frame foreground coverage
and rejection. Preserve the existing color mask logic, do not reintroduce
unqualified depth union. These historical reports are not a current native
game result and do not validate the source mirror against installed binaries.
The separate P3 mask is a candidate oracle, not a reason to add another
full-screen dispatch to the product by default. Prefer improving capture
authority and reusing the existing mask pass.

The new benchmark artifact is independent of the game, normal launch does
not require validation layers; CI still exercises validation-on and off.
Adapter selection is explicit or prefers the first enumerated discrete adapter
for compute fixtures. Report selected device, compare both 1920x1200 and 1080p.
No new runtime code, no game plugin or FSR changes. The real game boundary
correspondence and full-resolution reference captures remain unverified.
No further research framework expansion until hardware results or new source
boundary evidence changes the decision.

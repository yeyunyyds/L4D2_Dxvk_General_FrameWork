The schema13 offline cohort analyzer is now forward-compatible
with Observer schema14 while keeping observational scope and fail-closed
checks. By default, --kind 2 processes Array2, including old schema13
files. With schema14, --kind 0 processes independently identified single
DrawModel records, which carry the majority of infected/survivor
palettes in old logs. Each kind is evaluated separately to avoid
confusing two render-path submissions with independent entity objects.
Schema13 with --kind 0 is rejected: that older Observer did not collect
this type of EHANDLE witness. Synthetic tests verify both modes,
no cross-kind pair contamination, failed Present authority, invalid
serial and duplicate-view conditions. The 108/73/7 schema13 results
remain unchanged. Full model resource matching, accepted native Present
and occlusion are still explicitly unverified.
# Resident runtime source/legacy A/B triage

b55154a CI 47972526069: fully linked x64 compile and 24 legacy/source
GPU shader parity cases (348960 bytes) plus 12288 direct projections all
passed. Real DXVK/llvmpipe fixture launched and frame 0 backbuffer passed,
but frame 1 generated texture oracle failed in source CONTROL (new direct
camera OFF) with RGB=(46,163,98) at tile (2,2). Later runs never executed.
This is a real output regression/failure, not proof of a camera regression.

CI now builds old embedded-SPIR-V and new source-specialized variants from
the exact same scene and strict pixel test. Run legacy, source control and
source direct, all under the same version-pinned official DXVK and llvmpipe.
All failures are still fatal, but bounded logs from all three modes are
printed before failing. On texture mismatch also print expected pixel and
nearest matching tile location within 10 pixels for diagnosis only, never
as a substitute for the original strict check. No extra user download or
game product modifications. Don't advance native model motion until actual
end-to-end custom FG baseline/pixel protection passes.

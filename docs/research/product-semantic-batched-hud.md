# Batched HUD+final capture without a ninth GPU submission

7ea9982 CI 47975056342 passed. The old embedded shader, source rebuild,
and direct-camera option all ran 8 real original frames + 6 generated
frames at DXVK/llvmpipe, including a Reset and correct pixel oracles.
Vulkan validation yielded no error. Direct path applied to frames 1/5/6/7,
and the expected conservative fallback applied to frames 2/3.

The necessary custom HUD fix initially added a separate transfer of
hudSnapshot to CurrentUi: correct, but creates a second D3D9/Vulkan
resource transition/flush/copy/wait in the same Present. Reuse the
existing **provider-tested** withTransferredColorSources<2> and
ResidentFg::copyInto deferred submission instead. Transition/wait both
already-owned source images, record CurrentFinal then CurrentUi copies
in the same ResidentFg command buffer, submit and await completion once
before restoring both D3D source layouts. This is the same previously
supported begin()/deferSubmit/end() contract, no new GPU buffer,
command pool, queue, fences, shader, hook or additional semantic flag.

The actual backbuffer CI verifier also asserts the original eight
ResidentFg GPU submissions for every generated custom frame. It retains
all 14 actual-present pixel checks, original HUD/weapon, moving texture,
Reset, fallback and validation gates. The target improvement is one
fewer GPU submission and transition/flush round-trip compared with
7ce0e94, not an invented FPS uplift or saved full-scene copy.
No FSR3, main, Observer, or Host changes. Game/B580 not yet tested.

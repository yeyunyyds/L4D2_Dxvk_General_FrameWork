# Optional F7 post-scene identity handoff (research only)

The LDGF research Host accepts typed Bridge message 8 (fixed 36-byte
F7StageWitness v1). A separate, opt-in DangoMusic research producer emits it
from its *already installed*, verified post-scene callback only after its
existing same-thread D3D9 RT0/Depth and viewport checks pass. No new
rendering hook, source import or graphics command is added.

The message carries only an epoch, monotonically increasing render ordinal,
dimensions and producer thread ID, never COM pointers, VkImages, pixel
data or matrix copies. The Bridge does not synchronize L4D2's independent
internal asynchronous D3D command executor: packet order by UID alone cannot
certify that Host state is at the identical draw boundary.

HostPluginsPhaseSurface (x64) enables [LDGF] F7StageProbe=1 in its adjacent
hostplugin.ini. At most 24 received stage messages per device generation
snapshot Host-bound RT0/Depth interop metadata, then at the next matching
BeforePresent and AfterPresent emit LDGF_F7_STAGE_PAIR. Additional output:
LDGF_F7_STAGE_CONFIG, LDGF_F7_STAGE_READ, LDGF_F7_PRESENT_READ and
LDGF_F7_STAGE_STOP. Stage complete / same-color / same-depth remain *identity
comparisons*, not world-pixel, pre-HUD, depth-content, GPU ownership or
FSR3 proof. The gate rejects duplicate source serials, out-of-order
Present UIDs, mismatched generations and exhausted quota.

The DangoMusic candidate is entirely separate from its main/release branch.
It is enabled only while World Follow Lyrics is enabled and its main-scene
callback already sees a validated framebuffer. No separate camera/draw hook
is installed. If the Bridge stream extension is absent, the candidate
forwards normally without any LDGF message.

Test offline/non-VAC. Never copy any published game-process COM address to
the Host or enable FSR3 because this gate reports complete.

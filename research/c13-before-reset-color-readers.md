# C13 BeforeReset color-reader audit

Base: `52f09ffee0e0291d5a8eee03982597e0a1117fff`. Scope: private copies with no downstream compute submission. Evidence: static inspection of the actual Host and snapshot implementation.

| Caller | Last available proof | First lost return route |
| --- | --- | --- |
| Residual | The item's Snapshot owns its copy fence and the separate DXVK return-marker fence. A successful poll of both sets asyncReady. The item carries the original color token. | c03CloseResidual only tests cached asyncReady and nativeMatches after converter close. It clears the item even when pending, losing its snapshot pointer and token. |
| Shadow Alpha | The black/white snapshot and the original-color sceneSnapshot each have a copy and return marker. Normal pre-compute service polls both snapshots. The scene token belongs to the latter; the black/white source has a separate owner. | c03CloseShadowAlpha marks unresolved items quarantined. c03CloseShadowNative clears the caller item. The subsequent shadow stop quarantines outstanding readers and detaches their owner, while releaseGpu requires a Ready record. |

Snapshot::load retains a D3D9 interop interface. Source pins retain the source COM objects. Snapshot::nativeMatches compares the reported native handles and family. Snapshot::pollAsync uses those handles to call vkGetFenceStatus on the original fences. The fixed integration provides no verified native-device lifetime guarantee spanning Reset that authorizes this call on pending old fences. The AfterReset result and incremented Host generation alone do not establish that guarantee. A single successful copy fence would also omit the return marker.

BeforeReset can discharge already-proven reads under each caller's existing guards. Pending, poisoned, or ambiguously submitted work remains quarantined. No late polling, deferred queue, or behavior change was introduced. There is no post-fix run or real-device observation. To re-open Residual requires evidence of the old native device and both fences remaining valid at the proposed poll point. Shadow additionally needs a valid return route for the old black/white owner if retiring the combined item.

# C01 frame identity and ownership

Target parent 0eb58958bf34d61eb6ec9a81e11fb7c965a52112. Identify the actual build by the candidate commit and binary hashes in the run manifest. Scope every device and record to that build and the Host log session; timestamps are diagnostic only.

| Record key | Producer and mapping |
| --- | --- |
| source pair | Both Capture receipts: sourceEpoch, generation, serial, stageUid, presentUid, slot; also record Host device id. Require the same epoch and generation and adjacent serials. |
| Converter owner | Outputs.slot, epoch, generation, previousSerial, currentSerial. Validate against both pinned receipts. A slot number alone can recur. |
| Asteria clone | Owner of the copy command and its completion fence, tied to the Converter owner above. The independent depth and motion images become readable after native completion. |
| Native ticket | Layer-issued registration, device, swapchain, generation, frame, imageIndex and acquireId. Swapchain generation has its own namespace. A later Acquire queried in AfterPresent cannot be attributed to an earlier F7 Present by timing. |
| Outcome | Record actual native submit, generated Present result, visible evidence, fallback and final GPU use/release independently. Unknown or unattempted stays explicit. Motion in the current Host is zero fallback. |

| Owner | Acquire | May recycle | Ambiguous result |
| --- | --- | --- | --- |
| Snapshot pair | retainPair before conversion | Last converter reader retires after conversion fence | Quarantine |
| L1 Converter output | Completed converter fence, exact pair and output slot | After the clone's own copy fence; retain through copy submission | Quarantine on failed submit, device loss or unmatched identity |
| L2 Asteria clone | Successful copy fence and shader-read-only layout | Without Layer admission, drop as unused; with admission, require final GPU completion and matching Layer release | Quarantine; Present return alone grants no release |

For native display the Presenter needs an authoritative association recorded at the Layer Acquire/Present boundary, plus scene/UI semantics. The source stream's successful D3D9 primary Present is already in the past when this Host callback polls completion. Do not reuse that Present's numeric UID as a Layer ticket.

## Runtime stage reached

On top of the existing continuous wire, async GPU and converter options, F7AsteriaClone=1 enables a second native queue submission under the DXVK queue lock. Each completed copy is polled in a later primary AfterPresent. This research option allocates independent clone images for each accepted pair. Allocation cost and sustained frame pacing still require measurement.

F7AsteriaObserveTicket=1 additionally queries the loaded Layer at primary BeforePresent and stores the observation in the actual pending Snapshot receipt. If a ticket existed, the Host re-queries its exact swapchain after the copy fence. LDGF_C01_TICKET records both acquire IDs and whether the registration, swapchain generation, frame, image index and extent still match. The before query uses the Layer's device-scoped lookup. Exact source-to-swapchain identity needs a Layer-side association in a multi-swapchain process. The observer neither loads another Layer nor submits a frame. A refused registration stays refused.

LDGF_C01_CLONE records both stage and Host Present UIDs, Snapshot slots, Converter slot and zero-motion provenance. In the current callback, a clone without authenticated display inputs is retired unused. A matching ticket observation alone never grants submission. To reach native display, input readiness and the actual Layer admission window must overlap; later polling of already-presented source pairs cannot retroactively authorize their Present.

# LDGF-C03 · Early-window evidence gate (M)

Read the actual source boundary audit first: [ldgf-c03-early-window.md](../../../docs/research/ldgf-c03-early-window.md).
This is a **fail-closed, offline inventory**, not a second Presenter, not a replacement for Layer admission, and not a simulation of real generated-frame display.

Run from repository root:

```sh
python3 tools/offline/c03/test_eligibility.py -v
python3 tools/offline/c03/eligibility.py tools/offline/c03/current-paths.jsonl
```

The two cases encode the source-review conclusions:
- `f7-after-present-clone`: **blocked**. Its source Present has returned before the clone is ready; a later Acquire cannot authorize it.
- `historical-early-provider`: **unknown**, not successful. An earlier provider callback exists, but complete F7 scene identity, real Layer binding and fence/window evidence have not been demonstrated.

All identity numbers in `current-paths.jsonl` are **illustrative C02-style placeholders**, not captured game telemetry. The source call ordering and admitted/unobserved evidence reflect the C03 code review; these are not runtime measurements. A positive synthetic unit fixture is deliberately labelled `hypothetical_only`. Even the `review_ready_not_authorized` result never authorizes native Submit.

Each manifest requires two adjacent independently identified source receipts; identical session/build/device/epoch/Host generation, distinct slots and serials; exact Layer-issued swapchain ticket bound to both source serials; explicit provenance for color before HUD, same-frame overlay, matched depth, calibrated camera and dynamic model motion; GPU copy completion, queue ownership and two leases; and positive overlap of readiness, submission and the owning window. Missing evidence is reported as `unobserved` instead of being inferred false from incomplete logs. Known contradiction is `blocked`.

## M follow-up: evidence before implementation

1. **First unblocker:** establish the true pre-HUD scene color and separate same-frame overlay content identity at a producer callback before actual native window close. A backbuffer candidate / successful `StretchRect` enqueue alone is insufficient.
2. Bind the **two** F7 source receipts to the exact native Layer registration, device, swapchain generation, image index and Acquire ID at the owner boundary. Do not create ticket identities in Host or retrospectively assign a later ticket.
3. Reuse existing C01 L1/L2 leases: acquire producer copy fence, full consumer queue ownership, per-clone Layer release and final read fence. Reset, failed Present, and reconstruction close old identities; never infer resource return from Present alone.
4. Only if the first three claims are supported in the same timeline, integrate the earliest real submission opportunity and add native display telemetry. Otherwise keep native presentation and **do not request an install or game test**.

The historical early-provider callback is only a candidate; the current post-Present clone cannot meet the time requirement. If early source semantics prove impossible, develop a separate **bounded delayed-present** design with independently retained source color/UI/motion/depth and an explicit source-frame-to-output ordering contract, rather than relabeling a stale clone with the next Acquire.

**M owns runtime, public ABI, packaging and Presenter; S continues only independent offline comparison.** The main/release branches and the existing CI-verified streamer are unchanged.

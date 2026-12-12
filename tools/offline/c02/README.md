# C02 exact-window replay

Run from the repository root:

    python3 tools/offline/c02/replay.py tools/offline/c02/windows.jsonl

Each JSON line is one independently scoped synthetic session. In this model the only provider owns both boundaries; the acquire and native_present records carry that boundary's source receipt directly. No wildcard swapchain resolution is performed. All Submit, Present, release and GPU events in this file are synthetic. The actual C01 GPU regression remains a separate CI job.

S mapping: scope = [session, build, device, source epoch, Host generation]. sources contains previous and current [serial, Snapshot slot, stage UID, primary Present UID], matching the C01 4→5 sample. owner = [Converter slot, slot incarnation, independent clone ID, copy fence ID]. Each ticket = [registration, device, exact swapchain, swapchain generation, image index, acquire ID, native frame]. A decide event carries the queried ticket and the scene source pair. The scene pair in the positive fixture represents already verified same-frame color/UI inputs. last_gpu_read denotes completion on all consuming queues for this exact lease. Output columns are case, admission decision, simulated Submit, simulated generated Present, release, final read, recycled. Visible output is unobserved throughout.

## Where the actual Host path stops

Capture::afterPresent requires successful primary Present and promotes the pending source to CopyPending. Only dual-fenced ready snapshots reach pairReady and converter.submit. On later primary AfterPresent calls the Host polls the converter, submits the independent clone, then polls its fence. This ordering places clone readiness strictly after the source's own Host Present returned. Waiting inside the source Present would prevent those callbacks. A later Acquire cannot establish ownership of that old source. The runtime emits LDGF_C02_WINDOW when it actually takes a completed clone: source_present_uid and clone_poll_present_uid identify the two Host events, with source_present_returned and explicit unattempted submission. It leaves native_boundary unobserved: a returned D3D9 Present cannot identify an exact native swapchain window.

The real Layer has no C02 authoritative association for both source receipts at its exact swapchain boundary in this build. The device-wide optional C01 ticket query is diagnostic and cannot fill that gap. The positive replay establishes what a usable window would require; this Host entry point cannot provide one. Continue original presentation and reclaim the unused clone after copy completion. A different producer scheduling design would need to prove source/scene readiness before the owning Layer closes its window. Retaining old color/UI for delayed presentation is a separate design.

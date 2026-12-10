"""Fail-closed acceptance of the research Host native-DXVK async color pilot.

Only tests log identity/lifetime accounting. A passing report does NOT verify
actual world/UI source provenance, native depth or FSR3 frame generation.
"""
import argparse
import json
from pathlib import Path

TOTAL = 24
SLOTS = 3


def read_events(raw: str):
    events = []
    kinds = {
        "LDGF_ASYNC_COLOR": "frame",
        "LDGF_ASYNC_COLOR_CONFIG": "config",
        "LDGF_ASYNC_COLOR_WARMUP": "warmup",
        "LDGF_ASYNC_COLOR_CPU": "cpu",
        "LDGF_ASYNC_COLOR_LOCK": "lock",
        "LDGF_ASYNC_COLOR_ABORT": "abort",
        "LDGF_ASYNC_COLOR_PRESENT_REFUSED": "present_refused",
        "LDGF_ASYNC_COLOR_SUMMARY": "summary",
        "LDGF_ASYNC_COLOR_STOP": "stop",
        "LDGF_ASYNC_COLOR_REFUSED": "refused",
    }
    for line in raw.splitlines():
        parts = line.strip().split()
        if not parts or parts[0] not in kinds:
            continue
        attrs = {}
        for word in parts[1:]:
            if "=" not in word:
                continue
            key, value = word.split("=", 1)
            try:
                attrs[key] = int(value, 0) if value.startswith("0x") else int(value)
            except ValueError:
                attrs[key] = value
        events.append((kinds[parts[0]], attrs))
    return events


def verify(raw: str):
    events = read_events(raw)
    errors = []
    frames = [a for k, a in events if k == "frame"]
    configs = [a for k, a in events if k == "config"]
    warmups = [a for k, a in events if k == "warmup"]
    cpu = [a for k, a in events if k == "cpu"]
    locks = [a for k, a in events if k == "lock"]
    summaries = [a for k, a in events if k == "summary"]
    stopped = [a for k, a in events if k == "stop"]
    refused = [a for k, a in events if k == "refused"]
    aborted = [a for k, a in events if k == "abort"]
    present_refused = [a for k, a in events if k == "present_refused"]
    if len(configs) != 1 or (
        configs and (configs[0].get("compiled") != 1
                     or configs[0].get("enabled") != 1
                     or configs[0].get("slots") != SLOTS
                     or configs[0].get("max_observations") != TOTAL
                     or configs[0].get("sync_depth") != 0
                     or configs[0].get("marker_retire") not in (0, 1)
                     or configs[0].get("fast_marker") not in (0, 1)
                     or configs[0].get("observed_warmup") not in (0, 6)
                     or (configs[0].get("fast_marker") == 1
                         and configs[0].get("marker_retire") != 1)
                     or configs[0].get("sdk_dispatch") != 0)
    ):
        errors.append("missing/inactive/mismatched experimental Host runtime opt-in")
    warmup_count = configs[0].get("observed_warmup") if len(configs) == 1 else None
    if warmup_count is not None and len(warmups) != warmup_count:
        errors.append("missing or unexpected successful original Present warmup receipts")
    last_warm_uid = None
    for index, w in enumerate(warmups, 1):
        uid = w.get("present_uid")
        if (w.get("frame") != index or w.get("physical_present") != index
                or w.get("observed") != 1 or w.get("gpu_borrowed") != 0
                or w.get("sdk_dispatch") != 0
                or not isinstance(uid, int) or uid <= 0
                or (last_warm_uid is not None and uid <= last_warm_uid)):
            errors.append("warmup Present was unordered, unpaired or claimed GPU ownership")
        last_warm_uid = uid
    if refused:
        errors.append("capture refused")
    if aborted:
        errors.append("capture aborted before retirement or admission completion")
    if present_refused:
        errors.append("failed or unordered native Present")
    if len(frames) != TOTAL:
        errors.append(f"expected {TOTAL} observed Present frames, got {len(frames)}")
    if len(summaries) != 1:
        errors.append("expected one complete retirement summary")
    fields = (
        "source_flush_us", "copy_lock_us", "copy_submit_us",
        "return_flush_us", "marker_lock_us", "marker_submit_us",
        "dxvk_busy_query_us", "poll_cpu_us"
    )
    if len(cpu) != 1 or cpu[0].get("gpu_duration_measured") != 0:
        errors.append("missing or invalid bounded CPU stage timing receipt")
    elif (cpu[0].get("captures") is None or
          not all(isinstance(cpu[0].get(k), int) and cpu[0][k] >= 0 for k in fields)):
        errors.append("invalid DXVK CPU stage timing fields")
    if stopped and any(a.get("quarantine") != 0 for a in stopped):
        errors.append("unretired resources quarantined at Reset/Destroy")
    device = generation = previous_uid = previous_frame = None
    count_capture = count_drop = 0
    previous_retired = 0
    for a in frames:
        if device is None:
            device, generation = a.get("device"), a.get("generation")
        if a.get("device") != device or a.get("generation") != generation:
            errors.append("mixed device/generation in single acceptance log")
        frame = a.get("frame")
        uid = a.get("present_uid")
        if not isinstance(frame, int) or frame <= 0:
            errors.append("invalid frame ordinal")
        if previous_frame is None and frame != 1:
            errors.append("first admitted source must have capture ordinal 1")
        if previous_frame is not None and frame != previous_frame + 1:
            errors.append("frame ordinal gap/regression")
        if (not isinstance(frame, int) or warmup_count is None
                or a.get("physical_present") != frame + warmup_count):
            errors.append("physical Present and source-capture ordinals disagree")
        if previous_frame is None and warmup_count and (
                not isinstance(uid, int) or last_warm_uid is None
                or uid <= last_warm_uid):
            errors.append("first GPU source was not later than six real Presents")
        if not isinstance(uid, int) or uid <= 0:
            errors.append("invalid Present UID")
        if previous_uid is not None and (not isinstance(uid, int) or uid <= previous_uid):
            errors.append("Present UID gap/regression")
        previous_frame, previous_uid = frame, uid
        state = a.get("state")
        if state == 1:
            count_capture += 1
        elif state == 2:
            count_drop += 1
        else:
            errors.append(f"invalid frame admission state {state!r}")
        copied, retired, dropped, outstanding = (
            a.get("copied"), a.get("retired"), a.get("dropped"),
            a.get("outstanding"))
        if copied != count_capture or dropped != count_drop:
            errors.append("copy/drop count inconsistent with observed frames")
        if not isinstance(retired, int) or retired < previous_retired or retired > count_capture:
            errors.append("GPU retirement count invalid")
        else:
            previous_retired = retired
        if not isinstance(outstanding, int) or not 0 <= outstanding <= SLOTS:
            errors.append("private GPU owner count exceeded three slots")
        elif isinstance(retired, int) and outstanding != count_capture - retired:
            errors.append("in-flight owner count differs from copy-retirement ledger")
        if state == 2 and outstanding != SLOTS:
            errors.append("backpressure drop without three occupied private slots")
        if a.get("source_preui_verified") != 0 or a.get("depth_verified") != 0:
            errors.append("unverified world/depth authority was claimed")
        if a.get("sdk_dispatch") != 0:
            errors.append("FSR3 dispatch must remain disabled")
    if any(w.get("device") != device or w.get("generation") != generation
           for w in warmups):
        errors.append("warmup and GPU capture device/generation identities disagree")
    if cpu and (cpu[0].get("device") != device or
                cpu[0].get("generation") != generation or
                cpu[0].get("captures") != count_capture or
                cpu[0].get("sdk_dispatch") != 0):
        errors.append("CPU timing receipt device/capture identity invalid")
    if cpu:
        sample = cpu[0]
        count = sample.get("copy_lock_samples")
        fields = ("copy_lock_first_us", "copy_lock_rest_us",
                  "copy_lock_p50_us", "copy_lock_p95_us", "copy_lock_max_us")
        valid = (
            isinstance(count, int) and not isinstance(count, bool)
            and count == count_capture
            and all(isinstance(sample.get(k), int) and sample[k] >= 0
                    for k in fields)
            and isinstance(sample.get("copy_lock_slow1ms"), int)
            and 0 <= sample["copy_lock_slow1ms"] <= count_capture
        )
        if valid:
            total = sample["copy_lock_us"]
            first = sample["copy_lock_first_us"]
            rest = sample["copy_lock_rest_us"]
            valid = (
                first <= sample["copy_lock_max_us"] <= total
                and sample["copy_lock_p50_us"] <= sample["copy_lock_p95_us"]
                <= sample["copy_lock_max_us"]
                and abs(first + rest - total) <= 1
                and ((sample["copy_lock_max_us"] >= 1000)
                     == (sample["copy_lock_slow1ms"] > 0))
            )
        if not valid:
            errors.append("copy-lock sample distribution or first-frame receipt invalid")
    # The lock histogram is not a generic average; each sampled lock
    # belongs to one specific captured Present, COM source identity and
    # GPU-owner backlog. Match every observation to the captured frame.
    captures = [(x["frame"], x["present_uid"], x.get("outstanding"))
                for x in frames
                if x.get("state") == 1 and
                isinstance(x.get("frame"), int) and
                isinstance(x.get("present_uid"), int)]
    if len(locks) != count_capture:
        errors.append("missing or duplicate frame-specific queue-lock observations")
    elif cpu:
        total_ns = 0
        durations = []
        for index, (lock, expected) in enumerate(zip(locks, captures), start=1):
            ns = lock.get("elapsed_ns")
            if (lock.get("capture_index") != index or
                    (lock.get("frame"), lock.get("present_uid")) != expected[:2] or
                    lock.get("other_owners") != expected[2] - 1 or
                    lock.get("device") != device or
                    lock.get("generation") != generation or
                    not isinstance(ns, int) or ns < 0 or
                    lock.get("gpu_duration_measured") != 0 or
                    lock.get("sdk_dispatch") != 0 or
                    not isinstance(lock.get("slot"), int) or
                    not 0 <= lock["slot"] < SLOTS or
                    not isinstance(lock.get("other_owners"), int) or
                    not 0 <= lock["other_owners"] < SLOTS):
                errors.append("copy-lock observation identity, provenance or owner backlog invalid")
            else:
                total_ns += ns
                durations.append(ns)
        if len(durations) == count_capture and durations:
            ordered = sorted(durations)
            def pct(p):
                return ordered[(len(ordered) * p + 99) // 100 - 1] // 1000
            ref = cpu[0]
            if (abs(total_ns // 1000 - ref["copy_lock_us"]) > 1 or
                    abs(durations[0] // 1000 - ref["copy_lock_first_us"]) > 1 or
                    ref["copy_lock_max_us"] != max(durations) // 1000 or
                    ref["copy_lock_p50_us"] != pct(50) or
                    ref["copy_lock_p95_us"] != pct(95) or
                    ref["copy_lock_slow1ms"] != sum(ns >= 1000000 for ns in durations)):
                errors.append("individual lock costs inconsistent with aggregate CPU histogram")
    if cpu and configs:
        busy_calls = cpu[0].get("dxvk_busy_query_calls")
        fast = configs[0].get("fast_marker") == 1
        if (not isinstance(busy_calls, int)
                or (fast and (busy_calls != 0
                              or cpu[0].get("dxvk_busy_query_us") != 0))
                or (not fast and busy_calls < count_capture)
                or (isinstance(cpu[0].get("poll_cpu_us"), int)
                    and isinstance(cpu[0].get("dxvk_busy_query_us"), int)
                    and cpu[0]["poll_cpu_us"] < cpu[0]["dxvk_busy_query_us"])):
            errors.append("DXVK busy-query CPU counter or fast-path proof invalid")
    if summaries:
        s = summaries[0]
        if s.get("device") != device or s.get("generation") != generation:
            errors.append("summary device/generation mismatch")
        if (s.get("captured") != count_capture or s.get("dropped") != count_drop
                or s.get("retired") != count_capture
                or s.get("outstanding") != 0 or s.get("sdk_dispatch") != 0
                or s.get("source_qualified") != 0):
            errors.append("final resource retirement/semantic proof invalid")
        if (not configs or s.get("marker_retire") != configs[0].get("marker_retire")
                or s.get("fast_marker") != configs[0].get("fast_marker")
                or not isinstance(s.get("retired_while_dxvk_busy"), int)
                or not 0 <= s.get("retired_while_dxvk_busy") <= count_capture):
            errors.append("return-marker retirement mode or busy counter invalid")
        if (not configs or not isinstance(s.get("busy_probe_skipped"), int)
                or s.get("busy_probe_skipped") != (
                    count_capture if configs[0].get("fast_marker") == 1 else 0)
                or (configs[0].get("fast_marker") == 1
                    and s.get("retired_while_dxvk_busy") != 0)):
            errors.append("DXVK busy-query skip proof invalid")
    if count_capture + count_drop != TOTAL:
        errors.append("not all Presents were accounted for")
    if count_capture < 6:
        errors.append("insufficient GPU copy evidence for rolling acceptance")
    return {
        "result": "PASS" if not errors else "FAIL",
        "observed": len(frames),
        "captured": count_capture,
        "dropped": count_drop,
        "fully_retired": bool(summaries) and not errors,
        "native_source_provenance_verified": False,
        "fsr3_dispatch": False,
        "errors": list(dict.fromkeys(errors)),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host_log", type=Path)
    args = parser.parse_args()
    result = verify(args.host_log.read_text(encoding="utf-8", errors="replace"))
    print(json.dumps(result, ensure_ascii=False, sort_keys=True, indent=2))
    if result["result"] != "PASS":
        raise SystemExit(1)


if __name__ == "__main__":
    main()

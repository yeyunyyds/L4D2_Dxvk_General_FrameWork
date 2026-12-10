import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from analyze_ldgf_async_color import verify


def complete_log(dropped_at=4, fast_marker=False, observed_warmup=False):
    lines = [
        "LDGF_ASYNC_COLOR_CONFIG compiled=1 enabled=1 slots=3 "
        "max_observations=24 sync_depth=0 marker_retire={0} fast_marker={0} "
        "observed_warmup={1} sdk_dispatch=0".format(
            int(fast_marker), 6 if observed_warmup else 0
        )
    ]
    if observed_warmup:
        for frame in range(1, 7):
            lines.append(
                "LDGF_ASYNC_COLOR_WARMUP device=1 generation=2 "
                "frame={0} physical_present={0} present_uid={1} "
                "observed=1 gpu_borrowed=0 sdk_dispatch=0".format(frame, 100 + frame)
            )
    offset = 6 if observed_warmup else 0
    copied = skipped = 0
    captured_frames = []
    for frame in range(1, 25):
        state = 2 if frame == dropped_at else 1
        if state == 2:
            skipped += 1
        else:
            copied += 1
        # Mock some overlapping GPU work while maintaining <=3 owners.
        retired = (0 if dropped_at == 4 and frame <= 4
                   else max(0, copied - 2))
        outstanding = copied - retired
        if state == 1:
            captured_frames.append((frame, 100 + frame + offset, outstanding))
        lines.append(
            "LDGF_ASYNC_COLOR device=1 generation=2 frame={0} physical_present={7} "
            "present_uid={1} state={2} copied={3} retired={4} dropped={5} "
            "outstanding={6} source_preui_verified=0 depth_verified=0 sdk_dispatch=0".format(
                frame, 100 + frame + offset, state, copied, retired, skipped,
                outstanding, frame + offset
            )
        )
    # Exact bounded 23- or 24-copy fixture. P50=3us, P95=6us,
    # max=7us; the first lock costs 5us. One full extra frame adds 3us.
    lock_us = [5] + [3] * 12 + [4] * 4 + [5] * 4 + [6, 7]
    if copied == 24:
        lock_us.insert(2, 3)
    assert len(lock_us) == copied
    total = sum(lock_us)
    lines.append(
        "LDGF_ASYNC_COLOR_CPU device=1 generation=2 captures={0} "
        "source_flush_us=130 copy_lock_us={3} copy_submit_us=80 "
        "return_flush_us=135 marker_lock_us=86 marker_submit_us=75 "
        "dxvk_busy_query_us={1} dxvk_busy_query_calls={2} "
        "poll_cpu_us=500 copy_lock_samples={0} copy_lock_first_us=5 "
        "copy_lock_rest_us={4} copy_lock_p50_us=3 copy_lock_p95_us=6 "
        "copy_lock_max_us=7 copy_lock_slow1ms=0 "
        "gpu_duration_measured=0 sdk_dispatch=0".format(
            copied, 0 if fast_marker else 190, 0 if fast_marker else copied,
            total, total - 5
        )
    )
    for index, ((frame, uid, outstanding), duration) in enumerate(
            zip(captured_frames, lock_us), start=1):
        lines.append(
            "LDGF_ASYNC_COLOR_LOCK device=1 generation=2 "
            "capture_index={0} frame={1} present_uid={2} slot={3} "
            "other_owners={4} elapsed_ns={5} "
            "gpu_duration_measured=0 sdk_dispatch=0".format(
                index, frame, uid, (index - 1) % 3,
                outstanding - 1, duration * 1000
            )
        )
    lines.append(
        "LDGF_ASYNC_COLOR_SUMMARY device=1 generation=2 "
        "captured={0} dropped={1} retired={0} outstanding=0 "
        "marker_retire={2} fast_marker={2} busy_probe_skipped={3} "
        "retired_while_dxvk_busy=0 source_qualified=0 sdk_dispatch=0".format(
            copied, skipped, int(fast_marker), copied if fast_marker else 0
        )
    )
    return "\n".join(lines)


class AsyncColorAcceptance(unittest.TestCase):
    def test_complete_with_drop(self):
        result = verify(complete_log())
        self.assertEqual(result["result"], "PASS", result["errors"])
        self.assertEqual((result["captured"], result["dropped"]), (23, 1))
        self.assertFalse(result["native_source_provenance_verified"])

    def test_complete_without_drop(self):
        self.assertEqual(verify(complete_log(dropped_at=-1))["result"], "PASS")

    def test_six_existing_presents_precede_first_gpu_copy(self):
        raw = complete_log(dropped_at=-1, fast_marker=True, observed_warmup=True)
        self.assertEqual(verify(raw)["result"], "PASS", verify(raw)["errors"])
        self.assertEqual(verify(raw.replace("observed_warmup=6", "observed_warmup=0"))["result"], "FAIL")
        self.assertEqual(verify(raw.replace("physical_present=7 present_uid=107",
                                            "physical_present=6 present_uid=107"))["result"], "FAIL")
        self.assertEqual(verify(raw.replace("gpu_borrowed=0", "gpu_borrowed=1", 1))["result"], "FAIL")
        self.assertEqual(verify(raw.replace("present_uid=107 state=1",
                                            "present_uid=106 state=1", 1))["result"], "FAIL")
        self.assertEqual(verify("\n".join(
            line for line in raw.splitlines()
            if not ("LDGF_ASYNC_COLOR_WARMUP" in line and "frame=3 " in line)
        ))["result"], "FAIL")

    def test_missing_or_disabled_config(self):
        raw = complete_log()
        self.assertEqual(verify("\n".join(raw.splitlines()[1:]))["result"], "FAIL")
        self.assertEqual(verify(raw.replace("enabled=1", "enabled=0"))["result"], "FAIL")

    def test_fast_marker_requires_exact_probe_skip_count(self):
        raw = complete_log(fast_marker=True)
        self.assertEqual(verify(raw)["result"], "PASS", verify(raw)["errors"])
        self.assertEqual(
            verify(raw.replace("busy_probe_skipped=23", "busy_probe_skipped=22"))["result"],
            "FAIL",
        )
        self.assertEqual(
            verify(raw.replace("fast_marker=1", "fast_marker=0", 1))["result"],
            "FAIL",
        )
        self.assertEqual(
            verify(raw.replace("retired_while_dxvk_busy=0", "retired_while_dxvk_busy=1"))["result"],
            "FAIL",
        )

    def test_invalid_marker_retire_receipt(self):
        raw = complete_log()
        self.assertEqual(verify(raw.replace("marker_retire=0", "marker_retire=1", 1))["result"], "FAIL")
        self.assertEqual(verify(raw.replace("retired_while_dxvk_busy=0", "retired_while_dxvk_busy=30"))["result"], "FAIL")

    def test_copy_lock_long_tail_receipt(self):
        base = complete_log()
        self.assertEqual(verify(base)["result"], "PASS", verify(base)["errors"])
        cases = (
            base.replace("copy_lock_samples=23", "copy_lock_samples=22"),
            base.replace("copy_lock_rest_us=85", "copy_lock_rest_us=1"),
            base.replace("copy_lock_p95_us=6", "copy_lock_p95_us=10"),
            base.replace("copy_lock_max_us=7", "copy_lock_max_us=9000"),
            base.replace("copy_lock_slow1ms=0", "copy_lock_slow1ms=1"),
        )
        for bad in cases:
            self.assertEqual(verify(bad)["result"], "FAIL", bad)

    def test_exact_per_frame_lock_identity_and_backlog(self):
        base = complete_log()
        self.assertEqual(verify(base)["result"], "PASS", verify(base)["errors"])
        cases = (
            base.replace("capture_index=1 frame=1", "capture_index=2 frame=1"),
            base.replace("capture_index=1 frame=1", "capture_index=1 frame=2"),
            base.replace("slot=0 other_owners=0 elapsed_ns=5000",
                         "slot=3 other_owners=0 elapsed_ns=5000"),
            base.replace("slot=0 other_owners=0 elapsed_ns=5000",
                         "slot=0 other_owners=3 elapsed_ns=5000"),
            base.replace("slot=0 other_owners=0 elapsed_ns=5000",
                         "slot=0 other_owners=1 elapsed_ns=5000"),
            base.replace("slot=0 other_owners=0 elapsed_ns=5000",
                         "slot=0 other_owners=0 elapsed_ns=5000000"),
            base.replace("present_uid=101 slot=0",
                         "present_uid=102 slot=0"),
        )
        for bad in cases:
            self.assertEqual(verify(bad)["result"], "FAIL", bad)
        self.assertEqual(verify("\n".join(
            line for line in base.splitlines()
            if "LDGF_ASYNC_COLOR_LOCK" not in line
            or "capture_index=5 " not in line
        ))["result"], "FAIL")

    def test_no_busy_query_fast_contract(self):
        raw = complete_log(fast_marker=True)
        self.assertEqual(verify(raw)["result"], "PASS", verify(raw)["errors"])
        self.assertEqual(verify(
            raw.replace("dxvk_busy_query_calls=0", "dxvk_busy_query_calls=1")
        )["result"], "FAIL")
        self.assertEqual(verify(
            raw.replace("dxvk_busy_query_us=0", "dxvk_busy_query_us=1")
        )["result"], "FAIL")
        self.assertEqual(verify(
            complete_log().replace("dxvk_busy_query_calls=23",
                                   "dxvk_busy_query_calls=22")
        )["result"], "FAIL")

    def test_cpu_stage_receipt(self):
        raw = complete_log()
        self.assertEqual(
            verify(raw.replace("copy_lock_us=90", "copy_lock_us=-1"))["result"],
            "FAIL",
        )
        self.assertEqual(
            verify(raw.replace("gpu_duration_measured=0", "gpu_duration_measured=1"))["result"],
            "FAIL",
        )
        self.assertEqual(
            verify("\n".join(
                line for line in raw.splitlines()
                if not line.startswith("LDGF_ASYNC_COLOR_CPU")
            ))["result"], "FAIL"
        )

    def test_missing_summary(self):
        self.assertEqual(verify("\n".join(complete_log().splitlines()[:-1]))["result"], "FAIL")

    def test_duplicate_uid(self):
        raw = complete_log().replace("present_uid=102", "present_uid=101")
        self.assertEqual(verify(raw)["result"], "FAIL")

    def test_frame_gap(self):
        self.assertEqual(verify(complete_log().replace("frame=10 ", "frame=12 "))["result"], "FAIL")

    def test_invalid_drop_without_capacity(self):
        raw = complete_log().replace("state=2 copied=3 retired=0 dropped=1 outstanding=3",
                                     "state=2 copied=3 retired=1 dropped=1 outstanding=2")
        self.assertEqual(verify(raw)["result"], "FAIL")

    def test_quarantine(self):
        raw = complete_log() + "\nLDGF_ASYNC_COLOR_STOP quarantine=1"
        self.assertEqual(verify(raw)["result"], "FAIL")

    def test_false_sdk_proof(self):
        self.assertEqual(verify(complete_log().replace("sdk_dispatch=0", "sdk_dispatch=1", 1))["result"], "FAIL")
        self.assertEqual(verify(complete_log().replace("source_qualified=0", "source_qualified=1"))["result"], "FAIL")

    def test_false_source_provenance(self):
        self.assertEqual(verify(complete_log().replace("depth_verified=0", "depth_verified=1", 1))["result"], "FAIL")

    def test_failed_present_and_abort(self):
        raw = complete_log()
        self.assertEqual(verify(raw + "\nLDGF_ASYNC_COLOR_PRESENT_REFUSED present_uid=109 hr=1")["result"], "FAIL")
        self.assertEqual(verify(raw + "\nLDGF_ASYNC_COLOR_ABORT outstanding=0")["result"], "FAIL")

    def test_exclusive_sync_depth_gate(self):
        self.assertEqual(
            verify(complete_log().replace("sync_depth=0", "sync_depth=1"))["result"],
            "FAIL",
        )

    def test_retirement_inconsistent(self):
        self.assertEqual(verify(complete_log().replace("outstanding=2", "outstanding=9", 1))["result"], "FAIL")


if __name__ == "__main__":
    unittest.main()

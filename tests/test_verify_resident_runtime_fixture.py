import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "scripts"))
from verify_resident_runtime_fixture import events, verify, verify_validation_layer


class ResidentRuntimeLogTests(unittest.TestCase):
    def test_mixed_dxvk_stdout_and_native_events(self):
        with tempfile.TemporaryDirectory() as temp:
            p = pathlib.Path(temp) / "capture.jsonl"
            p.write_text(
                "info: DXVK adapter selected\n"
                "warn: D3D9 informational message\n"
                '{"event":"fixture_present","frame":1}\n'
                "DEBUG | LAYER: dynamic library loaded\n"
                '{"event":"completed","frames":8}\n',
                encoding="utf-8",
            )
            self.assertEqual(
                [row["event"] for row in events(p)],
                ["fixture_present", "completed"],
            )

    def test_malformed_structured_event_fails(self):
        with tempfile.TemporaryDirectory() as temp:
            p = pathlib.Path(temp) / "capture.jsonl"
            p.write_text('info: adapter\n{"event":"completed"\n', encoding="utf-8")
            with self.assertRaisesRegex(AssertionError, "malformed fixture JSON"):
                events(p)

    def test_non_event_json_object_fails(self):
        with tempfile.TemporaryDirectory() as temp:
            p = pathlib.Path(temp) / "capture.jsonl"
            p.write_text('{"foo":"bar"}\n', encoding="utf-8")
            with self.assertRaisesRegex(AssertionError, "missing fixture event"):
                events(p)

    def test_khronos_layer_loader_observation_in_mixed_stdout(self):
        verify_validation_layer(
            "DEBUG | LAYER: Unloading layer library libVkLayer_khronos_validation.so",
            "DXVK info",
        )
        verify_validation_layer(
            "", 'Insert instance layer "VK_LAYER_KHRONOS_validation"'
        )

    def test_missing_layer_observation_fails_closed(self):
        with self.assertRaisesRegex(AssertionError, "validation activation not observed"):
            verify_validation_layer("info: DXVK", "info: Vulkan initialized")

    def test_vulkan_validation_errors_fail_in_either_stream(self):
        with self.assertRaisesRegex(AssertionError, "Vulkan validation error"):
            verify_validation_layer(
                "DEBUG | LAYER: Unloading layer library libVkLayer_khronos_validation.so"
                "\\nValidation Error: invalid image layout", ""
            )
        with self.assertRaisesRegex(AssertionError, "Vulkan validation error"):
            verify_validation_layer(
                "", 'Insert instance layer "VK_LAYER_KHRONOS_validation"'
                "\\nVUID-VkImageLayout-00001"
            )

    def test_missing_completion_not_accepted(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            (root / "capture.jsonl").write_text(
                'info: adapter\n{"event":"fixture_present","frame":1}\n',
                encoding="utf-8",
            )
            with self.assertRaisesRegex(AssertionError, "fixture did not complete"):
                verify(root, False)


if __name__ == "__main__":
    unittest.main()

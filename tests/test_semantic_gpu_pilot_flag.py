"""Prevent silently breaking the opt-in D3D9 GPU scene pilot flag.

This only tests activation syntax; it does not certify GPU readiness or HUD phase.
"""
from pathlib import Path
import unittest

HEADER = Path(__file__).resolve().parents[1] / "integration/semantic/semantic_host.h"


class SemanticGpuPilotFlagTests(unittest.TestCase):
    def test_wide_null_terminator_is_single_escape(self):
        source = HEADER.read_text(encoding="utf-8")
        valid = "v[1]==L'" + chr(92) + "0'"
        invalid = "v[1]==L'" + chr(92) * 2 + "0'"
        self.assertIn(valid, source)
        self.assertNotIn(invalid, source)

    def test_pilot_is_still_explicit_opt_in(self):
        source = HEADER.read_text(encoding="utf-8")
        self.assertIn('LDGF_SEMANTIC_GPU_SCENE_PILOT', source)
        self.assertIn("return n==1&&v[0]==L'1'", source)
        self.assertIn("if(b.pilotAttempted||!gpuPilotEnabled()", source)


if __name__ == "__main__":
    unittest.main()

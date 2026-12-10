import pathlib,sys,unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/"scripts"))
from route_semantic_ci import MODULES,select
class Router(unittest.TestCase):
    def test_core(self):
        self.assertEqual(select(["shaders/semantic_camera_core.comp",".github/workflows/source-semantic-fg.yml"]),{"core","host"})
    def test_host(self):
        self.assertEqual(select(["tools/host_extension/host.cpp"]),{"host"})
    def test_actual_host_dxvk_verification_routes_to_host(self):
        for filename in (
            "scripts/analyze_ldgf_async_color.py",
            "scripts/verify_host_async_dxvk.py",
            "tests/test_analyze_ldgf_async_color.py",
        ):
            self.assertEqual(select([filename]), {"host"}, filename)
    def test_wire(self):
        self.assertEqual(select(["integration/host_extension/diagnostic_wire.h"]),{"host","observer","native"})
        self.assertEqual(select(["integration/host_extension/view_correlator.h"]),{"host","observer","native"})
    def test_benchmark(self):
        self.assertEqual(select(["tools/semantic_depth_ablation.cpp"]),{"benchmark"})
    def test_shared(self):
        self.assertEqual(select(["tools/semantic_vulkan_fixture.h"]),{"core","interval","replay","benchmark"})
    def test_manual_and_unknown(self):
        self.assertEqual(select([],True),set(MODULES))
        self.assertEqual(select(["new_dependency.h"]),set(MODULES))
        self.assertEqual(select([".github/workflows/source-semantic-fg.yml"]),set(MODULES))
    def test_geometry_submission(self):
        # Leaf adapter is not included in any Host, Observer, or Resident binary.
        self.assertEqual(select(["integration/semantic/geometry_submission.h",
                                 "tests/semantic_geometry_submission_cases.cpp",
                                 ".github/workflows/source-semantic-fg.yml"]),{"native"})
    def test_native_model_identity(self):
        self.assertEqual(select(["integration/semantic/native_model_identity.h",
                                 "tests/semantic_native_model_identity_cases.cpp"]),{"native"})
    def test_pe_binary_preflight(self):
        self.assertEqual(select(["scripts/native_model_pe_attest.py",
                                 "tests/test_native_model_pe_attest.py"]),{"native"})
    def test_handle_cohort_analyzer(self):
        self.assertEqual(select(["scripts/semantic_handle_cohort.py",
                                 "tests/test_semantic_handle_cohort.py"]),{"native"})
    def test_pixel_effect_gate(self):
        self.assertEqual(select(["scripts/semantic_pixel_gate.py",
                                 "tests/test_semantic_pixel_gate.py"]),{"native"})
    def test_docs(self):
        self.assertEqual(select(["docs/research/example.md"]),set())
if __name__=="__main__":unittest.main()

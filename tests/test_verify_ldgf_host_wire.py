import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"scripts"))
from verify_ldgf_host_wire import audit

Z="native_gpu_executed=0 world_verified=0 prehud_verified=0 depth_pixels_verified=0 sdk_dispatch=0"
def example():
    return "\n".join([
       f"LDGF_HOST_WIRE_CONFIG schema=1 compiled=1 enabled=1 max_samples=64 {Z}",
       "LDGF_HOST event=created device=7 generation=1 uid=1",
       f"LDGF_HOST_WIRE_PRESENT schema=1 origin=host_dispatch device=7 host_generation=1 uid=22 ordinal=1 paired=1 backend_hr=0 {Z}",
       f"LDGF_HOST_WIRE_PRESENT schema=1 origin=host_dispatch device=7 host_generation=1 uid=27 ordinal=2 paired=1 backend_hr=0 {Z}",
       f"LDGF_HOST_WIRE_STOP schema=1 device=7 host_generation=1 observed=2 logged=2 unpaired=0 truncated=0 {Z}",
       "LDGF_HOST event=destroy device=7 generation=1 uid=28"])

class HostOnly(unittest.TestCase):
    def test_consistent_real_callback_log_not_renderer_evidence(self):
        result=audit(example())
        self.assertEqual(result["result"],"PASS",result["errors"])
        self.assertEqual(result["native_present_uids_observed"],2)
        self.assertFalse(result["same_bridge_session_authenticated"])
        self.assertFalse(result["fsr3_dispatch_eligible"])
    def test_fail_closed(self):
        for a,b in [
            ("max_samples=64","max_samples=65"),
            ("uid=27 ordinal=2","uid=22 ordinal=2"),
            ("ordinal=2","ordinal=1"),
            ("paired=1","paired=0"),
            ("backend_hr=0","backend_hr=2"),
            ("observed=2","observed=3"),
            ("sdk_dispatch=0","sdk_dispatch=1"),
            ("event=destroy","event=before_reset"),
            ("truncated=0","truncated=1")]:
            with self.subTest(change=a):
                self.assertEqual(audit(example().replace(a,b,1))["result"],"FAIL")
        self.assertEqual(audit("\n".join(example().splitlines()[:-2]))["result"],"FAIL")

if __name__=="__main__":unittest.main()

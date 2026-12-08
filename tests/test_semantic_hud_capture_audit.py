import pathlib
import sys
import tempfile
import unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/"scripts"))
import semantic_hud_capture_audit as audit

class CaptureAudit(unittest.TestCase):
    def test_metrics(self):
        a=bytes([0,0,0, 0,0,0, 9,9,9, 0,0,0])
        b=bytes([9,0,0, 0,9,0, 9,9,9, 0,0,0])
        c=bytes([9,0,0, 0,0,0, 9,9,9, 2,0,0])
        self.assertEqual(audit.compare(a,b,c,1),dict(pixels=4,candidate_pixels=2,
          exact_current_candidate_pixels=1,residual_candidate_pixels=1,
          outside_candidate_changed_pixels=1,max_candidate_residual_8bit=9))
    def test_pairs_and_rejection(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d)
            def write(name,w,h,pixels):
                (p/name).write_bytes(f"P6\n{w} {h}\n255\n".encode()+pixels)
            write("12-before-ui.ppm",1,1,b"\x00\x00\x00")
            write("12-current.ppm",1,1,b"\xff\x00\x00")
            write("12-generated.ppm",1,1,b"\xff\x00\x00")
            write("13-before-ui.ppm",1,1,b"\x00\x00\x00")
            result=audit.run(p)
            self.assertEqual(len(result["frames"]),1)
            self.assertEqual(len(result["rejected"]),1)
            self.assertFalse(result["authoritative_hud"])
            self.assertFalse(result["full_resolution"])
            self.assertEqual(result["frames"][0]["exact_current_candidate_pixels"],1)
if __name__=="__main__":unittest.main()

import pathlib
import sys
import unittest

sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/"scripts"))
from semantic_studio_asset_join import analyze,model_name

NAME="models/survivors/survivor_gambler.mdl"
CHECKSUM="12ab34cd"
RAW="001a9003"
def evidence(n=1,status="validated_lod0",bones=126):
    return {"schema":1,"log_evidence":{"sha256":"a"*64},
      "models":[{"name":NAME,"checksum":CHECKSUM,
       "observed_bones":bones,"status":status,
       "matches":[{"sha256":["a"*64,"b"*64,"c"*64],
                    "geometry":{"bones":bones}} for _ in range(n)]}]}
def log(name=NAME,handle=RAW,checksum=CHECKSUM,draw_uid=10,pose_uid=11,match=1,kind=0):
    encoded=(name.encode("ascii")+bytes(64-len(name))).hex()
    flags="1" if kind==2 else "0"
    return (
      f"LDGF_STUDIO_DRAW device=2 generation=2 uid={draw_uid} view=91 kind={kind} "
      f"raw={handle} checksum={checksum} bones=126 caller_rva=0006a35d "
      f"client_class=8 model_hex={encoded} stage=studio_candidate\n"
      f"LDGF_POSE_EHANDLE device=2 generation=2 uid={pose_uid} view=91 kind={kind} "
      f"raw={RAW} checksum={CHECKSUM} bones=126 stored=1 "
      f"camera_envelope_associated=1 studio_draw_associated={match}\n"
    )

class AssetJoin(unittest.TestCase):
    def test_unique_candidate_from_same_receipt(self):
        result=analyze(log(),evidence())
        self.assertEqual(result["counters"]["unique_offline_asset_candidate"],1)
        self.assertEqual(result["candidate_models"][0]["single_draw_candidates"],1)
        self.assertEqual(result["candidate_models"][0]["mdl_vvd_vtx_sha256"],["a"*64,"b"*64,"c"*64])
        self.assertFalse(result["native_live_revision_verified"])
        self.assertFalse(result["gpu_motion_verified"])
    def test_absent_model_hex_does_not_guess_from_checksum(self):
        old=log().replace(" model_hex="+(NAME.encode()+bytes(64-len(NAME))).hex(),"")
        result=analyze(old,evidence())
        self.assertEqual(result["counters"]["missing_or_invalid_model_name"],1)
        self.assertEqual(result["candidate_models"],[])
    def test_mismatch_and_replay_rejected(self):
        self.assertEqual(analyze(log(handle="00022003"),evidence())["counters"]["inconsistent_receipt"],1)
        self.assertEqual(analyze(log(draw_uid=15,pose_uid=11),evidence())["counters"]["inconsistent_receipt"],1)
        self.assertEqual(analyze(log(match=0),evidence())["counters"]["not_bound_to_draw"],1)
    def test_ambiguous_mount_and_bones_refused(self):
        self.assertEqual(analyze(log(),evidence(n=2,status="ambiguous"))["counters"]["ambiguous_or_unresolved_asset"],1)
        self.assertEqual(analyze(log(),evidence(bones=55))["counters"]["bone_count_mismatch"],1)
        e=evidence()
        e["models"].append(e["models"][0])
        self.assertEqual(analyze(log(),e)["counters"]["no_unique_model_log_entry"],1)
    def test_no_directory_escape_and_no_nonzero_padding(self):
        name=b"models/a.mdl\0"+b"\x01"+bytes(50)
        self.assertIsNone(model_name(name[:64].hex()))
        self.assertIsNone(model_name(("../a.mdl").encode().ljust(64,b"\0").hex()))
    def test_present_invalidates_unconsumed_draw(self):
        data=log().splitlines()
        interrupted=data[0]+"\nLDGF_HOST event=present device=2 generation=2 uid=10\n"+data[1]+"\n"
        self.assertEqual(analyze(interrupted,evidence())["counters"]["not_bound_to_draw"],1)
    def test_scan_errors_never_count_unique_asset(self):
        e=evidence()
        e["scan_errors"]=[{"file":"broken_dir.vpk","error":"truncated"}]
        result=analyze(log(),e)
        self.assertEqual(result["counters"]["source_scan_incomplete"],1)
        self.assertEqual(result["source_scan_errors"],1)
        self.assertEqual(result["candidate_models"],[])
    def test_unterminated_sixtyfour_byte_name_is_rejected(self):
        self.assertIsNone(model_name(("a"*64).encode("ascii").hex()))
    def test_kind2_count(self):
        result=analyze(log(kind=2),evidence())
        self.assertEqual(result["candidate_models"][0]["direct_array2_candidates"],1)

if __name__=="__main__":
    unittest.main()

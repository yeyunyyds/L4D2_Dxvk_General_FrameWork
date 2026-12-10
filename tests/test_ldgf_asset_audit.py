import pathlib
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "scripts"))
from ldgf_asset_audit import audit, host_model_hints

NAME = "models/infected/hunter.mdl"
CHECKSUM = "12ab34cd"
def host(name=NAME, checksum=CHECKSUM, paired=True):
    encoded = name.encode("ascii").ljust(64, b"\0").hex()
    return (
        f"LDGF_STUDIO_DRAW device=2 generation=2 uid=90 view=8 kind=0 "
        f"raw=00011003 checksum={checksum} bones=127 model_hex={encoded}\n"
        f"LDGF_POSE_EHANDLE device=2 generation=2 uid=91 view=8 kind=0 "
        f"raw=00011003 checksum={checksum} bones=127 stored=1 "
        f"studio_draw_associated={int(paired)} camera_envelope_associated=1\n"
    )
def fake_report(assets, *, errors=None):
    return {
        "schema":1, "scan_errors":errors or [],
        "log_evidence":{"sha256":"f"*64},
        "summary":{"validated_lod0":len(assets)},
        "models":[{
            "name":key[0],"checksum":f"{key[1]:08x}", "observed_bones":bones,
            "status":"validated_lod0",
            "matches":[{
                "sha256":["a"*64,"b"*64,"c"*64],
                "geometry":{"bones":bones}
            }]
        } for key,bones in assets.items()]
    }

class AuditTests(unittest.TestCase):
    def test_only_witnessed_models_are_scanned(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp)
            observed={(NAME,int(CHECKSUM,16)):127,
                      ("models/unrelated.mdl",0x456):44}
            captured=[]
            def run(game,assets,samples,evidence,cache_dir):
                captured.append(assets)
                return fake_report(assets)
            with mock.patch("ldgf_asset_audit.read_log",
                            return_value=(observed,{})), \
                 mock.patch("ldgf_asset_audit.run_assets", side_effect=run):
                r=audit(root,host(),root/"observer.zip")
            self.assertEqual(captured,[{(NAME,int(CHECKSUM,16)):127}])
            self.assertEqual(r["summary"]["host_draw_model_hints"],1)
            self.assertEqual(r["summary"]["models_attempted"],1)
            self.assertEqual(r["summary"]["observer_keys_unseen_in_host"],1)
            self.assertEqual(r["summary"]["unique_candidate_models"],1)
            self.assertFalse(r["summary"]["loaded_game_asset_revision_verified"])
    def test_source_scan_error_does_not_certify_offline_candidate(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp)
            observed={(NAME,int(CHECKSUM,16)):127}
            with mock.patch("ldgf_asset_audit.read_log",
                            return_value=(observed,{})), \
                 mock.patch("ldgf_asset_audit.run_assets",
                            return_value=fake_report(observed,errors=[{"file":"bad.vpk"}])):
                r=audit(root,host(),root/"observer.zip")
            self.assertEqual(r["summary"]["source_scan_errors"],1)
            self.assertEqual(r["summary"]["unique_candidate_models"],0)
            self.assertEqual(r["join"]["counters"]["source_scan_incomplete"],1)
    def test_missing_witness_never_scans_unrelated_assets(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp)
            observed={(NAME,int(CHECKSUM,16)):127}
            with mock.patch("ldgf_asset_audit.read_log",
                            return_value=(observed,{})), \
                 mock.patch("ldgf_asset_audit.run_assets") as run:
                r=audit(root,host(name="models/unknown.mdl"),root/"observer.zip")
            run.assert_not_called()
            self.assertEqual(r["summary"]["models_attempted"],0)
            self.assertEqual(r["summary"]["host_keys_missing_observer_resources"],1)
            self.assertEqual(r["summary"]["unique_candidate_models"],0)
    def test_unsupported_mdl_version_summarized_but_not_accepted(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp)
            observed={(NAME,int(CHECKSUM,16)):127}
            broken=fake_report(observed)
            broken["models"][0]["status"]="unresolved"
            broken["models"][0]["matches"]=[]
            broken["models"][0]["attempts"]=[
                {"source":"mod.vpk","error":"unsupported MDL version",
                 "header_probe":{"mdl_version":48,"v49_geometry_compatible":False}}]
            with mock.patch("ldgf_asset_audit.read_log",return_value=(observed,{})), \
                 mock.patch("ldgf_asset_audit.run_assets",return_value=broken):
                r=audit(root,host(),root/"observer.zip")
            self.assertEqual(r["summary"]["unsupported_mdl_version_attempts"],{"48":1})
            self.assertEqual(r["summary"]["v53_legacy_layout_diagnostic_walks"],{})
            self.assertFalse(r["summary"]["v53_geometry_admitted"])
            self.assertEqual(r["summary"]["unique_candidate_models"],0)
    def test_v53_diagnostic_walk_never_admits_geometry(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp)
            observed={(NAME,int(CHECKSUM,16)):127}
            broken=fake_report(observed)
            item=broken["models"][0]
            item["status"]="unresolved"
            item["matches"]=[]
            item["attempts"]=[{"error":"unsupported MDL version",
                "header_probe":{"mdl_version":53},
                "v53_legacy_layout_probe":{
                    "legacy_layout_walk":"passed","geometry_eligible":False}}]
            with mock.patch("ldgf_asset_audit.read_log",return_value=(observed,{})), \
                 mock.patch("ldgf_asset_audit.run_assets",return_value=broken):
                report=audit(root,host(),root/"observer.zip")
            self.assertEqual(report["summary"]["v53_legacy_layout_diagnostic_walks"],{"passed":1})
            self.assertEqual(len(report["summary"]["v53_model_diagnostics"]),1)
            self.assertEqual(report["summary"]["v53_model_diagnostics"][0]["model"], NAME)
            self.assertEqual(report["summary"]["v53_model_diagnostics"][0]["legacy_layout_walk"],"passed")
            self.assertFalse(report["summary"]["v53_model_diagnostics"][0]["geometry_eligible"])
            self.assertEqual(report["summary"]["v53_rejected_reasons"],{})
            self.assertFalse(report["summary"]["v53_geometry_admitted"])
            self.assertEqual(report["summary"]["unique_candidate_models"],0)
    def test_two_v53_failure_reasons_are_attributed_per_asset(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp)
            observed={(NAME,int(CHECKSUM,16)):127}
            broken=fake_report(observed)
            item=broken["models"][0]
            item["status"]="unresolved"
            item["matches"]=[]
            item["attempts"]=[
                {"source":"modB.vpk","asset_name":NAME,
                 "error":"unsupported MDL version",
                 "header_probe":{"mdl_version":53,"mdl_bones_header_hint":127,
                                 "vvd_version_hint":4,"vtx_version_hint":7},
                 "v53_legacy_layout_probe":{
                     "legacy_layout_walk":"rejected","reason":"array range"}},
                {"source":"modA.vpk","asset_name":NAME,
                 "error":"unsupported MDL version",
                 "header_probe":{"mdl_version":53,"mdl_bones_header_hint":1},
                 "v53_legacy_layout_probe":{
                     "legacy_layout_walk":"rejected","reason":"v53 bone field mismatch"}}
            ]
            with mock.patch("ldgf_asset_audit.read_log",return_value=(observed,{})), \
                 mock.patch("ldgf_asset_audit.run_assets",return_value=broken):
                report=audit(root,host(),root/"observer.zip")
            summary=report["summary"]
            self.assertEqual(summary["v53_legacy_layout_diagnostic_walks"],{"rejected":2})
            self.assertEqual(summary["v53_rejected_reasons"],
                             {"array range":1,"v53 bone field mismatch":1})
            self.assertEqual([x["source"] for x in summary["v53_model_diagnostics"]],
                             ["modA.vpk","modB.vpk"])
            self.assertFalse(summary["v53_geometry_admitted"])
            self.assertEqual(summary["unique_candidate_models"],0)
    def test_runtime_v49_header_crosschecks_offline_v53_without_promoting(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp)
            observed={(NAME,int(CHECKSUM,16)):127}
            broken=fake_report(observed)
            item=broken["models"][0]
            item["status"]="unresolved"
            item["matches"]=[]
            item["attempts"]=[{
                "source":"custom.vpk",
                "asset_name":NAME,
                "error":"unsupported MDL version",
                "header_probe":{"mdl_version":53,"mdl_bones_header_hint":55,
                    "mdl_versionless_first240_sha256":"b"*64,
                    "mdl_version_and_bonesless_first240_sha256":"c"*64},
                "v53_legacy_layout_probe":{
                    "legacy_layout_walk":"rejected",
                    "reason":"v53 bone field mismatch",
                    "legacy_header_bones_hint":55,
                    "legacy_layout_without_bone_agreement":"rejected",
                    "layout_rejection_reason":"MDL header",
                    "nearby_observed_bones_offset_hints":[160],
                    "geometry_eligible":False}
            }]
            def read(path, evidence):
                evidence["runtime_resource_headers"]=[{
                    "name":NAME,"checksum":CHECKSUM,"mdl_versions":[49],
                    "bone_counts":[127],"resource_rows":3,
                    "versionless_header_sha256":["a"*64],
                    "version_and_bone_countless_header_sha256":["c"*64],
                    "whole_file_identity_verified":False}]
                return observed,{}
            with mock.patch("ldgf_asset_audit.read_log",side_effect=read), \
                 mock.patch("ldgf_asset_audit.run_assets",return_value=broken):
                result=audit(root,host(),root/"observer.zip")
            summary=result["summary"]
            self.assertEqual(summary["v53_disk_runtime_version_disagreements"],1)
            self.assertEqual(summary["observer_resource_header_models"],1)
            diag=summary["v53_model_diagnostics"][0]
            self.assertEqual(diag["runtime_header_versions"],[49])
            self.assertEqual(diag["runtime_header_bones"],[127])
            self.assertEqual(diag["header_bones_hint"],55)
            self.assertFalse(diag["first240_equal_except_version"])
            self.assertTrue(diag["first240_equal_except_version_and_bones"])
            self.assertFalse(diag["first240_comparison_entire_asset_verified"])
            self.assertEqual(summary["v53_first240_only_version_diff_count"],0)
            self.assertEqual(summary["v53_first240_only_version_and_bones_diff_count"],1)
            self.assertEqual(diag["legacy_layout_without_bone_agreement"],"rejected")
            self.assertEqual(diag["layout_rejection_reason"],"MDL header")
            self.assertEqual(diag["nearby_observed_bones_offset_hints"],[160])
            self.assertFalse(diag["geometry_eligible"])
            self.assertFalse(summary["v53_geometry_admitted"])
            self.assertEqual(summary["unique_candidate_models"],0)

    def test_unterminated_hint_is_invalid(self):
        bad=("a"*64).encode("ascii").hex()
        data=f"LDGF_STUDIO_DRAW model_hex={bad} checksum=12ab34cd\n"
        hints,invalid=host_model_hints(data)
        self.assertEqual(hints,set())
        self.assertEqual(invalid,1)
    def test_missing_game_directory_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaisesRegex(ValueError,"Missing local game"):
                audit(pathlib.Path(tmp)/"not_installed",host(),pathlib.Path(tmp)/"a.zip")

if __name__=="__main__":
    unittest.main()

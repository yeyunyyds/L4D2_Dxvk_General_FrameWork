"""Portable C16 preflight controls; all files are synthetic."""
import json
import os
import subprocess
from pathlib import Path
import tempfile
import unittest
import preflight as p


class Preflight(unittest.TestCase):
    def test_fingerprint_and_separate_copy(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            game, stable = root/'lab', root/'stable'
            stable.mkdir()
            for name in ('left4dead2.exe','left4dead2/bin/client.dll','bin/engine.dll'):
                f = game/name
                f.parent.mkdir(parents=True, exist_ok=True)
                f.write_bytes(name.encode())
            c = p.sha(game/'left4dead2/bin/client.dll')
            e = p.sha(game/'bin/engine.dll')
            self.assertTrue(p.check_game(game, stable, c, e))
            self.assertFalse(p.check_game(game, stable, c, '0'*64))
            with self.assertRaisesRegex(ValueError, 'fingerprint mismatch'):
                p.check_game(game, stable, '0'*64, e)
            with self.assertRaisesRegex(ValueError, 'separate test copy'):
                p.check_game(game, game, c, e)
            (stable/'bin').mkdir()
            (stable/'bin/engine.dll').hardlink_to(game/'bin/engine.dll')
            with self.assertRaisesRegex(ValueError, 'hard-linked'):
                p.check_game(game, stable, c, e)

    def test_kit_manifest_and_hashes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            bundled = {}
            for rel in p.REQUIRED:
                f = root/rel
                f.parent.mkdir(parents=True, exist_ok=True)
                f.write_bytes(rel.encode())
                bundled[rel] = p.sha(f)
            m = dict(bridge_commit=p.BRIDGE, overlay_commit=p.OVERLAY, upstream_dxvk='2.6.1',
                     capture_default_on=False, bundled=bundled)
            (root/'MANIFEST.json').write_text(json.dumps(m))
            p.check_kit(root)
            (root/'tools/export.py').write_text('changed')
            with self.assertRaisesRegex(ValueError, 'hash mismatch'):
                p.check_kit(root)


    def test_all_destinations_and_hard_links(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            target = root/'bin/.l4d2bridge/HostPlugins/hostplugin.ini'
            plan = {'payload/bin/.l4d2bridge/HostPlugins/hostplugin.ini': '',
                    'payload/bin/neko/plugins/LDGFF7Stage.dll': ''}
            self.assertEqual(p.check_destinations(root, plan), 2)
            target.parent.mkdir(parents=True)
            target.write_bytes(b'test')
            self.assertEqual(p.check_destinations(root, plan), 2)
            alias = root/'outside-config'
            alias.hardlink_to(target)
            with self.assertRaisesRegex(ValueError, 'hard-linked'): p.check_destinations(root, plan)
            alias.unlink()
            upper = 'payload/bin/NEKO/PLUGINS/LDGFF7STAGE.DLL'
            with self.assertRaisesRegex(ValueError, 'case-alias'): p.check_destinations(root, plan | {upper: ''})
            for name in ('payload/bin/../outside.dll','payload/bin/CON.ini','payload/bin/file.dll.'):
                with self.assertRaisesRegex(ValueError, 'unsafe install name'):
                    p.check_destinations(root, plan | {name: ''})

    def test_plugin_parent_link_or_windows_junction(self):
        # Resolve only the OS temp root; the path under test remains lexical.
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            lab, stable = root/'test', root/'original'
            (lab/'bin').mkdir(parents=True)
            stable.mkdir()
            linked = lab/'bin/neko'
            if os.name == 'nt':
                made = subprocess.run(['cmd.exe','/d','/c','mklink','/J','neko',str(stable)],
                                      cwd=linked.parent, capture_output=True, text=True)
                self.assertEqual(made.returncode, 0, made.stdout + made.stderr)
            else:
                linked.symlink_to(stable,target_is_directory=True)
            with self.assertRaisesRegex(ValueError, 'linked/reparse-point'):
                p.check_destinations(lab, {'payload/bin/neko/plugins/LDGFF7Stage.dll': ''})


if __name__ == '__main__':
    unittest.main()

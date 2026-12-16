import hashlib
import tempfile
import unittest
from pathlib import Path
from compare_trials import KEYS, compare

class Trials(unittest.TestCase):
    def setUp(self):
        t=tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.root=Path(t.name)
        self.baseline=self.trial(False)
        self.candidate=self.trial(True)

    def trial(self, fg):
        path=self.root/('on.csv' if fg else 'off.csv')
        rows=['time_ns,stream,kind']
        for t in range(0,3000,25):
            rows.extend((f'{t*10**6},source,source',f'{t*10**6},display,original'))
            if fg:rows.append(f'{(t+1)*10**6},display,generated')
        data='\n'.join(rows).encode()
        path.write_bytes(data)
        meta={k:'fixed' for k in KEYS}
        meta.update(events_sha256=hashlib.sha256(data).hexdigest(),fg_enabled=fg,
                    display_owner_verified=True,capture_loss_checked=True,fixed_scene_window=True,
                    lost_events=0,start_ns=0,end_ns=3*10**9,renderer_sha256='a'*64,settings_sha256='b'*64)
        return path,meta

    def paired(self,**override):
        p,m=self.candidate
        return compare(*self.baseline,p,dict(m,**override))

    def test_display_gain_does_not_become_source_gain(self):
        out=self.paired()
        self.assertEqual(out['on_minus_off']['source']['hz'],0)
        self.assertEqual(out['on_minus_off']['display']['hz'],40)
        self.assertEqual(out['on_minus_off']['display']['p99_interval_ms'],-1)
        self.assertIsNone(out['automated_verdict'])

    def test_refuse_mismatched_settings_or_trace(self):
        for updates in ({'refresh':'different'},{'events_sha256':'e'*64},
                        {'renderer_sha256':'f'*64},{'end_ns':2999*10**6},
                        {'lost_events':1},{'display_owner_verified':False}):
            with self.subTest(updates=updates),self.assertRaises(ValueError):
                self.paired(**updates)

if __name__=='__main__': unittest.main()

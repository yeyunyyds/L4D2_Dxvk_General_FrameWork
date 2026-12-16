import unittest
from ldgf_cadence import summarize

MS=1_000_000

def example(bunched, label):
    rows=[]
    for k in range(120):
        t=k*25*MS
        rows += [(str(t),'source','source'),(str(t),'display','original'),
                 (str(t+(1 if bunched else 12)*MS),'display',label)]
    return summarize(rows,0,3000*MS)

class AcceptanceTests(unittest.TestCase):
    def test_same_counter_different_cadence(self):
        good=example(False,'generated')
        bad=example(True,'generated')
        self.assertEqual(good['source']['hz'],40)
        self.assertEqual(good['display']['hz'],80)
        self.assertEqual(bad['display']['hz'],80)
        self.assertEqual(good['display']['p99_interval_ms'],13)
        self.assertEqual(bad['display']['p99_interval_ms'],24)
        self.assertFalse(good['latency_measured'])

    def test_unknown_is_not_generated(self):
        out=example(False,'unknown')
        self.assertEqual(out['display_frame_counts']['unknown'],120)
        self.assertEqual(out['display_frame_counts']['generated'],0)

    def test_no_display_and_bounds(self):
        out=summarize([('0','source','source'),('25','source','source'),
                      ('24','display','unknown')],0,24)
        self.assertEqual(out['source']['count'],1)
        self.assertIsNone(out['source']['median_interval_ms'])
        self.assertEqual(out['display']['count'],0)
        self.assertIsNone(out['display']['hz'])
        self.assertIsNone(out['display']['p99_interval_ms'])

    def test_duplicate_or_reversed_stream_fails_closed(self):
        for second in ('7','6'):
            with self.assertRaises(ValueError):
                summarize([('7','display','original'),(second,'display','generated')],0,8)

if __name__=='__main__':
    unittest.main()

"""Small, deterministic invariants. No downloaded data needed unless requested."""
import os
import unittest
from collections import Counter
import numpy as np
from corpus import MANIFEST, RATE
from cases import aligned, CLIPS, PEERS, cases
from metrics import Target, METRICS
from noise import stimulus, welch
from native import Plugin


class Measurements(unittest.TestCase):
    def test_split(self):
        self.assertEqual(len(MANIFEST),103)
        for key in ('sha256','pcm'):
            ids = [v[key] for v in MANIFEST.values()]
            self.assertEqual(len(ids),len(set(ids)))
            self.assertTrue(all(len(x)==64 for x in ids))
        self.assertEqual(Counter(v['split'] for v in MANIFEST.values()),
                         Counter(train=13,dev=30,test=60))
        self.assertTrue(all(k.endswith('-di') and v['record']==14963133
                            for k,v in MANIFEST.items() if v['split']=='train'))
        for split,clips in CLIPS.items():
            for k in clips:
                self.assertIn(PEERS[k],clips)
                self.assertNotEqual(PEERS[k],k)
                for suffix in ('-amp','-di'):
                    self.assertEqual(MANIFEST[k+suffix]['split'],split)
        # No string/fret tuple or pickup is reused across EGFxSet splits.
        for get in (lambda s:s.rsplit('-',3)[0],lambda s:tuple(s.rsplit('-',3)[1:3])):
            groups = [{get(k) for k,v in MANIFEST.items() if v['record']==7044411 and
                       v['split']==s} for s in ('dev','test')]
            self.assertFalse(groups[0]&groups[1])

    def test_welch(self):
        for color in ('white','pink'):
            x = stimulus(3701,color)
            rows = welch(x,x*.5)
            np.testing.assert_allclose(rows[:,:2],-6.0206,atol=1e-4)
            np.testing.assert_allclose(rows[:,2],1,atol=1e-7)
            self.assertLess(rows[:,3].max(),1e-7)
            distorted = welch(x,np.tanh(x*4))
            self.assertGreater(distorted[-1,3],.05)

    def test_alignment(self):
        x = stimulus(1709,'white')[:RATE]
        for d in [-110,0,150]:
            y,lag = aligned(x,np.roll(x,d),240)
            self.assertEqual(lag,d)
            np.testing.assert_array_equal(y[500:-500],x[500:-500])

    @unittest.skipUnless('LABDATA' in os.environ,'run corpus.py first')
    def test_level(self):
        for c in cases('dev',['mic']):
            x,y = c.pair.dry,c.pair.wet
            target = Target(x,y)
            same = target.score(y*.03)
            for k in METRICS:
                if np.isfinite(same[k]):
                    self.assertLess(same[k],.001)
            self.assertGreater(target.score(x)['mr'],.01)

    @unittest.skipUnless('LAB_PLUGIN' in os.environ,'compile bridge.cpp first')
    def test_calibration(self):
        p = Plugin(os.environ['LAB_PLUGIN'])
        for c in cases('dev',['mic']):
            m = p.process(c.pair.wet)
            u = p.process(c.pair.dry,m)
            np.testing.assert_allclose(u.state,p.state(u.text),atol=.011)
            self.assertLessEqual(np.max(abs(u.state[20:34])),6.01)
            self.assertTrue(np.isfinite(p.render(u.state,c.pair.dry)).all())


if __name__=='__main__':
    unittest.main()

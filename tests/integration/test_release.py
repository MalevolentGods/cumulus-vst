"""All missing evidence fails closed, including short render fragments."""
import unittest
from tools.matrix import cells, fragments, coverage
from tools.budgets import budget, reviewed


class Qualification(unittest.TestCase):
    def test_matrix(self):
        whole=list(cells())
        split=list(fragments())
        self.assertEqual(len(set(whole)),1920)
        self.assertEqual(len(set(split)),168)
        expected={k:dict.fromkeys(range(1,8),True) for k in whole+split}
        self.assertTrue(coverage(expected))
        for key in [whole[0],split[0],split[-1]]:
            missing=expected.copy()
            del missing[key]
            self.assertFalse(coverage(missing))
            broken=expected.copy()
            broken[key]={1:True}
            self.assertFalse(coverage(broken))

    def test_timing(self):
        for size in (1,2,4,8,16,32,48,56,60,62,63,64,128,512,1024):
            for pair in (1,2):
                d=size/96000*1e6
                row=dict(rate=96000,frames=size,instances=pair,p99=.19*d*pair,
                         maximum=.33*d*pair,misses=0,dropouts=0,leaks=0,nonfinite=0,
                         hangs=0,crashes=0,allocs=0,frees=0,private_growth=0,owned=1024,
                         editor=1024,state=1024,reported=384,measured=384)
                self.assertTrue(budget(row))
                for name in row:
                    partial=row.copy()
                    del partial[name]
                    self.assertFalse(budget(partial))
                for k,v in dict(p99=.201*d*pair,maximum=.351*d*pair,dropouts=1,
                            reported=382,measured=382,owned=16777217,editor=33554433,
                            state=524289,leaks=1,private_growth=1048577,maximum_invalid=None).items():
                    if k=='maximum_invalid': k,v='maximum',float('nan')
                    self.assertFalse(budget(dict(row,**{k:v})))

    def test_review(self):
        review=dict(identity='a',protocol='v1',approved=True,reviewer='Owner',
                    trials=['pass']*3,unresolved=[])
        self.assertTrue(reviewed(review,'a','v1'))
        for key,value in dict(identity='b',protocol='old',approved=False,reviewer='',
                              trials=['fail','pass','pass','pass'],unresolved=['timeout']).items():
            self.assertFalse(reviewed(dict(review,**{key:value}),'a','v1'))

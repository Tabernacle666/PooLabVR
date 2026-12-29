"""Small deterministic checks independent of the visit cache."""
import unittest
import numpy as np
from scipy.spatial import cKDTree
from select_pivot import detrend, dihedral, match, measure, residuals, size

class Motifs(unittest.TestCase):
    def test_same_ledge_on_other_slopes(self):
        # Preserve an asymmetric step. Translate it to a different altitude,
        # rotate/reflect it and change its supporting plane independently.
        raw=np.array([[0,2,1,1,4,6,3,7,11]],dtype=np.int16)
        raw-=np.rint(raw.mean()).astype('i2')
        book,_=detrend(raw)
        variants=dihedral(book)[:,0]
        self.assertEqual(len(np.unique(variants,axis=0)),8)
        y,x=np.mgrid[-1:2,-1:2]
        grade=np.arange(len(variants))[:,None]
        lifts=grade*1000
        slopes=grade*x.ravel()+(1-grade)*y.ravel()
        original=variants+slopes+lifts
        flat,coeff=detrend(original-lifts)
        _,chosen=match(flat,cKDTree(book),dihedral(book))
        decoded=chosen+coeff@np.array([x.ravel(),y.ravel()])+lifts
        np.testing.assert_array_equal(original,decoded)
        self.assertGreater(int(size(coeff.reshape(1,-1))[0]),1)

    def test_planar_offsets_cancel(self):
        y,x=np.mgrid[0:11,0:11]
        ramp=2500+99*x-41*y
        z=np.where(x>y,7,0)
        samples=np.array([z,z+ramp],dtype=np.int16)
        base,words,bias=residuals(samples)
        np.testing.assert_array_equal(base[1]-base[0],ramp)
        np.testing.assert_array_equal(words[:9],words[9:])
        np.testing.assert_array_equal(bias[:9],bias[9:])
        np.testing.assert_array_equal(measure(samples,samples),np.zeros((2,3)))

if __name__=='__main__':
    unittest.main()

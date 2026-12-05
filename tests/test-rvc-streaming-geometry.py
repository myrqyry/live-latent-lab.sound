import importlib.util, pathlib, unittest
import numpy as np
p=pathlib.Path(__file__).with_name('verify-rvc-streaming-onnx.py');s=importlib.util.spec_from_file_location('probe',p);m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
class Geometry(unittest.TestCase):
 def test_decode_pitch(self):
  salience=np.zeros((3,360),np.float32);salience[0,100]=1;salience[1,100:102]=1;salience[2,50]=.01
  f=m.decode_pitch(salience);self.assertAlmostEqual(float(f[0]),10*2**((1997.3794084376191+2000)/1200),places=4);self.assertGreater(f[1],f[0]);self.assertEqual(f[2],0)
 def test_pitch_cache_updates_tail_without_shifting_alignment(self):
  old=np.arange(120,dtype=np.float32);new=np.arange(48,dtype=np.float32)+1000
  cache=m.update_pitch(old,new,15);np.testing.assert_array_equal(cache[:-48],old[15:87]);np.testing.assert_array_equal(cache[-48:],new)
 def test_region_exact_hop_and_context(self):
  for hop in (10,15,25):
   start,end,crop,n=m.decoder_region(120,hop,6,3,1,8)
   self.assertEqual(start+crop,120-hop-6);self.assertEqual(n,hop+4);self.assertLessEqual(end,120);self.assertGreaterEqual(end-start,crop+n)
if __name__=='__main__':unittest.main()

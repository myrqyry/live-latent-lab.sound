import unittest
from dac44_partial_encoder import plan
class PlanTest(unittest.TestCase):
    def test_every_reused_activation_has_full_support_in_both_windows(self):
        p=plan(18432,4096,64,-469,532)
        self.assertEqual(p["reuse"],[8,216])
        self.assertEqual(p["previous"],[72,280])
        self.assertEqual(p["left_pcm"],[0,1024])
        self.assertEqual(p["right_pcm"],[13312,18432])
        self.assertEqual(p["right_local"],[8,80])
        for j in range(*p["reuse"]):
            self.assertGreaterEqual(j*64-469,0)
            self.assertLess((j+64)*64+532,18432)
    def test_invalid_geometry(self):
        for args in [(18432,4095,64,-469,532),(18432,18432,64,-469,532),(18432,4096,64,-10000,10000)]:
            with self.assertRaises(ValueError):plan(*args)
if __name__=="__main__":unittest.main()

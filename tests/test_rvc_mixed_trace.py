import unittest
from rvc_mixed_trace import qualify, triple_overlap
class TraceTest(unittest.TestCase):
    def fixture(self):
        lines=["RVC_STRESS_TRACE_WINDOW begin=10 end=30"]
        for i in range(1,31):
            lines.append(f"RVC_HOP_TRACE hop={i} finished_ns={i*150000000} ms=35.000000")
        lines.append("RVC_HOP_TRACE_END count=30 dropped=0")
        return "\n".join(lines)
    def test_complete(self):
        x=qualify(self.fixture(),20,1650000000,4350000000,2.7)
        self.assertEqual(x["motion_hops"]["count"],19)
        self.assertEqual(x["motion_hops"]["p95_ms"],35)
    def test_missing_and_dropped(self):
        for log in (self.fixture().replace("hop=15 finished_ns=2250000000 ms=35.000000","bad"),
                    self.fixture().replace("dropped=0","dropped=1"),
                    self.fixture().replace("hop=15 ","hop=14 "),
                    self.fixture().replace("finished_ns=2250000000","finished_ns=1000000000"),
                    self.fixture().replace("ms=35.000000","ms=nan")):
            with self.assertRaises(ValueError):qualify(log,20,1650000000,4350000000,2.7)
    def test_triple_overlap(self):
        log="SIGHT_MOTION_TRACE stream=1 generation=1 start_ns=1000000 end_ns=4000000\nSIGHT_MOTION_TRACE stream=2 generation=1 start_ns=3000000 end_ns=6000000\nSIGHT_MOTION_TRACE_END stream=1 count=1 dropped=0\nSIGHT_MOTION_TRACE_END stream=2 count=1 dropped=0"
        x=triple_overlap(log,[(1,5000000,3.0)], [{"request_ns":2000000,"reply_ns":4000000}],0,6000000)
        self.assertEqual(x["triple_host_overlap_ms"],2)
        self.assertEqual(x["rvc_hops_touching_triple"],1)
        with self.assertRaises(ValueError):triple_overlap(log.replace("dropped=0","dropped=1"),[(1,5000000,3.0)],[{"request_ns":2000000,"reply_ns":4000000}],0,6000000)
    def test_nonoverlap(self):
        with self.assertRaises(ValueError):qualify(self.fixture(),20,6000000000,8000000000,2)
if __name__=="__main__":unittest.main()

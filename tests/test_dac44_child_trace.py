import struct
import unittest
from dac44_child_trace import decode, overlap_intervals, parent_spans, join_spans, encoder_reused

MAGIC=0x4441435452433031
def fixture(rows,dropped=0):
    return struct.pack("<QQQ",MAGIC,len(rows),dropped)+b"".join(struct.pack("<8Q",*r) for r in rows)+bytes((2048-len(rows))*64)

class TraceTest(unittest.TestCase):
    def test_partial_record_survives_and_completed_parent_requires_complete_child(self):
        rows=decode(fixture([(1,10,20,30,40,50,60,70),(2,80,90,0,0,0,0,0)]))
        self.assertEqual(rows[2],(80,90,0,0,0,0,0))
        parents=parent_spans("DAC_HOP_TRACE hop=1 finished_ns=90 ms=0.1 sequence=1 request_ns=5 sent_ns=15 header_ns=65 reply_ns=80")
        result=join_spans(parents,rows)
        self.assertEqual(result[0]["encode_ms"],0.00001)
        self.assertEqual(result[0]["header_wait_ms"],0.00005)
        with self.assertRaises(ValueError):
            join_spans([dict(hop=2,sequence=2,finished_ns=150,request_ns=75,sent_ns=85,header_ns=120,reply_ns=140)],rows)

    def test_extended_reuse_bits(self):
        old=fixture([(1,10,20,30,40,50,60,70),(2,80,90,100,110,120,130,140)])
        new=struct.pack("<Q",MAGIC+1)+old[8:]+(2).to_bytes(256,"little")
        self.assertEqual(encoder_reused(new),{2})
        self.assertEqual(decode(new),decode(old))
        self.assertEqual(encoder_reused(old),set())
        with self.assertRaises(ValueError):encoder_reused(new[:-256]+(4).to_bytes(256,"little"))
    def test_reject_corrupt_and_overflow(self):
        for data in (fixture([(1,10,20,0,40,0,0,0)]),fixture([(2,10,20,30,40,50,60,70)]),
                     fixture([(1,10,20,19,40,50,60,70)]),fixture([],1),b"bad"):
            with self.assertRaises(ValueError):decode(data)

    def test_overlap_is_actual_intersection_not_just_same_audio_hop(self):
        self.assertEqual(overlap_intervals([(10,20),(30,50)],[(15,25),(40,60)]),[(15,20),(40,50)])
        self.assertEqual(overlap_intervals([(10,20)],[(20,30)]),[])

if __name__=="__main__":unittest.main()

import unittest
from dac44_decoder_crop import specialize
import onnx
from onnx import helper as h, TensorProto as T, numpy_helper
import numpy as np
import onnxruntime as ort

class CropTest(unittest.TestCase):
    def model(self):
        def weight(name,k):return numpy_helper.from_array(np.arange(k,dtype=np.float32).reshape(1,1,k)/10+.1,name)
        nodes=[h.make_node("Conv",["x","a"],["u"],kernel_shape=[3],pads=[1,1]),
               h.make_node("Sin",["u"],["v"]),
               h.make_node("ConvTranspose",["v","b"],["w"],kernel_shape=[4],strides=[2],pads=[1,1]),
               h.make_node("Conv",["w","c"],["y"],kernel_shape=[3],pads=[2,2],dilations=[2])]
        g=h.make_graph(nodes,"test",[h.make_tensor_value_info("x",T.FLOAT,[1,1,8])],[h.make_tensor_value_info("y",T.FLOAT,[1,1,16])],[weight("a",3),weight("b",4),weight("c",3)])
        return h.make_model(g,opset_imports=[h.make_opsetid("",17)],ir_version=8)
    def test_interior_and_boundary_phases(self):
        m=self.model();x=np.arange(8,dtype=np.float32).reshape(1,1,8)/8
        opts=ort.SessionOptions();opts.intra_op_num_threads=1
        ref=ort.InferenceSession(m.SerializeToString(),opts,providers=["CPUExecutionProvider"]).run(None,{"x":x})[0]
        for a,b in [(3,9),(0,5),(11,16),(1,2),(0,16)]:
            cropped,report=specialize(m,8,a,b)
            onnx.checker.check_model(cropped)
            out=ort.InferenceSession(cropped.SerializeToString(),opts,providers=["CPUExecutionProvider"]).run(None,{"x":x})[0]
            np.testing.assert_allclose(out,ref[:,:,a:b],atol=1e-7,rtol=1e-6)
    def test_residual_branch_and_phase_boundaries(self):
        m=self.model()
        # Two paths with different halos into the residual sum.
        g=m.graph
        g.node[-1].output[0]="filtered"
        g.node.append(h.make_node("Add",["w","filtered"],["y"]))
        x=np.random.default_rng(13).normal(size=(1,1,8)).astype(np.float32)
        opts=ort.SessionOptions();opts.intra_op_num_threads=1
        ref=ort.InferenceSession(m.SerializeToString(),opts,providers=["CPUExecutionProvider"]).run(None,{"x":x})[0]
        for a,b in [(0,3),(3,11),(13,16)]:
            cropped,_=specialize(m,8,a,b)
            out=ort.InferenceSession(cropped.SerializeToString(),opts,providers=["CPUExecutionProvider"]).run(None,{"x":x})[0]
            np.testing.assert_allclose(out,ref[:,:,a:b],atol=1e-7,rtol=1e-6)
    def test_live_resampler_bounds_all_clock_phases(self):
        # Rational host/model clock repeats after 147 hops. Check both
        # output and saved overlap tail, including every sinc tap.
        for hop in range(147):
            start=hop*4096
            first=start*160//147
            last=(start+6144)*160//147-1
            low=first*147//160-15-start+6144
            high=last*147//160+16-start+6144
            self.assertGreaterEqual(low,6128)
            self.assertLess(high,12304)
    def test_reject_nonlocal(self):
        m=self.model();m.graph.node[1].op_type="Softmax"
        with self.assertRaises(ValueError):specialize(m,8,3,9)
if __name__=="__main__":unittest.main()

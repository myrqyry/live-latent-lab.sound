import unittest
import onnx
from onnx import helper as h, TensorProto as T
from dac44_static_encoder import specialize
class StaticEncoderTest(unittest.TestCase):
    def model(self):
        g=h.make_graph([h.make_node("Constant",[],["audio_codes"],value=h.make_tensor("codes",T.INT64,[1,9,36],[0]*324))],"test",
            [h.make_tensor_value_info("input_values",T.FLOAT,["batch_size","num_channels","sequence_length"])],
            [h.make_tensor_value_info("audio_codes",T.INT64,["batch_size",9,"floor(floor(floor(floor(sequence_length/2)/4)/8)/8)"])])
        return h.make_model(g,opset_imports=[h.make_opsetid("",17)],ir_version=8)
    def test_contract(self):
        m=self.model();out=specialize(m)
        self.assertEqual([d.dim_value for d in out.graph.input[0].type.tensor_type.shape.dim],[1,1,18432])
        self.assertEqual([d.dim_value for d in out.graph.output[0].type.tensor_type.shape.dim],[1,9,36])
        self.assertEqual(m.graph.input[0].type.tensor_type.shape.dim[0].dim_param,"batch_size")
        self.assertEqual(list(m.graph.node),list(out.graph.node))
        onnx.checker.check_model(out)
    def test_reject_wrong_input(self):
        m=self.model();m.graph.input[0].name="pcm"
        with self.assertRaises(ValueError):specialize(m)
    def test_reject_wrong_output(self):
        m=self.model();m.graph.output[0].type.tensor_type.elem_type=T.FLOAT
        with self.assertRaises(ValueError):specialize(m)
if __name__=="__main__":unittest.main()

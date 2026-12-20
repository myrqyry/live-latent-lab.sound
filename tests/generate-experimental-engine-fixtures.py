"""Make small, valid functional fixtures; no external models or OBS installation."""
from pathlib import Path
import math
import struct
import sys
import wave

from onnx import TensorProto as T, checker, helper as h, save

root = Path(sys.argv[1])
root.mkdir(parents=True, exist_ok=True)
(root / "bpe.json").write_text('{"a":1,"Ġb":2,"aĠ":3,"b":4}', encoding="utf-8")
(root / "merges.txt").write_text("#version: 0.2\na Ġ\nĠ b\n", encoding="utf-8")
(root / "vocab.json").write_text('{"a":1,"<pad>":0,"</s>":2}', encoding="utf-8")
with wave.open(str(root / "reference.wav"), "wb") as wav:
    wav.setparams((2, 2, 44100, 0, "NONE", "not compressed"))
    wav.writeframes(b"".join(struct.pack("<hh", int(7000 * math.sin(i * 0.04)),
                                         int(7000 * math.sin(i * 0.04))) for i in range(4096)))


def info(name, dtype, shape):
    return h.make_tensor_value_info(name, dtype, shape)


def constant(output, shape, value):
    tensor = h.make_tensor(output, T.FLOAT, shape, [value] * math.prod(shape))
    return h.make_node("Constant", [], [output], value=tensor)


def model(name, nodes, inputs, outputs):
    graph = h.make_graph(nodes, name, inputs, outputs)
    m = h.make_model(graph, ir_version=8, opset_imports=[h.make_operatorsetid("", 13)])
    checker.check_model(m)
    save(m, root / (name + ".onnx"))


model("text_encoder",
      [h.make_node("Cast", ["attention_mask"], ["embedding"], to=T.FLOAT),
       h.make_node("Identity", ["input_ids"], ["tokens"])],
      [info("input_ids", T.INT64, [1, "tokens"]), info("attention_mask", T.INT64, [1, "tokens"])],
      [info("embedding", T.FLOAT, [1, "tokens"]), info("tokens", T.INT64, [1, "tokens"])])
model("musicgen_decoder",
      [constant("logits", [1, 1, 256], 0.1),
       h.make_node("Identity", ["input_ids"], ["decoder_tokens"])],
      [info("input_ids", T.INT64, [1, "tokens"]),
       info("encoder_hidden_states_0", T.FLOAT, [1, 1, 1])],
      [info("logits", T.FLOAT, [1, 1, 256]), info("decoder_tokens", T.INT64, [1, "tokens"])])
model("encodec_decoder", [constant("samples", [1, 800], 0.25)],
      [info("codes", T.INT64, [1, 4, "tokens"])], [info("samples", T.FLOAT, [1, 800])])

ins = ["pixels", "second_name_longer_than_inline_string_capacity", "scale"]
outs = ["features", "second_output_longer_than_inline_string_capacity", "bounds"]
model("media", [h.make_node("Identity", [a], [b]) for a, b in zip(ins, outs)],
      [info(a, T.FLOAT, [1, 3, 16, 16]) for a in ins],
      [info(b, T.FLOAT, [1, 3, 16, 16]) for b in outs])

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
(root / "alternate-bpe.json").write_text('{"a":11,"Ġb":12}', encoding="utf-8")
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
def values(output, shape, dtype, data):
    return h.make_node("Constant", [], [output], value=h.make_tensor(output, dtype, shape, data))


def integer(output, value):
    return values(output, [], T.INT64, [value])


# At the observed decoder seam, codebook 1's second slot is the start token.
# A time-major buffer masquerading as [1, 4, T] puts a pad in that slot.
model("encodec_decoder",
      [integer("one", 1), integer("start", 2048),
       h.make_node("Gather", ["codes", "one"], ["row"], axis=1),
       h.make_node("Gather", ["row", "one"], ["slot"], axis=1),
       h.make_node("Equal", ["slot", "start"], ["layout_ok"]),
       constant("correct", [1, 800], 0.25), constant("incorrect", [1, 800], -0.25),
       h.make_node("Where", ["layout_ok", "correct", "incorrect"], ["samples"])],
      [info("codes", T.INT64, [1, 4, "tokens"])], [info("samples", T.FLOAT, [1, 800])])

embedding_shape = [1, 1, 768]
model("speech_encoder",
      [constant("cond_emb", embedding_shape, 0.2),
       values("prompt_token", [1, 1], T.INT64, [42]),
       constant("speaker_embeddings", embedding_shape, 0.2),
       constant("speaker_features", embedding_shape, 0.3)],
      [info("audio_values", T.FLOAT, [1, "samples"])],
      [info("cond_emb", T.FLOAT, embedding_shape), info("prompt_token", T.INT64, [1, 1]),
       info("speaker_embeddings", T.FLOAT, embedding_shape),
       info("speaker_features", T.FLOAT, embedding_shape)])
model("embed_tokens", [constant("inputs_embeds", embedding_shape, 0.4)],
      [info("input_ids", T.INT64, [1, "tokens"])], [info("inputs_embeds", T.FLOAT, embedding_shape)])
# The final prefill position chooses EOS; the first position chooses a different token.
vocab = 6563
logits = [-1000.0] * (2 * vocab)
logits[5] = logits[vocab + 6562] = 1000.0
model("language_model", [values("logits", [1, 2, vocab], T.FLOAT, logits)],
      [info("inputs_embeds", T.FLOAT, [1, 2, 768]), info("input_ids", T.INT64, [1, "tokens"])],
      [info("logits", T.FLOAT, [1, 2, vocab])])
model("speech_decoder",
      [integer("first_generated_token", 2),
       h.make_node("Gather", ["speech_tokens", "first_generated_token"], ["chosen"], axis=1),
       h.make_node("Cast", ["chosen"], ["waveform"], to=T.FLOAT)],
      [info("speech_tokens", T.INT64, [1, "tokens"]),
       info("speaker_embeddings", T.FLOAT, embedding_shape),
       info("speaker_features", T.FLOAT, embedding_shape)],
      [info("waveform", T.FLOAT, [1])])

ins = ["pixels", "second_name_longer_than_inline_string_capacity", "scale"]
outs = ["features", "second_output_longer_than_inline_string_capacity", "bounds"]
model("media", [h.make_node("Identity", [a], [b]) for a, b in zip(ins, outs)],
      [info(a, T.FLOAT, [1, 3, 16, 16]) for a in ins],
      [info(b, T.FLOAT, [1, 3, 16, 16]) for b in outs])

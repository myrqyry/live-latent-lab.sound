#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Prepare the pinned VibeASR.cpp server for Sound's private bounded IPC.

Run on a disposable upstream checkout, not the Sound repository. The binary
retains its upstream MIT license. No model downloads or install side effects.
"""
import argparse
import hashlib
from pathlib import Path
import subprocess

REVISION = 'c4334009c88060f86cdbbd684b62662f710b6c20'
SOURCE_HASH = '740ddc8fb5e64a25799d508b5fd994614351ba76a96332a1bf40b9fed1325ac4'


def patch(source: str) -> str:
    def once(old, new):
        nonlocal source
        if source.count(old) != 1:
            raise ValueError(f'Unexpected upstream source: {old!r}')
        source = source.replace(old, new)

    once('struct server_params {', '''// Sound IPC v1. Transcript bytes are never interpreted as framing.
static void sound_reply(char kind, const std::string &text) {
    if (text.size() > 16384) { kind = 'E'; return sound_reply(kind, "response too large"); }
    const unsigned n = static_cast<unsigned>(text.size());
    const unsigned char header[] = {static_cast<unsigned char>(kind),
        static_cast<unsigned char>(n), static_cast<unsigned char>(n >> 8),
        static_cast<unsigned char>(n >> 16), static_cast<unsigned char>(n >> 24)};
    if (fwrite(header, 1, sizeof(header), stdout) != sizeof(header) ||
        fwrite(text.data(), 1, n, stdout) != n || fflush(stdout) != 0) exit(2);
}

struct server_params {''')
    once('if (!audio_io::load_audio(audio_path, params.target_sr, params.normalize, audio)) {',
         'if (!audio_io::load_wav(audio_path, params.target_sr, params.normalize, audio)) {')
    once('fprintf(stdout, "[ERROR] Failed to load audio: %s\\n---END---\\n", audio_path.c_str());\n        fflush(stdout);', 'sound_reply(\'E\', "audio load failed");')
    for upstream, reason in [('VAE acoustic encoding failed', 'acoustic encode failed'), ('VAE semantic encoding failed', 'semantic encode failed'), ('Failed to build prompt', 'prompt failed'), ('Segmented prefill failed', 'prefill failed')]:
        once(f'fprintf(stdout, "[ERROR] {upstream}\\n---END---\\n");\n        fflush(stdout);', f'sound_reply(\'E\', "{reason}");')
    once('if (llama_decode(lm_ctx, batch) != 0) {\n            break;\n        }', '''if (llama_decode(lm_ctx, batch) != 0) {
            llama_sampler_free(smpl);
            sound_reply('E', "decode failed");
            return -1;
        }''')
    once('    // Non-streaming mode: output all at once', '''    if (new_token != EOG_IM_END && new_token != EOG_ENDOFTEXT) {
        sound_reply('E', "token limit");
        return -1;
    }
    // Non-streaming mode: output all at once''')
    once('fprintf(stdout, "%s", output_text.c_str());', "sound_reply('T', output_text);")
    once('    fprintf(stdout, "\\n---END---\\n");\n    fflush(stdout);\n', '')
    once('    // Load VAE model\n', '    // Sound protocol is always completed plain-text phrases, not token lines or JSON.\n    params.token_stream = false;\n    params.prompt_format = "text";\n    params.greedy = true;\n\n    // Load VAE model\n')
    once('fprintf(stdout, "---READY---\\n");\n    fflush(stdout);', 'sound_reply(\'R\', "sound-vibeasr-1");')
    # The only accepted requests are private WAV paths or EXIT. Do not expose
    # upstream mode-changing commands in a fixed, framed protocol.
    start = source.index('        if (input.rfind("CONTEXT:", 0) == 0) {')
    end = source.index('        chunk_count++;', start)
    source = source[:start] + source[end:]
    return source


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout', type=Path)
    args = parser.parse_args()
    path = args.checkout.resolve()
    rev = subprocess.check_output(['git', '-C', str(path), 'rev-parse', 'HEAD'], text=True).strip()
    if rev != REVISION:
        parser.error(f'Expected pinned VibeASR revision {REVISION}, not {rev}')
    file = path / 'src/asr_server.cpp'
    raw = subprocess.check_output(['git', '-C', str(path), 'show', f'{REVISION}:src/asr_server.cpp'])
    if hashlib.sha256(raw).hexdigest() != SOURCE_HASH:
        parser.error('Upstream source digest mismatch')
    candidate = patch(raw.decode()).encode()
    if file.read_bytes() not in (raw, candidate):
        parser.error('Refusing to overwrite unrelated upstream server edits')
    file.write_bytes(candidate)
    print('Sound VibeASR IPC v1 source verified')


if __name__ == '__main__':
    main()

# Offline music caption interchange

`tools/music-caption-export.py` consumes Droplette/Songloom canonical audio sidecars (including the singing-first provider) and writes standard WebVTT or SubRip captions. It uses only Python's standard library and does not load an audio model or touch live OBS audio callbacks.

```sh
python3 tools/music-caption-export.py /path/to/audio.sidecar.json lyrics.vtt
python3 tools/music-caption-export.py /path/to/audio.sidecar.json lyrics.srt --granularity word
```

Line mode is the default; word mode uses the observed word intervals. Synthetic lines and lines without word evidence are excluded. Invalid intervals are rejected rather than repaired. Output files must not already exist. Keep the matching audio and its original clock; no offsets or durations are guessed. These subtitle assets are for compatible offline media/caption workflows; this is **not** a new live OBS source, native singing model, or realtime karaoke clock.

Verification: three unit tests, plus a real Songloom singing-first sidecar for a 189.84-second recording. FFprobe recognized 27 WebVTT packets and 175 SubRip word packets. No music, model weights, or generated subtitle assets are committed.

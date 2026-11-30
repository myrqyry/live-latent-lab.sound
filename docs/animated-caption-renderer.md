# Native animated caption renderer repair

The optional Animated Captions source now uses double-precision timestamps,
decodes UTF-8 code points once, uploads immutable glyph coverage correctly,
and renders premultiplied color and alpha through a native effect. The
Typewriter style is exposed in its existing properties. Future words remain
hidden, per-frame animation state is reset, invalid duration is bounded,
and wrapping follows the canvas width. A failed font replacement preserves
the working font; cache eviction and texture disposal preserve ownership.

Run tests/verify-caption-renderer.sh for the isolated Linux libobs/OpenGL
pixel regression with a real font. Before repair, the fade returned blank
frames; after repair, fade and typewriter changed visible pixels, red tint
was preserved, accented text was distinct from mojibake, backward seek was
exact, and an invalid font replacement preserved output.

Scope: native renderer verified directly, without model inference. This
does not qualify the entire optional Whisper source build, other operating
systems, full Unicode shaping or bidirectional layout. Existing experimental
feature gating remains unchanged.

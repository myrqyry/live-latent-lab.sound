# Mobile RVC checkpoint reader (experimental)

Upstream: https://github.com/nasuiyile/mobile-rvc
Revision: 0d392d20d67dcb1e167aace1aa14f7c1e362c016
Source: android/app/src/main/cpp/engine/{pth_reader.cpp,pth_reader.hpp,common.hpp,json.hpp}
Copyright (c) 2026 nasuiyile. MIT license in LICENSE.

The four files are retained as a narrow portable dependency. Local changes
to pth_reader.cpp/.hpp restrict the archive, tensor and pickle formats,
and add checked bounds and resource limits. common.hpp and json.hpp are
unchanged. This is a test-only dependency; not linked or installed by
the Sound plugin. See ../../docs/rvc-mobile-native-research.md.

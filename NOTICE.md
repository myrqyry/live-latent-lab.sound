# Sound licensing and attribution

Copyright © 2026 myrqyry.

Sound's original software in this revision is licensed under the GNU General
Public License, version 3 or (at your option) any later version
(GPL-3.0-or-later); see [LICENSE](LICENSE). Previously granted licenses
for earlier revisions are unaffected. The corresponding source is available
at https://github.com/myrqyry/live-latent-lab.sound.
The OBS plugin-support template contains a GPL-2.0-or-later notice.
The pinned starter realtime handoff header retains its GPL-2.0-or-later
notice; the source revision and digest are recorded in src/runtime/origin.json.
The shared Sight GPU admission implementation and protocol regression retain
the GPL-3.0-only grant; their exact source revision and digests are recorded
in src/framework/gpu-init-admission.origin.json.
Sound is an independent plugin for [OBS Studio](https://github.com/obsproject/obs-studio).
Developed in collaboration with a trusted AI colleague; this voluntary
acknowledgment describes the development process, not a warranty of quality.

External model weights and inference libraries are not licensed by this
repository's GPL. See [dependency and distribution inventory](docs/distribution.md)
for the boundary between source, the minimal test package, and separately
provisioned components. The small negative ONNX test fixture is derived
from Microsoft's ONNX Runtime distribution; see [fixture provenance](tests/fixtures/README.md).
The CI SDK recipe is reused from obs-ui-augment via Unscene; the workflow
calls the shared obs-plugin-ci project at a pinned revision.

No affiliation with OBS, model publishers or external speech services is implied.

The starter POSIX child ownership header also retains GPL-2.0-or-later;
its source revision and digest are in src/runtime/origin.json.

The starter SPSC implementation is pinned in src/runtime/origin.json;
Sound's runtime-sized RingBuffer is a compatibility adapter preserving
the original reserved-slot capacity and stopped-reset contract.

The independently authored starter planar-spsc.hpp and audio-epoch.hpp
retain GPL-2.0-or-later. The upstream revisions and digests, plus the
downstream planar-queue validation patch and resulting digest, are in
src/runtime/origin.json. Sound retains its stem mixing and per-pipeline
timing, fault recovery and model ownership.

The native sanoTTS Tiny runtime retains Ampixa’s MIT license; the exact
source revision and license are in [third_party/sanotts](third_party/sanotts/SOURCE-PIN.md).
The hash-locked sanoTTS Python wheel retains its own notices. Voice weights
are separately acquired from the publisher, not distributed by Sound.

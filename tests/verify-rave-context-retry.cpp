#include "../tools/rave-worker/context.hpp"
#include <cassert>
#include <iostream>
#include <limits>
#include <numeric>

namespace {
using namespace sound_rave;
struct FixtureModel {
    enum class Failure { None, Latent, Output };
    Failure failure = Failure::None;
    struct Latent {
        int n_latent = 0, frames = 0;
        std::vector<float> data;
        float at(int channel, int frame) const { return data.at(channel * frames + frame); }
    };
    struct Waveform { std::vector<float> samples; uint32_t sample_rate = rate; };

    Latent encode(const std::vector<float>& pcm) const {
        Latent z{8, int(pcm.size() / context_frames), std::vector<float>(8 * pcm.size() / context_frames)};
        for (int c = 0; c < 8; ++c)
            z.data[(c + 1) * z.frames - 1] = std::accumulate(pcm.begin(), pcm.end(), float(c)) / pcm.size();
        if (failure == Failure::Latent) z.data[4 * z.frames - 1] = std::numeric_limits<float>::quiet_NaN();
        return z;
    }

    Waveform decode(const Latent& z) const {
        assert(z.data.size() == size_t(8 * z.frames));
        Waveform y{std::vector<float>(size_t(z.frames) * context_frames,
            std::accumulate(z.data.begin(), z.data.end(), 0.f))};
        if (failure == Failure::Output) y.samples.back() = std::numeric_limits<float>::quiet_NaN();
        return y;
    }
};

void retry(FixtureModel::Failure failure) {
    FixtureModel model, clean_model;
    StreamContext<FixtureModel> stream(model), clean(clean_model);
    Request req;
    req.count = context_frames;
    std::vector<float> left(context_frames), right(context_frames);
    for (; req.sequence < 45; ++req.sequence) {
        std::fill(left.begin(), left.end(), .011f * req.sequence);
        std::fill(right.begin(), right.end(), .008f * req.sequence);
        auto l = left, r = right;
        assert(stream.process(req, l.data(), r.data()));
        assert(clean.process(req, left.data(), right.data()));
        assert(l == left && r == right);
    }
    left.assign(context_frames, .2f);
    right.assign(context_frames, .8f);
    const auto dry_left = left, dry_right = right;
    model.failure = failure;
    bool rejected = false;
    try {
        stream.process(req, left.data(), right.data());
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected && left == dry_left && right == dry_right);
    model.failure = FixtureModel::Failure::None;
    auto ref_left = dry_left, ref_right = dry_right;
    assert(stream.process(req, left.data(), right.data()));
    assert(clean.process(req, ref_left.data(), ref_right.data()));
    assert(left == ref_left && right == ref_right);
}
}
int main() {
    retry(FixtureModel::Failure::Latent);
    retry(FixtureModel::Failure::Output);
    std::cout << "RAVE_CONTEXT_ATOMIC_RETRY_PASS\n";
}

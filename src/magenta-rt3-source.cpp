// SPDX-License-Identifier: GPL-3.0-or-later
// OBS source frontend for Magenta RealTime 3 (E-02).
// Speaks LLMRT301 over a private Unix socket to the isolated
// sound-mrt3-native worker. Zero audiocpp.h linkage in the OBS plugin DSO.
#ifdef SOUND_WITH_MAGENTA_RT3

#include "framework/creative-receipts.hpp"
#include "framework/magenta_realtime_3.hpp"
#include "framework/stem-managed-worker.hpp"
#include "framework/worker_transport.hpp"

#include <media-io/audio-io.h>
#include <obs-module.h>
#include <util/platform.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

using namespace std::chrono_literals;
using sound_magenta_rt3::kDefaultDurationSec;
using sound_magenta_rt3::kMaxStyleRvqLevels;
using sound_magenta_rt3::kMaxTopK;
using sound_magenta_rt3::kMinDurationSec;
using sound_magenta_rt3::kOutputChannels;
using sound_magenta_rt3::kSampleRate;

constexpr size_t kFrameHeaderBytes = 40;
constexpr uint32_t kProtocolVersion = 1;
constexpr size_t kMaxReplyFrames = size_t(kSampleRate) * 600; // 10 min hard cap

inline uint32_t get_le32(const unsigned char* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
           (uint32_t(p[3]) << 24);
}

inline void put_le32(unsigned char* p, uint32_t value) {
    p[0] = uint8_t(value);
    p[1] = uint8_t(value >> 8);
    p[2] = uint8_t(value >> 16);
    p[3] = uint8_t(value >> 24);
}

struct Config {
    std::string model_path;
    std::string worker_path;
    std::string backend = "cuda";
    std::string mode = "streaming";
    std::string text_style;
    std::string target_role = "masked";
    double temperature = 1.0;
    int top_k = 30;
    uint32_t seed = 0;
    double duration_sec = kDefaultDurationSec;
    double guidance_scale = 1.4;
    double audio_guidance_scale = 0.6;
    double role_guidance_scale = 3.6;
    int style_rvq_levels = 6;
    bool use_mapper = true;
};

struct Clip {
    std::vector<float> pcm; // planar stereo: [L0..L(N-1), R0..R(N-1)]
    size_t frames = 0;
};

enum class Job { None, Generate };

struct State {
    explicit State(obs_source_t* s) : source(s) {}

    obs_source_t* source = nullptr;
    std::mutex mutex;
    std::condition_variable cv;
    std::thread worker;

    std::mutex sock_mutex;
    int active_fd = -1;

    Config config;
    Job pending = Job::None;
    bool worker_busy = false;
    lll_creative::Receipts receipts;

    std::atomic<bool> active{false};
    std::atomic<bool> enabled{true};
    std::atomic<bool> closing{false};
    std::atomic<uint64_t> epoch{0};
    std::atomic<uint64_t> started{0};
    std::atomic<uint64_t> completed{0};
    std::atomic<uint64_t> played{0};
    std::atomic<uint64_t> failed{0};
    std::atomic<uint32_t> seq{0};

    std::string stage = "idle";
    std::string message = "Ready";

    bool current(uint64_t e) const {
        return !closing.load() && active.load() && enabled.load() && epoch.load() == e;
    }
};

void cancel_socket(State& s) {
    std::lock_guard<std::mutex> lock(s.sock_mutex);
    if (s.active_fd >= 0) ::shutdown(s.active_fd, SHUT_RDWR);
}

void invalidate(State& s) {
    s.epoch.fetch_add(1);
    s.pending = Job::None;
    cancel_socket(s);
    s.cv.notify_all();
}

void set_status(State& s, uint64_t epoch, const char* stage, const std::string& msg) {
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.current(epoch)) {
        s.stage = stage;
        s.message = msg;
    }
}

std::string default_worker_path() {
    const char* mod_path = obs_get_module_binary_path(obs_current_module());
    if (!mod_path || !*mod_path) return {};
    return (std::filesystem::path(mod_path).parent_path() / "sound-mrt3-native").string();
}

// Builds and validates MRT3 request options.
// Enforces omitting duration_sec whenever audio input is supplied.
bool build_and_validate_request(const Config& cfg,
                                bool has_audio_input,
                                int input_sample_rate,
                                int input_channels,
                                sound_magenta_rt3::RequestOptions& opts,
                                std::string& error) {
    opts = sound_magenta_rt3::RequestOptions{};
    if (!sound_magenta_rt3::parse_target_role(cfg.target_role, opts.target_role)) {
        error = "Invalid target_role";
        return false;
    }
    opts.temperature = cfg.temperature;
    opts.top_k = cfg.top_k;
    opts.seed = cfg.seed;
    opts.guidance_scale = cfg.guidance_scale;
    opts.audio_guidance_scale = cfg.audio_guidance_scale;
    opts.role_guidance_scale = cfg.role_guidance_scale;
    opts.style_rvq_levels = cfg.style_rvq_levels;
    opts.use_mapper = cfg.use_mapper;
    opts.has_audio_input = has_audio_input;

    if (has_audio_input) {
        opts.duration_sec.reset();
        opts.input_sample_rate = input_sample_rate;
        opts.input_channels = input_channels;
    } else {
        opts.duration_sec = cfg.duration_sec;
    }

    return sound_magenta_rt3::validate(opts, error);
}

struct PlayClock {
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    const uint64_t clock = os_gettime_ns();
    uint64_t emitted = 0;

    std::chrono::nanoseconds elapsed() const {
        return std::chrono::seconds(emitted / kSampleRate) +
               std::chrono::nanoseconds((emitted % kSampleRate) * 1000000000ULL / kSampleRate);
    }
};

bool play_clip(State& s, const Clip& clip, uint64_t epoch) {
    constexpr size_t block = kSampleRate / 50; // 20 ms (960 frames)
    if (clip.frames == 0 || clip.pcm.size() != clip.frames * size_t(kOutputChannels)) return false;

    PlayClock clock;
    for (size_t i = 0; i < clip.frames; i += block) {
        const auto elapsed = clock.elapsed();
        {
            std::unique_lock<std::mutex> lock(s.mutex);
            s.cv.wait_until(lock, clock.start + elapsed, [&] { return !s.current(epoch); });
        }
        if (!s.current(epoch) || std::chrono::steady_clock::now() > clock.start + elapsed + 250ms) {
            return false;
        }
        obs_source_audio out{};
        out.data[0] = reinterpret_cast<const uint8_t*>(clip.pcm.data() + i);
        out.data[1] = reinterpret_cast<const uint8_t*>(clip.pcm.data() + clip.frames + i);
        out.frames = uint32_t(std::min(block, clip.frames - i));
        out.format = AUDIO_FORMAT_FLOAT_PLANAR;
        out.speakers = SPEAKERS_STEREO;
        out.samples_per_sec = uint32_t(kSampleRate);
        out.timestamp = clock.clock + uint64_t(elapsed.count());
        obs_source_output_audio(s.source, &out);
        clock.emitted += out.frames;
    }

    std::unique_lock<std::mutex> lock(s.mutex);
    s.cv.wait_until(lock, clock.start + clock.elapsed(), [&] { return !s.current(epoch); });
    return s.current(epoch);
}

bool exchange_llmrt301(State& s,
                       const std::string& socket_path,
                       const std::vector<float>& in_pcm,
                       uint32_t in_frames,
                       uint32_t in_rate,
                       uint32_t in_channels,
                       uint32_t seq,
                       uint64_t epoch,
                       Clip& out_clip,
                       std::string& error) {
    struct stat st{};
    if (socket_path.empty() || socket_path.size() >= sizeof(sockaddr_un{}.sun_path) ||
        ::lstat(socket_path.c_str(), &st) != 0 || !S_ISSOCK(st.st_mode) ||
        st.st_uid != ::geteuid() || (st.st_mode & 077) != 0) {
        error = "Invalid private worker socket";
        return false;
    }
    if (in_frames > 0 && in_pcm.size() != size_t(in_frames) * size_t(in_channels)) {
        error = "Input audio payload size mismatch";
        return false;
    }

    int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        error = "Failed to open Unix socket";
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(s.sock_mutex);
        if (!s.current(epoch)) {
            ::close(fd);
            error = "Cancelled";
            return false;
        }
        s.active_fd = fd;
    }
    struct FdGuard {
        State& st;
        int fd;
        ~FdGuard() {
            {
                std::lock_guard<std::mutex> lock(st.sock_mutex);
                if (st.active_fd == fd) st.active_fd = -1;
            }
            ::close(fd);
        }
    } guard{s, fd};

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, socket_path.c_str(), socket_path.size() + 1);
    if (::connect(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
        error = "Failed to connect to Magenta RealTime 3 worker";
        return false;
    }

    const auto deadline = sound_transport::TransportClock::now() + 60s;
    auto cancel = [&]() {
        return s.current(epoch) ? sound_transport::TransferCode::ok
                                : sound_transport::TransferCode::cancelled;
    };
    auto transfer = [&](void* data, size_t bytes, bool write) -> bool {
        const auto res = sound_transport::transfer_exact(fd, data, bytes, write, deadline, cancel);
        if (res.code != sound_transport::TransferCode::ok) {
            error = std::string("LLMRT301 transport ") + sound_transport::transfer_name(res.code);
            return false;
        }
        return true;
    };

    unsigned char req[kFrameHeaderBytes]{};
    std::memcpy(req, "LLMRT301", 8);
    put_le32(req + 8, kProtocolVersion);
    put_le32(req + 12, in_frames > 0 ? in_rate : uint32_t(kSampleRate));
    put_le32(req + 16, in_frames);
    put_le32(req + 20, in_frames > 0 ? in_channels : 0);
    put_le32(req + 24, seq);
    put_le32(req + 28, 0);
    put_le32(req + 32, 0);
    put_le32(req + 36, 0);

    if (!transfer(req, sizeof(req), true)) return false;
    if (in_frames > 0 &&
        !transfer(const_cast<float*>(in_pcm.data()), in_pcm.size() * sizeof(float), true)) {
        return false;
    }

    unsigned char reply[kFrameHeaderBytes]{};
    if (!transfer(reply, sizeof(reply), false)) return false;
    if (std::memcmp(reply, "LLMRT301", 8) != 0 || get_le32(reply + 8) != kProtocolVersion ||
        get_le32(reply + 24) != seq) {
        error = "Invalid LLMRT301 reply header";
        return false;
    }
    if (get_le32(reply + 28) != 1 || get_le32(reply + 32) != 0) {
        error = "Magenta RealTime 3 worker rejected request";
        return false;
    }
    const uint32_t out_rate = get_le32(reply + 12);
    const uint32_t out_frames = get_le32(reply + 16);
    const uint32_t out_channels = get_le32(reply + 20);
    if (out_rate != uint32_t(kSampleRate) || out_channels != uint32_t(kOutputChannels) ||
        out_frames == 0 || out_frames > kMaxReplyFrames) {
        error = "Unexpected Magenta RealTime 3 audio format";
        return false;
    }

    std::vector<float> interleaved(size_t(out_frames) * size_t(kOutputChannels));
    if (!transfer(interleaved.data(), interleaved.size() * sizeof(float), false)) return false;

    float peak = 0.0f;
    out_clip.frames = out_frames;
    out_clip.pcm.resize(size_t(out_frames) * size_t(kOutputChannels));
    for (size_t i = 0; i < out_frames; ++i) {
        const float l = interleaved[i * 2];
        const float r = interleaved[i * 2 + 1];
        if (!std::isfinite(l) || !std::isfinite(r)) {
            error = "Nonfinite Magenta RealTime 3 output sample";
            return false;
        }
        out_clip.pcm[i] = l;
        out_clip.pcm[out_frames + i] = r;
        peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
    }
    if (peak > 0.75f) {
        const float scale = 0.75f / peak;
        for (float& sample : out_clip.pcm) sample *= scale;
    }
    return true;
}

void run_generate(State& s, const Config& cfg, uint64_t epoch) {
    sound_magenta_rt3::Mode mode = sound_magenta_rt3::Mode::Streaming;
    if (!sound_magenta_rt3::parse_mode(cfg.mode, mode)) {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.receipts.set(epoch, "rejected", true);
        if (s.current(epoch)) {
            ++s.failed;
            s.stage = "idle";
            s.message = "Invalid mode (expected streaming or offline)";
        }
        return;
    }

    // Masked-input generation (no audio payload supplied).
    const std::vector<float> empty_pcm;
    const bool has_audio_input = false;
    sound_magenta_rt3::RequestOptions req_opts{};
    std::string error;
    if (!build_and_validate_request(cfg, has_audio_input, 0, 0, req_opts, error) ||
        cfg.model_path.empty()) {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.receipts.set(epoch, "rejected", true);
        if (s.current(epoch)) {
            ++s.failed;
            s.stage = "idle";
            s.message = cfg.model_path.empty() ? "Select a local Magenta RealTime 3 GGUF file"
                                               : error;
        }
        return;
    }

    const std::string helper = cfg.worker_path.empty() ? default_worker_path() : cfg.worker_path;
    std::vector<std::string> extra_args{
        "--backend", cfg.backend,
        "--mode", cfg.mode,
        "--target-role", cfg.target_role,
        "--temperature", std::to_string(cfg.temperature),
        "--top-k", std::to_string(cfg.top_k),
        "--seed", std::to_string(cfg.seed),
        "--guidance-scale", std::to_string(cfg.guidance_scale),
        "--audio-guidance-scale", std::to_string(cfg.audio_guidance_scale),
        "--role-guidance-scale", std::to_string(cfg.role_guidance_scale),
        "--style-rvq-levels", std::to_string(cfg.style_rvq_levels),
        "--use-mapper", cfg.use_mapper ? "true" : "false",
    };
    if (!cfg.text_style.empty()) {
        extra_args.push_back("--text");
        extra_args.push_back(cfg.text_style);
    }
    if (req_opts.duration_sec.has_value()) {
        extra_args.push_back("--duration-sec");
        extra_args.push_back(std::to_string(*req_opts.duration_sec));
    }
    stts::StemManagedWorker managed;
    set_status(s, epoch, "starting", "Starting Magenta RealTime 3 worker");
    if (!managed.start_native(helper, cfg.model_path, extra_args)) {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.receipts.set(epoch, "failed", true);
        if (s.current(epoch)) {
            ++s.failed;
            s.stage = "idle";
            s.message = "Unable to spawn sound-mrt3-native worker";
        }
        return;
    }

    if (!managed.wait_ready([&] { return s.current(epoch); }, 60s)) {
        const std::string worker_err = managed.error();
        managed.stop();
        std::lock_guard<std::mutex> lock(s.mutex);
        s.receipts.set(epoch, s.current(epoch) ? "failed" : "cancelled", true);
        if (s.current(epoch)) {
            ++s.failed;
            s.stage = "idle";
            s.message =
                worker_err.empty() ? "Magenta RealTime 3 worker failed to become ready" : worker_err;
        }
        return;
    }

    set_status(s, epoch, "generating", "Generating masked-input audio");
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.receipts.set(epoch, "running", false);
    }

    Clip clip;
    const uint32_t seq = s.seq.fetch_add(1) + 1;
    const bool ok =
        exchange_llmrt301(s, managed.path(), empty_pcm, 0, uint32_t(kSampleRate), 0, seq, epoch,
                          clip, error);
    managed.stop();

    if (!ok) {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.receipts.set(epoch, s.current(epoch) ? "failed" : "cancelled", true);
        if (s.current(epoch)) {
            ++s.failed;
            s.stage = "idle";
            s.message = error.empty() ? "Magenta RealTime 3 generation failed" : error;
        }
        return;
    }

    {
        std::lock_guard<std::mutex> lock(s.mutex);
        if (!s.current(epoch)) {
            s.receipts.set(epoch, "cancelled", true);
            return;
        }
        ++s.completed;
        s.stage = "playing";
        s.message = "Playing stereo 48 kHz output";
    }

    const bool played = play_clip(s, clip, epoch);
    std::lock_guard<std::mutex> lock(s.mutex);
    if (played) {
        ++s.played;
        s.receipts.set(epoch, "completed", true);
        s.stage = "idle";
        s.message = "Playback complete";
    } else {
        s.receipts.set(epoch, "cancelled", true);
        if (s.current(epoch)) {
            s.stage = "idle";
            s.message = "Playback interrupted";
        }
    }
}

void worker_loop(State* s) {
    for (;;) {
        Config cfg;
        Job job = Job::None;
        uint64_t epoch = 0;
        {
            std::unique_lock<std::mutex> lock(s->mutex);
            s->cv.wait(lock, [&] { return s->closing.load() || s->pending != Job::None; });
            if (s->closing.load()) break;
            job = s->pending;
            s->pending = Job::None;
            cfg = s->config;
            epoch = s->epoch.load();
            s->worker_busy = true;
            ++s->started;
            s->receipts.set(epoch, "running", false);
        }

        if (job == Job::Generate && s->current(epoch)) {
            run_generate(*s, cfg, epoch);
        } else {
            std::lock_guard<std::mutex> lock(s->mutex);
            s->receipts.set(epoch, "cancelled", true);
        }

        std::lock_guard<std::mutex> lock(s->mutex);
        s->worker_busy = false;
    }
}

void enqueue_generate(State& s) {
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.closing.load() || !s.active.load() || !s.enabled.load()) return;
    invalidate(s);
    const uint64_t id = s.epoch.load();
    s.receipts.admit(id);
    s.pending = Job::Generate;
    s.stage = "queued";
    s.message = "Queued generation";
    s.cv.notify_all();
}

void stop_cancel(State& s) {
    std::lock_guard<std::mutex> lock(s.mutex);
    const uint64_t prev = s.epoch.load();
    invalidate(s);
    s.receipts.set(prev, "cancelled", true);
    s.stage = "idle";
    s.message = "Stopped";
}

bool on_generate_clicked(obs_properties_t*, obs_property_t*, void* data) {
    enqueue_generate(*static_cast<State*>(data));
    return true;
}

bool on_stop_clicked(obs_properties_t*, obs_property_t*, void* data) {
    stop_cancel(*static_cast<State*>(data));
    return true;
}

void on_enabled(void* data, calldata_t* cd) {
    auto* s = static_cast<State*>(data);
    const bool en = calldata_bool(cd, "enabled");
    std::lock_guard<std::mutex> lock(s->mutex);
    s->enabled = en;
    if (!en) {
        const uint64_t prev = s->epoch.load();
        invalidate(*s);
        s->receipts.set(prev, "cancelled", true);
        s->stage = "idle";
        s->message = "Disabled";
    }
}

void activate(void* data) {
    auto* s = static_cast<State*>(data);
    std::lock_guard<std::mutex> lock(s->mutex);
    s->active = true;
}

void deactivate(void* data) {
    auto* s = static_cast<State*>(data);
    std::lock_guard<std::mutex> lock(s->mutex);
    s->active = false;
    const uint64_t prev = s->epoch.load();
    invalidate(*s);
    s->receipts.set(prev, "cancelled", true);
    s->stage = "idle";
    s->message = "Deactivated";
}

void update(void* data, obs_data_t* settings) {
    auto* s = static_cast<State*>(data);
    std::lock_guard<std::mutex> lock(s->mutex);
    s->config.model_path = obs_data_get_string(settings, "model_path");
    s->config.worker_path = obs_data_get_string(settings, "worker_path");
    s->config.backend = obs_data_get_string(settings, "backend");
    if (s->config.backend.empty()) s->config.backend = "cuda";
    s->config.mode = obs_data_get_string(settings, "mode");
    if (s->config.mode.empty()) s->config.mode = "streaming";
    s->config.text_style = obs_data_get_string(settings, "text_style");
    s->config.target_role = obs_data_get_string(settings, "target_role");
    if (s->config.target_role.empty()) s->config.target_role = "masked";
    s->config.temperature = obs_data_get_double(settings, "temperature");
    s->config.top_k = int(obs_data_get_int(settings, "top_k"));
    const long long raw_seed = obs_data_get_int(settings, "seed");
    s->config.seed = raw_seed < 0 ? 0u : uint32_t(raw_seed);
    s->config.duration_sec = obs_data_get_double(settings, "duration_sec");
    s->config.guidance_scale = obs_data_get_double(settings, "guidance_scale");
    s->config.audio_guidance_scale = obs_data_get_double(settings, "audio_guidance_scale");
    s->config.role_guidance_scale = obs_data_get_double(settings, "role_guidance_scale");
    s->config.style_rvq_levels = int(obs_data_get_int(settings, "style_rvq_levels"));
    s->config.use_mapper = obs_data_get_bool(settings, "use_mapper");
}

void defaults(obs_data_t* settings) {
    obs_data_set_default_string(settings, "backend", "cuda");
    obs_data_set_default_string(settings, "mode", "streaming");
    obs_data_set_default_string(settings, "target_role", "masked");
    obs_data_set_default_double(settings, "temperature", 1.0);
    obs_data_set_default_int(settings, "top_k", 30);
    obs_data_set_default_int(settings, "seed", 0);
    obs_data_set_default_double(settings, "duration_sec", kDefaultDurationSec);
    obs_data_set_default_double(settings, "guidance_scale", 1.4);
    obs_data_set_default_double(settings, "audio_guidance_scale", 0.6);
    obs_data_set_default_double(settings, "role_guidance_scale", 3.6);
    obs_data_set_default_int(settings, "style_rvq_levels", 6);
    obs_data_set_default_bool(settings, "use_mapper", true);
}

obs_properties_t* props(void* data) {
    auto* s = static_cast<State*>(data);
    obs_properties_t* p = obs_properties_create();

    obs_properties_add_path(p, "model_path", "Model GGUF", OBS_PATH_FILE,
                            "Magenta RT3 GGUF (*.gguf)", nullptr);
    obs_properties_add_path(p, "worker_path", "Worker binary (optional)", OBS_PATH_FILE,
                            "Executable (*)", nullptr);

    auto* backend = obs_properties_add_list(p, "backend", "Backend", OBS_COMBO_TYPE_LIST,
                                            OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(backend, "CUDA", "cuda");
    obs_property_list_add_string(backend, "CPU", "cpu");

    auto* mode = obs_properties_add_list(p, "mode", "Mode", OBS_COMBO_TYPE_LIST,
                                         OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(mode, "Streaming", "streaming");
    obs_property_list_add_string(mode, "Offline", "offline");

    obs_properties_add_text(p, "text_style", "Text style (optional)", OBS_TEXT_DEFAULT);

    auto* role = obs_properties_add_list(p, "target_role", "Target role", OBS_COMBO_TYPE_LIST,
                                         OBS_COMBO_FORMAT_STRING);
    for (const auto r : sound_magenta_rt3::kAllTargetRoles) {
        const char* name = sound_magenta_rt3::to_string(r);
        obs_property_list_add_string(role, name, name);
    }

    obs_properties_add_float(p, "temperature", "Temperature", 0.0, 4.0, 0.05);
    obs_properties_add_int(p, "top_k", "Top-K", 0, kMaxTopK, 1);
    obs_properties_add_int(p, "seed", "Seed", 0, 2147483647, 1);
    obs_properties_add_float(p, "duration_sec", "Duration (s, masked-input only)", kMinDurationSec,
                             600.0, 0.5);
    obs_properties_add_float(p, "guidance_scale", "Guidance scale", -1.0, 4.0, 0.1);
    obs_properties_add_float(p, "audio_guidance_scale", "Audio guidance scale", 0.0, 2.0, 0.1);
    obs_properties_add_float(p, "role_guidance_scale", "Role guidance scale", -1.0, 4.0, 0.1);
    obs_properties_add_int_slider(p, "style_rvq_levels", "Style RVQ levels", 0, kMaxStyleRvqLevels,
                                  1);
    obs_properties_add_bool(p, "use_mapper", "Use mapper");

    obs_properties_add_button(p, "generate", "Generate", on_generate_clicked);
    obs_properties_add_button(p, "stop_cancel", "Stop / Cancel", on_stop_clicked);

    std::string status_text;
    {
        std::lock_guard<std::mutex> lock(s->mutex);
        status_text = "Stage: " + s->stage + " | " + s->message;
    }
    obs_properties_add_text(p, "status", status_text.c_str(), OBS_TEXT_INFO);
    obs_properties_add_text(p, "attribution", sound_magenta_rt3::kAttribution, OBS_TEXT_INFO);
    return p;
}

void proc_status(void* data, calldata_t* cd) {
    auto* s = static_cast<State*>(data);
    std::lock_guard<std::mutex> lock(s->mutex);
    calldata_set_int(cd, "started", int64_t(s->started.load()));
    calldata_set_int(cd, "completed", int64_t(s->completed.load()));
    calldata_set_int(cd, "played", int64_t(s->played.load()));
    calldata_set_int(cd, "failed", int64_t(s->failed.load()));
    calldata_set_string(cd, "stage", s->stage.c_str());
    calldata_set_string(cd, "message", s->message.c_str());
}

void proc_request_status(void* data, calldata_t* cd) {
    auto* s = static_cast<State*>(data);
    std::lock_guard<std::mutex> lock(s->mutex);
    const int64_t req = calldata_int(cd, "request");
    calldata_set_string(cd, "state", req > 0 ? s->receipts.get(uint64_t(req)) : "unknown");
}

void* create(obs_data_t* settings, obs_source_t* source) {
    try {
        auto s = std::make_unique<State>(source);
        update(s.get(), settings);
        s->worker = std::thread(worker_loop, s.get());
        signal_handler_connect(obs_source_get_signal_handler(source), "enable", on_enabled,
                               s.get());
        proc_handler_add(
            obs_source_get_proc_handler(source),
            "void sound_magenta_rt3_status_v1(out int started, out int completed, out int played, out int failed, out string stage, out string message)",
            proc_status, s.get());
        proc_handler_add(
            obs_source_get_proc_handler(source),
            "void sound_magenta_rt3_request_status_v1(in int request, out string state)",
            proc_request_status, s.get());
        return s.release();
    } catch (...) {
        return nullptr;
    }
}

void destroy(void* data) {
    auto* s = static_cast<State*>(data);
    signal_handler_disconnect(obs_source_get_signal_handler(s->source), "enable", on_enabled, s);
    {
        std::lock_guard<std::mutex> lock(s->mutex);
        s->closing = true;
        invalidate(*s);
    }
    if (s->worker.joinable()) s->worker.join();
    delete s;
}

const char* get_name(void*) {
    return "lll.sound Magenta RealTime 3";
}

} // namespace

void register_sound_magenta_rt3() {
    static obs_source_info info = [] {
        obs_source_info x{};
        x.id = "lll.sound.magenta_rt3";
        x.type = OBS_SOURCE_TYPE_INPUT;
        x.output_flags = OBS_SOURCE_AUDIO;
        x.get_name = get_name;
        x.create = create;
        x.destroy = destroy;
        x.get_defaults = defaults;
        x.get_properties = props;
        x.update = update;
        x.activate = activate;
        x.deactivate = deactivate;
        return x;
    }();
    obs_register_source(&info);
}

#endif // SOUND_WITH_MAGENTA_RT3

// SPDX-License-Identifier: GPL-3.0-or-later
// OBS source frontend for ACE Music V1 Flash (E-01).
// Speaks LLACEM01 over a private Unix socket to the isolated
// sound-ace-music-native worker. Zero audiocpp.h linkage in the OBS plugin DSO.
#ifdef SOUND_WITH_ACE_MUSIC

#include "framework/ace_music_v1_flash.hpp"
#include "framework/creative-receipts.hpp"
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
using sound_ace_music::kDefaultDurationSec;
using sound_ace_music::kDefaultInferenceSteps;
using sound_ace_music::kDefaultLoopDepth;
using sound_ace_music::kDefaultSeed;
using sound_ace_music::kDefaultVaeTileFrames;
using sound_ace_music::kMaxDurationSec;
using sound_ace_music::kMaxVaeTileFrames;
using sound_ace_music::kMinDurationSec;
using sound_ace_music::kMinVaeTileFrames;
using sound_ace_music::kOutputChannels;
using sound_ace_music::kSampleRate;

constexpr size_t kFrameHeaderBytes = 40;
constexpr uint32_t kProtocolVersion = 1;
constexpr size_t kMaxTextBytes = 65536;
constexpr size_t kMaxLyricsBytes = 262144;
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
    std::string mode = "offline";
    std::string prompt;
    std::string lyrics;
    uint32_t seed = kDefaultSeed;
    double duration_sec = kDefaultDurationSec;
    // Default to balanced mem_saver so low-VRAM GPUs stay within budget.
    std::string mem_saver = "balanced";
    int vae_tile_frames = kDefaultVaeTileFrames;
    int steps = kDefaultInferenceSteps;
    int loop_depth = kDefaultLoopDepth;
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
    return (std::filesystem::path(mod_path).parent_path() / "sound-ace-music-native").string();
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

bool exchange_llacem01(State& s,
                       const std::string& socket_path,
                       const std::string& prompt,
                       const std::string& lyrics,
                       uint32_t seq,
                       uint64_t epoch,
                       Clip& out_clip,
                       std::string& error) {
    if (prompt.empty() || prompt.size() > kMaxTextBytes) {
        error = "Prompt must be 1..65536 bytes";
        return false;
    }
    if (lyrics.size() > kMaxLyricsBytes) {
        error = "Lyrics exceed 262144 bytes";
        return false;
    }
    struct stat st{};
    if (socket_path.empty() || socket_path.size() >= sizeof(sockaddr_un{}.sun_path) ||
        ::lstat(socket_path.c_str(), &st) != 0 || !S_ISSOCK(st.st_mode) ||
        st.st_uid != ::geteuid() || (st.st_mode & 077) != 0) {
        error = "Invalid private worker socket";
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
        error = "Failed to connect to ACE Music worker";
        return false;
    }

    const auto deadline = sound_transport::TransportClock::now() + 300s;
    auto cancel = [&]() {
        return s.current(epoch) ? sound_transport::TransferCode::ok
                                : sound_transport::TransferCode::cancelled;
    };
    auto transfer = [&](void* data, size_t bytes, bool write) -> bool {
        const auto res = sound_transport::transfer_exact(fd, data, bytes, write, deadline, cancel);
        if (res.code != sound_transport::TransferCode::ok) {
            error = std::string("LLACEM01 transport ") + sound_transport::transfer_name(res.code);
            return false;
        }
        return true;
    };

    unsigned char req[kFrameHeaderBytes]{};
    std::memcpy(req, "LLACEM01", 8);
    put_le32(req + 8, kProtocolVersion);
    put_le32(req + 12, uint32_t(prompt.size()));
    put_le32(req + 16, uint32_t(lyrics.size()));
    put_le32(req + 20, 0);
    put_le32(req + 24, seq);
    put_le32(req + 28, 0);
    put_le32(req + 32, 0);
    put_le32(req + 36, 0);

    if (!transfer(req, sizeof(req), true)) return false;
    if (!transfer(const_cast<char*>(prompt.data()), prompt.size(), true)) return false;
    if (!lyrics.empty() && !transfer(const_cast<char*>(lyrics.data()), lyrics.size(), true)) {
        return false;
    }

    unsigned char reply[kFrameHeaderBytes]{};
    if (!transfer(reply, sizeof(reply), false)) return false;
    if (std::memcmp(reply, "LLACEM01", 8) != 0 || get_le32(reply + 8) != kProtocolVersion ||
        get_le32(reply + 24) != seq) {
        error = "Invalid LLACEM01 reply header";
        return false;
    }
    if (get_le32(reply + 28) != 1 || get_le32(reply + 32) != 0) {
        error = "ACE Music worker rejected request";
        return false;
    }
    const uint32_t out_rate = get_le32(reply + 12);
    const uint32_t out_frames = get_le32(reply + 16);
    const uint32_t out_channels = get_le32(reply + 20);
    if (out_rate != uint32_t(kSampleRate) || out_channels != uint32_t(kOutputChannels) ||
        out_frames == 0 || out_frames > kMaxReplyFrames) {
        error = "Unexpected ACE Music audio format";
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
            error = "Nonfinite ACE Music output sample";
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

bool validate_config(const Config& cfg, std::string& error) {
    sound_ace_music::Mode mode = sound_ace_music::Mode::Offline;
    if (!sound_ace_music::parse_mode(cfg.mode, mode)) {
        error = "Invalid mode (expected offline or streaming)";
        return false;
    }
    sound_ace_music::SessionOptions sopts{};
    if (!sound_ace_music::parse_mem_saver(cfg.mem_saver, sopts.mem_saver)) {
        error = "Invalid mem_saver (expected off, balanced, or aggressive)";
        return false;
    }
    sopts.vae_tile_frames = cfg.vae_tile_frames;
    if (!sound_ace_music::validate(sopts, mode, error)) return false;

    sound_ace_music::RequestOptions ropts{};
    ropts.text = cfg.prompt;
    ropts.lyrics = cfg.lyrics;
    ropts.duration_sec = cfg.duration_sec;
    ropts.seed = cfg.seed;
    ropts.num_inference_steps = cfg.steps;
    ropts.loop_depth = cfg.loop_depth;
    if (!sound_ace_music::validate(ropts, mode, error)) return false;

    if (cfg.model_path.empty() || cfg.prompt.empty()) {
        error = "Select a local ACE Music GGUF file and enter a prompt";
        return false;
    }
    return true;
}

void run_generate(State& s, const Config& cfg, uint64_t epoch) {
    std::string error;
    if (!validate_config(cfg, error)) {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.receipts.set(epoch, "rejected", true);
        if (s.current(epoch)) {
            ++s.failed;
            s.stage = "idle";
            s.message = error;
        }
        return;
    }

    const std::string helper = cfg.worker_path.empty() ? default_worker_path() : cfg.worker_path;
    const std::vector<std::string> extra_args{
        "--backend", cfg.backend,
        "--mode", cfg.mode,
        "--mem-saver", cfg.mem_saver,
        "--vae-tile-frames", std::to_string(cfg.vae_tile_frames),
        "--duration-sec", std::to_string(cfg.duration_sec),
        "--steps", std::to_string(cfg.steps),
        "--loop-depth", std::to_string(cfg.loop_depth),
        "--seed", std::to_string(cfg.seed),
    };
    stts::StemManagedWorker managed;
    set_status(s, epoch, "starting", "Starting ACE Music worker");
    if (!managed.start_native(helper, cfg.model_path, extra_args)) {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.receipts.set(epoch, "failed", true);
        if (s.current(epoch)) {
            ++s.failed;
            s.stage = "idle";
            s.message = "Unable to spawn sound-ace-music-native worker";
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
            s.message = worker_err.empty() ? "ACE Music worker failed to become ready" : worker_err;
        }
        return;
    }

    set_status(s, epoch, "generating", "Generating audio");
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.receipts.set(epoch, "running", false);
    }

    Clip clip;
    const uint32_t seq = s.seq.fetch_add(1) + 1;
    const bool ok =
        exchange_llacem01(s, managed.path(), cfg.prompt, cfg.lyrics, seq, epoch, clip, error);
    managed.stop();

    if (!ok) {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.receipts.set(epoch, s.current(epoch) ? "failed" : "cancelled", true);
        if (s.current(epoch)) {
            ++s.failed;
            s.stage = "idle";
            s.message = error.empty() ? "ACE Music generation failed" : error;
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
    if (s->config.mode.empty()) s->config.mode = "offline";
    s->config.prompt = obs_data_get_string(settings, "prompt");
    s->config.lyrics = obs_data_get_string(settings, "lyrics");
    const long long raw_seed = obs_data_get_int(settings, "seed");
    s->config.seed = raw_seed < 0 ? kDefaultSeed : uint32_t(raw_seed);
    s->config.duration_sec = obs_data_get_double(settings, "duration_sec");
    s->config.mem_saver = obs_data_get_string(settings, "mem_saver");
    if (s->config.mem_saver.empty()) s->config.mem_saver = "balanced";
    s->config.vae_tile_frames = int(obs_data_get_int(settings, "vae_tile_frames"));
}

void defaults(obs_data_t* settings) {
    obs_data_set_default_string(settings, "backend", "cuda");
    obs_data_set_default_string(settings, "mode", "offline");
    obs_data_set_default_int(settings, "seed", int64_t(kDefaultSeed));
    obs_data_set_default_double(settings, "duration_sec", kDefaultDurationSec);
    // Low-VRAM safe default.
    obs_data_set_default_string(settings, "mem_saver", "balanced");
    obs_data_set_default_int(settings, "vae_tile_frames", kDefaultVaeTileFrames);
}

obs_properties_t* props(void* data) {
    auto* s = static_cast<State*>(data);
    obs_properties_t* p = obs_properties_create();

    obs_properties_add_path(p, "model_path", "Model GGUF", OBS_PATH_FILE,
                            "ACE Music GGUF (*.gguf)", nullptr);
    obs_properties_add_path(p, "worker_path", "Worker binary (optional)", OBS_PATH_FILE,
                            "Executable (*)", nullptr);

    auto* backend = obs_properties_add_list(p, "backend", "Backend", OBS_COMBO_TYPE_LIST,
                                            OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(backend, "CUDA", "cuda");
    obs_property_list_add_string(backend, "CPU", "cpu");

    auto* mode = obs_properties_add_list(p, "mode", "Mode", OBS_COMBO_TYPE_LIST,
                                         OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(mode, "Offline", "offline");
    obs_property_list_add_string(mode, "Streaming", "streaming");

    obs_properties_add_text(p, "prompt", "Prompt", OBS_TEXT_MULTILINE);
    obs_properties_add_text(p, "lyrics", "Lyrics (optional)", OBS_TEXT_MULTILINE);
    obs_properties_add_int(p, "seed", "Seed", 0, 2147483647, 1);
    obs_properties_add_float(p, "duration_sec", "Duration (s)", kMinDurationSec, kMaxDurationSec,
                             0.5);

    auto* mem_saver = obs_properties_add_list(p, "mem_saver", "Memory saver", OBS_COMBO_TYPE_LIST,
                                              OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(mem_saver, "Balanced (recommended low-VRAM default)", "balanced");
    obs_property_list_add_string(mem_saver, "Aggressive", "aggressive");
    obs_property_list_add_string(mem_saver, "Off", "off");

    obs_properties_add_int_slider(p, "vae_tile_frames", "VAE tile frames", kMinVaeTileFrames,
                                  kMaxVaeTileFrames, 1);

    obs_properties_add_button(p, "generate", "Generate", on_generate_clicked);
    obs_properties_add_button(p, "stop_cancel", "Stop / Cancel", on_stop_clicked);

    std::string status_text;
    {
        std::lock_guard<std::mutex> lock(s->mutex);
        sound_ace_music::SessionOptions sopts{};
        sound_ace_music::parse_mem_saver(s->config.mem_saver, sopts.mem_saver);
        sopts.vae_tile_frames = s->config.vae_tile_frames;
        status_text = "Stage: " + s->stage + " | " + s->message + " | effective_vae_tile_frames=" +
                      std::to_string(sound_ace_music::effective_vae_tile_frames(sopts));
    }
    obs_properties_add_text(p, "status", status_text.c_str(), OBS_TEXT_INFO);
    obs_properties_add_text(p, "attribution", sound_ace_music::kAttribution, OBS_TEXT_INFO);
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
            "void sound_ace_music_status_v1(out int started, out int completed, out int played, out int failed, out string stage, out string message)",
            proc_status, s.get());
        proc_handler_add(
            obs_source_get_proc_handler(source),
            "void sound_ace_music_request_status_v1(in int request, out string state)",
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
    return "lll.sound ACE Music V1 Flash";
}

} // namespace

void register_sound_ace_music() {
    static obs_source_info info = [] {
        obs_source_info x{};
        x.id = "lll.sound.ace_music_source";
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

#endif // SOUND_WITH_ACE_MUSIC

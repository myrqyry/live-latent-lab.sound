// Isolated native audio.cpp worker for ace_music (LLACEM01).
// All model loading, inference, and socket IO stay outside the OBS process so
// audio/render callbacks never block.
#include "audiocpp.h"
#include "framework/ace_music_v1_flash.hpp"
#include "framework/live-stem-client.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <signal.h>
#include <stdexcept>
#include <string>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

namespace {

using namespace sound_ace_music;
using stts::get_le32;
using stts::put_le32;
using stts::read_fully;
using stts::write_fully;

template <class T, void (*Free)(T*)>
using Handle = std::unique_ptr<T, decltype(Free)>;

void check(audiocpp_status s) {
    if (s != AUDIOCPP_OK) throw std::runtime_error(audiocpp_last_error());
}

bool all_finite(const std::vector<float>& v) {
    return std::all_of(v.begin(), v.end(), [](float x) { return std::isfinite(x); });
}

struct WorkerConfig {
    std::string model_path;
    std::string socket_path;
    std::string backend = "cuda";
    int device = 0;
    int threads = 4;
    pid_t parent_pid = 0;
    Mode mode = Mode::Offline;
    SessionOptions session{};
    RequestOptions request{};
    bool check_only = false;
};

bool registry_has_family(const audiocpp_registry* reg, const char* family) {
    const size_t n = audiocpp_registry_family_count(reg);
    for (size_t i = 0; i < n; ++i) {
        const char* name = nullptr;
        if (audiocpp_registry_family(reg, i, &name) == AUDIOCPP_OK && name && std::string(name) == family) {
            return true;
        }
    }
    return false;
}

class AceMusicRunner {
    Handle<audiocpp_registry, audiocpp_registry_free> registry_{nullptr, audiocpp_registry_free};
    Handle<audiocpp_model, audiocpp_model_free> model_{nullptr, audiocpp_model_free};
    Handle<audiocpp_session, audiocpp_session_free> session_{nullptr, audiocpp_session_free};
    WorkerConfig cfg_;

public:
    explicit AceMusicRunner(WorkerConfig cfg) : cfg_(std::move(cfg)) {
        audiocpp_registry* r = nullptr;
        check(audiocpp_registry_create(nullptr, &r));
        registry_.reset(r);
        if (!registry_has_family(r, kFamily)) {
            throw std::runtime_error("audio.cpp runtime does not register ace_music");
        }
        audiocpp_model_config mcfg{};
        mcfg.family_hint = kFamily;
        audiocpp_model* m = nullptr;
        check(audiocpp_model_load(r, cfg_.model_path.c_str(), &mcfg, nullptr, &m));
        model_.reset(m);

        std::vector<std::pair<std::string, std::string>> skvs;
        std::string err;
        if (!to_session_option_pairs(cfg_.session, cfg_.mode, skvs, err)) {
            throw std::runtime_error(err);
        }
        Handle<audiocpp_options, audiocpp_options_free> sopts(audiocpp_options_create(), audiocpp_options_free);
        if (!sopts) throw std::bad_alloc();
        for (const auto& kv : skvs) {
            check(audiocpp_options_set(sopts.get(), kv.first.c_str(), kv.second.c_str()));
        }

        audiocpp_backend_config backend{cfg_.backend.c_str(), cfg_.device, cfg_.threads};
        audiocpp_session* s = nullptr;
        check(audiocpp_session_create(m, kTask, to_string(cfg_.mode), &backend, sopts.get(), &s));
        session_.reset(s);
        if (std::string(audiocpp_session_family(s)) != kFamily) {
            throw std::runtime_error("Unexpected audio.cpp session family");
        }
    }

    std::vector<float> generate(const std::string& prompt, const std::string& lyrics) {
        RequestOptions opts = cfg_.request;
        opts.text = prompt;
        if (!lyrics.empty()) opts.lyrics = lyrics;
        std::vector<std::pair<std::string, std::string>> rkvs;
        std::string err;
        if (!to_request_option_pairs(opts, cfg_.mode, rkvs, err)) throw std::runtime_error(err);
        if (opts.text.empty()) throw std::runtime_error("ACE Music prompt text is required");

        Handle<audiocpp_request, audiocpp_request_free> req(audiocpp_request_create(), audiocpp_request_free);
        if (!req) throw std::bad_alloc();
        check(audiocpp_request_set_text(req.get(), opts.text.c_str(), nullptr));
        for (const auto& kv : rkvs) {
            check(audiocpp_request_set_option(req.get(), kv.first.c_str(), kv.second.c_str()));
        }

        audiocpp_result* raw_res = nullptr;
        if (cfg_.mode == Mode::Offline) {
            check(audiocpp_session_run(session_.get(), req.get(), &raw_res));
        } else {
            check(audiocpp_stream_start(session_.get(), req.get()));
            for (;;) {
                audiocpp_event* ev = nullptr;
                check(audiocpp_stream_next_event(session_.get(), &ev));
                if (!ev) break;
                audiocpp_event_free(ev);
            }
            check(audiocpp_stream_finish(session_.get(), &raw_res));
        }
        Handle<audiocpp_result, audiocpp_result_free> res(raw_res, audiocpp_result_free);

        const float* out_samples = nullptr;
        size_t out_frames = 0;
        int out_rate = 0;
        int out_ch = 0;
        check(audiocpp_result_audio(res.get(), &out_samples, &out_frames, &out_rate, &out_ch));
        if (!out_samples || out_rate != kSampleRate || out_ch != kOutputChannels) {
            throw std::runtime_error("Unexpected ACE Music output format");
        }
        std::vector<float> out(out_samples, out_samples + out_frames * size_t(kOutputChannels));
        if (!all_finite(out)) throw std::runtime_error("Nonfinite ACE Music output samples");
        return out;
    }
};

// Frame header (40 bytes, little-endian):
//   0..7:   "LLACEM01"
//   8..11:  version (1)
//   12..15: text_bytes (request) / sample_rate 48000 (reply)
//   16..19: lyrics_bytes (request) / frames (reply)
//   20..23: channels 2 (reply) / 0 (request)
//   24..27: seq
//   28..31: flags (0 request; 1 OK reply)
//   32..35: error_code (0 OK, 1 rejected)
//   36..39: reserved (0)
void serve(int fd, AceMusicRunner& runner) {
    timeval limit{300, 0};
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit)) ||
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit))) {
        return;
    }
    unsigned char h[40]{};
    if (!read_fully(fd, h, sizeof(h))) return;
    const bool header_ok = std::memcmp(h, "LLACEM01", 8) == 0 && get_le32(h + 8) == 1 &&
                           get_le32(h + 28) == 0 && get_le32(h + 32) == 0 && get_le32(h + 36) == 0;
    const uint32_t text_bytes = get_le32(h + 12);
    const uint32_t lyrics_bytes = get_le32(h + 16);
    const uint32_t seq = get_le32(h + 24);

    unsigned char reply[40]{};
    std::memcpy(reply, "LLACEM01", 8);
    put_le32(reply + 8, 1);
    put_le32(reply + 12, uint32_t(kSampleRate));
    put_le32(reply + 20, uint32_t(kOutputChannels));
    put_le32(reply + 24, seq);
    try {
        if (!header_ok) throw std::runtime_error("Invalid LLACEM01 header");
        if (text_bytes == 0 || text_bytes > 65536 || lyrics_bytes > 262144) {
            throw std::runtime_error("Invalid LLACEM01 payload length");
        }
        std::string text(text_bytes, '\0');
        std::string lyrics(lyrics_bytes, '\0');
        if (!read_fully(fd, text.data(), text.size()) ||
            (lyrics_bytes > 0 && !read_fully(fd, lyrics.data(), lyrics.size()))) {
            throw std::runtime_error("Truncated LLACEM01 payload");
        }
        auto out = runner.generate(text, lyrics);
        put_le32(reply + 16, uint32_t(out.size() / size_t(kOutputChannels)));
        put_le32(reply + 28, 1);
        if (write_fully(fd, reply, sizeof(reply))) {
            write_fully(fd, out.data(), out.size() * sizeof(float));
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "ACE_MUSIC_NATIVE_REJECTED seq=%u %s\n", seq, e.what());
        put_le32(reply + 28, 0);
        put_le32(reply + 32, 1);
        write_fully(fd, reply, sizeof(reply));
    }
}

bool parse_bool(const std::string& v, bool& out) {
    if (v == "true" || v == "1") { out = true; return true; }
    if (v == "false" || v == "0") { out = false; return true; }
    return false;
}

WorkerConfig parse_args(int argc, char** argv) {
    WorkerConfig cfg;
    for (int i = 1; i < argc; ++i) {
        std::string key = argv[i];
        if (key == "--check-only") { cfg.check_only = true; continue; }
        if (i + 1 >= argc) throw std::runtime_error("Missing value for " + key);
        std::string val = argv[++i];
        if (key == "--model") cfg.model_path = val;
        else if (key == "--socket") cfg.socket_path = val;
        else if (key == "--parent-pid") cfg.parent_pid = pid_t(std::stol(val));
        else if (key == "--backend") cfg.backend = val;
        else if (key == "--device") cfg.device = std::stoi(val);
        else if (key == "--threads") cfg.threads = std::stoi(val);
        else if (key == "--mode") {
            if (!parse_mode(val, cfg.mode)) throw std::runtime_error("Invalid --mode: " + val);
        } else if (key == "--mem-saver") {
            if (!parse_mem_saver(val, cfg.session.mem_saver)) throw std::runtime_error("Invalid --mem-saver: " + val);
        } else if (key == "--perf-mode") {
            if (!parse_perf_mode(val, cfg.session.perf_mode)) throw std::runtime_error("Invalid --perf-mode: " + val);
        } else if (key == "--vae-tile-frames") cfg.session.vae_tile_frames = std::stoi(val);
        else if (key == "--vae-weight-type") {
            if (!parse_vae_weight_type(val, cfg.session.vae_weight_type)) {
                throw std::runtime_error("Invalid --vae-weight-type: " + val);
            }
        } else if (key == "--stage-release") {
            bool b = false;
            if (!parse_bool(val, b)) throw std::runtime_error("Invalid --stage-release: " + val);
            cfg.session.stage_release = b;
        } else if (key == "--pipeline-overlap") {
            bool b = false;
            if (!parse_bool(val, b)) throw std::runtime_error("Invalid --pipeline-overlap: " + val);
            cfg.session.pipeline_overlap = b;
        } else if (key == "--duration-sec") cfg.request.duration_sec = std::stod(val);
        else if (key == "--steps") cfg.request.num_inference_steps = std::stoi(val);
        else if (key == "--loop-depth") cfg.request.loop_depth = std::stoi(val);
        else if (key == "--seed") cfg.request.seed = uint32_t(std::stoul(val));
        else if (key == "--sampler-mode") {
            if (!parse_sampler_mode(val, cfg.request.sampler_mode)) {
                throw std::runtime_error("Invalid --sampler-mode: " + val);
            }
        } else if (key == "--stop-after") {
            if (!parse_stop_after(val, cfg.request.stop_after)) {
                throw std::runtime_error("Invalid --stop-after: " + val);
            }
        } else if (key == "--stream-chunk-policy") {
            if (!parse_stream_chunk_policy(val, cfg.request.stream_chunk_policy)) {
                throw std::runtime_error("Invalid --stream-chunk-policy: " + val);
            }
        } else if (key == "--stream-frames-per-event") cfg.request.stream_frames_per_event = std::stoi(val);
        else {
            throw std::runtime_error("Unknown argument: " + key);
        }
    }
    return cfg;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        WorkerConfig cfg = parse_args(argc, argv);
        std::string err;
        if (!validate(cfg.session, cfg.mode, err)) throw std::runtime_error(err);
        if (!validate(cfg.request, cfg.mode, err)) throw std::runtime_error(err);

        if (cfg.check_only) {
            audiocpp_registry* raw_reg = nullptr;
            check(audiocpp_registry_create(nullptr, &raw_reg));
            Handle<audiocpp_registry, audiocpp_registry_free> reg(raw_reg, audiocpp_registry_free);
            if (!registry_has_family(reg.get(), kFamily)) {
                throw std::runtime_error("audio.cpp runtime does not register ace_music");
            }
            const uint32_t abi = audiocpp_abi_version();
            printf("ACE_MUSIC_WORKER_CHECK_OK abi=%u.%u.%u version=%s family=%s backend=%s mode=%s mem_saver=%s perf_mode=%s vae_tile_frames=%d\n",
                   (abi >> 16) & 0xFFu,
                   (abi >> 8) & 0xFFu,
                   abi & 0xFFu,
                   audiocpp_build_version(),
                   kFamily,
                   cfg.backend.c_str(),
                   to_string(cfg.mode),
                   to_string(cfg.session.mem_saver),
                   to_string(cfg.session.perf_mode),
                   effective_vae_tile_frames(cfg.session));
            fflush(stdout);
            return 0;
        }

        if (cfg.parent_pid <= 1 || prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != cfg.parent_pid) {
            throw std::runtime_error("Owning process unavailable");
        }
        if (std::filesystem::path(cfg.model_path).extension() != ".gguf" ||
            !std::filesystem::is_regular_file(cfg.model_path)) {
            throw std::runtime_error("Select a local ACE Music V1 Flash GGUF file");
        }
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        auto dir = std::filesystem::path(cfg.socket_path).parent_path();
        struct stat info{};
        if (cfg.socket_path.empty() || cfg.socket_path.size() >= sizeof(address.sun_path) ||
            !std::filesystem::path(cfg.socket_path).is_absolute() || lstat(dir.c_str(), &info) ||
            !S_ISDIR(info.st_mode) || info.st_uid != geteuid() || (info.st_mode & 077)) {
            throw std::runtime_error("Expected private socket directory");
        }
        if (lstat(cfg.socket_path.c_str(), &info) == 0 || errno != ENOENT) {
            throw std::runtime_error("Socket already exists or inaccessible");
        }

        AceMusicRunner runner(cfg);
        umask(0077);
        std::memcpy(address.sun_path, cfg.socket_path.c_str(), cfg.socket_path.size() + 1);
        int server = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (server < 0 || bind(server, reinterpret_cast<sockaddr*>(&address), sizeof(address)) ||
            chmod(cfg.socket_path.c_str(), 0600) || listen(server, 1)) {
            throw std::runtime_error("Private endpoint setup failed");
        }
        printf("ACE_MUSIC_WORKER_READY family=%s backend=%s mode=%s mem_saver=%s\n",
               kFamily,
               cfg.backend.c_str(),
               to_string(cfg.mode),
               to_string(cfg.session.mem_saver));
        fflush(stdout);
        for (;;) {
            int fd = accept4(server, nullptr, nullptr, SOCK_CLOEXEC);
            if (fd < 0) {
                if (errno == EINTR) continue;
                throw std::runtime_error("Accept failed");
            }
            serve(fd, runner);
            close(fd);
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "ACE_MUSIC_NATIVE_ERROR: %s\n", e.what());
        return 1;
    }
}

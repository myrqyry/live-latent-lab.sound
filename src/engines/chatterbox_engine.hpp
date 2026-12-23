#pragma once
#include "framework/inference_engine.hpp"
#include "framework/audio_utils.hpp"
#include "framework/gpu_utils.hpp"
#include "engines/bpe_tokenizer.hpp"
#include <onnxruntime_cxx_api.h>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <unordered_map>
#include <random>

namespace stts {

/**
 * @class ChatterboxEngine
 * @brief Text-to-Speech engine with Voice Cloning using Chatterbox-Turbo ONNX models.
 *
 * Pipeline:
 * 1. Speech Encoder: Encodes reference audio (voice cloning target)
 * 2. Token Embedder: Embeds text tokens
 * 3. Language Model: Generates speech tokens from text embeddings and speaker features
 * 4. Conditional Decoder: Generates audio from speech tokens and speaker embeddings
 */
class ChatterboxEngine : public InferenceEngine {
public:
    ChatterboxEngine() :
        env_(ORT_LOGGING_LEVEL_WARNING, "Chatterbox_Engine"),
        memory_info_(Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault)),
        rng_(std::random_device{}())
    {}

    virtual bool initialize(const std::string& config) override {
        try {
            // Parse config: speech_encoder|embed_tokens|language_model|decoder|threads|backend
            std::stringstream ss(config);
            std::string speech_enc_path, embed_tok_path, lm_path, decoder_path, threads_str, backend_str;
            std::getline(ss, speech_enc_path, '|');
            std::getline(ss, embed_tok_path, '|');
            std::getline(ss, lm_path, '|');
            std::getline(ss, decoder_path, '|');
            std::getline(ss, threads_str, '|');
            std::getline(ss, backend_str, '|');

            num_threads_ = 2;
            if (!threads_str.empty()) num_threads_ = std::stoi(threads_str);

            Ort::SessionOptions session_options;
            session_options.SetIntraOpNumThreads(num_threads_);

            // Configure GPU if available
            gpu::GPUConfig gpu_config;
            gpu_config.backend = gpu::parse_backend(backend_str.empty() ? "auto" : backend_str);
            use_gpu_ = gpu::configure_gpu_session(session_options, gpu_config);

            // Load models
            if (!speech_enc_path.empty()) {
                speech_encoder_session_ = std::make_unique<Ort::Session>(env_, speech_enc_path.c_str(), session_options);
                log_model_info("SpeechEncoder", speech_encoder_session_.get());
            }
            if (!embed_tok_path.empty()) {
                embed_tokens_session_ = std::make_unique<Ort::Session>(env_, embed_tok_path.c_str(), session_options);
                log_model_info("EmbedTokens", embed_tokens_session_.get());
            }
            if (!lm_path.empty()) {
                language_model_session_ = std::make_unique<Ort::Session>(env_, lm_path.c_str(), session_options);
                log_model_info("LanguageModel", language_model_session_.get());
                inspect_language_model_kv_cache();
            }
            if (!decoder_path.empty()) {
                decoder_session_ = std::make_unique<Ort::Session>(env_, decoder_path.c_str(), session_options);
                log_model_info("Decoder", decoder_session_.get());
            }

            ready_ = (speech_encoder_session_ && embed_tokens_session_ &&
                      language_model_session_ && decoder_session_);

            std::cout << "[Chatterbox] Initialized with " << num_threads_ << " threads"
                      << (use_gpu_ ? " (GPU)" : " (CPU)") << std::endl;
            return ready_;
        } catch (const std::exception& e) {
            std::cerr << "[Chatterbox] Init error: " << e.what() << std::endl;
            ready_ = false;
            return false;
        }
    }

    // Since this is TTS, the 'input' here acts as the reference audio for voice cloning
    // The text to speak must be set via set_text() before processing
    virtual std::vector<float> process(const std::vector<float>& input, uint32_t sample_rate) override {
        if (!ready_ || current_text_.empty()) return input;

        // If we have generated audio cached, return it
        if (!generated_audio_.empty()) {
            std::vector<float> chunk = generated_audio_;
            generated_audio_.clear(); // Clear after consuming
            return chunk;
        }

        try {
            // 1. Prepare Reference Audio (resample to 24kHz)
            std::vector<float> ref_audio = Resampler::resample(input, sample_rate, 24000);
            if (ref_audio.empty()) return input;

            // 2. Tokenize Text
            std::vector<int64_t> input_ids = tokenize(current_text_);
            if (input_ids.empty()) return input;

            // 3. Generate Audio
            std::vector<float> output = generate_speech(input_ids, ref_audio);

            // Resample to output rate
            if (sample_rate != 24000) {
                output = Resampler::resample(output, 24000, sample_rate);
            }

            return output;
        } catch (const std::exception& e) {
            std::cerr << "[Chatterbox] Generate error: " << e.what() << std::endl;
            return input;
        }
    }

    void set_text(const std::string& text) {
        current_text_ = text;
    }

    virtual std::string get_name() const override { return "Chatterbox (TTS + Clone)"; }
    virtual bool is_ready() const override { return ready_; }

private:
    // =========================================================================
    // Core Generation Logic
    // =========================================================================
    std::vector<float> generate_speech(const std::vector<int64_t>& input_ids, const std::vector<float>& ref_audio) {
        // Step 1: Run Speech Encoder
        // Returns: cond_emb, prompt_token, speaker_embeddings, speaker_features
        auto [cond_emb, prompt_token, spk_emb, spk_feat] = run_speech_encoder(ref_audio);

        // Step 2: Run Embed Tokens
        std::vector<float> text_embeds = run_embed_tokens(input_ids);

        // Concatenate cond_emb + text_embeds
        // Shapes: [1, seq_len_cond, 768] + [1, seq_len_text, 768] -> [1, total_len, 768]
        std::vector<float> inputs_embeds = concatenate_embeddings(cond_emb, text_embeds);

        // Step 3: Run Language Model (Autoregressive)
        std::vector<int64_t> speech_tokens = run_language_model(inputs_embeds);

        // Combine prompt_token + speech_tokens + silence
        std::vector<int64_t> full_speech_tokens = prompt_token;
        full_speech_tokens.insert(full_speech_tokens.end(), speech_tokens.begin(), speech_tokens.end());
        // Add silence tokens (4299)
        for(int i=0; i<3; ++i) full_speech_tokens.push_back(4299);

        // Step 4: Run Conditional Decoder
        return run_decoder(full_speech_tokens, spk_emb, spk_feat);
    }

    // =========================================================================
    // 1. Speech Encoder
    // =========================================================================
    struct EncoderOutput {
        std::vector<float> cond_emb;
        std::vector<int64_t> prompt_token;
        std::vector<float> spk_emb;
        std::vector<float> spk_feat;
    };

    EncoderOutput run_speech_encoder(const std::vector<float>& ref_audio) {
        std::vector<int64_t> shape = {1, static_cast<int64_t>(ref_audio.size())};
        Ort::Value audio_tensor = Ort::Value::CreateTensor<float>(
            memory_info_, const_cast<float*>(ref_audio.data()), ref_audio.size(),
            shape.data(), shape.size());

        const char* input_names[] = {"audio_values"};
        const char* output_names[] = {"cond_emb", "prompt_token", "speaker_embeddings", "speaker_features"};

        auto outputs = speech_encoder_session_->Run(
            Ort::RunOptions{nullptr},
            input_names, &audio_tensor, 1,
            output_names, 4);

        EncoderOutput out;

        // Extract cond_emb
        float* cond_data = outputs[0].GetTensorMutableData<float>();
        auto cond_shape = outputs[0].GetTensorTypeAndShapeInfo().GetShape(); // [1, seq, 768]
        out.cond_emb.assign(cond_data, cond_data + (cond_shape[0]*cond_shape[1]*cond_shape[2]));

        // Extract prompt_token
        int64_t* prompt_data = outputs[1].GetTensorMutableData<int64_t>();
        auto prompt_shape = outputs[1].GetTensorTypeAndShapeInfo().GetShape();
        size_t prompt_size = 1; for(auto s : prompt_shape) prompt_size *= s;
        out.prompt_token.assign(prompt_data, prompt_data + prompt_size);

        // Extract speaker_embeddings
        float* spk_data = outputs[2].GetTensorMutableData<float>();
        auto spk_shape = outputs[2].GetTensorTypeAndShapeInfo().GetShape();
        size_t spk_size = 1; for(auto s : spk_shape) spk_size *= s;
        out.spk_emb.assign(spk_data, spk_data + spk_size);

        // Extract speaker_features
        float* feat_data = outputs[3].GetTensorMutableData<float>();
        auto feat_shape = outputs[3].GetTensorTypeAndShapeInfo().GetShape();
        size_t feat_size = 1; for(auto s : feat_shape) feat_size *= s;
        out.spk_feat.assign(feat_data, feat_data + feat_size);

        return out;
    }

    // =========================================================================
    // 2. Embed Tokens
    // =========================================================================
    std::vector<float> run_embed_tokens(const std::vector<int64_t>& input_ids) {
        std::vector<int64_t> shape = {1, static_cast<int64_t>(input_ids.size())};
        Ort::Value input_tensor = Ort::Value::CreateTensor<int64_t>(
            memory_info_, const_cast<int64_t*>(input_ids.data()), input_ids.size(),
            shape.data(), shape.size());

        const char* input_names[] = {"input_ids"};
        const char* output_names[] = {"inputs_embeds"};

        auto outputs = embed_tokens_session_->Run(
            Ort::RunOptions{nullptr},
            input_names, &input_tensor, 1,
            output_names, 1);

        float* data = outputs[0].GetTensorMutableData<float>();
        auto out_shape = outputs[0].GetTensorTypeAndShapeInfo().GetShape(); // [1, seq, 768]
        size_t total = 1; for(auto s : out_shape) total *= s;

        return std::vector<float>(data, data + total);
    }

    // =========================================================================
    // 3. Language Model (Autoregressive with KV Caching)
    // =========================================================================
    std::vector<int64_t> run_language_model(const std::vector<float>& inputs_embeds) {
        constexpr int64_t START_SPEECH_TOKEN = 6561;
        constexpr int64_t STOP_SPEECH_TOKEN = 6562;
        constexpr int MAX_NEW_TOKENS = 1024;
        constexpr float TEMPERATURE = 0.8f;

        std::vector<int64_t> generated_tokens;
        generated_tokens.push_back(START_SPEECH_TOKEN);

        if (!language_model_session_) {
            std::cerr << "[Chatterbox] Language model session not initialized" << std::endl;
            return generated_tokens;
        }

        // Chatterbox-Turbo defaults; overridden by inspected model metadata when available.
        const int64_t hidden_size = 768;
        const int64_t num_heads = (lm_num_heads_ > 0) ? lm_num_heads_ : 12;
        const int64_t head_dim = (lm_head_dim_ > 0) ? lm_head_dim_ : (hidden_size / num_heads);

        // Input embeddings shape from encoder step: [1, seq_len, hidden_size]
        const int64_t input_seq_len = static_cast<int64_t>(inputs_embeds.size()) / hidden_size;

        const bool use_kv_cache = lm_has_kv_cache_ && lm_num_layers_ > 0;
        const size_t num_layers = use_kv_cache ? static_cast<size_t>(lm_num_layers_) : 0;
        int64_t kv_seq_len = 0;

        if (use_kv_cache) {
            past_keys_.resize(num_layers);
            past_values_.resize(num_layers);
            past_key_shapes_.resize(num_layers);
            past_value_shapes_.resize(num_layers);

            const size_t max_seq_len = static_cast<size_t>(
                std::max<int64_t>(1, input_seq_len + MAX_NEW_TOKENS + 1));
            const size_t reserve_elems = static_cast<size_t>(num_heads) *
                                         static_cast<size_t>(head_dim) *
                                         max_seq_len;
            for (size_t layer = 0; layer < num_layers; ++layer) {
                if (past_keys_[layer].capacity() < reserve_elems) {
                    past_keys_[layer].reserve(reserve_elems);
                }
                if (past_values_[layer].capacity() < reserve_elems) {
                    past_values_[layer].reserve(reserve_elems);
                }
                past_keys_[layer].clear();
                past_values_[layer].clear();
                past_key_shapes_[layer] = {1, num_heads, 0, head_dim};
                past_value_shapes_[layer] = {1, num_heads, 0, head_dim};
            }

            lm_step_input_names_.reserve(2 + 2 * num_layers);
            lm_step_output_names_.reserve(1 + 2 * num_layers);
            lm_step_inputs_.reserve(2 + 2 * num_layers);
        }

        try {
            // Prefill step: process full input embeddings (and empty KV cache if supported)
            {
                std::vector<int64_t> embed_shape = {1, input_seq_len, hidden_size};
                Ort::Value embed_tensor = Ort::Value::CreateTensor<float>(
                    memory_info_, const_cast<float*>(inputs_embeds.data()), inputs_embeds.size(),
                    embed_shape.data(), embed_shape.size());

                std::vector<int64_t> tokens = {START_SPEECH_TOKEN};
                std::vector<int64_t> tokens_shape = {1, 1};
                Ort::Value tokens_tensor = Ort::Value::CreateTensor<int64_t>(
                    memory_info_, tokens.data(), tokens.size(),
                    tokens_shape.data(), tokens_shape.size());

                lm_step_input_names_.clear();
                lm_step_output_names_.clear();
                lm_step_inputs_.clear();

                lm_step_input_names_.push_back("inputs_embeds");
                lm_step_inputs_.push_back(std::move(embed_tensor));
                lm_step_input_names_.push_back("input_ids");
                lm_step_inputs_.push_back(std::move(tokens_tensor));

                lm_step_output_names_.push_back("logits");

                float empty_kv_sentinel = 0.0f;
                if (use_kv_cache) {
                    for (size_t layer = 0; layer < num_layers; ++layer) {
                        lm_step_input_names_.push_back(lm_kv_input_key_names_[layer].c_str());
                        lm_step_inputs_.push_back(Ort::Value::CreateTensor<float>(
                            memory_info_, &empty_kv_sentinel, 0,
                            past_key_shapes_[layer].data(), past_key_shapes_[layer].size()));

                        lm_step_input_names_.push_back(lm_kv_input_value_names_[layer].c_str());
                        lm_step_inputs_.push_back(Ort::Value::CreateTensor<float>(
                            memory_info_, &empty_kv_sentinel, 0,
                            past_value_shapes_[layer].data(), past_value_shapes_[layer].size()));

                        lm_step_output_names_.push_back(lm_kv_output_key_names_[layer].c_str());
                        lm_step_output_names_.push_back(lm_kv_output_value_names_[layer].c_str());
                    }
                }

                auto outputs = language_model_session_->Run(
                    Ort::RunOptions{nullptr},
                    lm_step_input_names_.data(), lm_step_inputs_.data(), lm_step_inputs_.size(),
                    lm_step_output_names_.data(), lm_step_output_names_.size());

                if (outputs.empty() || !outputs[0].IsTensor())
                    throw std::runtime_error("prefill returned no logits tensor");
                const auto info = outputs[0].GetTensorTypeAndShapeInfo();
                const auto logits_shape = info.GetShape();
                if (info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
                    logits_shape.empty() || logits_shape.size() > 3 ||
                    (logits_shape.size() == 3 && logits_shape.front() != 1) ||
                    logits_shape.back() <= 0 ||
                    info.GetElementCount() < static_cast<size_t>(logits_shape.back()))
                    throw std::runtime_error("invalid prefill logits geometry");
                const int64_t vocab_size = logits_shape.back();
                float* last_logits = outputs[0].GetTensorMutableData<float>() +
                    (info.GetElementCount() - static_cast<size_t>(vocab_size));
                int64_t next_token = sample_with_temperature(last_logits, vocab_size, TEMPERATURE);
                generated_tokens.push_back(next_token);

                if (use_kv_cache) {
                    kv_seq_len = update_kv_cache_from_outputs(outputs, num_layers);
                } else {
                    kv_seq_len = input_seq_len + 1;
                }
            }

            // Autoregressive generation loop
            std::vector<int64_t> tokens(1, START_SPEECH_TOKEN);
            const std::vector<int64_t> tokens_shape = {1, 1};
            for (int step = 1; step < MAX_NEW_TOKENS; step++) {
                int64_t last_token = generated_tokens.back();

                // Check for stop condition
                if (last_token == STOP_SPEECH_TOKEN) {
                    break;
                }

                tokens[0] = last_token;
                Ort::Value tokens_tensor = Ort::Value::CreateTensor<int64_t>(
                    memory_info_, tokens.data(), tokens.size(),
                    tokens_shape.data(), tokens_shape.size());

                lm_step_input_names_.clear();
                lm_step_output_names_.clear();
                lm_step_inputs_.clear();

                lm_step_input_names_.push_back("input_ids");
                lm_step_inputs_.push_back(std::move(tokens_tensor));

                lm_step_output_names_.push_back("logits");

                if (use_kv_cache) {
                    float empty_kv_sentinel = 0.0f;
                    for (size_t layer = 0; layer < num_layers; ++layer) {
                        lm_step_input_names_.push_back(lm_kv_input_key_names_[layer].c_str());
                        lm_step_inputs_.push_back(Ort::Value::CreateTensor<float>(
                            memory_info_,
                            past_keys_[layer].empty() ? &empty_kv_sentinel : past_keys_[layer].data(),
                            past_keys_[layer].size(),
                            past_key_shapes_[layer].data(), past_key_shapes_[layer].size()));

                        lm_step_input_names_.push_back(lm_kv_input_value_names_[layer].c_str());
                        lm_step_inputs_.push_back(Ort::Value::CreateTensor<float>(
                            memory_info_,
                            past_values_[layer].empty() ? &empty_kv_sentinel : past_values_[layer].data(),
                            past_values_[layer].size(),
                            past_value_shapes_[layer].data(), past_value_shapes_[layer].size()));

                        lm_step_output_names_.push_back(lm_kv_output_key_names_[layer].c_str());
                        lm_step_output_names_.push_back(lm_kv_output_value_names_[layer].c_str());
                    }
                }

                auto outputs = language_model_session_->Run(
                    Ort::RunOptions{nullptr},
                    lm_step_input_names_.data(), lm_step_inputs_.data(), lm_step_inputs_.size(),
                    lm_step_output_names_.data(), lm_step_output_names_.size());

                if (outputs.empty() || !outputs[0].IsTensor())
                    throw std::runtime_error("decode returned no logits tensor");
                const auto info = outputs[0].GetTensorTypeAndShapeInfo();
                const auto logits_shape = info.GetShape();
                if (info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
                    logits_shape.empty() || logits_shape.size() > 3 ||
                    (logits_shape.size() == 3 && logits_shape.front() != 1) ||
                    logits_shape.back() <= 0 ||
                    info.GetElementCount() < static_cast<size_t>(logits_shape.back()))
                    throw std::runtime_error("invalid decode logits geometry");

                const int64_t vocab_size = logits_shape.back();
                float* last_logits = outputs[0].GetTensorMutableData<float>() +
                    (info.GetElementCount() - static_cast<size_t>(vocab_size));

                // Sample with temperature
                int64_t next_token = sample_with_temperature(last_logits, vocab_size, TEMPERATURE);
                generated_tokens.push_back(next_token);

                if (next_token == STOP_SPEECH_TOKEN) {
                    break;
                }

                if (use_kv_cache) {
                    kv_seq_len = update_kv_cache_from_outputs(outputs, num_layers);
                } else {
                    ++kv_seq_len;
                }
            }
            (void)kv_seq_len;

        } catch (const std::exception& e) {
            std::cerr << "[Chatterbox] LM generation error: " << e.what() << std::endl;
        }

        return generated_tokens;
    }
    
    /**
     * Sample a token from logits using temperature-scaled softmax.
     * Lower temperature = more deterministic, higher = more random.
     */
    int64_t sample_with_temperature(float* logits, int64_t vocab_size, float temperature) {
        // Apply temperature scaling
        std::vector<float> probs(vocab_size);
        float max_logit = *std::max_element(logits, logits + vocab_size);
        
        float sum_exp = 0.0f;
        for (int64_t i = 0; i < vocab_size; i++) {
            probs[i] = std::exp((logits[i] - max_logit) / temperature);
            sum_exp += probs[i];
        }
        
        // Normalize to probabilities
        for (int64_t i = 0; i < vocab_size; i++) {
            probs[i] /= sum_exp;
        }
        
        // Sample from the distribution
        std::uniform_real_distribution<float> dist(0.0f, 1.0f);
        float rand_val = dist(rng_);
        
        float cumsum = 0.0f;
        for (int64_t i = 0; i < vocab_size; i++) {
            cumsum += probs[i];
            if (rand_val <= cumsum) {
                return i;
            }
        }
        
        return vocab_size - 1; // Fallback
    }

    // =========================================================================
    // 4. Conditional Decoder
    // =========================================================================
    std::vector<float> run_decoder(
        const std::vector<int64_t>& speech_tokens,
        const std::vector<float>& speaker_embeddings,
        const std::vector<float>& speaker_features
    ) {
        std::vector<int64_t> tokens_shape = {1, static_cast<int64_t>(speech_tokens.size())};
        // Speaker embeddings shape: [1, 1, 768] usually
        // Speaker features shape: [1, 1, 768] usually
        // We need to verify shapes from model loading, but assuming standard here
        std::vector<int64_t> spk_shape = {1, 1, 768};

        Ort::Value tokens_tensor = Ort::Value::CreateTensor<int64_t>(
            memory_info_, const_cast<int64_t*>(speech_tokens.data()), speech_tokens.size(),
            tokens_shape.data(), tokens_shape.size());

        Ort::Value spk_emb_tensor = Ort::Value::CreateTensor<float>(
            memory_info_, const_cast<float*>(speaker_embeddings.data()), speaker_embeddings.size(),
            spk_shape.data(), spk_shape.size());

        Ort::Value spk_feat_tensor = Ort::Value::CreateTensor<float>(
            memory_info_, const_cast<float*>(speaker_features.data()), speaker_features.size(),
            spk_shape.data(), spk_shape.size());

        const char* input_names[] = {"speech_tokens", "speaker_embeddings", "speaker_features"};
        const char* output_names[] = {"waveform"};

        std::vector<Ort::Value> inputs;
        inputs.push_back(std::move(tokens_tensor));
        inputs.push_back(std::move(spk_emb_tensor));
        inputs.push_back(std::move(spk_feat_tensor));

        auto outputs = decoder_session_->Run(
            Ort::RunOptions{nullptr},
            input_names, inputs.data(), inputs.size(),
            output_names, 1);

        float* data = outputs[0].GetTensorMutableData<float>();
        auto out_shape = outputs[0].GetTensorTypeAndShapeInfo().GetShape();
        size_t total = 1; for(auto s : out_shape) total *= s;

        return std::vector<float>(data, data + total);
    }

    // =========================================================================
    // Utilities
    // =========================================================================
public:
    void load_tokenizer_vocab(const std::string& vocab_path, const std::string& merges_path) {
        if (vocab_path.empty() || merges_path.empty()) return;
        tokenizer_.load(vocab_path, merges_path);
    }

    std::vector<int64_t> tokenize(const std::string& text) {
        if (!tokenizer_.is_ready()) {
            // Fallback if not loaded
            std::vector<int64_t> ids;
            for (char c : text) {
                ids.push_back(static_cast<int64_t>(c) + 100);
            }
            return ids;
        }
        return tokenizer_.encode(text);
    }

    std::vector<float> concatenate_embeddings(const std::vector<float>& a, const std::vector<float>& b) {
        std::vector<float> result = a;
        result.insert(result.end(), b.begin(), b.end());
        return result;
    }

    void log_model_info(const std::string& name, Ort::Session* session) {
        if (!session) return;
        std::cout << "[Chatterbox] " << name << " loaded." << std::endl;
    }

    static bool parse_kv_tensor_name(const std::string& name,
                                     const std::string& prefix,
                                     int64_t& layer_idx,
                                     bool& is_key) {
        if (name.rfind(prefix, 0) != 0) return false;
        const size_t dot_pos = name.find('.', prefix.size());
        if (dot_pos == std::string::npos || dot_pos == prefix.size()) return false;

        int64_t parsed = 0;
        for (size_t i = prefix.size(); i < dot_pos; ++i) {
            const char ch = name[i];
            if (ch < '0' || ch > '9') return false;
            parsed = parsed * 10 + (ch - '0');
        }

        const std::string suffix = name.substr(dot_pos + 1);
        if (suffix == "key") {
            is_key = true;
        } else if (suffix == "value") {
            is_key = false;
        } else {
            return false;
        }

        layer_idx = parsed;
        return true;
    }

    void inspect_language_model_kv_cache() {
        lm_kv_input_key_names_.clear();
        lm_kv_input_value_names_.clear();
        lm_kv_output_key_names_.clear();
        lm_kv_output_value_names_.clear();
        lm_has_kv_cache_ = false;
        lm_num_layers_ = 0;
        lm_num_heads_ = 0;
        lm_head_dim_ = 0;

        if (!language_model_session_) return;

        Ort::AllocatorWithDefaultOptions allocator;
        std::unordered_map<int64_t, std::string> past_keys_map;
        std::unordered_map<int64_t, std::string> past_values_map;
        std::unordered_map<int64_t, std::string> present_keys_map;
        std::unordered_map<int64_t, std::string> present_values_map;

        const size_t input_count = language_model_session_->GetInputCount();
        for (size_t i = 0; i < input_count; ++i) {
            auto name_alloc = language_model_session_->GetInputNameAllocated(i, allocator);
            if (!name_alloc.get()) continue;
            const std::string name(name_alloc.get());

            int64_t layer_idx = -1;
            bool is_key = false;
            if (parse_kv_tensor_name(name, "past_key_values.", layer_idx, is_key)) {
                if (is_key) {
                    past_keys_map[layer_idx] = name;
                } else {
                    past_values_map[layer_idx] = name;
                }
                if (lm_num_heads_ <= 0 || lm_head_dim_ <= 0) {
                    try {
                        auto type_info = language_model_session_->GetInputTypeInfo(i);
                        auto shape_info = type_info.GetTensorTypeAndShapeInfo();
                        auto shape = shape_info.GetShape();
                        if (shape.size() == 4) {
                            if (shape[1] > 0) lm_num_heads_ = shape[1];
                            if (shape[3] > 0) lm_head_dim_ = shape[3];
                        }
                    } catch (const std::exception&) {
                        // Ignore optional metadata inspection errors; defaults apply.
                    }
                }
            }
        }

        const size_t output_count = language_model_session_->GetOutputCount();
        for (size_t i = 0; i < output_count; ++i) {
            auto name_alloc = language_model_session_->GetOutputNameAllocated(i, allocator);
            if (!name_alloc.get()) continue;
            const std::string name(name_alloc.get());

            int64_t layer_idx = -1;
            bool is_key = false;
            if (parse_kv_tensor_name(name, "present.", layer_idx, is_key)) {
                if (is_key) {
                    present_keys_map[layer_idx] = name;
                } else {
                    present_values_map[layer_idx] = name;
                }
            }
        }

        const size_t candidate_layers = past_keys_map.size();
        bool complete = (candidate_layers > 0 &&
                         past_values_map.size() == candidate_layers &&
                         present_keys_map.size() == candidate_layers &&
                         present_values_map.size() == candidate_layers);
        if (complete) {
            for (size_t layer = 0; layer < candidate_layers; ++layer) {
                const int64_t idx = static_cast<int64_t>(layer);
                if (!past_keys_map.count(idx) || !past_values_map.count(idx) ||
                    !present_keys_map.count(idx) || !present_values_map.count(idx)) {
                    complete = false;
                    break;
                }
            }
        }

        if (!complete) {
            std::cout << "[Chatterbox] LanguageModel KV-cache inputs/outputs not found; using fallback path." << std::endl;
            return;
        }

        lm_kv_input_key_names_.reserve(candidate_layers);
        lm_kv_input_value_names_.reserve(candidate_layers);
        lm_kv_output_key_names_.reserve(candidate_layers);
        lm_kv_output_value_names_.reserve(candidate_layers);

        for (size_t layer = 0; layer < candidate_layers; ++layer) {
            const int64_t idx = static_cast<int64_t>(layer);
            lm_kv_input_key_names_.push_back(std::move(past_keys_map[idx]));
            lm_kv_input_value_names_.push_back(std::move(past_values_map[idx]));
            lm_kv_output_key_names_.push_back(std::move(present_keys_map[idx]));
            lm_kv_output_value_names_.push_back(std::move(present_values_map[idx]));
        }

        lm_num_layers_ = static_cast<int64_t>(candidate_layers);
        lm_has_kv_cache_ = true;

        past_keys_.resize(candidate_layers);
        past_values_.resize(candidate_layers);
        past_key_shapes_.resize(candidate_layers);
        past_value_shapes_.resize(candidate_layers);

        const int64_t heads = (lm_num_heads_ > 0) ? lm_num_heads_ : 12;
        const int64_t head_dim = (lm_head_dim_ > 0) ? lm_head_dim_ : 64;
        const size_t initial_reserve = static_cast<size_t>(heads) *
                                       static_cast<size_t>(head_dim) * 256;
        for (size_t layer = 0; layer < candidate_layers; ++layer) {
            past_keys_[layer].clear();
            past_values_[layer].clear();
            if (past_keys_[layer].capacity() < initial_reserve) {
                past_keys_[layer].reserve(initial_reserve);
            }
            if (past_values_[layer].capacity() < initial_reserve) {
                past_values_[layer].reserve(initial_reserve);
            }
            past_key_shapes_[layer] = {1, heads, 0, head_dim};
            past_value_shapes_[layer] = {1, heads, 0, head_dim};
        }

        lm_step_input_names_.reserve(2 + 2 * candidate_layers);
        lm_step_output_names_.reserve(1 + 2 * candidate_layers);
        lm_step_inputs_.reserve(2 + 2 * candidate_layers);

        std::cout << "[Chatterbox] LanguageModel KV-cache enabled ("
                  << lm_num_layers_ << " layers, heads=" << heads
                  << ", head_dim=" << head_dim << ")." << std::endl;
    }

    int64_t update_kv_cache_from_outputs(std::vector<Ort::Value>& outputs, size_t num_layers) {
        const size_t expected_outputs = 1 + 2 * num_layers;
        if (outputs.size() < expected_outputs) {
            throw std::runtime_error("language model returned fewer KV-cache outputs than expected");
        }

        int64_t new_seq_len = 0;
        for (size_t layer = 0; layer < num_layers; ++layer) {
            auto& k_out = outputs[1 + 2 * layer];
            auto& v_out = outputs[1 + 2 * layer + 1];
            if (!k_out.IsTensor() || !v_out.IsTensor()) {
                throw std::runtime_error("KV-cache output is not a tensor");
            }

            const auto k_info = k_out.GetTensorTypeAndShapeInfo();
            const auto v_info = v_out.GetTensorTypeAndShapeInfo();
            if (k_info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
                v_info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT) {
                throw std::runtime_error("KV-cache output element type is not float");
            }

            const auto k_shape = k_info.GetShape();
            const auto v_shape = v_info.GetShape();
            const size_t k_count = k_info.GetElementCount();
            const size_t v_count = v_info.GetElementCount();

            if (past_keys_[layer].capacity() < k_count) {
                past_keys_[layer].reserve(k_count * 2);
            }
            if (past_values_[layer].capacity() < v_count) {
                past_values_[layer].reserve(v_count * 2);
            }

            const float* k_data = k_out.GetTensorMutableData<float>();
            const float* v_data = v_out.GetTensorMutableData<float>();
            past_keys_[layer].assign(k_data, k_data + k_count);
            past_values_[layer].assign(v_data, v_data + v_count);
            past_key_shapes_[layer] = k_shape;
            past_value_shapes_[layer] = v_shape;

            if (layer == 0 && k_shape.size() == 4) {
                new_seq_len = k_shape[2];
            }
        }
        return new_seq_len;
    }

    // Member variables
    Ort::Env env_;
    Ort::MemoryInfo memory_info_;

    std::unique_ptr<Ort::Session> speech_encoder_session_;
    std::unique_ptr<Ort::Session> embed_tokens_session_;
    std::unique_ptr<Ort::Session> language_model_session_;
    std::unique_ptr<Ort::Session> decoder_session_;

    // Language model KV-cache metadata and reusable buffers
    bool lm_has_kv_cache_ = false;
    int64_t lm_num_layers_ = 0;
    int64_t lm_num_heads_ = 0;
    int64_t lm_head_dim_ = 0;
    std::vector<std::string> lm_kv_input_key_names_;
    std::vector<std::string> lm_kv_input_value_names_;
    std::vector<std::string> lm_kv_output_key_names_;
    std::vector<std::string> lm_kv_output_value_names_;
    std::vector<std::vector<float>> past_keys_;
    std::vector<std::vector<float>> past_values_;
    std::vector<std::vector<int64_t>> past_key_shapes_;
    std::vector<std::vector<int64_t>> past_value_shapes_;
    std::vector<const char*> lm_step_input_names_;
    std::vector<const char*> lm_step_output_names_;
    std::vector<Ort::Value> lm_step_inputs_;

    std::mt19937 rng_;
    std::string current_text_;
    std::vector<float> generated_audio_;
    int num_threads_ = 2;
    bool use_gpu_ = false;
    bool ready_ = false;

    BPETokenizer tokenizer_;
};

} // namespace stts

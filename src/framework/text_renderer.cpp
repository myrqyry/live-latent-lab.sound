#include "text_renderer.hpp"
#include "text_effects.hpp"
#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/platform.h>
#include <sstream>
#include <cstring>
#include <cmath>
#include <graphics/vec4.h>

namespace stts {
namespace {
// Decode once at admission, never byte-by-byte on every rendered frame.
// Invalid sequences yield a replacement codepoint, not an out-of-range glyph.
std::vector<uint32_t> decode_utf8(const std::string& input) {
    std::vector<uint32_t> result;
    for (size_t i=0;i<input.size();) {
        const unsigned char first=static_cast<unsigned char>(input[i]);
        if(first<0x80){result.push_back(first);++i;continue;}
        const unsigned n=first>=0xc2&&first<=0xdf?2:first>=0xe0&&first<=0xef?3:first>=0xf0&&first<=0xf4?4:0;
        if(!n||i+n>input.size()){result.push_back(0xfffd);++i;continue;}
        uint32_t cp=first&((1u<<(7-n))-1u);
        bool valid=true;
        for(unsigned j=1;j<n;++j){
            const unsigned char b=static_cast<unsigned char>(input[i+j]);
            if((b&0xc0)!=0x80){valid=false;break;}
            cp=(cp<<6)|(b&0x3f);
        }
        if(!valid||(n==3&&cp<0x800)||(n==4&&cp<0x10000)||(cp>=0xd800&&cp<=0xdfff)||cp>0x10ffff){
            result.push_back(0xfffd);++i;continue;
        }
        result.push_back(cp);i+=n;
    }
    return result;
}
constexpr const char* glyph_shader=R"(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform float4 glyph_tint;
sampler_state glyphSampler{Filter=Linear;AddressU=Clamp;AddressV=Clamp;};
struct Vert{float4 pos:POSITION;float2 uv:TEXCOORD0;};
Vert VSMain(Vert v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 PSMain(Vert v):TARGET{
 float a=image.Sample(glyphSampler,v.uv).r*glyph_tint.a;
 return float4(glyph_tint.rgb*a,a);
}
technique Draw{pass{vertex_shader=VSMain(v);pixel_shader=PSMain(v);}}
)";
float normalized_progress(double elapsed,float duration){
    if(!std::isfinite(elapsed))return 0;
    const double seconds=std::isfinite(duration)&&duration>0?duration:.5;
    return static_cast<float>(std::max(0.0,elapsed)/seconds);
}
}


TextRenderer::TextRenderer() {
    if (FT_Init_FreeType(&ft_)) {
        blog(LOG_ERROR, "[TextRenderer] Failed to initialize FreeType");
    }
    face_ = nullptr;
}

TextRenderer::~TextRenderer() {
    clear_cache();
    if (glyph_effect_ || !graveyard_.empty()) {
        obs_enter_graphics();
        if(glyph_effect_)gs_effect_destroy(glyph_effect_);
        graveyard_.clear();
        obs_leave_graphics();
    }
    if (face_) FT_Done_Face(face_);
    if (ft_) FT_Done_FreeType(ft_);
}

bool TextRenderer::load_font(const std::string& font_path, uint32_t size) {
    std::map<uint32_t, std::unique_ptr<GlyphInfo>> old_cache_to_destroy;
    
    {
        std::lock_guard<std::mutex> lock(cache_mutex_);
        
        FT_Face replacement = nullptr;
        if (!ft_ || FT_New_Face(ft_,font_path.c_str(),0,&replacement)) {
            blog(LOG_WARNING,"[TextRenderer] Failed to load font: %s",font_path.c_str());
            return false;
        }
        size=std::clamp(size,1u,256u);
        if(FT_Set_Pixel_Sizes(replacement,0,size)){FT_Done_Face(replacement);return false;}
        if(face_)FT_Done_Face(face_);
        face_=replacement;
        font_size_=size;
        font_loaded_ = true;
        
        // Move cache out to destroy after unlocking
        old_cache_to_destroy = std::move(glyph_cache_);
        glyph_cache_.clear();
    }
    
    // Cleanup old textures
    if (!old_cache_to_destroy.empty()) {
        obs_enter_graphics();
        old_cache_to_destroy.clear();
        obs_leave_graphics();
    }
    
    return true;
}

void TextRenderer::clear_cache() {
    // Move cache out of lock, then destroy
    std::map<uint32_t, std::unique_ptr<GlyphInfo>> old_cache;
    {
        std::lock_guard<std::mutex> lock(cache_mutex_);
        old_cache = std::move(glyph_cache_);
        glyph_cache_.clear();
    }
    
    // Destroy glyphs safely inside graphics context
    // (GlyphInfo::~GlyphInfo requires graphics context to be active)
    if (!old_cache.empty()) {
        obs_enter_graphics();
        old_cache.clear();
        obs_leave_graphics();
    }
}

GlyphInfo* TextRenderer::get_glyph(uint32_t char_code, bool create_texture) {
    std::lock_guard<std::mutex> lock(cache_mutex_);
    auto it = glyph_cache_.find(char_code);
    
    GlyphInfo* info = nullptr;
    if (it != glyph_cache_.end()) {
        info = it->second.get();
    } else {
        if (!font_loaded_ || !face_) return nullptr;
        
        if (FT_Load_Char(face_, char_code, FT_LOAD_RENDER)) {
            return nullptr;
        }
        
        FT_GlyphSlot g = face_->glyph;
        
        auto new_info = std::make_unique<GlyphInfo>();
        new_info->width = g->bitmap.width;
        new_info->height = g->bitmap.rows;
        new_info->bearing_x = g->bitmap_left;
        new_info->bearing_y = g->bitmap_top;
        new_info->advance = (int)(g->advance.x >> 6);
        new_info->tex_u1 = 0.0f;
        new_info->tex_v1 = 0.0f;
        new_info->tex_u2 = 1.0f;
        new_info->tex_v2 = 1.0f;
        
        info = new_info.get();
        
        // Enforce cache limit
        const size_t MAX_CACHE_SIZE = 512;
        if (glyph_cache_.size() >= MAX_CACHE_SIZE) {
            auto begin = glyph_cache_.begin();
            auto end = std::next(begin, MAX_CACHE_SIZE / 4); // Remove oldest 25%
            
            // Move to graveyard
            for (auto git = begin; git != end; ++git) {
                if (git->second && git->second->texture) {
                    graveyard_.push_back(std::move(git->second));
                }
            }
            glyph_cache_.erase(begin, end);
        }
        glyph_cache_[char_code] = std::move(new_info);
    }

    if (create_texture && info && !info->texture) {
         if (FT_Load_Char(face_, char_code, FT_LOAD_RENDER)) return nullptr; 
         FT_GlyphSlot g = face_->glyph;

         // Empty glyphs (spaces, etc.) have metrics but no bitmap.
         if (!g->bitmap.width || !g->bitmap.rows || !g->bitmap.buffer) return info;
         if (g->bitmap.pixel_mode != FT_PIXEL_MODE_GRAY) return info;
         const auto width=g->bitmap.width, height=g->bitmap.rows;
         std::vector<uint8_t> packed(static_cast<size_t>(width)*height);
         for(unsigned y=0;y<height;++y){
             const auto* row=g->bitmap.buffer+static_cast<ptrdiff_t>(y)*g->bitmap.pitch;
             std::memcpy(packed.data()+static_cast<size_t>(y)*width,row,width);
         }
         const uint8_t* pixels=packed.data();
         // Initial data upload is valid for immutable R8 textures; no map of a
         // non-dynamic texture, and only the coverage channel is stored.
         info->texture=gs_texture_create(width,height,GS_R8,1,&pixels,0);
    }
    
    return info;
}

void TextRenderer::add_text(const std::string& text, double timestamp) {
    if (text.empty() || !std::isfinite(timestamp)) return;
    
    std::lock_guard<std::mutex> lock(words_mutex_);

    // Simple word splitting
    std::vector<std::string> words;
    std::string current;
    std::stringstream ss(text);
    while (ss >> current) {
        words.push_back(current);
    }

    float x_offset = 20.0f;
    float y_offset = font_size_ + 20.0f;
    float line_height = font_size_ * 1.2f;
    float max_width = std::max(40.0f,anim_params_.canvas_width-20.0f);
    
    float word_delay = 0.0f;
    for (const auto& w : words) {
        AnimatedWord word;
        word.text = decode_utf8(w);
        word.start_time = timestamp + word_delay;
        word.current_time = timestamp;
        word.color = default_color_;
        word.alpha = 0.0f;
        word.scale = 1.0f;
        
        // Calculate word width
        float w_width = 0;
        for (uint32_t c : word.text) {
            // SAFE: Create texture = false
            GlyphInfo* g = get_glyph((uint32_t)c, false);
            if (g) w_width += g->advance;
        }
        
        if (x_offset > 20.0f && x_offset + w_width > max_width) {
            x_offset = 20.0f;
            y_offset += line_height;
        }
        
        word.pos = {x_offset, y_offset};
        word.original_pos = word.pos;
        word.width = w_width;
        
        active_words_.push_back(word);
        
        GlyphInfo* space_g = get_glyph(' ', false);
        if (space_g) {
            x_offset += w_width + space_g->advance;
        } else {
            x_offset += w_width + (font_size_ / 4); // Fallback
        }
        word_delay += 0.05f; 
    }
}

void TextRenderer::update_animations(double timestamp) {
    last_timestamp_=timestamp;
    for(auto it=active_words_.begin();it!=active_words_.end();){
        it->pos=it->original_pos;
        it->scale=1.0f;
        it->alpha=0.0f;
        const double elapsed=timestamp-it->start_time;
        if(elapsed<0){++it;continue;}
        float progress=normalized_progress(elapsed,anim_params_.duration);
        if(!anim_params_.endless||anim_params_.style!="tunnel")progress=std::min(progress,1.0f);
        // Apply effects based on style
        if (anim_params_.style == "fade") {
            AnimationEngine::apply_fade(*it, progress);
        } else if (anim_params_.style == "pop") {
            AnimationEngine::apply_pop(*it, progress);
        } else if (anim_params_.style == "slide") {
            AnimationEngine::apply_slide(*it, progress, 20.0f);
        } else if (anim_params_.style == "bounce") {
            AnimationEngine::apply_bounce(*it, progress);
        } else if (anim_params_.style == "tunnel") {
            AnimationEngine::apply_tunnel(*it, progress, anim_params_.canvas_width, anim_params_.canvas_height);
        } else if (anim_params_.style == "wave") {
            AnimationEngine::apply_wave(*it, progress);
        } else if (anim_params_.style == "shake") {
            AnimationEngine::apply_shake(*it, progress);
        } else if (anim_params_.style == "typewriter") {
            it->alpha = 1.0f;
        } else if (anim_params_.style == "rainbow") {
            // Position/Alpha handled normally, color overridden in draw_word
            it->alpha = 1.0f;
        } else {
            AnimationEngine::apply_fade(*it,progress);
        }
        
        float ttl = anim_params_.endless ? 20.0f : 5.0f;

        if (elapsed > ttl) { // TTL for words
            it = active_words_.erase(it);
        } else {
            ++it;
        }
    }
}

void TextRenderer::draw_word(const AnimatedWord& word) {
    if(word.alpha<=0.0f||!glyph_effect_)return;
    auto* image=gs_effect_get_param_by_name(glyph_effect_,"image");
    auto* tint=gs_effect_get_param_by_name(glyph_effect_,"glyph_tint");
    float x=word.pos.x;
    const auto progress=normalized_progress(last_timestamp_-word.start_time,anim_params_.duration);
    for(size_t i=0;i<word.text.size();++i){
        auto* g=get_glyph(word.text[i],true);
        if(!g)continue;
        float alpha=word.alpha;
        if(anim_params_.style=="typewriter")
            alpha*=AnimationEngine::get_typewriter_progress(word,std::min(progress,1.0f),i,word.text.size());
        vec4 color=word.color;
        if(anim_params_.style=="rainbow"){
            const float phase=anim_params_.endless?static_cast<float>((last_timestamp_-word.start_time)*.5):progress;
            color=AnimationEngine::apply_rainbow(word,phase,static_cast<float>(i));
            color.w=word.color.w;
        }
        if(g->texture&&alpha>0.0f&&word.scale>0.0f){
            struct ::vec4 rgba;
            vec4_set(&rgba,color.x,color.y,color.z,std::clamp(color.w*alpha,0.0f,1.0f));
            gs_effect_set_vec4(tint,&rgba);
            gs_effect_set_texture(image,g->texture);
            gs_matrix_push();
            gs_matrix_translate3f(x+g->bearing_x*word.scale,word.pos.y-g->bearing_y*word.scale,0);
            while(gs_effect_loop(glyph_effect_,"Draw"))
                gs_draw_sprite(g->texture,0,static_cast<uint32_t>(g->width*word.scale),static_cast<uint32_t>(g->height*word.scale));
            gs_matrix_pop();
        }
        x+=g->advance*word.scale;
    }
}

void TextRenderer::render(double timestamp) {
    if(!std::isfinite(timestamp))return;
    if(!glyph_effect_){
        glyph_effect_=gs_effect_create(glyph_shader,"caption-glyph",nullptr);
        if(!glyph_effect_)return;
    }
    // 1. Process Graveyard (Destroy old textures safely)
    {
        std::vector<std::unique_ptr<GlyphInfo>> zombies;
        {
            std::lock_guard<std::mutex> lock(cache_mutex_);
            zombies = std::move(graveyard_);
            graveyard_.clear();
        }
        // Zombies destroyed here (GlyphInfo dtor -> gs_texture_destroy), safe because we are in render thread
        zombies.clear();
    }
    
    std::lock_guard<std::mutex> lock(words_mutex_);
    update_animations(timestamp);
    
    for (const auto& word : active_words_) {
        draw_word(word);
    }
}

} // namespace stts

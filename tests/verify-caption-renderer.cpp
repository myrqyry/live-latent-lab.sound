// Actual libobs/OpenGL pixels from production TextRenderer, without model or microphone dependencies.
#include "framework/text_renderer.hpp"
#include <obs.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>
constexpr unsigned W=320,H=120;
using Frame=std::vector<unsigned char>;
static Frame capture(stts::TextRenderer& renderer,double t){
 Frame result;
 obs_enter_graphics();
 auto* target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
 assert(target&&stage&&gs_texrender_begin(target,W,H));
 gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
 gs_blend_state_push();gs_blend_function(GS_BLEND_ONE,GS_BLEND_INVSRCALPHA);
 struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
 renderer.render(t);
 gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
 gs_stage_texture(stage,gs_texrender_get_texture(target));
 uint8_t* pixels=nullptr;uint32_t pitch=0;
 assert(gs_stagesurface_map(stage,&pixels,&pitch));
 result.resize(W*H*4);
 for(unsigned y=0;y<H;y++)std::memcpy(result.data()+y*W*4,pixels+y*pitch,W*4);
 gs_stagesurface_unmap(stage);gs_stagesurface_destroy(stage);gs_texrender_destroy(target);
 obs_leave_graphics();return result;
}
static unsigned count(const Frame& f){unsigned n=0;for(size_t i=3;i<f.size();i+=4)n+=f[i]>20;return n;}
static unsigned energy(const Frame& f){unsigned n=0;for(size_t i=3;i<f.size();i+=4)n+=f[i];return n;}
int main(int argc,char**argv){
 assert(argc==2);
 assert(obs_startup("en-US",nullptr,nullptr));
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 assert(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);
 {
  stts::TextRenderer r;assert(r.load_font(argv[1],32));r.set_color({1,0,0,1});
  stts::TextRenderer::AnimationParams p;p.style="fade";p.duration=1;p.canvas_width=W;p.canvas_height=H;r.set_animation_params(p);
  constexpr double base=1000000000.;
  r.add_text("HELLO",base);
  const auto early=capture(r,base-.2),mid=capture(r,base+.5),full=capture(r,base+1);
  std::cout<<"FADE "<<count(early)<<" "<<energy(mid)<<" "<<energy(full)<<std::endl;
  assert(count(early)==0&&energy(mid)>0&&energy(full)>energy(mid)*1.6);
  unsigned red=0,green=0,blue=0;for(size_t i=0;i<full.size();i+=4){red+=full[i];green+=full[i+1];blue+=full[i+2];}
  assert(red>0&&green==0&&blue==0);
  assert(capture(r,base+.5)==mid);
 }
 {
  stts::TextRenderer r;assert(r.load_font(argv[1],32));
  stts::TextRenderer::AnimationParams p;p.style="typewriter";p.duration=1;p.canvas_width=W;p.canvas_height=H;r.set_animation_params(p);
  r.add_text("ABCD",10);
  auto first=capture(r,10.20),all=capture(r,11);
  std::cout<<"TYPEWRITER "<<count(first)<<" "<<count(all)<<std::endl;
  assert(count(first)>0&&count(all)>count(first)*2);
 }
 {
  stts::TextRenderer r;assert(r.load_font(argv[1],32));
  stts::TextRenderer::AnimationParams p;p.style="fade";p.duration=1;p.canvas_width=W;p.canvas_height=H;r.set_animation_params(p);
  r.add_text(u8"é",0);
  auto actual=capture(r,1);
  stts::TextRenderer other;assert(other.load_font(argv[1],32));other.set_animation_params(p);other.add_text(u8"Ã©",0);
  auto mojibake=capture(other,1);
  assert(count(actual)>0&&actual!=mojibake);
  // A failed replacement must preserve the existing working font and its cache.
  assert(!r.load_font("/nonexistent/font.ttf",32));assert(capture(r,1)==actual);
 }
 obs_shutdown();std::cout<<"CAPTION_RENDERER_GPU_PASS"<<std::endl;
}

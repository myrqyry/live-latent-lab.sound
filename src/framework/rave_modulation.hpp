#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace sound_rave {
// Audio-clock LFO. Called only once per inference hop, never on the OBS
// callback. The two overlapping wet windows are crossfaded by the pipeline.
class Lfo {
public:
 void reset(){phase_=0;}
 float offset(int shape,float hz,float depth,uint32_t rate,size_t hop){
  if(shape<1||shape>2||!rate||!std::isfinite(hz)||!std::isfinite(depth))return 0;
  const double value=shape==1?std::sin(6.283185307179586*phase_):1-4*std::abs(phase_-.5);
  phase_+=double(std::clamp(hz,0.f,1.f))*double(hop)/rate;
  phase_-=std::floor(phase_);
  return float(value)*std::clamp(depth,0.f,3.f);
 }
private:
 double phase_=0;
};
inline float modulated_latent(float base,float modulation){return std::clamp(base+modulation,-3.f,3.f);}
}

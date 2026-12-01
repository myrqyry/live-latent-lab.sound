#pragma once
#include <array>
#include <cmath>
#include <cstdint>
namespace sound_prompt {
// Native SA3 envelopes use output-relative seconds and lane amounts.
// Keep the prefix outside the transition for Continue requests.
struct Envelope {
    std::array<float,34> points{};
    uint32_t count=0;
};
inline bool build(double begin,double end,double start_percent,double end_percent,
                  double from_percent,double to_percent,bool smooth,Envelope& out){
    if(!std::isfinite(begin)||!std::isfinite(end)||begin<0||end<=begin||end>60.001||
       !std::isfinite(start_percent)||!std::isfinite(end_percent)||start_percent<0||end_percent>100||start_percent>=end_percent||
       !std::isfinite(from_percent)||!std::isfinite(to_percent)||from_percent<0||from_percent>100||to_percent<0||to_percent>100)
        return false;
    Envelope next;
    const double start=begin+(end-begin)*start_percent/100;
    const double stop=begin+(end-begin)*end_percent/100;
    next.count=smooth?17:2;
    for(uint32_t i=0;i<next.count;++i){
        const double t=double(i)/(next.count-1);
        const double amount=smooth?t*t*(3-2*t):t;
        next.points[2*i]=float(start+(stop-start)*t);
        next.points[2*i+1]=float((from_percent+(to_percent-from_percent)*amount)/100);
    }
    out=next;return true;
}
}

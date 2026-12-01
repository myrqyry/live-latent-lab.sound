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
// SA3 velocity is vA + sum(w_i * (v_i-vA)). The three lanes
// therefore represent B,C,D; the remainder is A. All samples share
// a time grid so linear interpolation between them stays convex.
inline bool build_canvas(double begin,double end,double start,double stop,
    double x0,double y0,double x1,double y1,bool smooth,std::array<Envelope,3>& out){
    Envelope time;
    if(!build(begin,end,start,stop,0,100,true,time))return false;
    for(double v:{x0,y0,x1,y1})if(!std::isfinite(v)||v<0||v>100)return false;
    std::array<Envelope,3> next{};
    for(auto& lane:next)lane.count=17;
    for(unsigned i=0;i<17;++i){
        double t=double(i)/16;
        if(smooth)t=t*t*(3-2*t);
        const double x=(x0+(x1-x0)*t)/100,y=(y0+(y1-y0)*t)/100;
        const double weights[]={x*(1-y),(1-x)*y,x*y};
        for(unsigned k=0;k<3;++k){
            next[k].points[2*i]=time.points[2*i];
            next[k].points[2*i+1]=float(weights[k]);
        }
    }
    out=next;return true;
}
}

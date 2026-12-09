#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <sstream>
#include <vector>
#include <string>
#include <locale>
#include <cstdint>
namespace sound_resonator {
constexpr unsigned side=64, sections=64;
using Mask=std::array<float,side*side>;
struct Point{double x,y;};
inline std::vector<Point> polygon(const std::string& text){
    if(text.size()>4096)throw std::runtime_error("Polygon exceeds size limit");
    std::istringstream in(text);in.imbue(std::locale::classic());
    std::vector<Point> p;
    while(in>>std::ws&&!in.eof()){
        Point v{};char comma=0;
        if(!(in>>v.x>>comma>>v.y)||comma!=','||!std::isfinite(v.x)||!std::isfinite(v.y)||std::abs(v.x)>1||std::abs(v.y)>1)
            throw std::runtime_error("Expected x,y pairs in [-1,1], separated by semicolons");
        p.push_back(v);if(p.size()>64)throw std::runtime_error("Maximum 64 vertices");
        in>>std::ws;if(in.eof())break;
        char sep=0;if(!(in>>sep)||sep!=';')throw std::runtime_error("Expected semicolon");
    }
    if(p.size()<3)throw std::runtime_error("At least 3 polygon vertices required");
    return p;
}
inline Mask rasterize(const std::string& text){
    auto p=polygon(text);Mask out{};double total=0;
    // Coverage antialiasing in the same y-up normalized coordinate space
    // as upstream. Explicitly use even-odd fill.
    for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x){
        unsigned hits=0;
        for(unsigned sy=0;sy<4;++sy)for(unsigned sx=0;sx<4;++sx){
            double px=(x+(sx+.5)/4)*2/side-1,py=1-(y+(sy+.5)/4)*2/side;bool inside=false;
            for(size_t i=0,j=p.size()-1;i<p.size();j=i++){
                auto a=p[i],b=p[j];if((a.y>py)!=(b.y>py)&&px<(b.x-a.x)*(py-a.y)/(b.y-a.y)+a.x)inside=!inside;
            }
            hits+=inside;
        }
        total+=(out[y*side+x]=hits/16.f);
    }
    if(total<16)throw std::runtime_error("Shape covers too little area");
    return out;
}
struct Sos {float b0,b1,b2,a0,a1,a2;};
using Coeffs=std::array<Sos,sections>;
inline bool stable(const Sos& s){
    for(float v:{s.b0,s.b1,s.b2,s.a0,s.a1,s.a2})if(!std::isfinite(v)||std::abs(v)>32)return false;
    return s.a0==1&&std::abs(s.a2)<1&&1.+s.a1+s.a2>1e-8&&1.-s.a1+s.a2>1e-8;
}
inline Coeffs decode(const float* raw){
    Coeffs c{};
    for(unsigned i=0;i<sections;++i){
        auto* x=raw+5*i;for(int j=0;j<5;++j)if(!std::isfinite(x[j]))throw std::runtime_error("Nonfinite neural prediction");
        double g=1/(1+std::exp(-double(x[0]))),zr=x[1],zi=x[2],pr=x[3],pi=x[4],mag=std::hypot(pr,pi);
        double k=mag>1e-20?std::tanh(mag)/mag:1.;pr*=k;pi*=k;
        c[i]={float(g),float(-2*g*zr),float(g*(zr*zr+zi*zi)),1,float(-2*pr),float(pr*pr+pi*pi)};
        if(!stable(c[i]))throw std::runtime_error("Unstable or out-of-range neural coefficients");
    }
    return c;
}
class Bank{
    Coeffs c_{};struct Delay{double z1=0,z2=0;};
    std::array<std::array<Delay,sections>,2> states_{};
public:
    Bank()=default;
    explicit Bank(const Coeffs& c):c_(c){for(auto s:c)if(!stable(s))throw std::runtime_error("Invalid resonator section");}
    double process(unsigned channel,double x)noexcept{
        double result=0;auto& state=states_[channel];
        for(unsigned i=0;i<sections;i+=2){
            double v=x;
            for(unsigned j=i;j<i+2;++j){
                const auto& s=c_[j];auto& z=state[j];
                const double y=s.b0*v+z.z1;
                z.z1=s.b1*v-s.a1*y+z.z2;z.z2=s.b2*v-s.a2*y;
                // Avoid subnormal tails; fault containment for arbitrary input.
                if(std::abs(z.z1)<1e-25)z.z1=0;if(std::abs(z.z2)<1e-25)z.z2=0;
                if(!std::isfinite(y)||!std::isfinite(z.z1)||!std::isfinite(z.z2)||std::abs(y)>1e6){z={};v=0;}else v=y;
            }
            result+=v;
        }
        return std::isfinite(result)?std::clamp(result,-4.,4.):0;
    }
};
struct Request {uint32_t magic=0x4e523031,sequence=0;Mask shape{};std::array<float,7> controls{};};
struct Reply {uint32_t magic=0x4e523031,sequence=0;Coeffs coeffs{};};
inline bool valid(const Reply& r,uint32_t seq){
    return r.magic==0x4e523031&&r.sequence==seq&&std::all_of(r.coeffs.begin(),r.coeffs.end(),stable);
}
}

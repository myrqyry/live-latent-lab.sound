#pragma once
// Worker-only bounded rational-clock window conversion. Phase is derived
// from absolute sample coordinates, not rounded independently per hop.
#include "dac44_latent.hpp"
#include <array>
namespace sound_dac44 {
inline constexpr int64_t live_hop=8*hop,live_context=12*hop,live_overlap=4*hop;
inline constexpr size_t live_window=live_hop+2*live_context+live_overlap;
inline constexpr int radius=16;
inline constexpr size_t max_output=(live_hop*160+146)/147,max_input=(live_window*160+146)/147+2*radius+4;
inline constexpr int delay_ms=480;
inline constexpr size_t delay_samples=delay_ms*48;
inline int64_t floor_div(int64_t n,int64_t d){const auto q=n/d;return n%d<0?q-1:q;}
inline int64_t host_at(int64_t model){return floor_div(model*160,147);}
inline int64_t capture_end(int64_t start){return host_at(start+live_hop+live_overlap+live_context)+radius+1;}
inline size_t initial_read(){return size_t(capture_end(0));}

template<int Num,int Den>
class RationalSinc {
    std::array<std::array<float,2*radius>,Den> weights_{};
public:
    RationalSinc(){
        constexpr double pi=3.14159265358979323846;
        constexpr double cutoff=Num>Den?.92*double(Den)/Num:.96;
        for(int phase=0;phase<Den;++phase){
            double sum=0;
            for(int j=0;j<2*radius;++j){
                double x=double(j-radius+1)-double(phase)/Den;
                double sinc=std::abs(x)<1e-12?cutoff:std::sin(pi*cutoff*x)/(pi*x);
                double w=(std::abs(x)<radius)?sinc*(.5+.5*std::cos(pi*x/radius)):0.;
                weights_[phase][j]=float(w);sum+=w;
            }
            for(auto& w:weights_[phase])w=float(w/sum);
        }
    }
    template<class Read>float sample(int64_t output_index,Read&& read)const{
        const int64_t numerator=output_index*Num;
        const auto center=floor_div(numerator,Den);
        const auto phase=size_t(numerator-center*Den);
        double v=0;
        for(int j=0;j<2*radius;++j)v+=double(weights_[phase][j])*read(center+j-radius+1);
        return float(v);
    }
};

class LiveWindow{
    int64_t start_=0,base_=host_at(-live_context)-radius-1,end_=0;
    bool pending_=false,have_tail_=false;
    Vec capture_,tail_;
    std::array<float,live_window> window_{};
    RationalSinc<160,147> down_;
    RationalSinc<147,160> up_;
public:
    LiveWindow(){capture_.reserve(max_input);capture_.resize(size_t(-base_),0.f);tail_.reserve(max_output);}
    size_t needed()const{return size_t(capture_end(start_)-end_);}
    size_t next_needed()const{return size_t(capture_end(start_+live_hop)-capture_end(start_));}
    int64_t model_start()const{return start_;}
    const std::array<float,live_window>& push(const float*l,const float*r,size_t n){
        require(!pending_&&l&&r&&n==needed()&&capture_.size()+n<=max_input,"Invalid live capture");
        for(size_t i=0;i<n;++i){float v=.5f*l[i]+.5f*r[i];capture_.push_back(std::isfinite(v)?std::clamp(v,-1.f,1.f):0.f);}
        end_+=int64_t(n);
        for(size_t i=0;i<live_window;++i){
            window_[i]=std::clamp(down_.sample(start_-live_context+int64_t(i),[&](int64_t x){
                require(x>=base_&&x<end_,"Capture resample context");return capture_[size_t(x-base_)];
            }),-1.f,1.f);
        }
        pending_=true;return window_;
    }
    size_t render(const float* decoded,size_t count,float* out,size_t capacity){
        require(pending_&&decoded&&count==live_window&&out,"Invalid live decode");
        const auto begin=host_at(start_),end=host_at(start_+live_hop),tail_end=host_at(start_+live_hop+live_overlap);
        const size_t n=size_t(end-begin);
        require(n<=capacity&&n<=max_output,"Invalid output size");
        auto at=[&](int64_t x){
            float v=up_.sample(x,[&](int64_t m){
                auto i=m-start_+live_context;
                require(i>=0&&i<int64_t(count),"Decode resample context");return decoded[i];
            });
            require(std::isfinite(v),"Nonfinite resampled output");return std::clamp(v,-1.f,1.f);
        };
        for(size_t i=0;i<n;++i){
            float v=at(begin+int64_t(i));
            if(have_tail_&&i<tail_.size()){
                float a=float(i+1)/float(tail_.size()+1);a=a*a*(3-2*a);
                v=blend(tail_[i],v,a);
            }
            out[i]=v;
        }
        tail_.resize(size_t(tail_end-end));
        for(size_t i=0;i<tail_.size();++i)tail_[i]=at(end+int64_t(i));
        have_tail_=true;pending_=false;start_+=live_hop;
        const auto next_base=host_at(start_-live_context)-radius-1;
        const auto drop=size_t(next_base-base_);
        require(drop<=capture_.size(),"Invalid capture retirement");
        capture_.erase(capture_.begin(),capture_.begin()+drop);base_=next_base;
        return n;
    }
};
}

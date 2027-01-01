#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace ddsp {
struct Controls {float amplitude=0;std::array<float,60> harmonics{};std::array<float,65> noise{};};
inline Controls blend(const Controls& a,const Controls& b,float mix){
    mix=std::clamp(mix,0.f,1.f);Controls c;
    c.amplitude=(1-mix)*a.amplitude+mix*b.amplitude;
    for(size_t k=0;k<60;++k)c.harmonics[k]=c.amplitude>1e-9f?((1-mix)*a.amplitude*a.harmonics[k]+mix*b.amplitude*b.harmonics[k])/c.amplitude:0;
    for(size_t k=0;k<65;++k)c.noise[k]=(1-mix)*a.noise[k]+mix*b.noise[k];
    return c;
}
// Fixed 16 kHz model domain. Independent implementation of phase-continuous
// additive synthesis and frequency-sampled Hann-windowed FIR noise shaping.
class Synth {
    static constexpr double tau=6.2831853071795864769;
    std::array<float,60> previous{};
    std::array<float,128> fir{};
    std::array<float,256> history{};
    std::array<std::array<float,65>,128> basis{};
    size_t cursor=0;uint32_t rng=0x98d321u;
    double phase=0;float previous_hz=0;
public:
    Synth(){
        for(size_t n=0;n<128;++n){
            const double offset=double(n)-64;
            const double window=.5+.5*std::cos(tau*offset/128.);
            for(size_t k=0;k<65;++k)basis[n][k]=float(window*std::cos(tau*offset*k/128.)*(k==0||k==64?1:2)/128.);
        }
    }
    void render(const Controls& c,float hz,float harmonic_gain,float noise_gain,std::array<float,320>& out){
        hz=std::clamp(hz,20.f,4000.f);
        std::array<float,60> next{},slope{};
        float sum=0;
        const float amp_gain=std::clamp(c.amplitude,0.f,2.f)*harmonic_gain;
        for(size_t k=0;k<60;++k)if(hz*(k+1)<7900)sum+=std::max(0.f,c.harmonics[k]);
        if(sum>1e-9f){
            const float inv_sum=amp_gain/sum;
            for(size_t k=0;k<60;++k)if(hz*(k+1)<7900)next[k]=std::max(0.f,c.harmonics[k])*inv_sum;
        }
        const float inv_out=1.f/float(out.size());
        for(size_t k=0;k<60;++k)slope[k]=(next[k]-previous[k])*inv_out;
        std::array<float,65> noise_k{};
        for(size_t k=0;k<65;++k)noise_k[k]=std::clamp(c.noise[k],0.f,2.f)*noise_gain;
        std::array<float,128> target{};
        // basis[n][k] == basis[128-n][k] for n=1..63, and basis[0][k] == 0.
        for(size_t n=1;n<64;++n){
            float acc=0;
            for(size_t k=0;k<65;++k)acc+=basis[n][k]*noise_k[k];
            target[n]=acc;
            target[128-n]=acc;
        }
        {
            float acc=0;
            for(size_t k=0;k<65;++k)acc+=basis[64][k]*noise_k[k];
            target[64]=acc;
        }
        const float old_hz=previous_hz>0?previous_hz:hz;
        const float hz_diff=hz-old_hz;
        for(size_t i=0;i<out.size();++i){
            const float step=float(i+1);
            const float w=step*inv_out,f=old_hz+hz_diff*w;
            phase+=tau*f/16000.;if(phase>=tau)phase-=tau;
            size_t K=size_t(std::clamp(int(7900.f/f),0,60));
            while(K>0&&!(f*float(K)<7900.f))--K;
            while(K<60&&f*float(K+1)<7900.f)++K;
            const double s1=std::sin(phase),c1=std::cos(phase);
            double sk=s1,ck=c1;
            float y=0;
            for(size_t k=0;k<K;++k){
                y+=(previous[k]+slope[k]*step)*float(sk);
                const double nsk=sk*c1+ck*s1;
                const double nck=ck*c1-sk*s1;
                sk=nsk;ck=nck;
            }
            rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
            const float xn=float(double(rng)/2147483648.-1.);
            cursor=cursor==0?127:cursor-1;
            history[cursor]=xn;
            history[cursor+128]=xn;
            const float* hptr=history.data()+cursor;
            float conv_old=0,conv_new=0;
            for(size_t n=0;n<128;++n){
                const float x=hptr[n];
                conv_old+=fir[n]*x;
                conv_new+=target[n]*x;
            }
            y+=(1.f-w)*conv_old+w*conv_new;
            out[i]=std::clamp(y,-.95f,.95f);
        }
        previous=next;fir=target;previous_hz=hz;
    }
};
}

// Actual CUDA RAVE context experiment; no live-engine integration.
#include <brosoundml/rave.h>
#include <brotensor/runtime.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace b=brosoundml;
namespace bt=brotensor;
namespace fs=std::filesystem;
static void require(bool v,const char* msg){if(!v)throw std::runtime_error(msg);}
static void finite(const std::vector<float>& v){require(std::all_of(v.begin(),v.end(),[](float x){return std::isfinite(x);}),"nonfinite tensor");}
int main(int argc,char**argv){
    if(argc!=4)return 2;
    bt::init();require(bt::is_available(bt::Device::CUDA),"CUDA unavailable");
    b::Rave rave;rave.load(argv[1],bt::Device::CUDA);
    auto cfg=rave.config();require(cfg.sampling_rate==48000&&cfg.total_ratio==2048&&cfg.cropped_latent_size==8,"model geometry");
    auto pcm=b::resample(b::read_wav(argv[2]),48000);
    int hop=cfg.total_ratio,frames=100;
    require(pcm.samples.size()>=size_t(hop*frames),"fixture length");
    pcm.samples.resize(size_t(hop*frames));
    auto latent=rave.encode(pcm.samples);require(latent.frames==frames&&latent.n_latent==8,"latent geometry");finite(latent.data);
    auto original=rave.decode(latent);require(original.samples.size()==pcm.samples.size(),"decode geometry");finite(original.samples);
    fs::path output=argv[3];require(fs::create_directory(output),"output exists");
    original.write_wav((output/"reference.wav").string());
    auto edit=latent;for(int i=0;i<frames;++i)edit.at(2,i)+=1.5f;
    auto modified=rave.decode(edit);finite(modified.samples);require(modified.samples.size()==original.samples.size(),"edit geometry");
    modified.write_wav((output/"latent2-plus1.5.wav").string());
    double edit_delta=0,ref_norm=0;
    for(size_t i=0;i<original.samples.size();++i){double e=modified.samples[i]-original.samples[i];edit_delta+=e*e;ref_norm+=double(original.samples[i])*original.samples[i];}
    require(ref_norm>0&&edit_delta>1e-8,"no latent edit effect");
    std::cout<<"RAVE_CUDA_EDIT frames="<<frames<<" relative_l2="<<std::sqrt(edit_delta/ref_norm)<<std::endl;
    for(int ctx:{0,2,4,8,16,20,24,28,32}){
        std::vector<float> rendered;rendered.reserve(pcm.samples.size());std::vector<double> times;
        double err=0,norm=0,maxerr=0,zerr=0,znorm=0;
        for(int f=0;f<frames;++f){
            int first=std::max(0,f-ctx),n=f-first+1;
            auto t=std::chrono::steady_clock::now();
            auto z=rave.encode(pcm.samples.data()+first*hop,n*hop);
            require(z.frames==n&&z.n_latent==8,"window latent shape");finite(z.data);
            auto y=rave.decode(z);require(y.samples.size()==size_t(n*hop),"window output shape");finite(y.samples);
            times.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count());
            for(int j=0;j<hop;++j){
                auto v=y.samples[(n-1)*hop+j],r=original.samples[f*hop+j];
                double e=double(v)-r;err+=e*e;norm+=double(r)*r;maxerr=std::max(maxerr,std::abs(e));rendered.push_back(v);
            }
            for(int j=0;j<8;++j){double v=z.at(j,n-1),r=latent.at(j,f);zerr+=(v-r)*(v-r);znorm+=r*r;}
        }
        std::sort(times.begin(),times.end());
        b::AudioBuffer(std::move(rendered),48000).write_wav((output/("context-"+std::to_string(ctx)+".wav")).string());
        std::cout<<"RAVE_CONTEXT "<<ctx<<" waveform_l2="<<std::sqrt(err/norm)<<" latent_l2="<<std::sqrt(zerr/znorm)
          <<" peak_error="<<maxerr<<" p50_ms="<<times[times.size()/2]<<" p95_ms="<<times[times.size()*95/100]<<" max_ms="<<times.back()<<std::endl;
    }
    // Cache only the most recent 33 latent frames. Encode the latest hop
    // with 8 prior waveform hops; decode retained context, emit newest hop.
    // This is a deterministic fresh-cache screen for THIS checkpoint.
    std::vector<float> rendered;rendered.reserve(pcm.samples.size());
    std::vector<double> times;
    std::vector<std::vector<float>> history(8);
    double err=0,norm=0,maxerr=0;
    for(int f=0;f<frames;++f){
        auto t=std::chrono::steady_clock::now();
        int first=std::max(0,f-8),n=f-first+1;
        auto z=rave.encode(pcm.samples.data()+first*hop,n*hop);
        require(z.frames==n&&z.n_latent==8,"split encode geometry");finite(z.data);
        for(int c=0;c<8;++c){
            auto& row=history[c];if(row.size()==33)row.erase(row.begin());
            row.push_back(z.at(c,n-1));
        }
        b::RaveLatent window;window.n_latent=8;window.frames=int(history[0].size());
        for(auto& row:history)window.data.insert(window.data.end(),row.begin(),row.end());
        auto y=rave.decode(window);require(y.samples.size()==size_t(window.frames*hop),"split decode geometry");finite(y.samples);
        times.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count());
        for(int j=0;j<hop;++j){
            auto v=y.samples[(window.frames-1)*hop+j],r=original.samples[f*hop+j];
            double e=double(v)-r;err+=e*e;norm+=double(r)*r;maxerr=std::max(maxerr,std::abs(e));rendered.push_back(v);
        }
    }
    std::sort(times.begin(),times.end());
    b::AudioBuffer(std::move(rendered),48000).write_wav((output/"split-context.wav").string());
    std::cout<<"RAVE_SPLIT_CONTEXT 8/32 waveform_l2="<<std::sqrt(err/norm)<<" peak_error="<<maxerr
        <<" p50_ms="<<times[times.size()/2]<<" p95_ms="<<times[times.size()*95/100]<<" max_ms="<<times.back()<<std::endl;
    require(std::sqrt(err/norm)<1e-4&&maxerr<1e-5,"split context failed offline parity");

}

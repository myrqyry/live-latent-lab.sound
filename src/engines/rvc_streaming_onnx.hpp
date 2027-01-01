#pragma once
// Qualified fixed-shape candidate: 16 kHz mono -> 40 kHz mono. Worker only.
#include "framework/rvc_streaming_geometry.hpp"
#include "framework/rvc_stage_timing.hpp"
#include "framework/rvc_streaming_voice_rate.hpp"
#ifdef RVC_FCPE_PITCH
#include "framework/rvc_fcpe_pitch.hpp"
#endif
#include "framework/sola_stitcher.hpp"
#include "framework/rvc_droop_governor.hpp"
#ifdef RVC_RETRIEVAL
#ifdef RVC_DEVICE_BRIDGE
#error RVC retrieval requires host feature path
#endif
#include "framework/rvc_retrieval.hpp"
#include "framework/rvc_retrieval_controls.hpp"
#endif
#include <onnxruntime_cxx_api.h>
#ifdef RVC_STATIC_SESSION_SHAPES
#include "engines/rvc_session_shapes.hpp"
#endif
#include <fftw3.h>
#include <array>
#include <filesystem>
#include <random>
#include <memory>
#include <string>
#ifdef RVC_DEVICE_BRIDGE
#include "engines/rvc_device_bridge.hpp"
#include <cstdlib>
#endif
namespace rvc_stream {
inline void require(bool ok,const char*msg){if(!ok)throw std::runtime_error(msg);}
inline void finite(const float*p,size_t n){require(std::all_of(p,p+n,[](float x){return std::isfinite(x);}),"Nonfinite RVC tensor");}
class Mel {
    static constexpr size_t fft=1024,bins=513,mels=128;
    std::array<float,fft> in_{},window_{};
    std::array<fftwf_complex,bins> out_{};
    fftwf_plan plan_=nullptr;
    std::array<float,mels*bins> weights_{};
public:
    Mel(){
        constexpr double pi=3.14159265358979323846;
        for(size_t i=0;i<fft;++i)window_[i]=float(.5-.5*std::cos(2*pi*i/fft));
        const double lo=2595*std::log10(1+30./700),hi=2595*std::log10(1+8000./700);
        std::array<double,mels+2> hz{};for(size_t i=0;i<hz.size();++i)hz[i]=700*(std::pow(10.,(lo+(hi-lo)*i/(mels+1))/2595)-1);
        for(size_t m=0;m<mels;++m)for(size_t j=0;j<bins;++j){double f=16000.*j/fft;weights_[m*bins+j]=float(std::max(0.,std::min((f-hz[m])/(hz[m+1]-hz[m]),(hz[m+2]-f)/(hz[m+2]-hz[m+1])))*2/(hz[m+2]-hz[m]));}
        plan_=fftwf_plan_dft_r2c_1d(fft,in_.data(),out_.data(),FFTW_ESTIMATE);require(plan_!=nullptr,"RVC FFT plan");
    }
    ~Mel(){if(plan_)fftwf_destroy_plan(plan_);}Mel(const Mel&)=delete;Mel&operator=(const Mel&)=delete;
    std::vector<float> run(const float*audio,size_t frames,size_t& padded){
        const size_t n=frames/160+1;padded=(n+31)/32*32;std::vector<float> mel(mels*padded);
        for(size_t t=0;t<n;++t){
            for(size_t j=0;j<fft;++j)in_[j]=audio[reflected(ptrdiff_t(t*160+j)-512,frames)]*window_[j];
            fftwf_execute(plan_);std::array<float,bins> mag{};for(size_t j=0;j<bins;++j)mag[j]=std::hypot(out_[j][0],out_[j][1]);
            for(size_t m=0;m<mels;++m){float sum=0;for(size_t j=0;j<bins;++j)sum+=mag[j]*weights_[m*bins+j];mel[m*padded+t]=std::log(std::max(sum,1e-5f));}
        }
        for(size_t m=0;m<mels;++m)for(size_t t=n;t<padded;++t)mel[m*padded+t]=mel[m*padded+reflected(t,n)];
        return mel;
    }
};
class Engine {
    Ort::Env env_{ORT_LOGGING_LEVEL_WARNING,"sound-rvc-stream"};
    Ort::SessionOptions opts_;Ort::MemoryInfo mem_=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
    Ort::Session hubert_{nullptr},pitch_{nullptr},enc_{nullptr},dec_{nullptr};
    Mel mel_;std::vector<float> audio_=std::vector<float>(context*160),f0_=std::vector<float>(context);
    bool initial_=true;std::mt19937 rng_{42};std::normal_distribution<float> gaussian_;
    VoiceRate voice_;size_t zc_;stts::SolaStitcher stitch_;std::vector<float> stitch_out_;int droop_tier_=2;
#ifdef RVC_RETRIEVAL
    std::unique_ptr<Retrieval> retrieval_;
    RetrievalControls retrieval_controls_{};
#endif
#ifdef RVC_DEVICE_BRIDGE
    struct Bound {
        DeviceBridge gpu;
        Ort::MemoryInfo mem{"Cuda",OrtDeviceAllocator,0,OrtMemTypeDefault};
        Ort::Value features,phone,latent,slice;
        Ort::IoBinding h,e,d;
        bool verify=std::getenv("SOUND_RVC_DEVICE_BRIDGE_VERIFY")!=nullptr;
        template<size_t N> Ort::Value view(float*p,const std::array<int64_t,N>& shape){
            size_t count=1;for(auto dim:shape)count*=size_t(dim);
            return Ort::Value::CreateTensor<float>(mem,p,count,shape.data(),N);
        }
        Bound(Ort::Session&hubert,Ort::Session&enc,Ort::Session&dec,const Ort::MemoryInfo&cpu)
            :features(view(gpu.features(),std::array<int64_t,3>{1,59,768})),
             phone(view(gpu.phone(),std::array<int64_t,3>{1,context,768})),
             latent(view(gpu.latent(),std::array<int64_t,3>{1,latent_channels,context})),
             slice(view(gpu.slice(),std::array<int64_t,3>{1,latent_channels,int64_t(gpu.frames())})),
             h(hubert),e(enc),d(dec){
            h.BindOutput("features",features);e.BindOutput("z",latent);d.BindOutput("audio",cpu);
        }
        static void run(Ort::Session& session,Ort::IoBinding& binding){
            binding.SynchronizeInputs();session.Run(Ort::RunOptions{nullptr},binding);binding.SynchronizeOutputs();binding.ClearBoundInputs();
        }
        void check_features(const float* reference){
            std::vector<float> actual(context*768);gpu.download_phone(actual.data());
            for(size_t i=0;i<actual.size();++i)require(std::abs(actual[i]-reference[std::min<size_t>((i/768)/2,58)*768+i%768])<1e-5f,"RVC device feature parity");
        }
        void check_slice(const float* reference){
            std::vector<float> actual(latent_channels*gpu.frames());gpu.download_slice(actual.data());const auto r=region(context,hop);
            for(size_t i=0;i<actual.size();++i)require(std::abs(actual[i]-reference[(i/gpu.frames())*context+r.begin+i%gpu.frames()])<1e-4f,"RVC device latent parity");
        }
    };
    std::unique_ptr<Bound> bound_;
#endif

    template<class T,size_t N>Ort::Value tensor(std::vector<T>&x,const std::array<int64_t,N>& dims){return Ort::Value::CreateTensor<T>(mem_,x.data(),x.size(),dims.data(),N);}
    static const float* output(const Ort::Value&v,std::initializer_list<int64_t> dims){require(v.IsTensor(),"RVC output not tensor");require(v.GetTensorMemoryInfo().GetDeviceType()==OrtMemoryInfoDeviceType_CPU,"RVC output must be host accessible");auto i=v.GetTensorTypeAndShapeInfo();require(i.GetElementType()==ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT&&i.GetShape()==std::vector<int64_t>(dims),"RVC output shape");const auto*p=v.GetTensorData<float>();finite(p,i.GetElementCount());return p;}
    Ort::Session session(const std::filesystem::path&root,const char*name,const std::string&profile){auto o=opts_.Clone();
#ifdef RVC_STATIC_SESSION_SHAPES
        fixed_session_shapes(o,name,zc_*100);
#endif
        if(!profile.empty())o.EnableProfiling((profile+"-"+name).c_str());
        return Ort::Session(env_,(root/(std::string(name)+".onnx")).c_str(),o);}
    std::vector<float> extract_pitch(size_t n){
#ifdef RVC_FCPE_PITCH
        const std::array<int64_t,3> dims{1,int64_t(n*160),1};
        auto in=Ort::Value::CreateTensor<float>(mem_,audio_.data()+audio_.size()-n*160,n*160,dims.data(),dims.size());
        const char* inputs[]={"audio"},*outputs[]={"f0_hz"};
        auto out=pitch_.Run(Ort::RunOptions{nullptr},inputs,&in,1,outputs,1);
        require(out.size()==1&&out[0].IsTensor(),"FCPE output");
        require(out[0].GetTensorMemoryInfo().GetDeviceType()==OrtMemoryInfoDeviceType_CPU,"FCPE output location");
        auto shape=out[0].GetTensorTypeAndShapeInfo();
        require(shape.GetElementType()==ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT&&shape.GetShape()==std::vector<int64_t>({1,int64_t(n+1),1}),"FCPE output shape");
        return fcpe_frames(out[0].GetTensorData<float>(),shape.GetElementCount(),n);
#else
        size_t padded=0;auto m=mel_.run(audio_.data()+audio_.size()-n*160,n*160,padded);auto in=tensor(m,std::array<int64_t,3>{1,128,int64_t(padded)});const char*inputs[]={"mel"},*outputs[]={"salience"};auto out=pitch_.Run(Ort::RunOptions{nullptr},inputs,&in,1,outputs,1);const auto*p=output(out[0],{1,int64_t(padded),360});std::vector<float> f(n);for(size_t t=0;t<n;++t)f[t]=decode_pitch(p+t*360);return f;
#endif
    }
public:
    explicit Engine(const std::filesystem::path&root,const std::string&profile={},size_t native_rate=40000,bool reference_cpu=false)
        :voice_(native_rate),zc_(native_rate/100),stitch_({voice_.native_hop(),3*zc_,zc_,0.f,1.f}),stitch_out_(voice_.native_hop()){
        opts_.SetIntraOpNumThreads(2);opts_.SetInterOpNumThreads(1);opts_.SetGraphOptimizationLevel(ORT_ENABLE_ALL);
        // Experimental Mobile RVC-inspired scheduling option. No priority or affinity changes.
        const char* stop_spin=std::getenv("RVC_ORT_FORCE_SPIN_STOP");
        if(stop_spin&&std::string_view(stop_spin)=="1"){
            opts_.AddConfigEntry("session.force_spinning_stop","1");
            std::fprintf(stderr,"RVC_ORT_SPIN_STOP enabled\n");
        }
        // Explicit CPU reference used only by a separate qualification executable.
        // The actual socket worker always takes the CUDA path.
        if(!reference_cpu){
            const auto providers=Ort::GetAvailableProviders();require(std::find(providers.begin(),providers.end(),"CUDAExecutionProvider")!=providers.end(),"CUDA provider unavailable");
            const auto& api=Ort::GetApi();OrtCUDAProviderOptionsV2* raw=nullptr;Ort::ThrowOnError(api.CreateCUDAProviderOptions(&raw));
            struct Guard{OrtCUDAProviderOptionsV2*p;~Guard(){Ort::GetApi().ReleaseCUDAProviderOptions(p);}} guard{raw};
            const char* keys[]={"device_id","cudnn_conv_algo_search","arena_extend_strategy"};const char* values[]={"0","HEURISTIC","kSameAsRequested"};Ort::ThrowOnError(api.UpdateCUDAProviderOptions(raw,keys,values,3));opts_.AppendExecutionProvider_CUDA_V2(*raw);
        }
#ifdef RVC_RETRIEVAL
        retrieval_=std::make_unique<Retrieval>(root/"retrieval.index");
        std::fprintf(stderr,"RVC_RETRIEVAL_STORAGE %s vector_bytes=%zu\n",retrieval_->is_compact()?"fp16-lossless":"fp32",retrieval_->vector_bytes());
#endif
        hubert_=session(root,"hubert",profile);
#ifdef RVC_FCPE_PITCH
        pitch_=session(root,"fcpe",profile);
#else
        pitch_=session(root,"rmvpe",profile);
#endif
        enc_=session(root,"voice.enc",profile);dec_=session(root,"voice.dec",profile);
#ifdef RVC_DEVICE_BRIDGE
        if(!reference_cpu)bound_=std::make_unique<Bound>(hubert_,enc_,dec_,mem_);
#endif

    }
#ifdef RVC_RETRIEVAL
    void set_retrieval_controls(RetrievalControls c){(void)encode_controls(c);retrieval_controls_=c;}
#endif
    // Opt-in stage shedding (see rvc_droop_governor.hpp). Default
    // tier 2 is the qualified full path; tiers only shed refinement.
    void set_droop_tier(int tier){droop_tier_=std::clamp(tier,0,2);}
    int droop_tier()const{return droop_tier_;}
    void reset(){std::fill(audio_.begin(),audio_.end(),0);std::fill(f0_.begin(),f0_.end(),0);initial_=true;rng_.seed(42);gaussian_.reset();stitch_.reset();voice_.reset();}
    std::vector<float> run(const float*pcm,int semitones,volatile StageTiming::Row* timing=nullptr){
        auto mark=[&](StageTiming::Stage stage){if(timing)StageTiming::mark(timing,stage);};
        mark(StageTiming::Begin);
        require(semitones>=-24&&semitones<=24,"RVC pitch shift");finite(pcm,pcm_in);require(std::all_of(pcm,pcm+pcm_in,[](float x){return std::abs(x)<=1;}),"RVC PCM range");
        std::move(audio_.begin()+pcm_in,audio_.end(),audio_.begin());std::copy_n(pcm,pcm_in,audio_.end()-pcm_in);
        mark(StageTiming::Input);
        if(droop_tier_==0&&!initial_)hold_pitch(f0_,hop);
        else{auto tail=extract_pitch(initial_?context:48);if(initial_)f0_=std::move(tail);else update_pitch(f0_,tail,hop);}
        initial_=false;
        mark(StageTiming::Pitch);
        std::vector<float> f=f0_;std::vector<int64_t> coarse(context);for(size_t i=0;i<context;++i){f[i]*=std::exp2(semitones/12.f);coarse[i]=coarse_pitch(f[i]);}
        auto audio=tensor(audio_,std::array<int64_t,2>{1,int64_t(context*160)});const char*hin[]={"input_values"},*hout[]={"features"};
        std::vector<int64_t> length{context},sid{0};std::vector<float> noise(latent_channels*context);for(float&v:noise)v=gaussian_(rng_);
        auto len_t=tensor(length,std::array<int64_t,1>{1});
        auto coarse_t=tensor(coarse,std::array<int64_t,2>{1,context});
        auto sid_t=tensor(sid,std::array<int64_t,1>{1});
        auto noise_t=tensor(noise,std::array<int64_t,3>{1,latent_channels,context});
        const char*ein[]={"phone","lengths","pitch","sid","noise"},*eout[]={"z"};
        const auto r=region(context,hop);const auto n=r.end-r.begin;std::vector<float> pitch(f.begin()+r.begin,f.begin()+r.end);
        auto pitch_t=tensor(pitch,std::array<int64_t,2>{1,int64_t(n)});
        const char*din[]={"z","nsff0","sid"},*dout[]={"audio"};
        std::vector<Ort::Value> d;
        mark(StageTiming::Prepare);
#ifdef RVC_DEVICE_BRIDGE
        if(bound_){
            auto&b=*bound_;
            b.h.BindInput(hin[0],audio);Bound::run(hubert_,b.h);mark(StageTiming::Content);b.gpu.expand_features();
            if(b.verify){auto ref=hubert_.Run(Ort::RunOptions{nullptr},hin,&audio,1,hout,1);b.check_features(output(ref[0],{1,59,768}));}
            mark(StageTiming::Features);
            b.e.BindInput(ein[0],b.phone);b.e.BindInput(ein[1],len_t);b.e.BindInput(ein[2],coarse_t);b.e.BindInput(ein[3],sid_t);b.e.BindInput(ein[4],noise_t);
            Bound::run(enc_,b.e);mark(StageTiming::Encoder);b.gpu.slice_latent();
            if(b.verify){
                std::vector<float> phone(context*768);b.gpu.download_phone(phone.data());
                std::array<Ort::Value,5> ei{tensor(phone,std::array<int64_t,3>{1,context,768}),tensor(length,std::array<int64_t,1>{1}),tensor(coarse,std::array<int64_t,2>{1,context}),tensor(sid,std::array<int64_t,1>{1}),tensor(noise,std::array<int64_t,3>{1,latent_channels,context})};
                auto ref=enc_.Run(Ort::RunOptions{nullptr},ein,ei.data(),ei.size(),eout,1);b.check_slice(output(ref[0],{1,latent_channels,context}));
            }
            mark(StageTiming::Slice);
            b.d.BindInput(din[0],b.slice);b.d.BindInput(din[1],pitch_t);b.d.BindInput(din[2],sid_t);
            Bound::run(dec_,b.d);d=b.d.GetOutputValues();
        }else
#endif
        {
            auto h=hubert_.Run(Ort::RunOptions{nullptr},hin,&audio,1,hout,1);
            mark(StageTiming::Content);
            const float*features=output(h[0],{1,59,768});
#ifdef RVC_RETRIEVAL
            std::vector<float> retrieved;
            if(retrieval_controls_.strength&&droop_tier_>=2){
                retrieved.assign(features,features+59*768);
                retrieval_->blend(retrieved.data(),59,retrieval_controls_.strength*.01f);
            }
#endif
            std::vector<float> phone(context*768);
            for(size_t i=0;i<context;++i){
                auto row=std::min<size_t>(i/2,58)*768;
#ifdef RVC_RETRIEVAL
                if(!retrieved.empty()){
                    protect_retrieved(phone.data()+i*768,features+row,retrieved.data()+row,768,f0_[i],retrieval_controls_.protection);
                    continue;
                }
#endif
                std::copy_n(features+row,768,phone.data()+i*768);
            }
            std::array<Ort::Value,5> ei{tensor(phone,std::array<int64_t,3>{1,context,768}),std::move(len_t),std::move(coarse_t),tensor(sid,std::array<int64_t,1>{1}),std::move(noise_t)};
            mark(StageTiming::Features);
            auto e=enc_.Run(Ort::RunOptions{nullptr},ein,ei.data(),ei.size(),eout,1);const float*z=output(e[0],{1,latent_channels,context});mark(StageTiming::Encoder);
            std::vector<float> sliced(latent_channels*n);for(size_t i=0;i<latent_channels;++i)std::copy_n(z+i*context+r.begin,n,sliced.data()+i*n);
            std::array<Ort::Value,3> di{tensor(sliced,std::array<int64_t,3>{1,latent_channels,int64_t(n)}),std::move(pitch_t),std::move(sid_t)};
            mark(StageTiming::Slice);
            d=dec_.Run(Ort::RunOptions{nullptr},din,di.data(),di.size(),dout,1);
        }
        mark(StageTiming::Decoder);
        require(d.size()==1,"RVC decoder output count");const float*y=output(d[0],{1,int64_t(n*zc_)});stitch_.push_into(y+r.crop*zc_,r.count*zc_,stitch_out_.data(),stitch_out_.size());for(auto&v:stitch_out_)v=std::clamp(v,-1.f,1.f);auto result=voice_.convert(stitch_out_);mark(StageTiming::Output);return result;
    }
    void finish_profiles(){Ort::AllocatorWithDefaultOptions alloc;for(auto*s:{&hubert_,&pitch_,&enc_,&dec_}){auto path=s->EndProfilingAllocated(alloc);(void)path;}}
};
}

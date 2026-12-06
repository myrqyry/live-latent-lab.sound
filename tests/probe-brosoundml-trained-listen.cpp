// Local research screen: upstream-trained weights, independent synthetic clips.
// No concurrent upstream snapshot reads. No recognition accuracy claim.
#include <brosoundml/audio.h>
#include <brosoundml/listen_bus.h>
#include <brotensor/runtime.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace b=brosoundml;
namespace bt=brotensor;
namespace fs=std::filesystem;
static void check(bool v,const char*why){if(!v)throw std::runtime_error(why);}
static std::vector<float> clip(const fs::path& path){
    auto a=b::resample(b::read_wav(path.string()),16000);
    check(!a.empty()&&a.samples.size()<16000*10,"clip geometry");
    std::vector<float> x(16000,0);x.insert(x.end(),a.samples.begin(),a.samples.end());x.resize(x.size()+8000,0);
    return x;
}
int main(int argc,char**argv){
    if(argc!=4)return 2;
    fs::path weights=argv[1],speech=argv[2];
    std::string device=argv[3];
    if(device!="CPU"&&device!="CUDA")return 2;
    bt::init();
    const auto dev=device=="CUDA"?bt::Device::CUDA:bt::Device::CPU;
    check(bt::is_available(dev),"requested device unavailable");
    auto pn=std::make_shared<const b::PhonemeNet>(b::PhonemeNet::load((weights/"phoneme/english.bpm").string(),dev));
    auto wn=std::make_shared<const b::BcResnet2d>(b::BcResnet2d::load((weights/"wake/computer.bw").string(),dev));
    b::PhonemeSpotter direct(pn),shared(pn);
    b::WakeWord direct_w(wn),shared_w(wn);
    b::ListenBus bus(shared.mel_config());b::SensorHubConfig cfg;cfg.mel=shared.mel_config();b::SensorHub hub(cfg);
    bus.check_compatible(hub);bus.check_compatible(shared);bus.check_compatible(shared_w);
    b::SpotterConfig policy;policy.threshold=.30f;
    auto ref=clip(speech/"computer-en-us-145.wav");
    auto len=direct.enroll_from_audio("computer",ref.data(),int(ref.size()),&policy);
    b::TemplateView view;check(len>=3&&direct.inspect("computer",view),"reference enrollment failed");
    std::vector<int> classes;for(const auto&v:view.states){check(!v.gap,"unexpected gap");classes.push_back(v.cls);}
    check(shared.enroll_from_classes("computer",classes,&policy)==len,"template parity");
    // Use same plain class sequence on both paths (audio enrollment may have alternatives).
    direct.clear();check(direct.enroll_from_classes("computer",classes,&policy)==len,"reference template");
    std::cout<<"DEVICE "<<device<<" classes="<<direct.class_map().num_classes<<" template="<<len<<std::endl;
    int pos=0,neg=0,wpos=0,wneg=0,positives=0,negatives=0;size_t frames=0;double maxdiff=0;std::vector<double> timings;
    for(auto word:{"computer","banana"})for(auto voice:{"en-us","en-gb"})for(int speed:{145,175}){
        auto x=clip(speech/(std::string(word)+"-"+voice+"-"+std::to_string(speed)+".wav"));
        direct.reset();shared.reset();direct_w.reset();shared_w.reset();hub.reset();bus.reset();
        size_t events=0,wakes=0;float peak=0,confidence=0;
        for(size_t i=0;i<x.size();i+=320){
            auto n=int(std::min<size_t>(320,x.size()-i));
            auto start=std::chrono::steady_clock::now();
            auto a=bus.feed(x.data()+i,n,&hub,&shared,&shared_w);
            timings.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
            auto other=direct.feed(x.data()+i,n);auto wake=direct_w.feed(x.data()+i,n);
            check(a.spots.size()==other.size()&&a.wake_fired==wake,"shared/direct event divergence");
            for(size_t j=0;j<other.size();++j){
                check(a.spots[j].name==other[j].name&&a.spots[j].end_frame==other[j].end_frame&&std::abs(a.spots[j].confidence-other[j].confidence)<1e-5,"event fields");
                confidence=std::max(confidence,a.spots[j].confidence);
            }
            auto p=shared.last_posterior(),q=direct.last_posterior();
            check(p.size()==q.size(),"posterior geometry");
            for(size_t j=0;j<p.size();++j){check(std::isfinite(p[j])&&std::isfinite(q[j]),"nonfinite posterior");maxdiff=std::max(maxdiff,double(std::abs(p[j]-q[j])));}
            check(std::abs(shared_w.last_score()-direct_w.last_score())<1e-5,"wake score parity");
            peak=std::max(peak,shared_w.last_score());events+=a.spots.size();wakes+=a.wake_fired;frames+=a.frames;
        }
        bool target=std::string(word)=="computer";
        if(target){++positives;pos+=events>0;wpos+=wakes>0;}else{++negatives;neg+=events>0;wneg+=wakes>0;}
        std::cout<<word<<" "<<voice<<" "<<speed<<" spots="<<events<<" confidence="<<confidence<<" wakes="<<wakes<<" wake_peak="<<peak<<std::endl;
    }
    check(maxdiff<1e-5,"posterior parity");
    std::sort(timings.begin(),timings.end());
    std::cout<<"TRAINED_LISTEN_PASS "<<device<<" frames="<<frames<<" max_posterior_delta="<<maxdiff
        <<" spot_hits="<<pos<<"/"<<positives<<" spot_false="<<neg<<"/"<<negatives<<" wake_hits="<<wpos<<"/"<<positives<<" wake_false="<<wneg<<"/"<<negatives
        <<" median_ms="<<timings[timings.size()/2]<<" p95_ms="<<timings[timings.size()*95/100]<<" max_ms="<<timings.back()<<std::endl;
}

#pragma once
#include <onnxruntime_cxx_api.h>
#include "framework/dac44-encoder-history.hpp"
namespace sound_dac44 {
// One worker owns the sessions, bindings and both CUDA tensors. The output
// allocation never aliases the input; synchronous fences precede publication.
class LiveEncoder {
    static constexpr const char* cut="/encoder/block.3/res_unit1/snake1/Reshape_output_0";
    Ort::Session seed_,partial_;
    Ort::MemoryInfo cpu_=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
    Ort::MemoryInfo cuda_{"Cuda",OrtDeviceAllocator,0,OrtMemTypeDefault};
    Ort::Allocator allocator_;
    std::array<Ort::Value,2> features_;
    std::array<int64_t,324> code_storage_{};
    LiveEncoderHistory history_;
    unsigned current_=0;
    uint64_t reuse_=0,seeds_=0;
    static Ort::Value allocate(Ort::Allocator& allocator){
        const int64_t dims[]={1,512,288};
        auto v=Ort::Value::CreateTensor<float>(allocator,dims,3);
        require(v.GetTensorMemoryInfo().GetDeviceType()==OrtMemoryInfoDeviceType_GPU,"Live encoder cache must reside on GPU");
        return v;
    }
public:
    LiveEncoder(Ort::Session seed,Ort::Session partial)
      :seed_(std::move(seed)),partial_(std::move(partial)),allocator_(seed_,cuda_),
       features_{allocate(allocator_),allocate(allocator_)}{}
    void reset()noexcept{history_.invalidate();}
    uint64_t reuse_count()const noexcept{return reuse_;}
    uint64_t seed_count()const noexcept{return seeds_;}
    Codes encode(const Vec& pcm,uint32_t seq){
        require(pcm.size()==live_window&&seq!=0,"Invalid live encoder input");finite(pcm);
        require(std::all_of(pcm.begin(),pcm.end(),[](float v){return std::abs(v)<=1.f;}),"PCM outside [-1,1]");
        const bool reuse=history_.eligible(pcm,seq);
        history_.invalidate(); // Never publish failed inference as usable history.
        const unsigned next=1-current_;
        auto& session=reuse?partial_:seed_;
        const int64_t dims[]={1,1,live_window},cdims[]={1,9,36};
        auto in=Ort::Value::CreateTensor<float>(cpu_,const_cast<float*>(pcm.data()),pcm.size(),dims,3);
        auto codes=Ort::Value::CreateTensor<int64_t>(cpu_,code_storage_.data(),code_storage_.size(),cdims,3);
        Ort::IoBinding binding(session);
        binding.BindInput("input_values",in);
        if(reuse)binding.BindInput("previous_features",features_[current_]);
        binding.BindOutput("audio_codes",codes);
        binding.BindOutput(cut,features_[next]);
        binding.SynchronizeInputs();
        session.Run(Ort::RunOptions{nullptr},binding);
        binding.SynchronizeOutputs();
        Codes result{36,{code_storage_.begin(),code_storage_.end()}};validate(result);
        history_.commit(pcm,seq);current_=next;
        if(reuse)++reuse_;else ++seeds_;
        return result;
    }
};
}

#include "translation_hymt_bridge.hpp"
#include "translation_hymt.hpp"
namespace sound_translation {
struct HyMtBridge::Impl {
    HyMtEngine engine;
    explicit Impl(std::string runtime):engine(std::move(runtime)){}
};
HyMtBridge::HyMtBridge(std::string runtime):impl_(std::make_unique<Impl>(std::move(runtime))){}
HyMtBridge::~HyMtBridge()=default;
bool HyMtBridge::open(const std::string& model,const std::string& device,std::string& error){return impl_->engine.open(model,device,error);}
bool HyMtBridge::translate(const std::string& text,const std::string& from,const std::string& to,std::string& out,std::string& error){return impl_->engine.translate(text,from,to,out,error);}
void HyMtBridge::close(){impl_->engine.close();}
}

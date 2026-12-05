#include "framework/dac44-live-crop.hpp"
#include <cstdio>
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FAIL %d %s\n",__LINE__,#x);return 1;}}while(false)
using namespace sound_dac44;
int main(){
    CHECK(live_crop_begin==6128&&live_crop_end==12304&&live_crop_count==6176);
    Vec crop(live_crop_count);
    for(size_t i=0;i<crop.size();++i)crop[i]=float(i+1);
    auto pcm=expand_live_crop(crop);
    CHECK(pcm.size()==live_window&&pcm[live_crop_begin-1]==0&&pcm[live_crop_begin]==1&&pcm[live_crop_end-1]==float(crop.size())&&pcm[live_crop_end]==0);
    bool rejected=false;try{expand_live_crop(Vec(1));}catch(const std::invalid_argument&){rejected=true;}
    CHECK(rejected);
    CHECK(!live_crop_requested(nullptr)&&!live_crop_requested("0")&&live_crop_requested("1")&&!live_crop_requested("true"));
    std::puts("DAC44_LIVE_CROP_CONTRACT_PASS");
}

#pragma once
#include "dac44_live_window.hpp"
#include <string_view>
namespace sound_dac44 {
inline constexpr size_t live_crop_begin=live_context-radius;
inline constexpr size_t live_crop_end=live_context+live_hop+live_overlap+radius;
inline constexpr size_t live_crop_count=live_crop_end-live_crop_begin;
static_assert(live_crop_begin==6128&&live_crop_end==12304&&live_window==18432);
inline bool live_crop_requested(const char* flag){return flag&&std::string_view(flag)=="1";}
// Wire contract remains full-size. Only LiveWindow::render may consume this
// representation, whose rational-clock support is covered by the crop.
inline Vec expand_live_crop(const Vec& crop){
    require(crop.size()==live_crop_count,"Invalid live decoder crop");finite(crop);
    Vec full(live_window);
    std::copy(crop.begin(),crop.end(),full.begin()+live_crop_begin);
    return full;
}
}

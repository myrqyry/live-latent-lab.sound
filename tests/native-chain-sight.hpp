#pragma once
// Explicit manual test extension, compiled against the sibling Sight ABI.
// No production dependency. One graphics pump, separate from audio dispatch.
#include <graphics/graphics.h>
#include "sight_matte_v1.h"
#include <algorithm>
#include <memory>

namespace chain_sight {
using Clock=std::chrono::steady_clock;
inline std::mutex ui_mutex;
inline std::vector<std::pair<obs_task_t,void*>> ui_tasks;
inline std::atomic<bool> ui_error=false;
inline void queue_ui(obs_task_t task,void* param,bool wait){
    if(!task)return;
    if(wait){ui_error=true;return;}
    std::lock_guard lock(ui_mutex);ui_tasks.emplace_back(task,param);
}
inline void drain_ui(){
    std::vector<std::pair<obs_task_t,void*>> tasks;
    {std::lock_guard lock(ui_mutex);tasks.swap(ui_tasks);}
    for(auto [task,param]:tasks)task(param);
}
inline uint64_t ns(){return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();}
struct Counts{
    long long gpu=-1,cpu=-1,denial=-1,pairs=-1,resident_denial=-1;
    bool valid()const{return gpu>=0&&cpu>=0&&denial>=0&&pairs>=0&&resident_denial>=0;}
};
inline Counts counts(obs_source_t*f){
    Counts v;calldata_t c{};auto*h=obs_source_get_proc_handler(f);
    if(proc_handler_call(h,"sight_longpipe_warp_stats_v1",&c)){
        calldata_get_int(&c,"gpu_warps",&v.gpu);calldata_get_int(&c,"cpu_warps",&v.cpu);calldata_get_int(&c,"memory_denials",&v.denial);
    }
    calldata_free(&c);calldata_t r{};
    if(proc_handler_call(h,"sight_longpipe_resident_canvas_v1",&r)){
        calldata_get_int(&r,"pairs",&v.pairs);calldata_get_int(&r,"memory_denials",&v.resident_denial);
    }
    calldata_free(&r);return v;
}
class Motion{
    static constexpr unsigned W=1280,H=768;
    const char* original_=nullptr,*moved_=nullptr;
    obs_source_t* source_[2]{},*filter_[2]{};
    std::thread thread_;
    std::atomic<bool> stop_=false,failed_=false;
    std::atomic<unsigned> cycles_=0;
    std::array<Counts,2> before_{};
    unsigned before_cycles_=0;
    static bool module(const char*path,const char*data){
        obs_module_t*m=nullptr;
        return path&&data&&obs_open_module(&m,path,data)==MODULE_SUCCESS&&obs_init_module(m);
    }
    static void change(obs_source_t*s,const char*path){
        auto*d=obs_data_create();obs_data_set_string(d,"file",path);obs_source_update(s,d);obs_data_release(d);
    }
    static bool render(obs_source_t*s){
        bool ok=false;
        obs_enter_graphics();
        auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
        auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
        if(t&&stage&&gs_texrender_begin(t,W,H)){
            gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
            obs_source_video_render(s);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);
            if(auto*tex=gs_texrender_get_texture(t)){
                gs_stage_texture(stage,tex);uint8_t*data=nullptr;uint32_t pitch=0;
                if(gs_stagesurface_map(stage,&data,&pitch)){
                    // Actual readback, not merely a submitted render.
                    ok=data&&pitch>=W*4;
                    gs_stagesurface_unmap(stage);
                }
            }
        }
        if(stage)gs_stagesurface_destroy(stage);if(t)gs_texrender_destroy(t);
        obs_leave_graphics();drain_ui();return ok&&!ui_error;
    }
    static double center(obs_source_t*f){
        auto snap=std::make_unique<sight_matte_v1>();
        snap->abi_version=SIGHT_MATTE_ABI_V1;snap->struct_size=sizeof(*snap);
        calldata_t c{};calldata_set_ptr(&c,"snapshot",snap.get());calldata_set_int(&c,"max_age_ms",5000);calldata_set_int(&c,"known_sequence",0);
        bool available=false;
        bool ok=proc_handler_call(obs_source_get_proc_handler(f),"sight_matte_read_v1",&c)&&calldata_get_bool(&c,"available",&available)&&available;
        calldata_free(&c);
        if(!ok||!snap->sequence||snap->source_width!=W||snap->source_height!=H||snap->width!=320||snap->height!=192)return -1;
        auto n=size_t(snap->width)*snap->height;auto [lo,hi]=std::minmax_element(snap->pixels,snap->pixels+n);
        if(*hi<=*lo+20)return -1;
        double sum=0,weighted=0;
        for(unsigned y=0;y<snap->height;++y)for(unsigned x=0;x<snap->width;++x){
            double a=snap->pixels[size_t(y)*snap->width+x];sum+=a;weighted+=a*(x+.5)/snap->width;
        }
        return sum>0?weighted/sum:-1;
    }
    bool pump(unsigned frames){
        for(unsigned i=0;i<frames&&!stop_;++i){
            if(!render(source_[0])||!render(source_[1]))return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(45));
        }
        return true;
    }
public:
    bool init(){
        original_=std::getenv("SOUND_CHAIN_SIGHT_ORIGINAL");moved_=std::getenv("SOUND_CHAIN_SIGHT_MOVED");
        const char*model=std::getenv("SOUND_CHAIN_SIGHT_MODEL"),*flow=std::getenv("SOUND_CHAIN_SIGHT_FLOW");
        if(!original_||!moved_||!model||!flow)return false;
        obs_set_ui_task_handler(queue_ui);
        obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
        v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.colorspace=VIDEO_CS_DEFAULT;v.range=VIDEO_RANGE_DEFAULT;v.scale_type=OBS_SCALE_DISABLE;
        if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS||
           !module(std::getenv("SOUND_CHAIN_SIGHT_MODULE"),std::getenv("SOUND_CHAIN_SIGHT_DATA"))||
           !module(std::getenv("SOUND_CHAIN_SIGHT_IMAGE_MODULE"),"/usr/share/obs/obs-plugins/image-source"))return false;
        for(int i=0;i<2;++i){
            auto*d=obs_data_create();obs_data_set_string(d,"file",i?moved_:original_);
            source_[i]=obs_source_create("image_source",i?"Chain Sight B":"Chain Sight A",d,nullptr);obs_data_release(d);
            if(!source_[i]||obs_source_get_base_width(source_[i])!=W||obs_source_get_base_height(source_[i])!=H)return false;
            d=obs_data_create();obs_data_set_string(d,"model_path",model);obs_data_set_int(d,"cutout_model_family",2);
            obs_data_set_string(d,"cutout_flow_model",flow);obs_data_set_double(d,"matte_retention",.6);
            filter_[i]=obs_source_create("lll.sight.u2net_filter",i?"Chain Cutout B":"Chain Cutout A",d,nullptr);obs_data_release(d);
            if(!filter_[i])return false;
            obs_source_filter_add(source_[i],filter_[i]);
        }
        // Verify real independent matte geometry before and after opposite motion.
        double a=-1,b=-1;
        for(int i=0;i<120;++i){if(!pump(1))return false;a=center(filter_[0]);b=center(filter_[1]);if(a>=0&&b>a+.02)break;}
        if(a<0||b<=a+.02)return false;
        change(source_[0],moved_);change(source_[1],original_);
        double ma=-1,mb=-1;
        for(int i=0;i<100;++i){if(!pump(1))return false;ma=center(filter_[0]);mb=center(filter_[1]);auto x=counts(filter_[0]),y=counts(filter_[1]);if(ma>=0&&mb>=0&&ma>a+.02&&mb<b-.02&&x.gpu>0&&y.gpu>0&&x.pairs>0&&y.pairs>0)break;}
        auto x=counts(filter_[0]),y=counts(filter_[1]);
        bool ok=ma>=0&&mb>=0&&ma>a+.02&&mb<b-.02&&x.valid()&&y.valid()&&x.gpu>0&&y.gpu>0&&x.pairs>0&&y.pairs>0;
        printf("NATIVE_CHAIN_SIGHT_WARM centers=%.5f/%.5f moved=%.5f/%.5f gpu=%lld/%lld pairs=%lld/%lld pass=%d\n",a,b,ma,mb,x.gpu,y.gpu,x.pairs,y.pairs,ok);
        if(!ok)return false;
        thread_=std::thread([this]{
            while(!stop_){
                bool reverse=cycles_.load()%2==0;
                change(source_[0],reverse?original_:moved_);change(source_[1],reverse?moved_:original_);
                if(!pump(4)){failed_=true;break;}
                ++cycles_;
            }
        });
        return true;
    }
    void begin(){
        for(int i=0;i<2;++i)before_[i]=counts(filter_[i]);
        before_cycles_=cycles_;
        printf("NATIVE_CHAIN_SIGHT_BEGIN ns=%llu\n",(unsigned long long)ns());
    }
    bool end(int seconds){
        printf("NATIVE_CHAIN_SIGHT_END ns=%llu\n",(unsigned long long)ns());
        auto a=counts(filter_[0]),b=counts(filter_[1]);auto x=before_[0],y=before_[1];
        const auto cycles=cycles_.load()-before_cycles_;
        auto ga=a.gpu-x.gpu,gb=b.gpu-y.gpu,ca=a.cpu-x.cpu,cb=b.cpu-y.cpu,da=a.denial-x.denial,db=b.denial-y.denial,pa=a.pairs-x.pairs,pb=b.pairs-y.pairs;
        const bool ok=!failed_&&!ui_error&&a.valid()&&b.valid()&&x.valid()&&y.valid()&&cycles>=unsigned(seconds)&&ga>=seconds&&gb>=seconds&&pa>=seconds&&pb>=seconds&&ca==0&&cb==0&&da==0&&db==0&&a.resident_denial==x.resident_denial&&b.resident_denial==y.resident_denial;
        printf("NATIVE_CHAIN_SIGHT_STRESS cycles=%u gpu=%lld/%lld cpu=%lld/%lld denial=%lld/%lld pairs=%lld/%lld pass=%d\n",cycles,ga,gb,ca,cb,da,db,pa,pb,ok);
        return ok;
    }
    void shutdown(){
        stop_=true;if(thread_.joinable())thread_.join();
        for(int i=0;i<2;++i){
            if(filter_[i]){if(source_[i])obs_source_filter_remove(source_[i],filter_[i]);obs_source_release(filter_[i]);filter_[i]=nullptr;}
            if(source_[i]){obs_source_release(source_[i]);source_[i]=nullptr;}
        }
        drain_ui();obs_wait_for_destroy_queue();drain_ui();
    }
};
}

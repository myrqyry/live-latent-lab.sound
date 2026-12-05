#pragma once
#include <obs.h>
#include <filesystem>
#include <cstdlib>
struct RecoveryFixture {
    std::filesystem::path root,alias;
    bool create(){char tmp[]="/tmp/sound-recovery-proc-XXXXXX";if(!mkdtemp(tmp))return false;root=tmp;alias=root/"asset";return true;}
    ~RecoveryFixture(){if(!root.empty()){std::error_code ec;std::filesystem::remove_all(root,ec);}}
    bool repair(const char*target){std::error_code ec;std::filesystem::create_symlink(std::filesystem::absolute(target),alias,ec);return !ec;}
};
inline bool explicit_recovery(obs_source_t*f){
    auto call=[&](bool execute,long long rev,long long* current=nullptr){
        calldata_t c;calldata_init(&c);calldata_set_bool(&c,"execute",execute);calldata_set_int(&c,"revision",rev);calldata_set_bool(&c,"confirm",false);
        bool called=proc_handler_call(obs_source_get_proc_handler(f),"mqr_inference_recovery_v1",&c);
        if(current)*current=calldata_int(&c,"current_revision");
        bool ok=called&&(execute?calldata_bool(&c,"accepted"):calldata_bool(&c,"available")&&!calldata_bool(&c,"clear_required"));calldata_free(&c);return ok;
    };
    long long rev=0;bool available=call(false,0,&rev),stale=!call(true,rev-1),accepted=call(true,rev),duplicate=!call(true,rev);
    printf("EXPLICIT_RECOVERY available=%d stale=%d accepted=%d duplicate=%d\n",available,stale,accepted,duplicate);
    return available&&stale&&accepted&&duplicate;
}

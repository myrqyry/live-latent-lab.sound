#include <obs.h>
#include <obs-module.h>
#include <cstdio>
#include <cstring>
int main(int argc,char**argv){if(argc!=3||!obs_startup("en-US",nullptr,nullptr))return 2;obs_module_t*m=nullptr;bool ok=obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS&&obs_init_module(m);bool found=false,legacy=false;const char*id=nullptr;for(size_t i=0;ok&&obs_enum_filter_types(i,&id);++i){found|=!strcmp(id,"lll.sound.stts_rvc_streaming_filter");legacy|=!strcmp(id,"lll.sound.stts_rvc_filter");}printf("RVC_STREAM_REGISTRATION new=%d legacy=%d\n",found,legacy);obs_shutdown();return ok&&found&&legacy?0:1;}

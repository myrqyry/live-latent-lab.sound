#include "engines/stt_whisper.hpp"
#include <cstdio>
#include <string>
// The model session must unload while the native library remains safe to
// reopen. Some GGML versions retain process-wide terminate handlers.
int main(int argc,char**argv){
    if(argc!=3)return 2;
    stts::SttWhisper engine;
    if(!engine.open(argv[1],argv[2],"en",false,"cpu"))return 1;
    engine.close();
    if(engine.open(argv[1],"/nonexistent/whisper-model.bin","en",false,"cpu"))return 1;
    if(!engine.open(argv[1],argv[2],"en",false,"cpu"))return 1;
    engine.close();
    puts("SOUND_STT_WHISPER_REOPEN_PASS=1");
}

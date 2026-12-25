// SPDX-License-Identifier: GPL-3.0-or-later
#include "engines/stt_vibeasr.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sys/wait.h>
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;
static bool abort_at(void* p){return Clock::now()>=*static_cast<Clock::time_point*>(p);}
int main(int argc,char** argv){
    if(argc!=5)return 2; // worker, model root, known mono PCM signed 16-bit LE at 16 kHz
    std::ifstream input(argv[3],std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(input)),{});
    if(bytes.empty()||bytes.size()%2||bytes.size()>16*16000*2)return 3;
    std::vector<float> pcm;pcm.reserve(bytes.size()/2);
    for(size_t i=0;i<bytes.size();i+=2)pcm.push_back(static_cast<int16_t>(unsigned(bytes[i])|(unsigned(bytes[i+1])<<8))/32768.f);
    stts::SttVibeAsr asr;
    if(asr.open(argv[1],"/nonexistent",3)||!asr.open(argv[1],argv[2],3))return 4;
    auto pid=asr.owned_pid();std::string text;
    for(int i=0;i<2;++i){
        auto start=Clock::now();
        if(!asr.transcribe(pcm,nullptr,nullptr,text)||text.empty()||asr.owned_pid()!=pid)return 5;
        std::cout<<"phrase="<<i+1<<" elapsed_ms="<<std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count()<<" text="<<text<<std::endl;
        if(text.find(argv[4])==std::string::npos)return 6;
    }
    auto cancel=Clock::now()+200ms;
    if(asr.transcribe(pcm,abort_at,&cancel,text)||!text.empty()||asr.owned_pid()!=-1)return 7;
    int status=0;if(waitpid(pid,&status,WNOHANG)!=-1||errno!=ECHILD)return 8;
    if(!asr.transcribe(pcm,nullptr,nullptr,text)||text.find(argv[4])==std::string::npos||asr.owned_pid()<=0)return 9;
    pid=asr.owned_pid();asr.close();if(asr.owned_pid()!=-1||waitpid(pid,&status,WNOHANG)!=-1||errno!=ECHILD)return 10;
    std::cout<<"VIBEASR_REAL_NATIVE_PERSISTENCE_CANCEL_RECOVERY_TEARDOWN_PASS=1\n";
}

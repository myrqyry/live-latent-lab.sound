#include "engines/translation_native.hpp"
#include <chrono>
#include <cstdio>
#include <string>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL: %s\n",#x);return 1;}}while(false)
int main(int argc,char**argv){
    CHECK(argc==3);
    sound_translation::Engine engine;
    std::string out,error;
    const std::string device=argv[2];
    CHECK(!engine.open("/nonexistent",device,error));
    CHECK(!engine.translate("Hello world!","en","es",out,error));
    const auto start=std::chrono::steady_clock::now();
    if(!engine.open(argv[1],device,error)){fprintf(stderr,"open: %s\n",error.c_str());return 1;}
    const auto loaded=std::chrono::steady_clock::now();
    CHECK(engine.device()==device);
    CHECK(!engine.translate("Hello world!","en","not-a-language",out,error));
    CHECK(out.empty());
    CHECK(!engine.translate(std::string(8193,'a'),"en","es",out,error));
    CHECK(out.empty());
    CHECK(!engine.translate(std::string("\xff",1),"en","es",out,error));
    CHECK(out.empty());
    CHECK(engine.translate("The weather is beautiful today.","en","es",out,error));
    printf("en-es=%s\n",out.c_str());
    CHECK(out.find("tiempo")!=std::string::npos&&out.find("hoy")!=std::string::npos);
    const auto first=std::chrono::steady_clock::now();
    CHECK(engine.translate("Me gustaría un vaso de agua.","es","en",out,error));
    printf("es-en=%s\n",out.c_str());
    CHECK(out.find("water")!=std::string::npos);
    CHECK(engine.translate("The weather is beautiful today.","en","ja",out,error));
    printf("en-ja=%s\n",out.c_str());
    CHECK(out.find_first_of("\xe3\xe4\xe5\xe6\xe7\xe8\xe9")!=std::string::npos);
    CHECK(engine.translate("Me gustaría un vaso de agua.","es","fr",out,error));
    printf("es-fr=%s\n",out.c_str());
    CHECK(out.find("eau")!=std::string::npos);
    const auto done=std::chrono::steady_clock::now();
    CHECK(engine.translate("Hello world!","en","en",out,error)&&out=="Hello world!");
    CHECK(engine.load_count()==1);
    printf("SOUND_TRANSLATION_NATIVE_PASS=1 device=%s compute=%s cold_ms=%lld first_ms=%lld subsequent_three_ms=%lld\n",engine.device().c_str(),engine.compute().c_str(),
        (long long)std::chrono::duration_cast<std::chrono::milliseconds>(loaded-start).count(),
        (long long)std::chrono::duration_cast<std::chrono::milliseconds>(first-loaded).count(),
        (long long)std::chrono::duration_cast<std::chrono::milliseconds>(done-first).count());
    engine.close();
    CHECK(!engine.translate("hello","en","es",out,error)&&out.empty());
}

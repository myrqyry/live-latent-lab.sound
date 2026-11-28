#include "engines/translation_hymt.hpp"
#include <cstdio>
#include <chrono>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %s: %s\n",#x,err.c_str());return 1;}}while(false)
int main(int argc,char**argv){
    if(argc!=4)return 2;
    sound_translation::HyMtEngine engine(argv[1]);std::string out,err;
    CHECK(!engine.open("/nonexistent.gguf",argv[3],err));
    auto start=std::chrono::steady_clock::now();
    CHECK(engine.open(argv[2],argv[3],err));
    printf("loaded %s %lld ms\n",argv[3],(long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count());
    struct Case{const char* text;const char* from;const char* to;const char* expected;};
    for(auto c:{Case{"Hello world!","en","es","Hola"},Case{"The weather is beautiful today.","en","es","tiempo"},Case{"Me gustaría un vaso de agua.","es","en","water"},Case{"Hello world!","en","ja","世界"},Case{"Me gustaría un vaso de agua.","es","fr","eau"}}){
        start=std::chrono::steady_clock::now();
        CHECK(engine.translate(c.text,c.from,c.to,out,err));
        printf("%s->%s %lldms: %s\n",c.from,c.to,(long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count(),out.c_str());
        CHECK(out.find(c.expected)!=std::string::npos);
    }
    CHECK(!engine.translate("Hello","en","xx",out,err)&&out.empty());
    CHECK(!engine.translate(std::string(8193,'x'),"en","es",out,err)&&out.empty());
    CHECK(!engine.translate(std::string("\xff",1),"en","es",out,err)&&out.empty());
    CHECK(engine.translate("Hello","en","en",out,err)&&out=="Hello");
    CHECK(engine.load_count()==1);
    engine.close();
    CHECK(!engine.translate("Hello","en","es",out,err));
    puts("SOUND_TRANSLATION_HYMT_PASS=1");
}

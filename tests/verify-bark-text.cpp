#include "framework/tts_text.hpp"
#include <iostream>
int main(){
    using namespace stts;
    if(normalize_bark_text("“Hello,” she said.\nIt’s fine…")!="\"Hello,\" she said. It\'s fine...")return 1;
    if(normalize_bark_text("One\xc2\xa0word—another\tword")!="One word-another word")return 2;
    if(!normalize_bark_text("café").empty()||!normalize_bark_text("你好").empty())return 3;
    auto chunks=split_speech(normalize_bark_text(std::string(158,'a')+"…"),160);
    if(chunks.size()!=2||chunks[0].size()!=160||chunks[0]+chunks[1]!=std::string(158,'a')+"...")return 4;
    std::cout<<"BARK_CPP_TEXT_PASS\n";
}

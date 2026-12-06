#include "framework/tts_text.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace stts;
    assert(!valid_speech_text(""));
    assert(!valid_speech_text(" \n\t"));
    assert(!valid_speech_text(std::string(MaxSpeechBytes+1,'a')));
    assert(!valid_speech_text("\xc0\x80"));
    assert(!valid_speech_text("\xed\xa0\x80"));
    assert(!valid_speech_text("\xf4\x90\x80\x80"));
    auto verify=[](const std::string& text){
        assert(valid_speech_text(text));
        auto chunks=split_speech(text);
        assert(!chunks.empty());
        std::string combined;
        for(const auto& chunk:chunks){
            assert(!chunk.empty()&&chunk.size()<=MaxChunkBytes);
            assert(valid_utf8(chunk));combined+=chunk;
        }
        assert(combined==text);
        return chunks;
    };
    assert(verify("Hello there.").size()==1);
    assert(verify(std::string(673,'a')).size()==3);
    std::string mixed;
    while(mixed.size()<2400)mixed+="Hola, señor. 日本語。 🫂  ";
    verify(mixed);
    auto sentences=verify(std::string(200,'a')+". "+std::string(200,'b')+"!");
    assert(sentences.front().back()=='.'||sentences.front().back()==' ');
    verify("hello"+std::string(600,' ')+"world");
    verify(std::string(MaxSpeechBytes,'x'));
    // Exact repeated phrase, Unicode codepoint offsets, and a span crossing
    // the byte-limited chunk boundary. Concatenation must remain lossless.
    const std::string phrase="café noir";
    const std::string tagged="é "+phrase+". "+std::string(140,'x')+" "+phrase+".";
    auto annotated=split_zonos_phrase(tagged,phrase,160);
    std::string rebuilt,matched;
    size_t occurrences=0;
    for(const auto& c:annotated){
        rebuilt+=c.text;assert(valid_utf8(c.text)&&c.text.size()<=160);
        for(auto span:c.spans){
            size_t cp=0;std::string fragment;
            for(size_t i=0;i<c.text.size();){size_t end=i+1;while(end<c.text.size()&&continuation(static_cast<unsigned char>(c.text[end])))++end;if(cp>=span.first&&cp<span.second)fragment+=c.text.substr(i,end-i);++cp;i=end;}
            matched+=fragment;++occurrences;
        }
    }
    assert(rebuilt==tagged&&matched==phrase+phrase&&occurrences>=2);
    auto crossing=split_zonos_phrase(std::string(158,'x')+"café noir!",phrase,160);
    assert(crossing.size()==2&&crossing[0].spans.size()==1&&crossing[1].spans.size()==1);
    assert(crossing[0].spans[0].first==158&&crossing[0].spans[0].second==160);
    assert(crossing[1].spans[0].first==0&&crossing[1].spans[0].second==7);
    auto none=split_zonos_phrase("Hello, world.","missing",160);assert(none.size()==1&&none[0].spans.empty());
    std::cout<<"SOUND_TTS_TEXT_PASS=1\n";
}

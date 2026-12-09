#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>
#include <utility>
namespace stts {
inline constexpr size_t MaxSpeechBytes=16384;
inline constexpr size_t MaxChunkBytes=300;
inline bool whitespace(char c){return c==' '||c=='\t'||c=='\r'||c=='\n'||c=='\f'||c=='\v';}
inline bool has_speech(const std::string& text){
    return std::any_of(text.begin(),text.end(),[](char c){return !whitespace(c);});
}
inline bool continuation(unsigned char c){return (c&0xc0)==0x80;}
inline bool valid_utf8(const std::string& text){
    for(size_t i=0;i<text.size();){
        auto c=static_cast<unsigned char>(text[i++]);
        if(c==0)return false;
        if(c<0x80)continue;
        size_t n;uint32_t value,min;
        if(c>=0xc2&&c<=0xdf){n=1;value=c&0x1f;min=0x80;}
        else if(c>=0xe0&&c<=0xef){n=2;value=c&0x0f;min=0x800;}
        else if(c>=0xf0&&c<=0xf4){n=3;value=c&7;min=0x10000;}
        else return false;
        if(text.size()-i<n)return false;
        for(size_t j=0;j<n;++j){
            auto b=static_cast<unsigned char>(text[i++]);
            if(!continuation(b))return false;
            value=(value<<6)|(b&0x3f);
        }
        if(value<min||value>0x10ffff||(value>=0xd800&&value<=0xdfff))return false;
    }
    return true;
}
inline bool valid_speech_text(const std::string& text){
    return text.size()<=MaxSpeechBytes&&has_speech(text)&&valid_utf8(text);
}
inline std::string normalize_bark_text(const std::string& text){
    if(!valid_speech_text(text))return {};
    std::string out;
    for(size_t i=0;i<text.size();){
        unsigned char c=text[i];
        if(c>=32&&c<=126){out+=text[i++];continue;}
        if(c=='\t'||c=='\n'||c=='\r'){out+=' ';++i;continue;}
        const std::pair<const char*,const char*> replacements[]={
            {"\xe2\x80\x98","'"},{"\xe2\x80\x99","'"},
            {"\xe2\x80\x9c","\""},{"\xe2\x80\x9d","\""},
            {"\xe2\x80\x93","-"},{"\xe2\x80\x94","-"},
            {"\xe2\x80\xa6","..."},{"\xc2\xa0"," "},
        };
        bool found=false;
        for(auto pair:replacements){
            std::string key(pair.first);
            if(text.compare(i,key.size(),key)==0){out+=pair.second;i+=key.size();found=true;break;}
        }
        if(!found)return {};
    }
    return valid_speech_text(out)?out:std::string{};
}
// Preserve the complete UTF-8 byte sequence. Prefer a sentence boundary
// in the second half, then a whitespace boundary, then a codepoint.
inline std::vector<std::string> split_speech(const std::string& text,size_t max_chunk=MaxChunkBytes){
    std::vector<std::string> chunks;
    if(!valid_speech_text(text)||max_chunk<4||max_chunk>MaxChunkBytes)return chunks;
    for(size_t start=0;start<text.size();){
        auto end=std::min(start+max_chunk,text.size());
        if(end<text.size()){
            while(end>start&&continuation(static_cast<unsigned char>(text[end])))--end;
            size_t sentence=0,word=0;
            for(size_t i=start+1;i<=end;++i){
                const char last=text[i-1];
                if(whitespace(last))word=i;
                if((last=='.'||last=='!'||last=='?'||last=='\n')&&(i==text.size()||whitespace(text[i])))sentence=i;
            }
            if(sentence>=start+max_chunk/2)end=sentence;
            else if(word>=start+max_chunk/2)end=word;
        }
        chunks.emplace_back(text.substr(start,end-start));start=end;
    }
    return chunks;
}
struct PhraseChunk {
    std::string text;
    std::vector<std::pair<size_t,size_t>> spans;
};
// Match before splitting, then intersect each occurrence with the lossless
// UTF-8 chunks. Upstream offsets count codepoints, not bytes.
inline std::vector<PhraseChunk> split_zonos_phrase(const std::string& text,const std::string& phrase,size_t limit=160){
    auto chunks=split_speech(text,limit);
    std::vector<std::pair<size_t,size_t>> matches;
    if(phrase.size()<=MaxSpeechBytes&&has_speech(phrase)&&valid_utf8(phrase)){
        for(size_t pos=0;(pos=text.find(phrase,pos))!=std::string::npos;pos+=phrase.size())matches.emplace_back(pos,pos+phrase.size());
    }
    auto chars=[](const std::string& value,size_t n){return size_t(std::count_if(value.begin(),value.begin()+n,[](unsigned char c){return !continuation(c);}));};
    std::vector<PhraseChunk> result;size_t start=0,index=0;
    for(auto& chunk:chunks){
        size_t end=start+chunk.size();PhraseChunk c{std::move(chunk),{}};
        while(index<matches.size()&&matches[index].second<=start)++index;
        for(size_t j=index;j<matches.size()&&matches[j].first<end;++j){
            c.spans.emplace_back(chars(c.text,std::max(start,matches[j].first)-start),chars(c.text,std::min(end,matches[j].second)-start));
        }
        result.push_back(std::move(c));start=end;
    }
    return result;
}

}

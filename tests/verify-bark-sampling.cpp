#include "bark-sampling.h"
#include <algorithm>
#include <iostream>
#include <vector>
int main(){
    std::vector<float> logits(10048,999.f);
    logits[123]=4;logits[10000]=8;
    auto semantic=bark_semantic_logits(logits,10000,10000);
    if(semantic.size()!=10001||semantic[123]!=4||semantic.back()!=8)return 1;
    logits.resize(9999);
    try{bark_semantic_logits(logits,10000,10000);return 2;}catch(const std::invalid_argument&){}
    for(int history:{0,1,458,512})for(int size:{1024,1025,1100,1154,1536,1537,2048,2500}){
        std::vector<int> hits(size);
        auto windows=bark_fine_windows(size,history);
        for(auto w:windows){
            if(w.start<0||w.start+1024>size||w.offset<0||w.offset>=1024)return 3;
            for(int i=w.offset;i<1024;++i){
                if(w.start+i>=size)return 4;
                ++hits[w.start+i];
                for(int c=2;c<8;++c)if(c*1024+i>=8192)return 5;
            }
        }
        for(int i=0;i<size;++i)if(hits[i]!=(i>=history?1:0))return 6;
    }
    std::cout<<"BARK_SAMPLING_CONTRACT_PASS\n";
}

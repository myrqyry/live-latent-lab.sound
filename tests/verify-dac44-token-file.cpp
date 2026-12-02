#include "framework/dac44_token_file.hpp"
#include <cstdio>
using namespace sound_dac44;
int main(){
    Codes c{3,{}};for(size_t i=0;i<c.frames*books;++i)c.values.push_back(int64_t((i*773+1023)%1024));
    const size_t samples=hop*3-17;
    auto bytes=pack(c,samples);
    auto decoded=unpack(bytes);
    bool ok=decoded.samples==samples&&decoded.codes.frames==c.frames&&decoded.codes.values==c.values&&bytes.size()==header_bytes+(c.values.size()*10+7)/8;
    auto rejects=[&](auto fn){try{fn();return false;}catch(const std::exception&){return true;}};
    auto bad=bytes;bad[0]^=1;ok&=rejects([&]{unpack(bad);});
    bad=bytes;bad.pop_back();ok&=rejects([&]{unpack(bad);});
    bad=bytes;bad.push_back(0);ok&=rejects([&]{unpack(bad);});
    bad=bytes;bad.back()|=0x80;ok&=rejects([&]{unpack(bad);});
    bad=bytes;bad[8]=2;ok&=rejects([&]{unpack(bad);});
    bad=bytes;bad[12]=0xff;bad[13]=0xff;bad[14]=0xff;bad[15]=0xff;ok&=rejects([&]{unpack(bad);});
    auto invalid=c;invalid.values[0]=1024;ok&=rejects([&]{pack(invalid,samples);});
    invalid=c;invalid.values.pop_back();ok&=rejects([&]{pack(invalid,samples);});
    ok&=rejects([&]{pack(c,0);})&&rejects([&]{pack(c,hop*2);});
    for(size_t f=1;f<=max_frames;++f){
        Codes a{f,std::vector<int64_t>(f*books)};for(size_t i=0;i<a.values.size();++i)a.values[i]=int64_t((i*73+f*17)%1024);
        size_t n=std::min(max_samples,f*hop);
        auto round=unpack(pack(a,n));ok&=round.samples==n&&round.codes.values==a.values;
    }
    std::printf("DAC44_TOKEN_FILE_PASS=%d test_frames=%zu bytes=%zu\n",ok,max_frames,bytes.size());return ok?0:1;
}

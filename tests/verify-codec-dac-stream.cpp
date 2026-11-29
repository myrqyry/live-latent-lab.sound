// Actual v0.1.0 C API in a separate process. Offline block qualification,
// not an OBS callback timing claim. Input/output mono 24 kHz raw float32.
#include "engines/dac_codec.hpp"
#include "framework/codec_overlap.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
using Vec=std::vector<float>;
using Clock=std::chrono::steady_clock;
using sound_dac::Codec;
static Vec window(const Vec&v,int start,int n){
    Vec w(n);
    for(int i=0;i<n;++i)if(start+i>=0&&start+i<int(v.size()))w[i]=v[start+i];
    return w;
}
static void write(const std::string&path,const Vec&v){
    std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<const char*>(v.data()),v.size()*sizeof(float));
}
static double rms_error(const Vec&a,const Vec&b,int from,int to){
    double sum=0;int n=0;
    for(int i=from;i<to;++i){double d=a[i]-b[i];sum+=d*d;++n;}
    return std::sqrt(sum/n);
}
int main(int argc,char**argv){
    if(argc!=5)return 2;
    try{
        std::ifstream f(argv[3],std::ios::binary|std::ios::ate);auto size=f.tellg();
        if(size<=0||size>24000*60*4||size%4)return 3;
        Vec x(size/4);f.seekg(0);f.read(reinterpret_cast<char*>(x.data()),size);
        if(!f||!std::all_of(x.begin(),x.end(),[](float v){return std::isfinite(v);}))return 3;
        constexpr int H=320;x.resize((x.size()+H-1)/H*H,0.f);
        Codec codec(argv[1],std::string(argv[2])=="vulkan");
        Vec reference=codec.process(x);
        write(std::string(argv[4])+"-reference.f32",reference);
        for(int hops:{8,16,32}){
            int hop=hops*H,context=8*H,overlap=4*H;
            stts::CodecOverlap stitch(hop,context,overlap);
            Vec naive(x.size()),contextual(x.size()),mixed(x.size()),block(hop);
            std::vector<double> times;
            for(int i=0;i<int(x.size());i+=hop){
                int n=std::min(hop,int(x.size())-i);
                auto raw=codec.process(window(x,i,hop));
                std::copy_n(raw.begin(),n,naive.begin()+i);
            }
            for(int i=0;i<int(x.size());i+=hop){
                int n=std::min(hop,int(x.size())-i);
                auto in=window(x,i-context,stitch.window());
                auto start=Clock::now();auto decoded=codec.process(in);
                times.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
                std::copy_n(decoded.begin()+context,n,contextual.begin()+i);
                if(!stitch.push(decoded.data(),decoded.size(),block.data()))return 4;
                std::copy_n(block.begin(),n,mixed.begin()+i);
            }
            double nerr=0,cerr=0,merr=0,njump=0,cjump=0,mjump=0;
            int seams=0;
            for(int i=hop;i+overlap<int(x.size());i+=hop){
                nerr+=rms_error(naive,reference,i,i+overlap);
                cerr+=rms_error(contextual,reference,i,i+overlap);
                merr+=rms_error(mixed,reference,i,i+overlap);
                auto jump=[&](const Vec&v){return std::abs((v[i]-v[i-1])-(reference[i]-reference[i-1]));};
                njump+=jump(naive);cjump+=jump(contextual);mjump+=jump(mixed);++seams;
            }
            if(!seams)return 5;
            double cold=times[0];std::sort(times.begin()+1,times.end());
            double p50=times[1+(times.size()-1)/2],worst=times.back();
            std::printf("DAC_STREAM hop_ms=%.3f window_ms=%.3f lookahead_ms=%.3f seams=%d cold_ms=%.3f warm_median_ms=%.3f warm_max_ms=%.3f seam_rms_naive=%.6f seam_rms_context=%.6f seam_rms_blend=%.6f jump_naive=%.6f jump_context=%.6f jump_blend=%.6f\n",
              hop/24.,stitch.window()/24.,stitch.lookahead()/24.,seams,cold,p50,worst,nerr/seams,cerr/seams,merr/seams,njump/seams,cjump/seams,mjump/seams);
            write(std::string(argv[4])+"-"+std::to_string(hops)+"-naive.f32",naive);
            write(std::string(argv[4])+"-"+std::to_string(hops)+"-context.f32",contextual);
            write(std::string(argv[4])+"-"+std::to_string(hops)+"-blend.f32",mixed);
        }
        std::puts("DAC_STREAM_PASS=1");return 0;
    }catch(const std::exception&e){std::fprintf(stderr,"DAC_STREAM_FAIL %s\n",e.what());return 1;}
}

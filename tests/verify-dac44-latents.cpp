#include "engines/dac44_onnx.hpp"
#include <cstdio>
#include <cmath>
#include <chrono>
#include <numeric>
using namespace sound_dac44;
double mse(const Vec&a,const Vec&b){
    if(a.size()!=b.size())throw std::runtime_error("length mismatch");
    double sum=0;for(size_t i=0;i<a.size();++i){double d=a[i]-b[i];sum+=d*d;}return sum/a.size();
}
double power(const Vec&a){double sum=0;for(float v:a)sum+=double(v)*v;return sum/a.size();}
int main(int argc,char**argv){
    if(argc!=2)return 2;
    try{
        Codec c(argv[1],4);const size_t n=512*32-37;
        Vec a(n),b(n);
        for(size_t i=0;i<n;++i){double t=double(i)/rate;a[i]=float(.21*sin(6.283185307*220*t)+.09*sin(6.283185307*440*t));b[i]=float(.2*sin(6.283185307*330*t)+.08*sin(6.283185307*660*t));}
        auto start=std::chrono::steady_clock::now();auto ca=c.encode(a),cb=c.encode(b);
        auto za=c.latent(ca,9),zb=c.latent(cb,9);
        auto reference=c.reference(ca),ra=c.decode(za,n),rb=c.decode(zb,n);reference.resize(n);
        auto z0=morph(za,zb,0,0),z1=morph(za,zb,1,1),zm=morph(za,zb,.5,.5);
        auto r0=c.decode(z0,n),r1=c.decode(z1,n),rm=c.decode(zm,n);
        Vec pcmMix(n);for(size_t i=0;i<n;++i)pcmMix[i]=(ra[i]+rb[i])*.5f;
        const auto q1=c.latent(ca,1),q2=c.latent(ca,2),qhalf=c.latent(ca,1.5f);
        const auto expected=morph(q1,q2,.5,.5);
        auto frozen=freeze(za,4,3);auto rf=c.decode(frozen,n);
        bool ok=ca.frames==32&&ra.size()==n&&rb.size()==n&&za.values.size()==1024*32&&
            mse(reference,ra)<1e-11&&mse(r0,ra)<1e-12&&mse(r1,rb)<1e-12&&
            mse(qhalf.values,expected.values)<1e-12&&mse(ra,rb)>1e-4&&mse(rm,pcmMix)>1e-5&&
            mse(rf,ra)>1e-5&&power(ra)>1e-5&&power(rm)>1e-6&&power(rf)>1e-6;
        for(size_t d=0;d<latent_dim;++d)for(size_t t=0;t<za.frames;++t)ok&=frozen.values[d*za.frames+t]==za.values[d*za.frames+4+t%3];
        auto rejects=[&](auto fn){try{fn();return false;}catch(const std::exception&){return true;}};
        ok&=rejects([&]{c.latent(ca,0);})&&rejects([&]{c.latent(ca,10);})&&rejects([&]{morph(za,zb,NAN,1);})&&rejects([&]{freeze(za,31,2);});
        auto wrong=ca;wrong.values[0]=1024;ok&=rejects([&]{c.latent(wrong,9);});
        auto malformed=za;malformed.values.pop_back();ok&=rejects([&]{c.decode(malformed,n);});
        auto invalid=a;invalid[1]=NAN;ok&=rejects([&]{c.encode(invalid);});
        auto sweep=morph(za,zb,0,1);
        for(size_t d=0;d<latent_dim;++d){ok&=sweep.values[d*za.frames]==za.values[d*za.frames];ok&=sweep.values[d*za.frames+za.frames-1]==zb.values[d*zb.frames+zb.frames-1];}
        std::printf("DAC44_LATENT_PASS=%d frames=%zu dim=%zu split_mse=%.12g endpoint_mse=%.12g/%.12g morph_vs_pcm_mse=%g freeze_mse=%g snr_db=%.3f elapsed_ms=%.1f\n",ok,ca.frames,latent_dim,mse(reference,ra),mse(r0,ra),mse(r1,rb),mse(rm,pcmMix),mse(rf,ra),10*log10(power(a)/mse(a,ra)),std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        return ok?0:1;
    }catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}

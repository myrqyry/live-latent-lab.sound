#include <codec.h>
#include <vector>
#include <cstdio>
#include <cmath>
int main(int argc,char**argv){
 if(argc!=2)return 2;
 auto mp=codec_model_default_params();mp.use_gpu=false;mp.n_threads=4;
 auto*m=codec_model_load_from_file(argv[1],mp);if(!m)return 3;
 auto*c=codec_init_from_model(m,codec_context_default_params());if(!c){codec_model_free(m);return 4;}
 std::vector<float>x(2560);for(size_t i=0;i<x.size();++i)x[i]=.12f*std::sin(6.2831853*220*i/24000.);
 codec_audio a{x.data(),int(x.size()),24000,1,CODEC_PCM_TYPE_F32};
 codec_token_buffer t{};codec_latent_buffer l{};
 auto r=codec_encode_latent(c,&a,&t,&l,codec_encode_default_params());
 bool ok=r==CODEC_STATUS_SUCCESS&&t.n_frames==8&&t.n_tokens==16&&!l.data&&l.n_frames==0&&l.latent_dim==0;
 std::printf("DAC_LATENT_PROBE status=%d tokens=%d latent_frames=%d latent_dim=%d empty=%d PASS=%d\n",int(r),t.n_tokens,l.n_frames,l.latent_dim,!l.data,ok);
 codec_latent_buffer_free(&l);codec_token_buffer_free(&t);codec_free(c);codec_model_free(m);
 return ok?0:1;
}

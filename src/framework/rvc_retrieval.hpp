#pragma once
// Restricted little-endian FAISS IVF-Flat/L2 reader for trusted local RVC assets.
// No general FAISS deserialization or runtime dependency.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>
#include <cstring>
#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
#include <immintrin.h>
#define SOUND_RVC_F16C 1
#endif

namespace rvc_stream {
class Retrieval {
    static constexpr size_t dim=768, k=8;
    static constexpr uint64_t max_bytes=512ULL*1024*1024;
    struct Reader {
        std::ifstream f;
        uint64_t left=0;
        explicit Reader(const std::filesystem::path& p){
            const uint16_t endian=1;
            check(*reinterpret_cast<const unsigned char*>(&endian)==1&&sizeof(float)==4&&std::numeric_limits<float>::is_iec559,"host representation");
            check(std::filesystem::is_regular_file(p),"index must be a regular file");
            left=std::filesystem::file_size(p);
            check(left>0&&left<=max_bytes,"index size");
            f.open(p,std::ios::binary);check(bool(f),"index file");
        }
        void read(void* p,size_t n){check(n<=left&&bool(f.read(static_cast<char*>(p),n)),"truncated index");left-=n;}
        template<class T>T number(){T x{};read(&x,sizeof x);return x;}
        void tag(const char* expected){std::array<char,4> t{};read(t.data(),4);check(std::equal(t.begin(),t.end(),expected),"index tag");}
        uint64_t header(){
            check(number<uint32_t>()==dim,"index dimension");
            auto n=number<uint64_t>();(void)number<uint64_t>();(void)number<uint64_t>();
            check(number<uint8_t>()==1&&number<uint32_t>()==1,"trained L2 index required");
            return n;
        }
        std::vector<float> floats(size_t n){
            check(n<=left/sizeof(float),"tensor length");
            std::vector<float> v(n);read(v.data(),v.size()*sizeof(float));
            check(std::all_of(v.begin(),v.end(),[](float x){return std::isfinite(x)&&std::abs(x)<=1e6f;}),"invalid index vector");return v;
        }
    };
    std::vector<float> centroids_,vectors_;
    std::vector<uint16_t> compact_;
    bool compact_mode_=false;
    std::vector<size_t> offsets_;
    size_t probe_=0;
    static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(std::string("RVC retrieval: ")+why);}
    static float distance(const float*a,const float*b){
        // Independent accumulators permit SIMD without fast-math.
        std::array<float,8> sum{};
        for(size_t j=0;j<dim;j+=8)for(size_t i=0;i<8;++i){float d=a[j+i]-b[j+i];sum[i]+=d*d;}
        float s=0;for(float x:sum)s+=x;return s;
    }
#ifdef SOUND_RVC_F16C
    __attribute__((target("avx,f16c"))) static bool pack(const float* src,uint16_t* dst,size_t n){
        for(size_t i=0;i<n;i+=8){
            auto v=_mm256_loadu_ps(src+i);
            auto h=_mm256_cvtps_ph(v,_MM_FROUND_TO_NEAREST_INT|_MM_FROUND_NO_EXC);
            alignas(32) float decoded[8];_mm256_store_ps(decoded,_mm256_cvtph_ps(h));
            if(std::memcmp(src+i,decoded,sizeof decoded)!=0)return false;
            _mm_storeu_si128(reinterpret_cast<__m128i*>(dst+i),h);
        }
        return true;
    }
    __attribute__((target("avx,f16c"))) static float compact_distance(const float*a,const uint16_t*b){
        auto sum0=_mm256_setzero_ps();
        auto sum1=_mm256_setzero_ps();
        auto sum2=_mm256_setzero_ps();
        auto sum3=_mm256_setzero_ps();
        for(size_t i=0;i<dim;i+=32){
            auto v0=_mm256_cvtph_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(b+i)));
            auto v1=_mm256_cvtph_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(b+i+8)));
            auto v2=_mm256_cvtph_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(b+i+16)));
            auto v3=_mm256_cvtph_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(b+i+24)));
            auto d0=_mm256_sub_ps(_mm256_loadu_ps(a+i),v0);
            auto d1=_mm256_sub_ps(_mm256_loadu_ps(a+i+8),v1);
            auto d2=_mm256_sub_ps(_mm256_loadu_ps(a+i+16),v2);
            auto d3=_mm256_sub_ps(_mm256_loadu_ps(a+i+24),v3);
            sum0=_mm256_add_ps(sum0,_mm256_mul_ps(d0,d0));
            sum1=_mm256_add_ps(sum1,_mm256_mul_ps(d1,d1));
            sum2=_mm256_add_ps(sum2,_mm256_mul_ps(d2,d2));
            sum3=_mm256_add_ps(sum3,_mm256_mul_ps(d3,d3));
        }
        auto sum=_mm256_add_ps(_mm256_add_ps(sum0,sum1),_mm256_add_ps(sum2,sum3));
        alignas(32) float lanes[8];_mm256_store_ps(lanes,sum);
        float s=0;for(float x:lanes)s+=x;return s;
    }
    __attribute__((target("avx,f16c"))) static void unpack(const uint16_t*src,float*dst,size_t n=dim){
        for(size_t i=0;i<n;i+=8)_mm256_storeu_ps(dst+i,_mm256_cvtph_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(src+i))));
    }
#endif
    float row_distance(const float*q,size_t v)const{
#ifdef SOUND_RVC_F16C
        if(compact_mode_)return compact_distance(q,compact_.data()+v*dim);
#endif
        return distance(q,vectors_.data()+v*dim);
    }
    using Match=std::pair<float,size_t>;
    template<size_t N>static void insert(std::array<Match,N>& best,Match m){
        if(m>=best.back())return;
        auto it=std::lower_bound(best.begin(),best.end(),m);
        std::move_backward(it,best.end()-1,best.end());*it=m;
    }
public:
    enum class Storage { automatic, fp32, compact };
    static bool compact_supported(){
#ifdef SOUND_RVC_F16C
        return __builtin_cpu_supports("avx")&&__builtin_cpu_supports("f16c");
#else
        return false;
#endif
    }
    // Explicit modes exist for reference/qualification tests; runtime always selects automatically.
    Retrieval(const std::filesystem::path& path,bool compact):Retrieval(path,compact?Storage::compact:Storage::fp32){}
    explicit Retrieval(const std::filesystem::path& path,Storage storage=Storage::automatic)
        :compact_mode_(storage!=Storage::fp32&&compact_supported()){
        check(storage!=Storage::compact||compact_mode_,"FP16 retrieval needs AVX/F16C");
        Reader r(path);r.tag("IwFl");auto total=r.header();
        auto n=r.number<uint64_t>();auto probe=r.number<uint64_t>();
        check(total>=k&&total<=max_bytes/(dim*4)&&n>=1&&n<=4096&&probe>=1&&probe<=8&&probe<=n,"index bounds");
        probe_=size_t(probe);r.tag("IxF2");check(r.header()==n&&r.number<uint64_t>()==n*dim,"centroid geometry");
        centroids_=r.floats(size_t(n)*dim);
        check(r.number<uint8_t>()==0&&r.number<uint64_t>()==0,"unsupported direct map");
        r.tag("ilar");check(r.number<uint64_t>()==n&&r.number<uint64_t>()==dim*4,"list geometry");
        r.tag("full");check(r.number<uint64_t>()==n,"list count");
        offsets_.push_back(0);
        for(size_t i=0;i<n;++i){auto count=r.number<uint64_t>();check(count<=2048&&count<=total-offsets_.back(),"list size bound");offsets_.push_back(offsets_.back()+size_t(count));}
        check(offsets_.back()==total&&r.left==total*(dim*4+8),"index length");
        if(compact_mode_)compact_.reserve(size_t(total)*dim);else vectors_.reserve(size_t(total)*dim);
        std::vector<bool> seen(size_t(total),false);
        for(size_t i=0;i<n;++i){
            auto count=offsets_[i+1]-offsets_[i];
            auto v=r.floats(count*dim);
            if(compact_mode_){
#ifdef SOUND_RVC_F16C
                const auto old=compact_.size();
                compact_.resize(old+v.size());
                const bool exact=std::all_of(v.begin(),v.end(),[](float x){return std::abs(x)<=65504.f;})&&
                    (v.empty()||pack(v.data(),compact_.data()+old,v.size()));
                if(!exact){
                    check(storage!=Storage::compact,"FP16 retrieval would lose vector precision");
                    // All earlier lists passed bitwise round-trip. Recover only those
                    // complete lists, discard partial conversion, retain original current list.
                    vectors_.reserve(size_t(total)*dim);vectors_.resize(old);
                    if(old)unpack(compact_.data(),vectors_.data(),old);
                    std::vector<uint16_t>().swap(compact_);compact_mode_=false;
                    vectors_.insert(vectors_.end(),v.begin(),v.end());
                }
#endif
            }else vectors_.insert(vectors_.end(),v.begin(),v.end());
            for(size_t j=0;j<count;++j){auto id=r.number<uint64_t>();check(id<total&&!seen[size_t(id)],"index IDs");seen[size_t(id)]=true;}
        }
        check(!r.left,"trailing index bytes");
    }
    size_t rows()const{return (compact_mode_?compact_.size():vectors_.size())/dim;}
    bool is_compact()const{return compact_mode_;}
    size_t vector_bytes()const{return vectors_.size()*sizeof(float)+compact_.size()*sizeof(uint16_t);}
    size_t lists()const{return offsets_.size()-1;}
    size_t blend(float* features,size_t frames,float amount,size_t* matches=nullptr)const{
        check(std::isfinite(amount)&&amount>=0&&amount<=1&&frames<=60,"blend geometry");
        if(matches)std::fill_n(matches,frames*k,SIZE_MAX);
        if(amount==0)return 0;
        size_t blended=0;
        constexpr size_t tile_b=8;
        const size_t nlists=lists();
        for(size_t f0=0;f0<frames;f0+=tile_b){
            const size_t tb=std::min(tile_b,frames-f0);
            for(size_t t=0;t<tb;++t){
                const float* q=features+(f0+t)*dim;
                check(std::all_of(q,q+dim,[](float x){return std::isfinite(x)&&std::abs(x)<=1e6f;}),"invalid query");
            }
            std::array<std::array<Match,8>,tile_b> coarse_tile;
            for(size_t t=0;t<tb;++t)coarse_tile[t].fill({INFINITY,SIZE_MAX});
            for(size_t j=0;j<nlists;++j){
                const float* c=centroids_.data()+j*dim;
                for(size_t t=0;t<tb;++t)insert(coarse_tile[t],{distance(features+(f0+t)*dim,c),j});
            }
            for(size_t t=0;t<tb;++t){
                const size_t f=f0+t;
                float* q=features+f*dim;
                const auto& coarse=coarse_tile[t];
                std::array<Match,8> near;near.fill({INFINITY,SIZE_MAX});
                for(size_t p=0;p<probe_;++p){auto j=coarse[p].second;for(size_t v=offsets_[j];v<offsets_[j+1];++v)insert(near,{row_distance(q,v),v});}
                // Match RVC's inverse squared L2-score weighting. Exact matches
                // share weight equally; fewer than k valid neighbours fail closed
                // for this frame (unchanged features), not an invalid index access.
                if(near.back().second==SIZE_MAX)continue;
                ++blended;
                if(matches)for(size_t i=0;i<k;++i)matches[f*k+i]=near[i].second;
                std::array<double,k> weights{};double sum=0;
                const double best_d=double(near[0].first);
                for(size_t i=0;i<k;++i){
                    const double d=double(near[i].first);
                    if(best_d==0)weights[i]=(d==0?1.:0.);
                    else{const double r=best_d/d;weights[i]=r*r;}
                    sum+=weights[i];
                }
                if(compact_mode_){
#ifdef SOUND_RVC_F16C
                    std::array<double,dim> values{};std::array<float,dim> row;
                    for(size_t i=0;i<k;++i){unpack(compact_.data()+near[i].second*dim,row.data());for(size_t j=0;j<dim;++j)values[j]+=weights[i]*row[j];}
                    for(size_t j=0;j<dim;++j)q[j]=float((1-amount)*q[j]+amount*values[j]/sum);
#endif
                }else for(size_t j=0;j<dim;++j){double value=0;for(size_t i=0;i<k;++i)value+=weights[i]*vectors_[near[i].second*dim+j];q[j]=float((1-amount)*q[j]+amount*value/sum);}
            }
        }
        return blended;
    }
};
}

#ifdef SOUND_RVC_F16C
#undef SOUND_RVC_F16C
#endif

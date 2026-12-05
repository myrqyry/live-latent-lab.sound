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
    std::vector<size_t> offsets_;
    size_t probe_=0;
    static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(std::string("RVC retrieval: ")+why);}
    static float distance(const float*a,const float*b){
        // Independent accumulators permit SIMD without fast-math.
        std::array<float,8> sum{};
        for(size_t j=0;j<dim;j+=8)for(size_t i=0;i<8;++i){float d=a[j+i]-b[j+i];sum[i]+=d*d;}
        float s=0;for(float x:sum)s+=x;return s;
    }
    using Match=std::pair<float,size_t>;
    template<size_t N>static void insert(std::array<Match,N>& best,Match m){
        if(m>=best.back())return;
        auto it=std::lower_bound(best.begin(),best.end(),m);
        std::move_backward(it,best.end()-1,best.end());*it=m;
    }
public:
    explicit Retrieval(const std::filesystem::path& path){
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
        vectors_.reserve(size_t(total)*dim);
        std::vector<bool> seen(size_t(total),false);
        for(size_t i=0;i<n;++i){
            auto count=offsets_[i+1]-offsets_[i];
            auto v=r.floats(count*dim);vectors_.insert(vectors_.end(),v.begin(),v.end());
            for(size_t j=0;j<count;++j){auto id=r.number<uint64_t>();check(id<total&&!seen[size_t(id)],"index IDs");seen[size_t(id)]=true;}
        }
        check(!r.left,"trailing index bytes");
    }
    size_t rows()const{return vectors_.size()/dim;}
    size_t lists()const{return offsets_.size()-1;}
    size_t blend(float* features,size_t frames,float amount)const{
        check(std::isfinite(amount)&&amount>=0&&amount<=1&&frames<=60,"blend geometry");
        if(amount==0)return 0;
        size_t blended=0;
        for(size_t f=0;f<frames;++f){
            float*q=features+f*dim;
            check(std::all_of(q,q+dim,[](float x){return std::isfinite(x)&&std::abs(x)<=1e6f;}),"invalid query");
            std::array<Match,8> coarse,near;coarse.fill({INFINITY,SIZE_MAX});near=coarse;
            for(size_t j=0;j<lists();++j)insert(coarse,{distance(q,centroids_.data()+j*dim),j});
            for(size_t p=0;p<probe_;++p){auto j=coarse[p].second;for(size_t v=offsets_[j];v<offsets_[j+1];++v)insert(near,{distance(q,vectors_.data()+v*dim),v});}
            // Match RVC's inverse squared L2-score weighting. Exact matches
            // share weight equally; fewer than k valid neighbours fail closed
            // for this frame (unchanged features), not an invalid index access.
            if(near.back().second==SIZE_MAX)continue;
            ++blended;
            std::array<double,k> weights{};double sum=0;
            for(size_t i=0;i<k;++i){double d=near[i].first;weights[i]=near[0].first==0?(d==0?1.:0.):std::pow(double(near[0].first)/d,2);sum+=weights[i];}
            for(size_t j=0;j<dim;++j){double value=0;for(size_t i=0;i<k;++i)value+=weights[i]*vectors_[near[i].second*dim+j];q[j]=float((1-amount)*q[j]+amount*value/sum);}
        }
        return blended;
    }
};
}

#include "World50Spatial.h"
namespace z3 {
using std::min;
#define WORLD50_HOST_TEST
#define __device__
#include "World50.cu"
#undef __device__
#undef WORLD50_HOST_TEST
}
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif
// DEFLATE is unpacked outside the DLL. Reuse the actual CUDA lattice
// equations for signed residuals, bit planes, partial rows and columns.
extern "C" EXPORT int SpatialPack(const uint8_t* z,unsigned bytes,const uint8_t* labels,unsigned nc,
                                 unsigned tag,unsigned w,unsigned h,uint8_t* out,unsigned capacity)try{
    using namespace OASIS;
    using Spatial::Check;
    Check(w&&h&&w<=WorldBlock&&h<=WorldBlock&&tag<136);
    const unsigned n=w*h,bits=tag>>3,mode=tag&3;
    Check(nc==((tag&4)?1:n));
    Check(bytes==(mode<2?1+(n*bits+7)/8:2*n));
    if(mode<2)Check(z[0]==bits);
    WorldPixels raw{};
    for(unsigned j=0;j<n;++j)raw.cover[j]=labels[(tag&4)?0:j];
    int carry=0;
    for(int j=0;j<z3::count(w,h,8);++j){
        carry+=z3::unpack(z,j,n,mode,bits);
        const auto i=z3::seedIndex(j,w,h);Check(i>=0&&unsigned(i)<n);
        raw.height[i]=int16_t(carry);
    }
    for(int k=4;k;k/=2)for(int y=0;y<int(h)-1;y+=k)for(int x=0;x<int(w)-1;x+=k){
        if(!((x|y)&k))continue;
        auto p=z3::rankAt(x,y,w,h,k);Check(p>=0&&unsigned(p)<n);
        raw.height[y*w+x]=int16_t(z3::predict(raw.height,x,y,w,h,k)+z3::unpack(z,p,n,mode,bits));
    }
    // A future label outside the current palette keeps the original block.
    if(*std::max_element(raw.cover,raw.cover+n)>=16)return 0;
    auto result=Spatial::Encode(w,h,raw);
    if(result.size()>=capacity)return 0;
    std::memcpy(out,result.data(),result.size());return int(result.size());
}catch(...){return -1;}

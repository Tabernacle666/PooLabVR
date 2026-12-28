// Host-side regression of the same integer primitives as NVRTC. No CUDA
// runtime and no link into the game. Check every possible edge-block shape.
#include <algorithm>
#include <cassert>
#include <cstdint>
using std::min;
#define WORLD50_HOST_TEST
#define __device__ static inline
#include "../src/core/World50.cu"

int main(){
    short input[area],coeff[area],output[area];
    byte planes[2*area+1];
    for(int i=0;i<area;++i)input[i]=short(uint32_t(i)*2654435761u);
    for(int h=1;h<=side;++h)for(int w=1;w<=side;++w){
        int n=w*h,idx=0;
        for(int k=8;k;k/=2)for(int i=0;i<n;++i){
            int x=i%w,y=i/w;
            if(level(x,y,w,h)!=k)continue;
            int p=rankAt(x,y,w,h,k);
            assert(p==idx);
            ++idx;
            if(k==8)assert(seedIndex(p,w,h)==i);
            coeff[p]=residual(input,i,w,h,k);
        }
        assert(idx==n);
        short a=0;
        for(int i=0;i<count(w,h,8);++i){
            a=short(a+coeff[i]);output[seedIndex(i,w,h)]=a;
        }
        for(int k=4;k;k/=2)for(int i=0;i<n;++i){
            int x=i%w,y=i/w;
            if(level(x,y,w,h)==k)
                output[i]=short(predict(output,x,y,w,h,k)+coeff[rankAt(x,y,w,h,k)]);
        }
        assert(std::equal(input,input+n,output));
    }
    for(int bits=0;bits<=16;++bits)for(int n=1;n<=side;++n){
        for(int i=0;i<n;++i)coeff[i]=unzig(unsigned(input[i])&((1u<<bits)-1));
        for(int i=0;i<ceildiv(n*bits,8);++i)planes[1+i]=bitByte(coeff,8*i,n,bits);
        for(int i=0;i<n;++i)assert(unpack(planes,i,n,0,bits)==coeff[i]);
    }
}

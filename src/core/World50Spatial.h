#pragma once
#include "World50Gpu.h"
#include <algorithm>
#include <array>
#include <vector>
#include <stdexcept>
#include <cstdint>
#include <cstring>

namespace OASIS::Spatial {
// One range stream per native World50 block. No prediction across a block edge.
// No height clipping. Even the mixed difference of opposite int16 extremes fits int.
inline void Check(bool ok){if(!ok)throw std::runtime_error("Invalid World50 Spatial block");}
struct Range {
    std::vector<uint8_t> out;
    const uint8_t* input{};
    size_t n{},pos{};
    uint32_t width=~0u,code{};
    uint64_t low{};
    unsigned cache{},pending=1;
    uint8_t Read(){Check(pos<n);return input[pos++];}
    Range()=default;
    Range(const uint8_t* data,size_t bytes):input(data),n(bytes){
        for(int i=0;i<5;++i)code=code*256+Read();
    }
    void Shift(){
        if(uint32_t(low)<0xff000000u||(low>>32)){
            unsigned a=cache;
            do{out.push_back(uint8_t(a+(low>>32)));a=255;}while(--pending);
            cache=uint32_t(low)>>24;
        }
        ++pending;low=uint32_t(low)<<8;
    }
    template<unsigned N> unsigned Symbol(unsigned s,const unsigned* p,unsigned sum){
        const unsigned unit=width/sum;
        unsigned from=0;
        if(input){
            s=0;
            while(s<N&&code>=(from+p[s])*unit)from+=p[s++];
            Check(s<N);code-=from*unit;
        }else{
            Check(s<N);
            for(unsigned j=0;j<s;++j)from+=p[j];
            low+=uint64_t(from)*unit;
        }
        width=unit*p[s];
        while(width<(1u<<24)){
            width<<=8;
            if(input)code=(code<<8)|Read();else Shift();
        }
        return s;
    }
    void Finish(){if(input)Check(pos==n);else for(int i=0;i<5;++i)Shift();}
};
template<unsigned N>struct Freq{
    unsigned n{},c[N]{};
    void Hit(unsigned s){
        ++n;++c[s];
        if(n>=32768){n=0;for(auto&x:c){x=(x+1)/2;n+=x;}}
    }
    unsigned Blend(unsigned* p,unsigned sum)const{
        if(!n)return sum;
        unsigned next=0;
        for(unsigned j=0;j<N;++j){p[j]=c[j]+1+N*p[j]/sum;next+=p[j];}
        return next;
    }
    unsigned Send(Range& r,unsigned x){
        unsigned p[N];for(unsigned j=0;j<N;++j)p[j]=1+c[j];
        unsigned s=r.Symbol<N>(x,p,n+N);Hit(s);return s;
    }
};
inline unsigned Zig(int v){return unsigned(v<0?-2*v-1:2*v);}
inline int Unzig(unsigned u){return u&1?-int((u+1)/2):int(u/2);}
inline int Sign(int a){return (a>0)-(a<0)+1;}
inline unsigned Class(int a){return std::min(Zig(a),4u-(Zig(a)&1u));}
struct Model {
    Freq<5> root,localFrequencies[625];
    Freq<2> sizes[18],digits[18];
    Freq<16> biome,adjacent[256];
    unsigned Residual(Range& r,unsigned z,unsigned key){
        unsigned p[]={1,1,1,1,1};
        auto sum=root.Blend(p,5);
        sum=localFrequencies[key].Blend(p,sum);
        unsigned s=r.Symbol<5>(std::min(z,4u-(z&1u)),p,sum);
        root.Hit(s);localFrequencies[key].Hit(s);
        if(s<3)return s;
        // The sign is already known. Encode the remaining magnitude as
        // a bit length followed by the low bits, without limiting large cliffs.
        unsigned a=r.input?1:(z-3)/2+1,bits=0;
        while(bits<17&&sizes[bits].Send(r,unsigned((a>>(bits+1))!=0)))++bits;
        unsigned v=1;
        while(bits){--bits;v=2*v+digits[bits].Send(r,(a>>bits)&1);}
        return s+2*(v-1);
    }
    void Run(Range& r,unsigned w,unsigned h,WorldPixels& pixels){
        Check(w&&h&&w<=WorldBlock&&h<=WorldBlock);
        auto z=pixels.height;auto c=pixels.cover;
        std::array<int,WorldBlock*2> errors{};
        for(unsigned y=0;y<h;++y){
            int a=0,d=0;
            for(unsigned x=0;x<w;++x){
                unsigned i=y*w+x;
                int l=x?z[i-1]:0,u=y?z[i-w]:0,q=x&&y?z[i-w-1]:0;
                int b=errors[x],e=x+1<w?errors[x+1]:0;
                // Opposite relief and identical local corrections share counters.
                int t=a?a:b?b:d?d:e?e:u!=q?u-q:l-q;
                int sign=t<0?-1:1;
                unsigned key=((Class(sign*a)*5+Class(sign*b))*5+Class(sign*d))*5+Class(sign*e);
                int pred=l+u-q;
                unsigned s=Residual(r,r.input?0:Zig(sign*(z[i]-pred)),key);
                int v=sign*Unzig(s);
                Check(pred+v>=-32768&&pred+v<=32767);
                z[i]=int16_t(pred+v);
                d=b;errors[x]=a=v;
                unsigned context=(x?c[i-1]:0)*16+(y?c[i-w]:0);
                unsigned p[16];for(auto& j:p)j=1;
                auto total=biome.Blend(p,16);
                total=adjacent[context].Blend(p,total);
                auto label=r.Symbol<16>(r.input?0:c[i],p,total);
                biome.Hit(label);adjacent[context].Hit(label);c[i]=uint8_t(label);
            }
        }
        r.Finish();
    }
};
inline void Decode(const uint8_t* data,size_t n,unsigned w,unsigned h,WorldPixels& out){
    Range r(data,n);Model model{};model.Run(r,w,h,out);
}
inline std::vector<uint8_t> Encode(unsigned w,unsigned h,const WorldPixels& ref){
    Range r;Model model{};auto copy=ref;model.Run(r,w,h,copy);
    WorldPixels decoded{};
    Decode(r.out.data(),r.out.size(),w,h,decoded);
    Check(!std::memcmp(ref.height,decoded.height,w*h*2)&&!std::memcmp(ref.cover,decoded.cover,w*h));
    return std::move(r.out);
}
}

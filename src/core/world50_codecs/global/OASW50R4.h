#pragma once
#include "World50Dictionary.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace OASIS::OASW50R4 {
inline constexpr unsigned N=144,G=N*N,O=G*65536u,B=O+48683u*8192u;
inline constexpr unsigned D=B+720u*G*104u,E=D+576u*G*80u;
inline void Require(bool v){if(!v)throw std::runtime_error("Invalid Courbes324 archive");}
template<class T> inline T At(const uint8_t* p){T v;std::memcpy(&v,p,sizeof(v));return v;}
inline double Half(unsigned w){
    int e=(w>>10)&31;
    Require(e!=31);
    return (w&32768?-1.:1.)*std::ldexp(double((w&1023)+(e?1024:0)),e?e-25:-24);
}
struct Bases {
    std::array<std::array<double,N>,N> cosines{};
    std::array<std::array<std::array<double,N>,N>,8> bell{};
    unsigned counts[8]{};
    Bases(){
        for(unsigned i=0;i<N;i++)for(unsigned j=0;j<N;j++)
            cosines[i][j]=std::cos(std::numbers::pi*i*(j+.5)/N)*std::sqrt((i?2.:1.)/N);
        for(int d=0;d<8;d++){
            const double sigma=std::ldexp(1.,d-1);
            for(unsigned center=0;;center=std::min(N-1,center+std::max(1u,unsigned(sigma)))){
                auto& a=bell[d][counts[d]++];
                double total=0;
                for(unsigned j=0;j<N;j++){
                    const double x=(double(j)-center)/sigma;
                    a[j]=std::exp(-.5*x*x);total+=a[j]*a[j];
                }
                for(auto& v:a)v/=std::sqrt(total);
                if(center==N-1)break;
            }
        }
    }
};
struct Region {
    unsigned x0,y0,x1,y1,stride;
    double* z;
    void Add(unsigned w)const{
        if(w==E)return;
        Require(w<E);
        if(w<B){
            static const Bases bases;
            const double *u,*v;
            double amplitude;
            if(w<O){
                const unsigned p=w>>16;
                u=bases.cosines[p/N].data();v=bases.cosines[p%N].data();amplitude=Half(w)*N;
            }else{
                unsigned p=(w-O)/8192,d=0;
                while(d<8&&p>=bases.counts[d]*bases.counts[d]){
                    p-=bases.counts[d]*bases.counts[d];++d;
                }
                Require(d<8);
                u=bases.bell[d][p/bases.counts[d]].data();v=bases.bell[d][p%bases.counts[d]].data();
                const double q=(w&4095)/4095.;
                amplitude=(w&4096?-262144.:262144.)*q*q;
            }
            for(unsigned y=y0;y<y1;y++)for(unsigned x=x0;x<x1;x++)
                z[(y-y0)*stride+x-x0]+=amplitude*u[y]*v[x];
            return;
        }
        constexpr double sections[][3]={{2,2,0},{3,3,1.5},{5,5,3},{8,8,0},{19,19,0},
                                        {2,9,0},{9,2,0},{3,20,0},{20,3,0}};
        constexpr unsigned profiles[]={0,1,2,3,5,6};
        const bool arc=w>=D;
        const unsigned word=w-(arc?D:B),qmax=arc?80:104,q=word%qmax;
        const unsigned index=word/qmax,k=index/G,i=k/16;
        const double cx=index%N,cy=(index/N)%N;
        const double angle=(k%16)*std::numbers::pi/16.,co=std::cos(angle),si=std::sin(angle);
        const double amp=(q>=qmax/2?-1.:1.)*std::exp2(1.+(q%(qmax/2))/(arc?4.:5.));
        const double length=arc?16u<<(i/12):4u<<(i/9);
        const auto sec=sections[arc?profiles[(i/2)%6]:i%9];
        // Conservative support, including both flanks and the parabolic end offsets.
        double du=.8*length,dv=std::max(sec[0],sec[1]);
        if(arc)dv=du*du/length+dv*std::hypot(1.,2*du/length);
        const double rx=std::abs(co)*du+std::abs(si)*dv,ry=std::abs(si)*du+std::abs(co)*dv;
        const int xmin=std::max(int(x0),int(std::floor(cx-rx))),xmax=std::min(int(x1),int(std::ceil(cx+rx))+1);
        const int ymin=std::max(int(y0),int(std::floor(cy-ry))),ymax=std::min(int(y1),int(std::ceil(cy+ry))+1);
        for(int y=ymin;y<ymax;y++)for(int x=xmin;x<xmax;x++){
            const double u=(x-cx)*co+(y-cy)*si;
            if(std::abs(u)>=du)continue;
            double v=(y-cy)*co-(x-cx)*si;
            if(arc){
                const double slope=(i%2?2.:-2.)*u/length;
                v=(v-slope*u/2)/std::sqrt(1+slope*slope);
            }
            const double width=sec[v<0?0:1];
            if(std::abs(v)>=width)continue;
            const double h=std::min(1.,(width-std::abs(v))/(width-sec[2]));
            const double t=std::min(1.,(du-std::abs(u))/(.65*length));
            z[(unsigned(y)-y0)*stride+(unsigned(x)-x0)]+=amp*h*h*(1+(sec[2]?2.:1.5)*(1-h))*t*t*(3-2*t);
        }
    }
};
inline void Decode(const WorldBlockContext& c,const uint8_t*,unsigned,unsigned,
                   unsigned w,unsigned h,WorldPixels& pixels){
    Require(c.globalPlacements&&w&&h&&w<=WorldBlock&&h<=WorldBlock&&
            c.latitude>=-90&&c.latitude<90&&c.longitude>=-180&&c.longitude<180);
    const auto key=unsigned((c.latitude+90)*360+c.longitude+180);
    auto& dict=c.dictionary;
    auto pos=At<uint64_t>(dict.Slice(key*8,8).data());
    Require(pos>=180*360*8);
    auto record=dict.Slice(pos,24).data();
    const unsigned bytes=At<uint32_t>(record+12),labels=At<uint32_t>(record+16);
    const unsigned cols=(c.tileWidth+N-1)/N;
    Require(At<int16_t>(record)==c.latitude&&At<int16_t>(record+2)==c.longitude&&
            bytes==324*cols*((c.tileHeight+N-1)/N));
    const auto words=dict.Slice(pos+24,bytes);
    const auto cover=dict.Slice(pos+24+bytes,labels);
    const unsigned nx=(c.tileWidth+127)/128,ny=(c.tileHeight+127)/128;
    Require(c.blockX<nx&&c.blockY<ny&&cover.size()>=12*nx*ny);
    auto entry=cover.data()+12*(nx*c.blockY+c.blockX);
    const size_t off=size_t(12)*nx*ny+At<uint32_t>(entry);
    const unsigned flag=At<uint16_t>(entry+4),n=At<uint16_t>(entry+6);
    Require(n&&off+n+1<=cover.size()&&(flag==1||flag==5));
    const auto page=cover.data()+off;
    Require(!page[0]&&World50CRC(page,n+1)==At<uint32_t>(entry+8));
    if(flag==5){Require(n==1);std::fill_n(pixels.cover,w*h,page[1]);}
    else DecodeWorldGPU(page,1,n,w,h,pixels,1);
    std::array<double,WorldBlock*WorldBlock> z;
    const unsigned x=c.blockX*WorldBlock,y=c.blockY*WorldBlock;
    for(unsigned by=y/N;by<=(y+h-1)/N;by++)for(unsigned bx=x/N;bx<=(x+w-1)/N;bx++){
        const unsigned left=std::max(x,bx*N),top=std::max(y,by*N);
        const unsigned right=std::min(x+w,bx*N+N),bottom=std::min(y+h,by*N+N);
        const auto stream=words.data()+324*(by*cols+bx);
        for(unsigned j=top;j<bottom;j++)
            std::fill_n(z.data()+(j-y)*w+(left-x),right-left,double(At<float>(stream)));
        const Region region{left-bx*N,top-by*N,right-bx*N,bottom-by*N,w,z.data()+(top-y)*w+(left-x)};
        for(unsigned j=1;j<=80;j++)region.Add(At<uint32_t>(stream+j*4));
    }
    if(c.precise)*c.precise=std::make_unique<float[]>(w*h);
    for(unsigned i=0;i<w*h;i++){
        Require(std::isfinite(z[i]));
        if(c.precise)(*c.precise)[i]=float(z[i]);
        pixels.height[i]=int16_t(std::clamp(std::round(z[i]),-32768.,32767.));
    }
}
}

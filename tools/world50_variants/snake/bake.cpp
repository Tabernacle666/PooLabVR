#include "Format.h"
#include <array>
namespace z3 {
using std::min;
#define WORLD50_HOST_TEST
#define __device__
#include "World50.cu"
#undef __device__
#undef WORLD50_HOST_TEST
}
#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif
namespace {
using namespace OASIS::Snake;
struct Sample {int16_t z;uint8_t cover,pad;};
static_assert(sizeof(Sample)==4);
struct Tile {
    int lat,lon,w,h;
    const Sample* const* blocks;
    Sample Get(int x,int y)const{
        const auto* b=blocks[(y/Side)*((w+Side-1)/Side)+x/Side];
        Require(b!=nullptr);
        return b[(y%Side)*Side+x%Side];
    }
};
}
EXPORT int SnakeDecode(const uint8_t* input,unsigned bytes,const uint8_t* cover,unsigned labels,
                       unsigned tag,unsigned w,unsigned h,Sample* out)try{
    if(!input||!cover||!out||!w||!h||w>Side||h>Side||tag>=17*8)return 0;
    const unsigned n=w*h,bits=tag>>3,mode=tag&3;
    if(labels!=((tag&4)?1:n)||bytes!=(mode<2?1+(n*bits+7)/8:2*n)||(mode<2&&input[0]!=bits))return 0;
    int16_t z[z3::area];
    int carry=0;
    for(int i=0;i<z3::count(w,h,8);++i){
        carry+=z3::unpack(input,i,n,mode,bits);
        z[z3::seedIndex(i,w,h)]=int16_t(carry);
    }
    for(int k=4;k;k/=2)for(int y=0;y<int(h)-1;y+=k)for(int x=0;x<int(w)-1;x+=k){
        if(!((x|y)&k))continue;
        const int i=z3::rankAt(x,y,w,h,k);
        z[y*w+x]=int16_t(z3::predict(z,x,y,w,h,k)+z3::unpack(input,i,n,mode,bits));
    }
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
        const auto i=y*w+x;
        const auto c=cover[(tag&4)?0:i];
        out[y*Side+x]={(!z[i]&&(c==8||!c))?Missing:z[i],c,0};
    }
    return 1;
}catch(...){return 0;}

namespace {
// Compare fits on the same measured profile. A low residual for two
// terraces separated by a break identifies a scarp. No grade cutoff.
// Shape is 0 for continuous relief, ±1/±2 for the side and interval of
// a step, 127 for an incomplete cross section.
int8_t Fit(const int16_t* z){
    double s=0.,t=0.,u=0.,norm=0.;
    for(int i=0;i<5;++i){
        if(z[i]==Missing)return 127;
        const double a=z[i]-z[2],x=i-2;
        s+=a;t+=a*x;u+=a*(x*x-2);norm+=a*a;
    }
    // Orthogonal columns 1, x, x²-2 on [-2,2].
    double best=norm-s*s/5-t*t/10-u*u/14,left=0.;
    int8_t shape=0;
    for(int i=1;i<=4;++i){
        left+=z[i-1]-z[2];
        const double right=s-left;
        const double err=norm-left*left/i-right*right/(5-i);
        if(err<best){best=err;shape=int8_t(i<=2?i-3:i-2);}
    }
    return shape;
}
// Maximum support of a link and its two flanks. No boundary padding
// with invented terrain. The same neighbour rule is used by the viewer.
constexpr int Margin=3;
struct Chart {
    const Tile& t;
    const int pitch;
    std::vector<Sample> cells;
    explicit Chart(const Tile* tiles,int count):t(tiles[0]),pitch(t.w+2*Margin),
        cells(size_t(pitch)*(t.h+2*Margin)){
        for(int y=-Margin;y<t.h+Margin;++y){
            auto* row=cells.data()+(y+Margin)*pitch+Margin;
            if(y>=0&&y<t.h){
                for(int x=0;x<t.w;x+=Side){
                    const auto* b=t.blocks[(y/Side)*((t.w+Side-1)/Side)+x/Side];
                    Require(b!=nullptr);
                    std::memcpy(row+x,b+(y%Side)*Side,std::min(Side,t.w-x)*sizeof(Sample));
                }
            }
            for(int x=-Margin;x<t.w+Margin;++x){
                if(x==0&&y>=0&&y<t.h)x=t.w;
                auto a=Move({t.lat,t.lon,0,0,t.w,t.h},x,y);
                row[x]={Missing,0,0};
                for(int j=0;j<count;++j)if(a.lat==tiles[j].lat&&a.lon==tiles[j].lon){
                    Require(a.w==tiles[j].w&&a.h==tiles[j].h);
                    row[x]=tiles[j].Get(a.x,a.y);break;
                }
            }
        }
    }
    // Test opposing slopes on the original lattice. A ridge and a valley
    // obey the same rule with opposite signs. A saddle may carry both.
    template<class Emit> void Trace(int x,int y,Emit emit)const{
        const auto* c=cells.data()+(y+Margin)*pitch+x+Margin;
        const int z=c->z;
        if(z==Missing)return;
        int best[2]{},along[2]{},dir[2]{};
        const int delta[]{1,pitch+1,pitch,pitch-1};
        for(int k=0;k<4;++k){
            const int side=delta[(k+2)&3];
            const int l=c[-side].z,r=c[side].z;
            if(l==Missing||r==Missing)continue;
            const int sign=z>l&&z>r?1:z<l&&z<r?-1:0;
            if(!sign)continue;
            const int n=sign<0;
            for(int reverse=0;reverse<2;++reverse){
                const auto* q=c+(reverse?-delta[k]:delta[k]);
                const int u=q[-side].z,v=q[side].z,h=q->z;
                if(h==Missing||u==Missing||v==Missing)continue;
                const int rise=sign*(h-z);
                if(rise<0||(!rise&&reverse))continue;
                // Confirm on the next cross section. A shoulder can end
                // the line. A uniformly tilted plane cannot start one.
                if(sign*(h-u)<0||sign*(h-v)<0||(u==h&&v==h))continue;
                const int strength=sign*(2*z-l-r+2*h-u-v);
                const int rank=(k&1)?2:1; // squared length in grid steps
                const auto merit=int64_t(strength)*strength*((dir[n]&1)?2:1);
                const auto current=int64_t(best[n])*best[n]*rank;
                if(merit>current||(merit==current&&rise>along[n])){
                    best[n]=strength;along[n]=rise;dir[n]=k+4*reverse;
                }
            }
        }
        for(int n=0;n<2;++n)if(best[n]){
            Link a{};
            a.xy=uint16_t((y%Side)*Side+x%Side);a.dir=uint8_t(dir[n]);a.ridge=!n;a.wet=c->cover==8;
            const auto d=D[(a.dir+2)&7];const int s=d.y*pitch+d.x;
            for(int j=-2;j<=2;++j)a.z[j+2]=c[j*s].z;
            a.end=int16_t(z+(n?-1:1)*along[n]);
            a.shape=Fit(a.z);
            emit(a,best[n]);
        }
    }
};
// Connected components set brightness only. Never delete, move or fuse a
// summit to reduce cost. Signs have disjoint vertex sets, even at a saddle.
// Counts are local to the degree being written. Links cross its boundary.
struct Components {
    int stride;
    std::vector<int> parent;
    explicit Components(const Tile& t):stride(t.w+2),parent(size_t(stride)*(t.h+2)*2,-1){}
    int Root(int i){
        int r=i;
        while(parent[r]>=0)r=parent[r];
        while(i!=r){int j=parent[i];parent[i]=r;i=j;}
        return r;
    }
    int Vertex(int x,int y,bool ridge)const{return 2*((y+1)*stride+x+1)+int(ridge);}
    void Add(int x,int y,const Link& l){
        const auto d=D[l.dir];
        int a=Root(Vertex(x,y,l.ridge)),b=Root(Vertex(x+d.x,y+d.y,l.ridge));
        if(a==b)return;
        if(parent[a]>parent[b])std::swap(a,b);
        parent[a]+=parent[b];parent[b]=a;
    }
    unsigned Arms(int x,int y,bool ridge){return unsigned(-parent[Root(Vertex(x,y,ridge))]-1);}
};
struct Peak {
    int weight{};Link link{};
    void Add(const Link& a,int v){
        if(a.power>link.power||(a.power==link.power&&v>weight)){link=a;weight=v;}
    }
    unsigned Power()const{return link.power;}
    uint32_t Mini()const{
        const unsigned x=(link.xy%Side)%Group,y=(link.xy/Side)%Group;
        return x|(y<<4)|(link.dir<<8)|(unsigned(link.ridge)<<11)|(Power()<<12)|
               (uint32_t(uint16_t(link.z[2]))<<16);
    }
};
struct Built {
    std::vector<uint8_t> data;
    explicit Built(const Chart& chart,uint64_t digest){
        const auto& t=chart.t;
        const int nx=(t.w+Side-1)/Side,ny=(t.h+Side-1)/Side;
        std::vector<Page> pages(nx*ny);
        Header header{digest,uint32_t(pages.size()),0};
        const unsigned prefix=unsigned(sizeof(header)+pages.size()*sizeof(Page));
        std::vector<uint32_t> middle;
        std::vector<uint8_t> detail;
        Components components(t);
        std::vector<std::vector<Link>> links(pages.size());
        for(int y=0;y<t.h;++y)for(int x=0;x<t.w;++x)
            chart.Trace(x,y,[&](const Link& a,int){
                components.Add(x,y,a);
                links[(y/Side)*nx+x/Side].push_back(a);
            });
        for(int by=0;by<ny;++by)for(int bx=0;bx<nx;++bx){
            auto& p=pages[by*nx+bx];
            p.offset=uint32_t(detail.size());
            p.middle=prefix+uint32_t(middle.size()*4);
            p.low=INT16_MAX;p.high=INT16_MIN;
            Encoder out{detail};
            Peak top{},peaks[64]{};
            for(auto& a:links[by*nx+bx]){
                const int x=a.xy%Side,y=a.xy/Side;
                const auto arms=components.Arms(x+bx*Side,y+by*Side,a.ridge);
                const int contrast=std::abs(2*a.z[2]-a.z[1]-a.z[3]);
                a.power=uint8_t(std::min(15u,unsigned(std::bit_width(arms))));
                ++p.count;
                p.low=std::min({p.low,a.z[2],a.end});p.high=std::max({p.high,a.z[2],a.end});
                top.Add(a,contrast);
                peaks[(y/Group)*Across+(x/Group)].Add(a,contrast);
                out.Write(a);
            }
            p.length=uint32_t(detail.size())-p.offset;
            if(!p.count){p.low=p.high=0;continue;}
            p.crc=OASIS::World50CRC(detail.data()+p.offset,p.length);
            p.xy=uint16_t(top.link.xy|(unsigned(top.link.ridge)<<14));
            p.peak=top.link.z[2];p.peakEnd=top.link.end;p.dir=top.link.dir;p.power=uint8_t(top.Power());
            for(unsigned i=0;i<64;++i)if(peaks[i].weight){
                p.mask|=uint64_t(1)<<i;middle.push_back(peaks[i].Mini());
            }
            const size_t n=std::popcount(p.mask);
            p.midCRC=OASIS::World50CRC(reinterpret_cast<const uint8_t*>(middle.data()+middle.size()-n),n*4);
        }
        const unsigned base=prefix+uint32_t(middle.size()*4);
        for(auto& p:pages)p.offset+=base;
        header.crc=DirectoryCRC(header,pages.data());
        data.resize(base+detail.size());
        std::memcpy(data.data(),&header,sizeof(header));
        std::memcpy(data.data()+sizeof(header),pages.data(),pages.size()*sizeof(Page));
        if(!middle.empty())std::memcpy(data.data()+prefix,middle.data(),middle.size()*4);
        if(!detail.empty())std::memcpy(data.data()+base,detail.data(),detail.size());
    }
};
}
EXPORT int SnakeBake(const Tile* tiles,int count,uint64_t digest,
                     int (*write)(const void*,unsigned))try{
    if(!tiles||!count||!write)return 0;
    const Built packed{Chart(tiles,count),digest};
    return write(packed.data.data(),unsigned(packed.data.size()));
}catch(...){return 0;}

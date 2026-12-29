// C1 is a line network, never a replacement height field. Build it once
// from the immutable Z3 atlas, without starting a game or using the headset.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>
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
struct Sum {int64_t metres; uint32_t count,wet;};
static_assert(sizeof(Sum)==16);
}
// A common angular lattice across degrees. G is derived from the native
// number of block rows. Every source point contributes once, even at poles.
EXPORT int CableReduce(const uint8_t* input,unsigned bytes,const uint8_t* cover,unsigned labels,
                       unsigned tag,unsigned W,unsigned H,unsigned bx,unsigned by,unsigned g,Sum* out)try{
    if(!input||!cover||!out||!W||!H||tag>=17*8||bx>=W||by>=H||!g)return 0;
    const unsigned w=std::min(unsigned(z3::side),W-bx),h=std::min(unsigned(z3::side),H-by);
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
    for(unsigned y=0;y<h;++y){
        Sum* row=out+((2*(by+y)+1)*g/(2*H))*g;
        for(unsigned x=0;x<w;++x){
            const auto i=y*w+x;
            // WorldCover water at the zero datum includes open sea. Missing
            // cover alone is not evidence of sea (ice caps, uncovered land).
            const auto c=cover[(tag&4)?0:i];
            if(!z[i]&&(c==8||!c))continue;
            auto& a=row[(2*(bx+x)+1)*g/(2*W)];
            a.metres+=z[i];++a.count;a.wet+=c==8;
        }
    }
    return 1;
}catch(...){return 0;}

namespace {
constexpr int16_t missing=std::numeric_limits<int16_t>::min();
// Little-endian, 32 bytes. The directed endpoint keys encode exact angular
// positions. Profiles go port to starboard, looking along the directed arc.
struct Arc {
    uint32_t source,target,area;
    float pitch;
    int16_t z[5],end;
    int8_t polarity,shape;
    uint8_t order,wet;
};
static_assert(sizeof(Arc)==32);
struct Step {int x,y;};
constexpr Step dirs[]={{-1,-1},{0,-1},{1,-1},{-1,0},{1,0},{-1,1},{0,1},{1,1}};
// Compare fits on the same measured profile. A low residual for two
// terraces separated by a break identifies a scarp. No grade cutoff.
// Shape is 0 for continuous relief, ±1/±2 for the side and interval of
// a step, 127 for an incomplete cross section.
int8_t Fit(const int16_t* z){
    double s=0.,t=0.,u=0.,norm=0.;
    for(int i=0;i<5;++i){
        if(z[i]==missing)return 127;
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
using Output=int (*)(int,int,const void*,uint32_t);
struct Globe {
    const int g,w,h;
    const uint32_t size;
    std::vector<int16_t> z;
    std::vector<uint8_t> wet;
    std::vector<double> east;
    explicit Globe(int step):g(step),w(360*g),h(180*g),size(uint32_t(w)*h),
         z(size,missing),wet(size),east(h){
        for(int y=0;y<h;++y)east[y]=std::cos(((y+.5)/h-.5)*std::numbers::pi);
    }
    uint32_t At(int x,int y)const{
        if(y<0){y=-1-y;x+=w/2;}
        if(y>=h){y=2*h-1-y;x+=w/2;}
        return uint32_t(y*w+(x+w)%w);
    }
    void Add(int lat,int lon,const Sum* data){
        for(int y=0;y<g;++y)for(int x=0;x<g;++x){
            const auto& a=data[y*g+x];
            if(!a.count)continue;
            const auto i=At((lon+180)*g+x,(89-lat)*g+y);
            z[i]=int16_t(std::lround(double(a.metres)/a.count));
            wet[i]=uint8_t(std::lround(255.*a.wet/a.count));
        }
    }
    // Take the perpendicular in the local metric, not in latitude/longitude
    // pixels. Choose the nearest of the eight sample directions.
    Step Normal(Step d,int y)const{
        const double e=east[y];
        const double a=-d.y/e,b=d.x*e,m=std::max(std::abs(a),std::abs(b));
        return {int(std::lround(a/m)),int(std::lround(b/m))};
    }
    int16_t Cross(int x,int y,Step d,int n)const{return z[At(x+n*d.x,y+n*d.y)];}
    void Trace(int sign,Output emit){
        // D8 to a lower station, or D8 on the negated planet. Flats
        // propagate from genuine exits, closed sinks stay closed.
        constexpr uint8_t none=8;
        std::vector<uint8_t> link(size,none),incoming(size),order(size),equal(size),seed(size),traced(size);
        std::vector<uint32_t> area(size),queue;
        const int pass=sign>0?0:1;
        const auto report=[&](int pos,const std::vector<Arc>& arcs={}){
            if(!emit(pass,pos,arcs.data(),uint32_t(arcs.size())))throw std::runtime_error("Interrupted");
        };
        for(int y=0;y<h;++y){
            if(y%g==0)report(y/g);
            const double e=east[y],inverse[]{1./std::hypot(e,1.),1.,1./e};
            for(int x=0;x<w;++x){
                const auto i=At(x,y);if(z[i]==missing)continue;
                double steep=0.;bool flat=false;
                for(uint8_t k=0;k<none;++k){
                    const auto d=dirs[k];
                    const auto j=At(x+d.x,y+d.y);if(z[j]==missing)continue;
                    const auto dz=sign*(z[j]-z[i]);
                    flat|=dz==0;
                    const double slope=dz*inverse[!d.y?2:!d.x?1:0];
                    if(slope>steep){steep=slope;link[i]=k;}
                }
                if(flat&&link[i]!=none)queue.push_back(i);
            }
        }
        for(size_t n=0;n<queue.size();++n){
            const auto i=queue[n];const int x=i%w,y=i/w;
            for(uint8_t k=0;k<none;++k){
                const auto d=dirs[k];const auto j=At(x+d.x,y+d.y);
                if(link[j]!=none||z[i]!=z[j])continue;
                // Across the pole the reverse direction reflects in Y.
                const uint8_t back=uint8_t(none-1-k);
                if(At(int(j%w)-d.x,int(j/w)-d.y)!=i)continue;
                link[j]=back;queue.push_back(j);
            }
        }
        queue.clear();
        for(int y=0;y<h;++y){
            if(y%g==0)report(180+y/g);
            for(int x=0;x<w;++x){
                const auto i=At(x,y);if(link[i]==none)continue;
                const auto d=dirs[link[i]];
                ++incoming[At(x+d.x,y+d.y)];
                const auto side=Normal(d,y);
                const auto l=Cross(x,y,side,-1),r=Cross(x,y,side,1);
                // No invented channel on a uniformly tilted plane.
                if(l!=missing&&r!=missing&&sign*(z[i]-l)>0&&sign*(z[i]-r)>0)
                    seed[i]=1;
            }
        }
        for(uint32_t i=0;i<size;++i)if(link[i]!=none&&!incoming[i])queue.push_back(i);
        for(size_t n=0;n<queue.size();++n){
            const auto i=queue[n];const auto d=dirs[link[i]];
            const auto j=At(int(i%w)+d.x,int(i/w)+d.y);
            ++area[i];area[j]+=area[i];
            // Strahler order counts independent arms, never just length.
            if(equal[i])++order[i];
            if(!order[i])order[i]=seed[i];
            if(order[i]>order[j]){order[j]=order[i];equal[j]=0;}
            else if(order[i]&&order[i]==order[j])equal[j]=1;
            // A single unbranched ridge/valley also has evidence when
            // adjacent stations both have the transverse extremum.
            if(order[i]>=2||(seed[i]&&seed[j]))traced[i]=1;
            traced[j]|=traced[i];
            if(!--incoming[j]&&link[j]!=none)queue.push_back(j);
        }
        std::vector<Arc> row;
        for(int y=0;y<h;++y){
            for(int x=0;x<w;++x){
                const auto i=At(x,y);
                if(link[i]==none)continue;
                if(incoming[i])throw std::runtime_error("Flow cycle");
                if(!traced[i])continue;
                const Step d=dirs[link[i]],side=Normal(d,y);
                const auto j=At(x+d.x,y+d.y);
                Arc a{};a.source=i;a.target=j;a.area=area[i];
                a.pitch=float(std::numbers::pi*6371000./h*std::hypot(side.x*east[y],double(side.y)));
                for(int p=-2;p<=2;++p)a.z[p+2]=Cross(x,y,side,p);
                a.end=z[j];a.polarity=int8_t(sign);a.shape=Fit(a.z);a.order=order[i];a.wet=wet[i];
                row.push_back(a);
            }
            if((y+1)%g==0){report(360+(y+1)/g,row);row.clear();}
        }
    }
};
}
// Source records contain the original Z3 header, G² reductions and their CRC.
EXPORT int CableGraph(const uint8_t* records,unsigned count,unsigned grid,Output emit)try{
    if(!grid||!count||!emit||!records||uint64_t(360)*180*grid*grid>INT32_MAX)return 0;
    Globe globe{int(grid)};
    std::vector<Sum> tile(size_t(grid)*grid);
    for(unsigned n=0;n<count;++n){
        int16_t ll[2];std::memcpy(ll,records+8,sizeof(ll));
        if(ll[0]<-90||ll[0]>=90||ll[1]<-180||ll[1]>=180)return 0;
        std::memcpy(tile.data(),records+36,tile.size()*sizeof(Sum));
        globe.Add(ll[0],ll[1],tile.data());
        records+=36+tile.size()*sizeof(Sum)+4;
    }
    globe.Trace(1,emit);globe.Trace(-1,emit);
    return 1;
}catch(...){return 0;}

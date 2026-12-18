#include "../src/app/GrassTravel.h"
#include "../src/forest/GrassTufts.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <utility>
using namespace OASIS;
namespace G=Forest::Grass;

struct Wheel {
    WorldPoint point;
    float halfWidth=.1f;
    bool touching=false;
    uint32_t relocation{};
    WorldPoint Position()const{return point;}
};
using Track=VehicleLab::GrassTravel<Wheel,4>;
struct Pass {
    std::array<G::Crushed,3> footprint;
    std::array<G::Directions,3> states;
    unsigned queries{},versions{},contacts{};
};
static void Drive(Pass& pass,double speed,int hz,bool sampled,bool planet=false,bool turn=false){
    static const G::Roots roots;
    constexpr std::array<float,4> x{-.42f,-.42f,.42f,.42f},z{.619f,-.619f,-.619f,.619f};
    Track track;
    std::array<Wheel,4> previous{};
    std::array<std::vector<G::Roots::Segment>,3> segments;
    for(int f=-5; ;++f){
        const double front=std::floor(120.*f/hz)*(speed/3.6/120.);
        const auto ns=int64_t(2'000'000'000)+(int64_t(f)*1'000'000'000)/hz;
        std::array<Wheel,4> now{};
        for(size_t w=0;w<now.size();++w){
            const double px=x[w]+(turn?std::sin(front*.9):0.),pz=front+(z[w]-z[0]);
            now[w]={{px,planet?Planet{}.TangentHeight(px,pz):0.,pz},z[w]>0.f?.1016f:.1143f,true};
        }
        std::array<bool,3> edited{};
        const auto sweep=[&](std::span<const Track::Knot> path,const Wheel& b){
            const auto r=b.halfWidth;
            double low=path[0].point.z,high=low;
            for(const auto& p:path){low=std::min(low,p.point.z);high=std::max(high,p.point.z);}
            for(int tile=0;tile<3;++tile){
                if(high+r<tile*10.||low-r>tile*10.+10.)continue;
                const Forest::Orientation pose{tile*1.57079632679f,0,0};
                const auto local=[&](WorldPoint p){
                    return G::OnStand(float(p.x),float(p.y),float(p.z-5.-10.*tile),pose,1.f);
                };
                for(size_t j=1;j<path.size();++j)
                    segments[tile].emplace_back(local(path[j-1].point),local(path[j].point),r,path[j].order,G::OnStand(0,0,1,pose,1));
            }
        };
        const auto resolve=[&]{
            for(int tile=0;tile<3;++tile)if(!segments[tile].empty()){
                ++pass.queries;
                roots.Sweep(segments[tile],pass.footprint[tile],[&](unsigned tuft,uint8_t dir){
                    assert(!pass.states[tile].contains(uint16_t(tuft)));
                    pass.states[tile].emplace(uint16_t(tuft),dir);
                    ++pass.contacts;edited[tile]=true;
                });
                segments[tile].clear();
            }
        };
        if(sampled){track.Advance(now,ns,sweep);resolve();}
        else for(size_t w=0;w<now.size();++w){
            sweep(std::array<Track::Knot,2>{{{f==-5?now[w].point:previous[w].point,0},{now[w].point,w+1}}},now[w]);
            resolve();
        }
        previous=now;
        for(bool e:edited)pass.versions+=e;
        if(front>34.)break;
    }
}
int main(){
    VehicleLab::GrassTravel<Wheel,1> single;
    int64_t f=0;
    std::vector<std::pair<double,double>> strokes;
    const auto event=[&](double z,bool touching=true,unsigned relocation=0,int skip=1){
        f+=skip;
        single.Advance({Wheel{{0.,0.,z},.1f,touching,relocation}},f*1'000'000'000/72,
            [&](const auto& path,const Wheel&){
                for(size_t i=1;i<path.size();++i)strokes.emplace_back(path[i-1].point.z,path[i].point.z);
            });
    };
    event(0);event(1);event(2);event(3);assert(strokes.size()==2);
    event(4);assert(strokes.size()==5&&strokes[2].first==1.&&strokes.back().second==4.);
    event(5);event(5);assert((strokes.back()==std::pair{4.,5.}));
    for(int i=0;i<200;++i)event(5);
    assert(strokes.size()==6);
    event(6);event(7);event(90,false);assert((strokes.back()==std::pair{6.,7.}));
    event(90);event(91);event(92);event(500,true,1);
    assert((strokes.back()==std::pair{500.,500.}));
    assert((strokes[strokes.size()-2]==std::pair{91.,92.}));
    event(501,true,1);event(502,true,1);event(501,true,1);event(500,true,1);
    assert(strokes[strokes.size()-2].first==502.&&strokes.back().second==500.);
    const auto n=strokes.size();
    event(490,true,1,40);assert(strokes.size()==n+1);
    event(std::numeric_limits<double>::quiet_NaN());event(9);
    assert((strokes.back()==std::pair{9.,9.}));

    // A multi-word stroke must preserve the earliest real direction even
    // when the second wheel was collected first.
    G::Roots index;G::Crushed bits;
    std::vector<G::Roots::Segment> overlap;
    const auto p=G::Root(18);
    overlap.emplace_back(p,p,0.f,66,G::Point{0,1});
    for(unsigned i=0;i<64;++i)overlap.emplace_back(G::Point{8,8},G::Point{8,8},0.f,i);
    overlap.emplace_back(p,p,0.f,65,G::Point{1,0});
    index.Sweep(overlap,bits,[](unsigned tuft,uint8_t direction){assert(tuft==18&&direction==1);});
    assert(bits.count()==1);

    for(int hz:{18,36,72,90,120})for(double speed:{1.,5.,20.,60.,80.,100.}){
        for(int curve=0;curve<3;++curve){
            Pass before,after;
            Drive(before,speed,hz,false,curve!=0,curve==2);
            Drive(after,speed,hz,true,curve!=0,curve==2);
            assert(before.states==after.states);
            assert(after.versions<=before.versions);
            if(hz==72&&speed==80.){
                std::printf("path=%d first contacts=%u queries=%u->%u tile updates=%u->%u\n",
                    curve,after.contacts,before.queries,after.queries,before.versions,after.versions);
                assert(after.queries*2<before.queries);
                if(curve!=2)assert(before.contacts==1276&&before.versions==105&&after.versions==38);
            }
            const auto v=after.versions;
            Drive(after,speed,hz,true,curve!=0,curve==2);
            assert(after.versions==v);
        }
    }
}

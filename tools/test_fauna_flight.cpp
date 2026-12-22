#include "../src/core/FaunaFlight.h"
#include "../src/core/PlanetSurface.h"
#include "../src/core/EarthMaterialCut.h"
#include <cassert>
#include <iostream>

using namespace OASIS;
using Flight=FaunaFlight;

static WorldPoint cross(WorldPoint a,WorldPoint b){
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
static double hit(WorldPoint d,WorldPoint a,WorldPoint b,WorldPoint c){
    const auto e=b-a,f=c-a,h=cross(d,f);
    const auto det=EarthGeo::Dot(e,h);
    if(std::abs(det)<1.e-12)return 1.e9;
    const auto s=a*(-1.),q=cross(s,e);
    const auto u=EarthGeo::Dot(s,h)/det,v=EarthGeo::Dot(d,q)/det,t=EarthGeo::Dot(f,q)/det;
    return u>=-1.e-7&&v>=-1.e-7&&u+v<=1.0000001&&t>0.?t:1.e9;
}
int main(int argc,char** argv){
    for(int hz:{60,72,80,90,120}){
        Flight f;
        constexpr int64_t start=7810000000000LL;
        f.Start(start);
        unsigned last=0,n=0;
        for(int i=0;i<=hz*6;++i){
            f.Advance(start+int64_t(i)*1000000000/hz,true);
            assert(f.active==(i<hz*6));
            if(const auto j=f.Station()){
                assert(j>last&&j<=Flight::count&&f.Rise()==1.&&f.Descent()==0.&&f.Release()==0.);
                last=j;++n;
            }
        }
        assert(std::abs(double(n)/hz-3.4)<.02&&f.elapsed==6.&&f.Descent()==1.&&f.Release()==1.);
    }
    Flight f;f.Start(0);f.Advance(1500000000,true);
    const auto prior=f.Station();
    f.Advance(1800000000,false);f.Advance(60000000000LL,true);
    assert(f.Station()==prior&&prior);
    f.Advance(64500000000LL,true);assert(!f.active);
    assert(argc==2);
    Sweni::visit=true;Lamar::population=218000;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const PlanetSurface s{Planet{},5000.};
    auto prev=Flight::Course(0);
    assert((prev.up*Planet::Radius-SweniFrame().at(Sweni::lookout)).Length()<.00001);
    double length=0.,worst=0.;unsigned total=0,miss=0,marine=0;
    for(unsigned j=1;j<=Flight::count+1;++j){
        const auto frame=Flight::Course(j);
        assert((cross(frame.right,frame.forward)+frame.up).Length()<1.e-10);
        assert(EarthGeo::Dot(prev.right,frame.right)>.9999);
        length+=Planet::Radius*std::acos(EarthGeo::Dot(prev.up,frame.up));
        prev=frame;
        if(j>Flight::count)break;
        const auto eye=Flight::Sample(s,j);
        const auto ground=s.RadialContact(eye);
        assert(ground);
        const auto geo=ActiveEarthAtlas->At(eye-s.body.center);
        const double top=geo.Marine()?geo.height:s.body.Altitude(*ground);
        assert(std::abs(s.body.Altitude(eye)-top-100.)<1.e-6);
        assert(EarthGeo::Dot(eye-*ground,frame.up)>99.);
        unsigned source=0;
        EarthMaterialCut cut{*ActiveEarthAtlas,s.body.center,eye,3072.};
        const auto r=frame.right*1.2,b=frame.forward*1.2,d=frame.up*(-1.);
        const WorldPoint rays[]={d,d+r+b,d+r-b,d-r+b,d-r-b};
        double hits[]={1.e9,1.e9,1.e9,1.e9,1.e9};
        s.Select(eye,680.,3072.,{},[&](WorldPoint a,WorldPoint p,WorldPoint c){
            cut.Visit(s.Warp(a),s.Warp(p),s.Warp(c),[&](WorldPoint x,WorldPoint y,WorldPoint z){
                ++total;++source;
                for(unsigned k=0;k<5;++k)
                    hits[k]=std::min(hits[k],hit(rays[k],x-eye,y-eye,z-eye));
            });
        });
        assert(source>0);
        if(geo.Marine()){
            ++marine;
            // The surface is rendered by MarineComposite. Intersect its
            // moving waterline independently of the camera sampler and keep
            // any foreground triangles. Repeat from each eye, including
            // the four oblique corner rays.
            const double phase=Flight::lift+(Flight::approach-Flight::lift)*j/Flight::count;
            for(double offset:{-.032,0.,.032}){
                const auto origin=eye-s.body.center+frame.right*offset;
                const auto* chart=MarineSurvey::Find(origin);
                assert(chart);
                for(unsigned k=0;k<5;++k){
                    auto above=[&](double t){
                        auto q=chart->Local(origin+rays[k]*t);
                        return q.y-MarineSurvey::Wave(q.x,q.z,phase);
                    };
                    double lo=0.,hi=200.;
                    assert(above(lo)>0.&&above(hi)<0.);
                    for(unsigned n=0;n<30;++n){
                        double mid=(lo+hi)*.5;
                        if(above(mid)>0.)lo=mid;else hi=mid;
                    }
                    assert(std::abs(hi-100.)<1.);
                    if(!offset)hits[k]=std::min(hits[k],hi);
                }
            }
        }
        for(auto t:hits)if(t>1.e8){++miss;std::cerr<<"miss "<<j<<"\n";}
        worst=std::max(worst,std::abs(hits[0]-100.));
    }
    const auto target=Flight::Arrival();
    assert((prev.up-target.up).Length()<1.e-10&&(prev.forward-target.forward).Length()<1.e-10);
    assert((prev.up*Planet::Radius-Flight::Hill()).Length()<1.e-5);
    const auto hill=s.RadialContact(s.body.center+Flight::Hill());
    assert(hill&&!ActiveEarthAtlas->At(*hill-s.body.center).Water());
    std::cout<<"6 s, arc "<<length/1000.<<" km, triangles "<<total<<", ray misses "<<miss
        <<", largest centre error "<<worst<<" m, arrival altitude "<<s.body.Altitude(*hill)+Flight::eye<<std::endl;
    std::cout<<"Ocean views "<<marine<<std::endl;
    assert(marine>0&&marine<Flight::count);
    assert(!miss&&worst<1.);
}

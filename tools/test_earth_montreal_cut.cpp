// Reproduce the x=2 km page transition from #314. Both cuts are
// projected from the final eye to isolate a geometry change from motion.
#include "../src/core/PlanetSurface.h"
#include <cassert>
#include <iostream>
using namespace OASIS;

int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface s{{},5000.,1000.};
    const auto catalogue=s.MeasuredPages();
    const auto eye=[&](double x){
        return s.body.Surface({x,s.body.TangentHeight(x,-500.),-500.},150.);
    };
    const auto before=eye(1999.95),after=eye(2000.05);
    const auto target=s.body.Surface({3325.,s.body.TangentHeight(3325.,-200.),-200.});
    const auto owner=GpuTileKey::At(target-s.Origin(),s.Page);
    const auto requested=[&](WorldPoint anchor){
        const auto keys=s.Request(anchor,s.fineReach);
        return std::set<GpuTileKey>(keys.begin(),keys.end());
    };
    assert(!requested(before).contains(owner)&&requested(after).contains(owner));
    assert(catalogue.contains(owner));
    const auto contact=s.RadialContact(target);
    assert(contact&&std::abs(s.body.Altitude(*contact)-203.761)<.01);
    const auto profile=[&](WorldPoint anchor){
        std::array<double,513> line;
        line.fill(-1.e9);
        auto edge=[&](WorldPoint a,WorldPoint b){
            if(a.x<.04&&b.x<.04)return;
            if(a.x<.04)a=a+(b-a)*((.04-a.x)/(b.x-a.x));
            if(b.x<.04)b=b+(a-b)*((.04-b.x)/(a.x-b.x));
            double l=1024*a.z/a.x,r=1024*b.z/b.x;
            if(l>r){std::swap(l,r);std::swap(a,b);}
            if(l>=r||r< -256||l>256)return;
            for(int i=int(std::ceil(std::max(-256.,l)));i<=std::min(256.,r);++i){
                const double t=(i-l)/(r-l);
                line[i+256]=std::max(line[i+256],1024*((1-t)*a.y/a.x+t*b.y/b.x));
            }
        };
        const auto triangle=[&](WorldPoint a,WorldPoint b,WorldPoint c){
            a=s.Warp(a)-after;b=s.Warp(b)-after;c=s.Warp(c)-after;
            edge(a,b);edge(b,c);edge(c,a);
        };
        auto resident=requested(anchor);
        resident.insert(catalogue.begin(),catalogue.end());
        for(auto k:resident)s.Generate(k,triangle);
        s.Select(anchor,(std::ceil(s.HorizonChord(anchor)/s.Page)+1)*s.Page,960.,resident,triangle);
        return line;
    };
    const auto a=profile(before),b=profile(after);
    double delta=0.;
    for(size_t i=0;i<a.size();++i){
        assert(a[i]>-1.e8&&b[i]>-1.e8);
        delta=std::max(delta,std::abs(a[i]-b[i]));
    }
    std::cout<<"Montreal pages="<<catalogue.size()<<" altitude="<<s.body.Altitude(*contact)
             <<" column+251="<<a[507]<<" -> "<<b[507]<<" max_delta_px="<<delta<<std::endl;
    assert(std::abs(a[507]-39.233)<.01&&delta<1.e-6);
}

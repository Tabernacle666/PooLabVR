// Offline integration check against the runtime network, mesh and contact.
#include "../../src/app/RouteWorks.h"
#include "../../src/app/HandlingYardMesh.h"
#include <iostream>
using namespace OASIS;
using namespace OASIS::Canada;
int main(int argc,char** argv){
    if(argc!=4)return 2;
    MarineSurvey::enabled=true;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    touring=true;
    Network prior;
    prior.Load(argv[2]);
    network.Load(argv[2],argv[3]);
    const PlanetSurface earth{Planet{},5000.};
    const auto& path=Spine();
    if(path.size()!=prior.main.size())return 3;
    size_t count=0,bridges=0,tunnels=0,ferries=0,faces=0,contacts=0;
    double slope=0.,separation=1.e6,cover=1.e6;
    for(size_t i=0;i<path.size();++i){
        const auto& a=path[i];const auto& old=prior.main[i];
        if((a.p-old.p).Length()!=0.||a.station!=old.station)return 4;
        if(!a.survey.width){
            if(a.flags!=old.flags||a.height!=old.height)return 5;
            continue;
        }
        ++count;
        const auto& b=path.at(i+1);
        slope=std::max(slope,std::abs((b.height-a.height)/(b.station-a.station)));
        if(a.flags&Ferry){if(!i||!(path[i-1].flags&Ferry))++ferries;continue;}
        if(a.spanWidth){
            if(a.station==a.start){if(a.flags&Bridge)++bridges;else ++tunnels;}
            const auto before=faces;
            RouteWorks::Build(earth,i,[&](WorldPoint p,WorldPoint q,WorldPoint r,float){
                if(!std::isfinite(p.Length()+q.Length()+r.Length()))throw std::runtime_error("nonfinite mesh");
                ++faces;
            });
            if(before==faces)return 6;
        }
        const auto axis=UnitVector(a.p+b.p);
        const auto site=At(axis);
        const auto test=[&](double h){
            auto hit=earth.RadialContact(earth.body.center+axis*(Planet::Radius+h));
            if(!hit||std::abs(earth.body.Altitude(*hit)-h)>.001){
                std::cerr<<"Contact at "<<a.station<<": "<<h<<" vs "<<(hit?earth.body.Altitude(*hit):-999.)<<"\n";
                return false;
            }
            ++contacts;return true;
        };
        if(!site.Paved()||site.Layered()!=(a.spanWidth>0.)||!test(site.height)){
            std::cerr<<"Road at "<<a.station<<" vs "<<site.station<<"\n";return 7;
        }
        if(!a.spanWidth)continue;
        if(!test(Survey(site)))return 8;
        for(double side:{-1.,0.,1.}){
            auto s=site;s.lateral=side*s.width;
            if(Terrain(s).surface!=Survey(s))return 9;
            if(s.bridge)separation=std::min(separation,s.height-Survey(s));
            else cover=std::min(cover,Survey(s)-s.height);
        }
    }
    std::cout<<count<<" knots / "<<path[count-1].station<<" m / "<<bridges<<" bridges / "
        <<tunnels<<" tunnel / "<<ferries<<" ferry / "<<contacts<<" contacts / "<<faces<<" faces / "
        <<slope<<" max grade / "<<separation<<" min gap / "<<cover<<" min roof level\n";
    return !(count==45482&&bridges==133&&tunnels==1&&ferries==1&&slope<=.060001&&
             separation>=1.799&&cover>=BridgeTrial::Crown);
}

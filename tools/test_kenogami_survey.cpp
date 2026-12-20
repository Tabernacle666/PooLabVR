// Sample the survey on an approximately 10 m grid. One admission per candidate chart.
#include "EarthSoilAdmission.h"
#include "EarthFlight.h"
#include <cstdio>
using namespace OASIS;
int main(int argc,char** argv){
 if(argc!=2)return 2;
 ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
 auto& atlas=*ActiveEarthAtlas;
 PlanetSurface s{Planet{},5000.};
 KenoMode=KenoPass::Basin;
 std::map<EarthSoilAdmission::Key,WorldPoint> sites;
 size_t crop=0,wood=0,area=0,wet=0;
 for(int v=0;v<1334;++v)for(int u=0;u<4440;++u){
  EarthGeo::Coord c{48.32+(v+.5)/11120.,-72.08+(u+.5)/7400.};
  if(!KenogamiSurvey::InTriangle(c))continue;
  ++area;
  const auto geo=atlas.At(c);
  if(geo.Grass()&&KenogamiSurvey::CropHeight(geo.land)&&geo.bank<=-5.f)++crop;
  if(KenogamiSurvey::Wooded(geo))++wood;
  if(geo.Water())++wet;
  if(!geo.riverAxis)continue;
  const auto p=EarthGeo::Direction(c.lat,c.lon)*Planet::Radius;
  sites[EarthSoilAdmission::Locate(p)]=p;
 }
 printf("points 10m area %zu crop %zu wood %zu wet %zu charts %zu\n",area,crop,wood,wet,sites.size());
 int hits=0,landings=0;double grade=0;
 for(auto& [k,p]:sites){
    EarthSoilAdmission a(atlas,s);
    auto start=s.RadialContact(s.body.center+p);
    if(!start)continue;
    a.Update(*start+s.body.Up(*start)*1.72);
    if(auto* r=a.Flowing()){
       ++hits;
       grade+=r->river->flow.grade;
       if(hits<8){
         auto c=EarthGeo::Geographic(r->Radial(r->river->center));
         printf("%d %.8f %.8f %.4f\n",hits,c.lat,c.lon,r->river->flow.grade);
       }
       const auto head=*start+s.body.Up(*start)*EarthFlight::ArrivalHeight;
       const auto fail=[&](const char* reason){
           const auto q=EarthGeo::Geographic(p);
           printf("Failure %s %.10f %.10f key %d %lld %lld\n",reason,q.lat,q.lon,k.face,(long long)k.u,(long long)k.v);
       };
       const auto arrival=a.RiverArrival(head);
       if(!arrival){fail("plan");continue;}
       const auto flow=r->river->state;
       a.Admit(arrival->site);
       EarthFlight flight(1.72);
       flight.BeginLanding(s.body,head,arrival->site);
       while(flight.Landing())a.Update(flight.Descend(s.body,1./72.));
       const auto* landed=a.Flowing();
       if(!landed||landed->river->state!=flow){fail("landing");continue;}
       const auto& chart=*landed->river;
       const auto stock=chart.Local({0.,-std::max(2.62,flow->radius+.96)});
       const auto top=a.Floor(landed->Position(stock,chart.datum));
       if(!top||s.body.Altitude(*top)-landed->Ground(stock)<.25){fail("stock");continue;}
       auto park=a.Acquire(arrival->parking);
       if(!park||!park->river||park->river->state!=flow||
          park->patch.WaterDepth(park->patch.Key(park->Local(arrival->parking)))>0.){fail("parking");continue;}
       ++landings;
    }
 }
 printf("%d activations, %d landings with stock and dry parking\n",hits,landings);
 if(!hits||size_t(hits)!=sites.size()||landings!=hits||!crop||!wood||!wet)return 1;
 printf("%d sites mean %.4f\n",hits,grade/hits);
}

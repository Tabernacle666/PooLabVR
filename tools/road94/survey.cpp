// Offline: read the original network, then sample the actual ungraded soil.
// No route masks, driver, editor or renderer are active during this pass.
#include "../../src/core/PlanetSurface.h"
#include <iostream>
using namespace OASIS;
using namespace OASIS::Canada;
struct Row {
    double distance,grade,width,ground[5],water[3];
};
int main(int argc,char** argv){
    if(argc!=4) return 2;
    MarineSurvey::enabled=true;
    touring=false;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    network.Load(argv[2]);
    // Grade also consults a populated laboratory network when touring is off.
    // Remove the index entirely before probing the planet.
    const auto line=std::move(network.main);
    network={};
    const PlanetSurface earth{Planet{},5000.};
    const size_t n=std::lower_bound(line.begin(),line.end(),900640.,
        [](const Knot& k,double s){return k.station<s;})-line.begin()+1;
    if(n>=line.size()||line[n-1].station>900665.)return 3;
    const size_t count=size_t(std::floor(line[n-1].station/4.));
    std::vector<Row> rows(n+count);
    #pragma omp parallel for schedule(dynamic,256)
    for(int i=0;i<int(rows.size());++i){
        Row& row=rows[i];
        const bool node=size_t(i)<n;
        const double s=node?line[i].station:4.*(i-n)+2.;
        const size_t j=node?size_t(i):std::upper_bound(line.begin(),line.begin()+n,s,
            [](double v,const Knot& k){return v<k.station;})-line.begin()-1;
        const auto& a=line[j];const auto& b=line[j+1];
        const double t=(s-a.station)/(b.station-a.station);
        const auto p=UnitVector(a.p+(b.p-a.p)*t)*Planet::Radius;
        const auto normal=Across(node?line[j+1].p-line[j?j-1:0].p:b.p-a.p,p);
        const auto width=[](const Knot& k){
            return k.spanWidth>0.?k.spanWidth:(k.flags&Motorway)?std::clamp(k.lanes*1.8+1.,halfWidth,9.):halfWidth;
        };
        row.distance=s;row.grade=std::lerp(a.height,b.height,t);
        row.width=node&&j?std::max(width(a),width(line[j-1])):width(a);
        const double offsets[]{0.,row.width,-row.width,32.,-32.};
        for(int k=0;k<(node?5:3);++k){
            const auto q=UnitVector(p+normal*offsets[k])*Planet::Radius;
            const auto hit=earth.RadialContact(earth.body.center+q);
            if(!hit)std::terminate();
            row.ground[k]=earth.body.Altitude(*hit);
            if(k>=3)continue;
            const auto col=ActiveEarthAtlas->At(q);
            row.water[k]=col.Lake()||MarineSurvey::seabed(col)?col.WaterLevel():
                col.Water()?row.ground[k]+EarthFilmDepth():-1.e6;
        }
    }
    std::ofstream file(argv[3],std::ios::binary);
    uint64_t size=n;
    file.write(reinterpret_cast<const char*>(&size),sizeof(size));
    file.write(reinterpret_cast<const char*>(rows.data()),rows.size()*sizeof(Row));
    std::cout<<n<<" vertices, "<<count<<" cross sections\n";
    return file?0:1;
}

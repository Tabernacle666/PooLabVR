// g++ -std=c++20 -O2 tests/Marine.cpp -o marine-tests
#include "../src/app/MarineContact.h"
#include "../src/app/EarthMatter.h"
#include "../src/core/PlanetSurface.h"
#include "../src/core/PlanetReception.h"
#include "../src/app/VehicleInteraction.h"
#include "../src/app/marine/Ocean.h"
#include "../src/app/SpxDynamics.h"
#include <cassert>
#include <cstdio>
using namespace OASIS;
using namespace OASIS::MarineSurvey;
int main(int argc,char** argv){
    const auto& bay=Site();
    EarthSample virgin{0,0.f};
    assert(!Survey(bay.centre,virgin)&&virgin.Water());
    enabled=true;PlanetComposition=ReceptionComposition::Marine;
    assert(ReceptionHasSurface()&&ReceptionHasTrees()&&ReceptionHasGrass()&&!ReceptionHasOffices());
    assert(!Survey({48.34,-71.59},virgin)&&virgin.Water());
    PlanetSurface globe{Planet{},500.,1000.};
    auto column=[&](const Chart& chart,double z){
        const auto point=chart.Radial(0,z);
        EarthSample s{};
        assert(Survey(EarthGeo::Geographic(point),s));
        assert(Find(point)==&chart);
        assert(std::abs(chart.Local(point).z-z)<.001);
        assert(!s.Water());
        const auto eye=globe.body.center+point*(1.+(s.height+1.55)/Planet::Radius);
        assert(!globe.Request(eye,1000.).empty());
        return s;
    };
    EarthSample land{1,2.f};
    assert(!Survey(bay.centre,land)&&land.biome==1&&land.height==2.f);
    assert(column(bay,-3).Bed()==EarthBed::Sable);
    assert(column(bay,10).Bed()==EarthBed::Sable);
    assert(std::abs(column(bay,Stops[2]).height+30.)<.001);
    assert(std::abs(column(bay,Stops[3]).height+70.)<.001);
    Pelagic::OceanGrid grid;
    for(double lat:{-88.,-15.,0.,52.,81.}){
        int row=grid.row(lat);
        assert(grid.wrap(grid.column(-180.,row),row)==grid.wrap(grid.column(180.,row),row));
        auto a=grid.point(-1,row),b=grid.point(grid.columns(row)-1,row);
        assert(a.lon==b.lon&&a.lat==b.lat);
    }
    assert(offshore({0,0},{16,0.f},300.f).biome==16);
    assert(offshore({0,0},land,300.f).height==land.height);
    assert(seabed(offshore({0,0},{},{})));
    if(argc>1){
        ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
        auto testContact=[&](const Chart& chart,double z){
            const auto p=chart.Radial(0,z);
            auto h=ActiveEarthAtlas->At(p);
            assert(!h.Water());
            if(z> -11)assert(std::abs(h.height-chart.Elevation(0,z))<.002);
            const auto hit=globe.RadialContact(globe.body.center+p);
            assert(hit);
            const double height=globe.body.Altitude(*hit);
            std::printf("Native contact z=%.2f, ground=%.3f m, tree weight %.2f\n",z,height,h.TreeWeight());
            assert(std::abs(height-h.height)<.55);
            return height;
        };
        assert(testContact(bay,-24)>1.);
        assert(testContact(bay,-3)>0);
        assert(testContact(bay,10)<-1.49);
        testContact(bay,Stops[2]);
        const double floorAtPlane=testContact(bay,Stops[3]);
        for(double z:{280.,286.,295.}){
            auto hit=globe.RadialContact(globe.body.center+bay.Radial(1.4,z));
            assert(hit);
            double gap=floorAtPlane+5.4-globe.body.Altitude(*hit);
            std::printf("Den clearance z=%.1f %.2f m\n",z,gap);
            assert(gap>2.5);
        }
        assert(EarthMatter::RecipeAt(bay.Radial(0.,320.),*ActiveEarthAtlas)==Matter::FieldMaterial::PlanetMud);
        const Chart basin(EarthGeo::Geographic(bay.Radial(0,Pelagic::BasinZ)));
        assert(Pelagic::navigable(basin,*ActiveEarthAtlas));
        double clearance=1.e6;
        for(int i=0;i<360;++i){
            auto p=Pelagic::migration(i*Pelagic::tau*Pelagic::TrackRadius/(360.*4.6),0.);
            auto hit=globe.RadialContact(globe.body.center+basin.Radial(p.x,p.z));
            assert(hit);
            clearance=std::min(clearance,p.y-globe.body.Altitude(*hit));
            assert(p.y<-15.&&clearance>25.);
        }
        std::printf("Whale track minimum centre to bed %.2f m\n",clearance);
        for(EarthGeo::Coord c: {EarthGeo::Coord{10.,-152.},{-25.,90.},{25.,-40.}}){
            auto p=EarthGeo::Direction(c.lat,c.lon)*Planet::Radius;
            auto s=ActiveEarthAtlas->At(p);
            assert(Find(p)&&seabed(s)&&s.waterDepth>50.f);
            assert(ActiveEarthAtlas->EnvironmentAt(c).fauna==FaunaGuild::Marine);
            auto hit=globe.RadialContact(globe.body.center+p);
            assert(hit&&std::abs(globe.body.Altitude(*hit)+s.waterDepth)<1.);
        }
        int wetCells=0;
        // 100 m survey grid. Count only actual charted ocean cells supporting reef life.
        for(int x=-17500;x<=17500;x+=100)for(int z=50;z<=17500;z+=100){
            auto p=bay.Radial(x,z);
            if(!Find(p))continue;
            const auto g=ActiveEarthAtlas->At(p);
            if(g.biome==13&&g.waterDepth>1.&&Pelagic::cover(x,z,g.waterDepth)>0.)++wetCells;
        }
        std::printf("Shelf sample %.2f km2\n",wetCells*.01);
        assert(wetCells>20000);
        for(int z:{14,150,210,320}){
            int n[7]{};
            for(int x=-2;x<=2;x++)for(int k=-2;k<=2;k++)for(int i=0;i<Pelagic::PerPage;i++){
                auto seed=Pelagic::seedHabitat(x,z/14+k,i);
                auto g=ActiveEarthAtlas->At(bay.Radial(seed.x,seed.z));
                if(g.biome==13&&Pelagic::colonize(seed,g.waterDepth))n[int(seed.kind)]++;
            }
            std::printf("z=%d coral=%d kelp=%d reef=%d tuna=%d sharks=%d\n",z,n[0],n[1],n[2],n[3],n[4]);
            if(z==210)assert(n[4]>2&&n[2]+n[3]>40);
            if(z==320)for(int count:n)assert(!count);
        }
        using namespace VehicleLab;
        SpxDynamics ski;
        ski.z=Berth;ski.y=-.21;
        // Cache a cross section of real displaced triangles along the course.
        std::array<double,350> bed{};
        for(int i=0;i<350;i++){
            auto p=bay.Radial(0,i);
            const auto hit=globe.RadialContact(globe.body.center+p);
            assert(hit);
            bed[i]=globe.body.Altitude(*hit);
            if(i>=3)assert(ActiveEarthAtlas->At(p).waterDepth>0&&bed[i]<-.3);
        }
        auto read=[&](double,double z){
            assert(z>=0.&&z<349.);
            const int i=int(z);
            const double h=std::lerp(bed[i],bed[i+1],z-i);
            return SpxDynamics::Sample{h,std::max(0.,-h)};
        };
        int next=1;
        for(int tick=0;tick<120*60&&next<=3;tick++){
            ski.Step(read,true,{0.,0.,1.,0.});
            assert(std::abs(ski.y)<1.5);
            if(ski.z>=Stops[next]){
                std::printf("SPX z=%.1f at %.2fs, %.2f m/s\n",ski.z,tick*SpxDynamics::tick,ski.Speed());
                next++;
            }
        }
        assert(next==4);
        assert(ActiveEarthAtlas->MayContainVegetation(bay.Radial(6,-24),20));
        assert(ActiveEarthAtlas->At(bay.Radial(6,-24)).TreeWeight()>0.f);
        assert(ActiveEarthAtlas->At(bay.Radial(0,-24)).TreeWeight()>0.f);
        assert(ActiveEarthAtlas->At(bay.Radial(0,10)).TreeWeight()==0.f);
        for(double z:{-6.,-3.,0.,1.,3.,10.,14.,150.}){
            auto q=bay.Radial(0,z);
            const auto recipe=EarthMatter::RecipeAt(q,*ActiveEarthAtlas);
            assert(recipe==Matter::FieldMaterial::PlanetSand);
            assert(recipe==EarthMatter::Recipe(EarthSample{13,0.f}));
        }
        for(int x=-30;x<=30;x+=2)for(int z=-50;z<=-12;z++){
            const auto p=bay.Radial(x,z);
            enabled=false;const auto before=ActiveEarthAtlas->At(p);
            enabled=true;const auto after=ActiveEarthAtlas->At(p);
            assert(before.biome==after.biome&&before.height==after.height&&before.land==after.land&&
                   before.TreeWeight()==after.TreeWeight()&&before.Bed()==after.Bed());
        }
        std::puts("1,209 land samples unchanged and 8 native sand recipes OK");
        double last=1000.;
        for(int i=-96;i<=48;i++){
            auto hit=globe.RadialContact(globe.body.center+bay.Radial(0,i*.25));
            assert(hit);
            double h=globe.body.Altitude(*hit);
            assert(i==-96||std::abs(last-h)<.06);
            last=h;
        }
        std::puts("Atlas and 145 continuous shore contacts OK");
    }
    // Intersect the native 50 m supporting triangles used by the shore.
    // No production atlas binaries are needed for this local recipe.
    int count=0;
    globe.LocalTriangles(globe.body.center+bay.Radial(0,0),90,[&](auto a,auto b,auto c){
        auto q=(a+b+c)*(1./3.);
        auto p=bay.Local(q-globe.body.center);
        if(std::abs(p.z)>50||std::abs(p.x)>50)return;
        auto h=[&](auto v){return bay.Local(v-globe.body.center).y;};
        assert(std::abs((h(a)+h(b)+h(c))/3.-h(q))<.002);
        ++count;
    });
    assert(count);
    std::puts("Earth survey, native triangles, streaming requests and dry preset isolation OK");
    Matter::SoilPatch patch(.1,640,.01,640);
    patch.ConfigureProceduralField([](auto,auto){return Matter::FieldMaterial::PlanetSand;},true);
    auto mass=[&]{
        double total=0.;
        for(int i=0;i<25;i++)for(int j=0;j<25;j++)total+=patch.Read({i,j}).thicknessM;
        return total;
    };
    assert(std::abs(patch.Read({12,12}).thicknessM-.30)<1.e-8);
    double before=mass();
    for(int i=0;i<45;i++)MarineContact::Rake(patch,{12,12},1./72.);
    assert(patch.SurfaceDelta({12,12})<-.074);
    assert(std::abs(mass()-before)<1.e-8);
    MarineContact::Rake(patch,{0,0},.045);
    assert(std::abs(mass()-before)<1.e-8);
    std::puts("SoilPatch PlanetSand excavation, parcel conservation and edge OK");
    {
        Matter::SoilPatch mud(.1,640,.01,640);
        mud.ConfigureProceduralField([](auto,auto){return Matter::FieldMaterial::PlanetMud;},true);
        mud.SetPlanetTrace(Matter::FieldMaterial::PlanetMud);
        assert(MarineContact::Rake(mud,{12,12},.03)>0.);
        assert(mud.SurfaceDelta({12,12})<0.);
        std::puts("SoilPatch PlanetMud excavation OK");
    }
    {
        using namespace Pelagic;
        bool used[PageCount*PageCount]{};
        for(int x=-7;x<-7+PageCount;x++)for(int z=-4;z<-4+PageCount;z++){
            int k=pageSlot(x,z);assert(!used[k]);used[k]=true;
        }
        Timing closeView,distant,turn;
        int a=0,b=0,c=0;
        for(int i=0;i<72;i++){
            a+=closeView.due(i/72.,1./72.,1.,0.,1050.,1.1,1.,0.,true);
            b+=distant.due(i/72.,1./72.,100.,.12,1050.,1.1,1.,0.,false);
            c+=turn.due(i/72.,1./72.,100.,.12,1050.,1.1,1.,.84,false);
        }
        assert(a==72&&b==24&&c==72);
        Timing fractional;
        int count70=0;
        for(int i=0;i<700;i++)count70+=fractional.due(i/70.,1./70.,100.,.12,1050.,1.1,-.9,0.,false);
        assert(count70==240);
        std::printf("MT2 samples contact=%d distant=%d turning=%d\n",a,b,c);
    }
    using namespace MarineContact;
    assert(FreeFlight({.11,0,0}).Length()==0);
    assert(std::abs(FreeFlight({0,0,1}).z*3.6-100.)<1.e-8);
    assert(ShoreClearance(-.72)==.33&&std::abs(ShoreClearance(-.12)-1.65)<1.e-7);
    assert(FreeFlight({0,0,-.5}).z<0);
    for(int i=1;i<=100;i++)assert(FreeFlight({0,i*.01,0}).y>=FreeFlight({0,(i-1)*.01,0}).y);
    VehicleInteraction rider;
    using E=VehicleInteraction::Event;
    rider.StartParked();
    auto drive=[&](float grip,bool b,int64_t t){return rider.Update(true,true,grip,0,b,t);};
    drive(0,false,1);assert(drive(1,false,2)==E::Board&&rider.Seated());
    drive(0,false,3);assert(rider.Seated());
    drive(0,true,4);assert(drive(0,false,100)==E::Feature&&rider.Seated());
    drive(0,true,101);assert(drive(0,true,100+rider.ExitHoldNs())==E::None);
    assert(drive(0,true,101+rider.ExitHoldNs())==E::Leave&&!rider.Seated());
    WorldPoint seat{0,1.074,0};
    auto path=[&](double t){return ExitArc(seat,{1,0,0},{0,1,0},seat.y,t);};
    assert((path(0)-seat).Length()==0.&&path(.25).y>seat.y&&path(1).y<-.4);
    assert((seat-WorldPoint{path(1).x,0,0}).Length()<rider.ApproachMeters);
    drive(0,false,2000000000);assert(drive(1,false,2000000001)==E::Board&&rider.Seated());
    assert((Nearest({3,1,0},{0,0,0},{0,2,0})-WorldPoint{0,1,0}).Length()<1.e-8);
    double t=1.2,z=8.,level=Wave(0,z,t);
    auto left=bay.Radial(-.03,z)*(1.+(level-.02)/Planet::Radius);
    auto right=bay.Radial(.03,z)*(1.+(level+.02)/Planet::Radius);
    auto submerged=[&](WorldPoint p){auto q=bay.Local(p);return q.y<Wave(q.x,q.z,t);};
    assert(submerged(left)&&!submerged(right));
    std::puts("Free flight, grip release, B, exit arc, reboarding, grip projection and split-eye immersion OK");
}

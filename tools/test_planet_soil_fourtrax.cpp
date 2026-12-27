#include "../src/app/PlanetTraceReport.h"
// Portable end-to-end CPU regression: actual atlas -> same native support
// triangles -> CAPACITES FourTrax -> column edits -> published 10 cm mesh.
#include "../src/app/EarthSoilMesh.h"
#include "../src/app/VehicleFourTraxDynamics.h"
#include <cassert>
#include <iostream>
int main(int argc,char** argv){
    using namespace OASIS;
    using namespace Matter;
    using namespace VehicleLab;
    assert(argc>=2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
    EarthSoilAdmission admission(atlas,surface);
    for(const auto site:{EarthGeo::Coord{4116.5/60.,-3112.5/60.},EarthGeo::Coord{24.,15.},EarthGeo::Coord{-85.,40.},
                         EarthGeo::Coord{-3.,-63.},EarthGeo::Coord{62.,-106.}}){
        const bool snow=site.lat==-85.,sand=site.lat==24.,strand=site.lat>62.;
        const auto up=EarthGeo::Direction(site.lat,site.lon);
        const auto east=EarthGeo::LongitudeEast(site.lon);
        assert(std::abs(EarthGeo::Dot(up,east))<1.e-10&&std::abs(east.Length()-1.)<1.e-10);
        const auto rel=up*Planet::Radius;
        const auto geo=atlas.At(rel);
        if(sand||snow){
            assert(snow?geo.Ice():geo.Desert());
            assert(!geo.Grass()&&geo.TreeWeight()==0.);
            assert(!atlas.MayContainVegetation(rel,7000.));
            assert(!atlas.MayContainVegetation(rel,50000.));
        }else if(strand)assert(geo.facies==EarthFacies::Strand);
        else assert(geo.Grass());
        const auto contact=surface.RadialContact(surface.body.center+rel);
        assert(contact);
        auto r=admission.Acquire(*contact);
        assert(r&&r->patch.Edits().empty());
        const auto p=r->Local(*contact);
        const auto key=r->patch.Key(p);
        const auto virgin=r->patch.Read(key);
        if(sand||snow||strand){
            assert(virgin.cover==SoilCover::Bare&&std::abs(virgin.thicknessM-(snow?.60:.30))<1.e-9);
            assert(!r->patch.SlipperyBase(key));
            assert(r->patch.SurfaceKind(key)==(snow?8u:5u));
        }else assert(virgin.cover==(site.lat<0.?SoilCover::Grass:SoilCover::Moss));
        for(int z=-4;z<=4;++z)for(int x=-4;x<=4;++x){
            const Tangent2 q{p.x+x*.25,p.y+z*.25};
            const auto native=surface.RadialContact(r->Position(q,0.));
            assert(native&&std::abs(r->Ground(q)-surface.body.Altitude(*native))<1.e-5);
        }
        r->drive.setup=FourTraxSoilSetup();
        FourTraxDynamics d;d.soilDrive=&r->drive;
        d.x=p.x;d.z=p.y;d.speed=.8;
        // This single-chart exercise starts close to a Greenland chart edge.
        // Aim inland within the owner, as the fixture has no session handoff.
        if(strand)d.yaw=std::atan2(EarthSoilAdmission::Side*.5-p.x,EarthSoilAdmission::Side*.5-p.y);d.SetEngine(true);
        for(int i=0;i<90;++i){
            d.Step({0.,.55,0.,0.,AtcGear::First},0.,64.,0.,64.);
            r->Tick(FourTraxDynamics::Tick);
            if(strand)admission.SnapshotChanges();
            assert(std::isfinite(d.speed)&&std::isfinite(r->drive.BodyWorldHeight()));
        }
        assert(r->drive.HasBodyPose());
        assert(std::abs(r->drive.BodyWorldHeight()-r->Ground({d.x,d.z}))<2.);
        assert(!r->patch.Edits().empty());
        r->Snapshot();
        PlanetTraceReport report;report.Read(admission);report.Write(std::cout);
        assert(report.columns>=r->patch.Edits().size()&&report.leaves>=r->Leaves().size());
        assert(report.packedPrintBytes<=report.pages*sizeof(FourTraxPrint::Page));
        size_t tris=0;double relief=0.;
        for(const auto& [k,l]:r->Leaves()){
            EarthSoilCut(l).Detail([&](WorldPoint a,WorldPoint b,WorldPoint c,unsigned kind){
                ++tris;
                for(auto v:{a,b,c}){
                    const auto delta=surface.body.Altitude(v)-r->Ground(r->Local(v));
                    assert(std::isfinite(delta)&&std::abs(delta)<2.);
                    relief=std::max(relief,std::abs(delta));
                }
            });
        }
        assert(tris&&relief>.0001);
        if(strand){
            assert(report.marks>0);
            std::cout<<"Greenland marks="<<report.marks<<" relief="<<relief<<std::endl;
        }
        const auto& leaves=r->Leaves();
        const auto old=leaves.begin()->second;
        r->Tick(0.);r->Snapshot();
        assert(r->Leaves().begin()->second==old);
        assert(admission.Floor(r->Position({d.x,d.z},r->Ground({d.x,d.z}))));
        std::cout<<(strand?"Greenland":snow?"Antarctica":sand?"Sahara":site.lat<0.?"Amazon":"Canada")<<": "<<r->patch.Edits().size()
            <<" physical columns, "<<tris<<" triangles, relief "<<relief<<" m\n";
    }
    const auto montreal=EarthGeo::Direction(45.505,-73.587)*Planet::Radius;
    assert(atlas.MontrealPark(montreal)&&EarthMatter::Technical(montreal,atlas));
    assert(IslandMud(EarthMatter::RecipeAt(montreal,atlas)));
    std::cout<<"Mont Royal destination material "<<unsigned(EarthMatter::RecipeAt(montreal,atlas))<<"\n";
}

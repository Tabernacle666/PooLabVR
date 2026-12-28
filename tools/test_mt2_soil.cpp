// Portable FourTrax A/B. Pass the unpacked Earth atlas directory.
#include "../src/app/EarthSoilAdmission.h"
#include "../src/app/VehicleFourTraxDynamics.h"
#include <cassert>
#include <iostream>

using namespace OASIS;
using namespace VehicleLab;

struct Result {
    size_t versions{},passive{},contactWork{},transfers{};
    double distance{};
    size_t stamps{},tailWork{},tailLeaves{};
};
static Result Run(EarthGeo::Coord site,bool enabled){
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
    EarthSoilAdmission admission(*ActiveEarthAtlas,surface,enabled);
    const auto up=EarthGeo::Direction(site.lat,site.lon);
    const auto right=EarthGeo::LongitudeEast(site.lon);
    const WorldPoint forward{right.y*up.z-right.z*up.y,right.z*up.x-right.x*up.z,right.x*up.y-right.y*up.x};
    const auto origin=surface.RadialContact(surface.body.center+up*Planet::Radius).value();
    auto r=admission.Acquire(origin);
    assert(r);
    const auto p=r->Local(origin);
    FourTraxDynamics d;
    d.ChangeSoil(&r->drive,0.);
    d.x=p.x;d.z=p.y;d.speed=.8;d.SetEngine(true);
    d.yaw=std::atan2(EarthGeo::Dot(forward,r->east),EarthGeo::Dot(forward,r->north));
    int ticks=0;
    Result result;
    for(int frame=0;frame<4*72;++frame){
        if(frame==2*72)r->mobility.ReleaseTreads();
        while(frame<2*72&&ticks<(frame+1)*120/72){
            d.Step({0.,.55,0.,0.,AtcGear::First},0.,64.,0.,64.);
            ++ticks;
        }
        admission.Tick(1./72.);
        if(frame<2*72)result.contactWork+=r->mobility.LastWork();
        const auto leaves=admission.SnapshotChanges();
        if(!frame)assert(!leaves.empty());
        if(frame>=2*72){
            result.tailWork+=r->mobility.LastWork();
            result.tailLeaves+=leaves.size();
        }
        if(enabled&&site.lat>40.&&frame>=3*72)assert(leaves.empty()&&!r->mobility.LastWork());
        for(const auto& l:leaves){
            if(l->substrate==Matter::FieldMaterial::PlanetMarsh)assert(!l->print);
            if(l->print)++result.stamps;
        }
        result.versions+=leaves.size();
        assert(r->Owns({d.x,d.z}));
    }
    const auto stats=admission.TakeTraceStats();
    assert(result.versions==stats.publishedLeaves);
    result.passive=stats.passiveCells;
    result.transfers=stats.snowTransfers;
    result.distance=std::hypot(d.x-p.x,d.z-p.y);
    assert(std::abs(r->patch.EditedVolumeDelta()+r->mobility.MobileVolume())<1.e-8);
    return result;
}
// Travel 92.6 cm in one MT2 sample, crossing both the phase wrap and
// a leaf seam. The wheel must print every intervening cell exactly once.
static void CheckPrint(){
    FourTraxPrint track;
    constexpr double radius=.2921,step=80./3.6/120.,turn=2.*std::numbers::pi;
    for(int i=0;i<=5;++i)
        track.Observe(0,{1.05,1.55+i*step},{0,1},std::remainder(i*step/radius,turn),
                      radius,.20,.011,0.,80./3.6,true);
    for(int y=0;y<2;++y){
        EarthSoilAdmission::Leaf l{};
        l.key={0,y};
        track.Apply(l,static_cast<const EarthSoilAdmission::Leaf*>(nullptr));
        assert(l.print);
        for(int k=15;k<=24;++k)if(k/20==y){
            const auto& m=(*l.print)[(k%20)*20+10];
            const auto uv=m.Encode(0.,0.);
            assert(m.code==44&&std::abs(uv.y)<.0001);
            assert(std::abs(std::remainder(uv.x+300.-(k-15)*.1,turn*radius/30.))<.0001);
        }
        const auto old=l;
        if(y==1){
            track.Finish();
            track.Apply(l,&old);
            assert(l.print==old.print);
        }
    }
}
int main(int argc,char** argv){
    CheckPrint();
    assert(argc>=2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    // Exercise real atlas wetlands instead of the retired Montreal noise.
    for(bool marsh:{false,true}){
        bool checked=false;
        const auto target=marsh?Matter::FieldMaterial::PlanetMarsh:Matter::FieldMaterial::PlanetMud;
        for(int y=-90*60;y<90*60&&!checked;y+=60)
        for(int x=-180*60;x<180*60&&!checked;x+=60){
            const EarthGeo::Coord site{(y+.5)/60.,(x+.5)/60.};
            const auto p=EarthGeo::Direction(site.lat,site.lon)*Planet::Radius;
            if(EarthMatter::RecipeAt(p,*ActiveEarthAtlas)!=target)continue;
            const auto east=EarthGeo::LongitudeEast(site.lon);
            const auto north=EarthGeo::Direction(site.lat+90.,site.lon);
            bool uniform=true;
            for(int i=-6;i<=6;i+=2)for(int j=-6;j<=9;j+=2)
                uniform&=EarthMatter::RecipeAt(p+east*i+north*j,*ActiveEarthAtlas)==target;
            if(!uniform)continue;
            const auto before=Run(site,false),after=Run(site,true);
            std::cout<<(marsh?"Marsh":"Mud")<<" "<<site.lat<<","<<site.lon<<" versions "<<before.versions<<" -> "<<after.versions
                <<", work "<<before.passive<<" -> "<<after.passive<<", tail "<<before.tailWork<<" -> "<<after.tailWork
                <<", tail leaves "<<after.tailLeaves<<", prints "<<after.stamps<<std::endl;
            assert(after.versions>0&&after.versions<before.versions);
            if(marsh)assert(!after.stamps&&after.passive<before.passive);
            else assert(after.stamps&&after.passive==0);
            checked=true;
        }
        assert(checked);
    }
    for(auto site:{EarthGeo::Coord{24.,15.},EarthGeo::Coord{-85.,40.}}){
        const auto before=Run(site,false),after=Run(site,true);
        assert(after.versions>0&&after.versions<before.versions);
        if(site.lat<0.){
            assert(before.transfers>0&&after.transfers==0&&after.passive==0);
        }else{
            assert(after.contactWork>0&&after.contactWork<before.contactWork);
            assert(std::isfinite(after.distance)&&after.distance>0.);
            assert(after.passive<before.passive);
        }
        std::cout<<(site.lat<0.?"Antarctica":"Sahara")<<" leaf versions "<<before.versions<<" -> "<<after.versions
            <<", passive cells "<<before.passive<<" -> "<<after.passive
            <<", snow transfers "<<before.transfers<<" -> "<<after.transfers<<"\n";
    }
}

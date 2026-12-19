// Portable functional regression: g++ -std=c++20 -O2 tools/test_soil_projector.cpp -o test_soil_projector
#include "../src/app/VehicleFourTraxDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;

// Same 120 Hz flight and 24 Hz settling split used by the playfield.
// Fire ten pulses at one point, then verify a single crest and a quiet tail.
static double Bank(SoilHistory h,unsigned rate,bool angled=false){
    SoilPatch patch(.1,300,0.);
    patch.ConfigureProceduralField([](auto,auto){return FieldMaterial::Asphalt;},true);
    patch.SetPlanetTrace(FieldMaterial::PlanetMarsh);
    patch.LimitTransportToHalo(0);
    SoilMobility m(patch,ReceptionMud);
    int impacts=0,work=0;
    for(int i=0;i<120*15;++i){
        if(i<240&&i%24==0){
            assert(m.SprayGun({15.05,6.05},angled?1.55:6.,{0.,angled?9.7:0.},angled?-2.4:-10.,h,rate));
        }
        m.Step(1./120.,i%5?0.:1./24.);
        m.DrainDeliveries([&](const auto& d){
            assert(d.type==SoilMobility::Delivery::Type::Impact&&d.parcel.fromGun);
            ++impacts;
        });
        if(m.LastWork()){assert(i%5==0);++work;}
        if(i>=240&&m.Parcels().empty()&&!m.ActiveCells()&&!patch.PendingMobility())break;
    }
    assert(impacts==10&&work>0&&!m.ActiveCells()&&!patch.PendingMobility());
    assert(std::abs(patch.EditedVolumeDelta()-.32*rate)<1.e-7);
    int peaks=0;
    double highest=0.,steepest=0.;
    for(const auto& [k,c]:patch.Edits()){
        const double height=patch.SurfaceDelta(k);
        if(height<=.001)continue;
        bool peak=true;
        for(int x=-1;x<=1;++x)for(int y=-1;y<=1;++y){
            if(!x&&!y)continue;
            const double drop=height-patch.SurfaceDelta({k.x+x,k.y+y});
            if(drop<=0.)peak=false;
            steepest=std::max(steepest,drop/std::hypot(double(x),double(y)));
        }
        peaks+=int(peak);
        highest=std::max(highest,height);
    }
    std::cout<<"rate "<<rate<<" x, peaks "<<peaks<<", height "<<highest
             <<" m, max drop per 10 cm "<<steepest<<" m, active ticks "<<work<<std::endl;
    assert(peaks==1);
    if(h.sandFraction==1.)assert(steepest>.09&&steepest<=.10001);
    patch.TakeSurfaceChanges();
    for(int i=0;i<24;++i)m.Step(1./24.);
    assert(!m.LastWork()&&!patch.PendingSurface());
    return highest;
}

static void Faces(){
    SoilPatch bed(.1,100,0.);
    bed.ConfigureProceduralField([](auto,auto){return FieldMaterial::Asphalt;},true);
    SoilMobility m(bed,ReceptionMud);
    SoilHistory snow{},wet=BedHistory(Bed::Forgiving);
    snow.snowFraction=1.;wet.excessPressureRatio=.95;
    bed.Deposit({20,20},{.28,snow},true);
    bed.Deposit({40,40},{.18,BedHistory(Bed::Forgiving)},true);
    bed.Deposit({60,60},{.18,wet},true);
    for(int i=0;i<48;++i)m.Step(1./24.);
    assert(bed.SurfaceDelta({20,20})==.28);
    assert(bed.SurfaceDelta({40,40})==.18);
    assert(bed.SurfaceDelta({60,60})<.08);
    SoilHistory water{};water.waterFraction=1.;
    bed.Deposit({40,40},{.09,water});
    assert(bed.PendingMobility());
    m.Step(1./120.,1./24.);
    assert(bed.SurfaceDelta({40,40})<.18);
}

int main(){
    Faces();
    SoilHistory snowPile{},mossPile{};snowPile.snowFraction=1.;mossPile.mossFraction=1.;
    const auto mud=BedHistory(Bed::Forgiving);
    const double snowHeight=Bank(snowPile,5),mudHeight=Bank(mud,5),sandHeight=Bank(BedHistory(Bed::Sand),5);
    assert(snowHeight>mudHeight&&mudHeight>sandHeight);
    Bank(mud,1,true);Bank(mud,5,true);Bank(snowPile,5,true);Bank(mossPile,5,true);
    for(bool snow:{false,true}){
        // Actual CAPACITES 1 km² mosaic, including the authored asphalt pad.
        SoilPatch strip(.1,10000,.01,10000);strip.ConfigureMosaicField(true,true);strip.LimitTransportToHalo(0);
        const double baseline=strip.EditedVolumeDelta();
        const auto edits=strip.Edits().size();
        strip.TakeSurfaceChanges();
        SoilMobility motion(strip,ReceptionMud);
        SoilHistory history{};history.snowFraction=snow?1.:0.;history.forgivingMudFraction=snow?0.:1.;
        // Five pulses at the runtime rate: 160 L. No geometry, dummy rigid
        // bodies or vehicle-only collision proxy is involved.
        const auto pulse=[&]{assert(motion.SprayGun({425.,500.},1.2,{10.,0.},0.,history));};
        pulse();
        assert(std::abs(motion.AirVolume()-.032)<1e-12&&strip.Edits().size()==edits);
        for(unsigned burst=1;burst<5;++burst){for(unsigned i=0;i<15;++i)motion.Step(1./72.);pulse();}
        assert(!motion.Supply({-1.,5.},1.2,{1.,0.},0.,.008,history,.25));
        for(unsigned i=0;i<6000&&(!motion.Parcels().empty()||motion.ActiveCells());++i)motion.Step(1./72.);
        assert(motion.Parcels().empty()&&motion.ActiveCells()==0);
        assert(std::abs(strip.EditedVolumeDelta()-baseline-.160)<1e-8);
        double highest=0.;SoilCellKey bank{};
        for(const auto& [key,col]:strip.Edits()){
            if(col.thicknessM<=0.||key.x>=4350)continue;
            assert(strip.IsAsphalt(key)&&SoilPatch::Movable(col)>0.);
            assert(strip.SurfaceKind(key)==(snow?8u:4u));
            const auto mat=strip.BearingMaterial(col,ReceptionMud);
            assert(std::abs(mat.bulkDensityKgM3-(snow?180.:1600.))<1e-8);
            if(strip.SurfaceDelta(key)>highest){highest=strip.SurfaceDelta(key);bank=key;}
        }
        assert(highest>.02);
        SoilSurface surface(strip,20);
        const Tangent2 center{(bank.x+.5)*.1,(bank.y+.5)*.1};
        assert(surface.Height(center)>.01);
        // Persistence at rest: no repeated publication or mobility work.
        strip.TakeSurfaceChanges();
        for(unsigned i=0;i<72;++i){motion.Step(1./72.);assert(motion.LastWork()==0&&strip.TakeSurfaceChanges().empty());}
        assert(strip.SurfaceDelta(bank)==highest);
        // Same FourTrax soil setup and wheel contact law used by its session.
        // A real deposited layer supports the tires and can be extracted again.
        AtcSoilDrive drive(strip,ReceptionMud,0.,0.);drive.setup=FourTraxSoilSetup();drive.BindMobility(motion);
        AtcSoilMotion vehicle{center.x-drive.setup.frontTrackM*.5,center.y-drive.setup.frontOffsetM,0.,0.,0.,0.};
        drive.Resolve(vehicle,0.,0.,0.,1./120.);
        assert(drive.supportHeightM[0]>0.||drive.supportHeightM[3]>0.);
        const auto extracted=strip.Extract(bank,.01);assert(extracted.thicknessM>0.);
        assert(std::abs(extracted.history.snowFraction-history.snowFraction)<1e-9);
        strip.Deposit(bank,extracted);
        const double volumeBeforeBlade=strip.EditedVolumeDelta()+motion.MobileVolume();
        AtcSoilMotion sweep{center.x,center.y-1.568-.15,0.,1.,0.,0.};
        drive.ClearContacts();drive.Resolve(sweep,0.,0.,0.,1./120.);
        const auto beforeBlade=strip.SurfaceDelta(bank);
        const auto force=drive.PlowSweep(sweep,1.568,-.12,1.2192,.30);
        assert(force>0.&&strip.SurfaceDelta(bank)<beforeBlade);
        assert(std::abs(strip.EditedVolumeDelta()+motion.MobileVolume()-volumeBeforeBlade)<1e-8);
        std::cout<<(snow?"snow":"mud")<<": 160 L landed; bank "<<highest<<" m, settled; FourTrax support and blade "<<force<<" N confirmed\n";
    }
}

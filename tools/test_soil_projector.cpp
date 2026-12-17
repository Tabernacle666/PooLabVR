// Portable functional regression: g++ -std=c++20 -O2 tools/test_soil_projector.cpp -o test_soil_projector
#include "../src/app/VehicleFourTraxDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;

int main(){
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
        const auto pulse=[&]{for(unsigned i=0;i<4;++i)
            assert(motion.Supply({425.,500.},1.2,{9.96,(i&1u)?.85:-.85},(i&2u)?.55:-.55,.008,history,.25));};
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

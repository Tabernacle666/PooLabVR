#include "../src/app/VehicleBigRedDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;
static constexpr SoilMaterial mud=ReceptionMud;
int main(){
    SoilPatch p(.1,100,2.,1000);p.ConfigureReceptionCover(false);
    for(int i=0;i<10;++i)assert(p.VisibleCover({50,100*i+50})==ReceptionCover[i]);
    assert(p.Edits().empty());
    SoilPatch reversed(.1,1000,2.,100);reversed.ConfigureReceptionCover(true,true);
    for(int i=0;i<10;++i)assert(reversed.VisibleCover({949-100*i,50})==ReceptionCover[i]);
    SoilContactState broad{},narrow{},grass{};
    const SoilCellKey wideKey{50,250},narrowKey{51,250},grassKey{50,50};
    const auto wide=SolveSoilBearing(p.BearingMaterial(p.Read(wideKey),mud),{},913.,.3175,.26,.20);
    const auto thin=SolveSoilBearing(p.BearingMaterial(p.Read(narrowKey),mud),{},1200.,.33,.10,.10);
    for(int i=0;i<120;++i){
        p.Contact(mud,wideKey,broad,913.,wide.contactLengthM*.26,{},1./120.);
        p.Contact(mud,narrowKey,narrow,1200.,thin.contactLengthM*.10,{},1./120.);
        p.AdvanceTime(1./120.);
    }
    const auto w=p.Read(wideKey),n=p.Read(narrowKey);
    std::cout<<"moss wide p="<<wide.pressurePa<<", compression="<<w.coverCompressionM<<", rooted="<<w.rooted<<"; narrow p="<<thin.pressurePa<<", rooted="<<n.rooted<<", work="<<n.coverWorkJm2<<'\n';
    assert(w.rooted&&w.coverCompressionM>0.&&w.coverCompressionM<w.coverM);
    assert(!n.rooted&&n.coverM>0.);
    assert(p.EditedVolumeDelta()==0.);
    const auto grassBearing=SolveSoilBearing(p.BearingMaterial(p.Read(grassKey),mud),{},913.,.3175,.26,.20);
    for(int i=0;i<120;++i)p.Contact(mud,grassKey,grass,913.,grassBearing.contactLengthM*.26,{-3.,0.},1./120.);
    assert(!p.Read(grassKey).rooted);
    const auto removed=p.Extract(grassKey,.035);
    assert(removed.history.grassFraction>.999&&p.Read(grassKey).coverM==0.);
    p.Deposit({50,350},removed);
    const auto organic=p.EditedOrganicVolumeDelta();assert(std::abs(organic[0])+std::abs(organic[1])<1e-12);
    assert(std::abs(p.EditedVolumeDelta())<1e-12);
    // Competing withdrawals and subsequent deposits preserve both organic fractions.
    p.Transfer({{{51,250},{50,350},.06},{{51,250},{51,350},.04}});
    const auto after=p.EditedOrganicVolumeDelta();assert(std::abs(after[0])+std::abs(after[1])<1e-12);
    assert(std::abs(p.EditedVolumeDelta())<1e-12);
    // Cover compression changes physical surface, without removing reference mass.
    assert(std::abs(p.SurfaceDelta(wideKey)+wide.sinkageM)<1e-6);
    // A dusting of displaced earth must not destroy the original root
    // network. An ordinary material transfer can take only loose soil.
    const SoilCellKey dust{10,10};const double cover=p.Read(dust).coverM;
    p.Deposit(dust,{.0001,{}});
    assert(p.VisibleCover(dust)==SoilCover::Grass);
    p.Transfer({{dust,{10,350},.02}});
    assert(p.Read(dust).rooted&&p.Read(dust).coverM==cover);
    assert(std::abs(p.Read(dust).overburdenM)<1e-12);
    const auto grassRest=SolveSoilBearing(p.BearingMaterial(p.Read(dust),mud),{},913.,.3175,.26,.20);
    assert(grassRest.sinkageM<wide.sinkageM);
    std::cout<<"grass detached, moss and grass reference volume conserved; moss surface delta="<<p.SurfaceDelta(wideKey)<<'\n';
}

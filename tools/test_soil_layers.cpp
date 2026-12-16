#include "../src/app/VehicleBigRedDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;
static constexpr SoilMaterial mud=ReceptionMud;
int main(){
    {
        // The immutable material map is independent of physical edits.
        SoilPatch p(.1,10000,.01,10000);p.ConfigureMosaicField();
        std::array<unsigned,10> counts{};
        for(int z=0;z<500;++z)for(int x=0;x<500;++x){
            const auto m=p.FieldTile(x,z);
            const SoilCellKey k{20*x+10,20*z+10};
            const auto column=p.Read(k);
            ++counts[unsigned(m)];
            assert(p.FieldAt(k)==m);
            assert(p.SurfaceKind(k)==FieldKind(m));
            assert(FieldGrass(m)==(column.cover==SoilCover::Grass));
            assert(p.IsPool(k)==FieldWet(m));
            assert(p.IsAsphalt(k)==(m==FieldMaterial::Asphalt));
            assert(p.SlipperyBase(k)==(m==FieldMaterial::Mud));
            if(m==FieldMaterial::SnowGrass)assert(column.looseM==.25&&column.rooted);
            if(m==FieldMaterial::Mud)assert(column.thicknessM==.01);
            if(m==FieldMaterial::Asphalt)assert(column.thicknessM==0.);
        }
        for(auto count:counts)assert(count>0);
        assert(p.Edits().empty());
        assert(p.FieldTile(250,250)==FieldMaterial::Mud);
        assert(p.ContainsEditedOrInitial({5000,5000}));
        assert(!p.SlipperyBase({-1,5000}));
    }
    {
        SoilPatch p(.1,1600,2.,100);p.ConfigureExpandedReception(true);
        const auto snow=p.Read({850,50});
        assert(std::abs(snow.looseM-.25)<1.e-12&&std::abs(p.SurfaceDelta({850,50})-.25)<1.e-12);
        p.Extract({850,50},.25);
        assert(p.Read({850,50}).thicknessM==0.&&std::abs(p.SurfaceDelta({850,50}))<1.e-12);
        assert(std::abs(p.WaterDepth({950,50})-.25)<1.e-12);
        const auto triple=p.Read({1250,50});
        assert(triple.cover==SoilCover::Grass&&triple.looseM==.25&&triple.history.gravelFraction==1.);
        p.Extract({1250,50},.25);
        assert(p.RootSupports(p.Read({1250,50})));
        assert(p.Read({550,50}).history.sandFraction==1.);
    }
    SoilPatch p(.1,100,2.,1000);p.ConfigureReceptionCover(false);
    for(int i=0;i<10;++i)assert(p.VisibleCover({50,100*i+50})==ReceptionCover[i]);
    assert(p.Edits().empty());
    for(unsigned i=0;i<10;++i){
        const SoilCellKey k{50,100*int(i)+50};
        const auto c=p.Read(k);
        assert(c.history.forgivingMudFraction==double(ReceptionForgiving(i)));
        if(c.cover!=SoilCover::Bare){
            assert(c.coverM==RootRecipe(c.cover).depthM);
            const auto cap=p.Extract(k,c.coverM);
            assert(cap.history.forgivingMudFraction==1.);
            assert(p.Read(k).history.forgivingMudFraction==1.);
            assert(p.VisibleCover(k)==SoilCover::Bare);
            p=SoilPatch(.1,100,2.,1000);p.ConfigureReceptionCover(false);
        }
    }
    const auto fun=p.Read({50,350}),fatal=p.Read({50,650});
    assert(fun.history.forgivingMudFraction==1.&&fatal.history.forgivingMudFraction==0.);
    const auto wet=MaterialForHistory(mud,fun.history),swamp=MaterialForHistory(mud,fatal.history);
    const SoilHistory churned{1.};
    const auto f=SolveSoilBearing(wet,churned,913.,.3175,.26,.20);
    const auto b=SolveSoilBearing(swamp,churned,913.,.3175,.26,.20);
    assert(f.sinkageM<b.sinkageM);
    assert(wet.residualCohesionPa>swamp.residualCohesionPa);
    const auto moved=p.Extract({50,350},.1);p.Deposit({-1,350},moved);
    assert(p.Read({-1,350}).history.forgivingMudFraction==1.);
    std::cout<<"remoulded forgiving/fatal sinkage "<<f.sinkageM<<'/'<<b.sinkageM<<'\n';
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
    assert(std::abs(p.EditedVolumeDelta())<1e-12);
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

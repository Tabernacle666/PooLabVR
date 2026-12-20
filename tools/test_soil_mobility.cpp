#include "../src/app/SoilMobility.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
int main(){
    // A five-centimetre powder-snow berm on the rooted grass section is
    // below the cohesive head at snow density, but not at mud density.
    // It must sleep without losing material; a large new deposit wakes it.
    {
        SoilPatch p(.1,1600,2.,100);p.ConfigureExpandedReception(true);p.LimitTransportToHalo(0);
        SoilMobility mobile(p,ForgivingMud);
        const SoilCellKey key{1250,50};SoilHistory snow{};snow.snowFraction=1.;
        p.Deposit(key,{.05,snow});
        mobile.Step(1./72.);
        assert(mobile.LastSnowWork()>0&&mobile.LastSnowTransfers()==0);
        assert(mobile.ActiveCells()==0);
        const auto height=p.SurfaceDelta(key);
        p.TakeSurfaceChanges();
        for(int i=0;i<100;++i){mobile.Step(1./72.);assert(p.TakeSurfaceChanges().empty());}
        assert(p.SurfaceDelta(key)==height);
        p.Deposit(key,{.60,snow});mobile.Step(1./72.);
        assert(mobile.LastSnowTransfers()>0&&mobile.ActiveCells()>0);
        assert(std::abs(p.EditedVolumeDelta()-.0065)<1.e-9);
    }
    // The reception frontier is event-driven: a requested no-op cannot wake
    // the solver. After a real deposit has settled its geometry and history
    // persist without publishing further changes, then a new contact wakes it.
    {
        SoilPatch p(.1,1600,2.,100);p.ConfigureExpandedReception(true);p.LimitTransportToHalo(0);
        SoilMobility mobile(p,ForgivingMud);
        mobile.Push({{{750,50},{751,50},.02}}); // solid asphalt, no mobile matter
        mobile.Step(1./72.);
        assert(mobile.ActiveCells()==0&&p.TakeSurfaceChanges().empty());
        const SoilCellKey key{250,50};
        p.Deposit(key,{.01,BedHistory(Bed::Forgiving)});
        mobile.Step(1./72.);
        assert(!p.TakeSurfaceChanges().empty());
        mobile.Step(1./72.);
        assert(mobile.ActiveCells()==0);
        const double height=p.SurfaceDelta(key);
        for(int i=0;i<1000;++i){mobile.Step(1./72.);assert(p.TakeSurfaceChanges().empty());}
        assert(p.SurfaceDelta(key)==height);
        p.Deposit(key,{.35,BedHistory(Bed::Forgiving)});
        mobile.Step(1./72.);
        assert(mobile.ActiveCells()>0&&!p.TakeSurfaceChanges().empty());
    }
    // An optional finite reception domain absorbs exported matter. Other
    // patches keep their original unbounded transport semantics.
    {
        SoilPatch bounded(.1,10,2.);
        bounded.LimitTransportToHalo(2);
        bounded.Deposit({12,5},{.1,{}});
        assert(bounded.Edits().empty());
        bounded.Transfer({{{9,5},{12,5},.1}});
        assert(std::abs(bounded.EditedVolumeDelta()+.001)<1.e-12);
        assert(!bounded.ContainsEditedOrInitial({12,5}));
        SoilMobility mobile(bounded,ForgivingMud);
        mobile.Move({{{8,5},{12,5},.1}},{1.3,.55},{4.,0.},4.,1500.);
        assert(mobile.Parcels().empty());
        assert(!bounded.ContainsEditedOrInitial({12,5}));
    }
    SoilMaterial m{6000.,800.,.40,.12,450000.,90000.,1.,120000.,.13};
    SoilPatch patch(.1,1000,2.);SoilMobility mobility(patch,m);
    assert(mobility.ActiveCells()==0);
    mobility.Move({{{50,50},{49,50},.2}},{4.9,5.05},{-3.,0.},4.,2500.);
    assert(mobility.Parcels().size()==1&&mobility.AirVolume()>0.);
    assert(std::abs(patch.EditedVolumeDelta()+mobility.AirVolume())<1e-12);
    const auto initial=mobility.Parcels().front();
    mobility.Step(.1);
    assert(mobility.Parcels().front().height>initial.height);
    assert(mobility.Parcels().front().p.x<initial.p.x);
    for(int i=0;i<240;++i){mobility.Step(1./120.);assert(std::abs(patch.EditedVolumeDelta()+mobility.AirVolume())<1e-10);}
    assert(mobility.Parcels().empty());
    SoilPatch pile(.1,1000,2.);SoilMobility slump(pile,m);
    pile.Deposit({100,100},{.8,{1.}});
    slump.Move({{{100,100},{101,100},.0001}},{10.1,10.05},{0.,0.},0.,2500.);
    const double before=pile.Read({100,100}).thicknessM;
    for(int i=0;i<240;++i)slump.Step(1./120.);
    assert(pile.Read({100,100}).thicknessM<before-.1);
    assert(std::abs(pile.EditedVolumeDelta()-.008)<1e-10);
    std::cout<<"airborne parcel landed, conservation verified; pile height reduced by "<<before-pile.Read({100,100}).thicknessM<<" m\n";
}

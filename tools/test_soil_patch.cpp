#include "../src/app/SoilPatch.h"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace OASIS::Matter;
int main() {
    SoilPatch p(.1,100,2.);
    assert(p.Edits().empty());
    const SoilCellKey a{0,0}, b{-1,0}, c{1,0};
    assert(p.Key({-.001,.01})==b);
    assert(p.Read(a).thicknessM==2. && p.Read(b).thicknessM==0.);
    SoilMaterial mud{4500.,800.,.35,.12,300000.,90000.,1.,120000.,.1};
    SoilContactState state{};
    double mobilized=0.;
    for(int i=0;i<120;++i){
        const auto r=p.Contact(mud,a,state,800.,.04,{-1.,0.},1./120.);
        mobilized+=r.plasticSlipM;
    }
    const double history=p.Read(a).history.plasticTravelM;
    assert(history>.5 && mobilized>.5);
    p.Transfer({{a,b,.2},{a,c,.1}});
    assert(std::abs(p.SurfaceDelta(a)+.3)<1e-12);
    assert(std::abs(p.SurfaceDelta(b)-.2)<1e-12);
    assert(std::abs(p.SurfaceDelta(c)-.1)<1e-12);
    assert(std::abs(p.Read(b).history.plasticTravelM-history)<1e-12);
    assert(std::abs(p.EditedVolumeDelta())<1e-12);
    // Competing requests cannot dig through bedrock or reuse newly arrived soil.
    p.Transfer({{a,b,2.},{a,c,2.},{b,a,.3}});
    assert(std::abs(p.Read(a).thicknessM-.2)<1e-12);
    assert(std::abs(p.Read(b).thicknessM-.85)<1e-12);
    assert(std::abs(p.EditedVolumeDelta())<1e-12);
    p.Transfer({{a,b,10.}});
    const auto hard=p.Contact(mud,a,state,800.,.04,{-1.,0.},1./120.);
    assert(p.Read(a).thicknessM==0. && hard.sinkageM==0. && state.elasticM.x==0.);
    assert(std::abs(p.EditedVolumeDelta())<1e-12);
    assert(p.Edits().size()==3);
    std::cout<<"conserved volume delta m3="<<p.EditedVolumeDelta()<<", edited columns="<<p.Edits().size()<<'\n';
}

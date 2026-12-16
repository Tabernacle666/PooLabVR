#include "../src/app/SoilMobility.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
int main(){
    const SoilMaterial m{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13,20000.,1600.,.55,.12};
    SoilHistory churned{1.};SoilContactState state{};
    SoilContactResult high{};
    for(int i=0;i<240;++i)high=StepSoilContact(m,churned,state,800.,.05,{-4.,0.},1./120.);
    assert(churned.excessPressureRatio>0.);
    auto reduced=churned;auto reducedState=state;SoilContactResult less{};
    for(int i=0;i<120;++i)less=StepSoilContact(m,reduced,reducedState,800.,.05,{-3.5,0.},1./120.);
    assert(reduced.excessPressureRatio<churned.excessPressureRatio&&less.shearStrengthPa>high.shearStrengthPa);
    const double damage=churned.plasticTravelM,pressure=churned.excessPressureRatio;
    SoilPatch p(.1,100,2.);p.Deposit({200,200},{.1,churned});p.AdvanceTime(2.);
    const auto rested=p.Read({200,200}).history;
    assert(rested.excessPressureRatio<pressure&&rested.plasticTravelM==damage);
    // A displaced soil volume carries pressure/damage, but not the bearing
    // set of its original column. Excavation does not create bearing credit.
    p.Transfer({{{0,0},{-1,0},.1,true}});
    assert(std::abs(p.Read({0,0}).bearingSetM-.1)<1e-12);
    assert(p.Read({-1,0}).bearingSetM==0.);
    p.Extract({0,0},.04);
    assert(std::abs(p.Read({0,0}).bearingSetM-.06)<1e-12);
    p.Deposit({0,0},{.03,{}});
    assert(std::abs(p.Read({0,0}).bearingSetM-.03)<1e-12);
    p.Extract({1,0},.5);assert(p.Read({1,0}).bearingSetM==0.);
    auto moved=p.Extract({200,200},.05);p.Deposit({201,200},moved);
    assert(p.Read({201,200}).history.plasticTravelM==damage);
    assert(std::abs(p.Read({201,200}).history.excessPressureRatio-rested.excessPressureRatio)<1e-12);
    // Disk clipping is independent of the lattice origin. A parcel exactly
    // on a corner contributes equally to four quadrants.
    for(double r:{.003,.05,.20,.73})for(double x:{-.03,.0,.041,.1}){
        double sum=0.;for(int i=-12;i<12;++i)for(int j=-12;j<12;++j)
            sum+=CircleCellArea(r,i*.1-x,(i+1)*.1-x,j*.1-.017,(j+1)*.1-.017);
        assert(std::abs(sum-std::numbers::pi*r*r)<1e-10);
    }
    const double quarter=CircleCellArea(.04,0.,.1,0.,.1);
    assert(std::abs(quarter-std::numbers::pi*.04*.04*.25)<1e-12);
    std::cout<<"high-slip strength Pa="<<high.shearStrengthPa<<", at 3.5 m/s="<<less.shearStrengthPa
        <<", excess ratio="<<pressure<<" -> "<<reduced.excessPressureRatio<<"; rested ratio="<<rested.excessPressureRatio
        <<", plastic damage unchanged="<<damage<<" m\n";
}

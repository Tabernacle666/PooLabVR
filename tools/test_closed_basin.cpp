#include "../src/app/HydraulicGrid.h"
#include <cassert>
#include <cstdio>
using namespace OASIS::Hydraulic;
int main(){
    ClosedBasin basin;
    // The divider extends from bank to bank. No transfer through dry fill.
    basin.Install(31,10,.1,0.,[](int x,int){return x==15?.5:-1.;});
    const double initial=basin.Volume();
    assert(std::abs(initial-3.)<1.e-10);
    basin.Advance(3600.);
    assert(!basin.Awake()&&basin.Delta()==0.);
    assert(basin.Change(5,-1.5)==-1.);
    assert(basin.Change(5,-1.)==0.);
    basin.Advance(5.);
    assert(basin.At(26).water==1.&&basin.At(5).water<1.);
    assert(std::abs(basin.Delta()+.01)<1.e-10);
    basin.SetFloor(15,-1.);
    basin.Advance(5.);
    assert(basin.At(15).water>.5&&basin.At(26).water<1.);
    assert(std::abs(basin.Delta()+.01)<1.e-10);
    basin.Change(5,1.);
    basin.Advance(1.);
    assert(std::abs(basin.Delta())<1.e-10);
    basin.Install(2,1,.1,0.,[](int x,int){return x?1.:-1.;});
    basin.SetFloor(0,.5);
    auto stepped=basin;
    for(int i=0;i<72;++i)stepped.Advance(1./72.);
    basin.Advance(1.);
    assert(basin.At(1).water>0.&&stepped.At(1).water==basin.At(1).water);
    assert(std::abs(basin.Delta())<1.e-10);
    // A new causeway divides the original wet component. Raising the bed
    // on one side afterwards cannot change the stage on the other side.
    basin.Install(15,10,.1,0.,[](int,int){return -1.;});
    for(int j=0;j<10;++j)basin.SetFloor(7+15*j,.5);
    basin.Advance(.01);
    const double before=basin.At(12).Level();
    basin.SetFloor(2,-.5);
    basin.Advance(2.);
    assert(basin.At(2).Level()>before&&std::abs(basin.At(12).Level()-before)<1.e-9);
    assert(std::abs(basin.Delta())<1.e-10);
    // All but one edge sealed. Only the real breach may receive overflow.
    double out=0.;
    basin.Install(5,4,.1,0.,[](int,int){return -1.;});
    basin.SetFloor(3,-.5);
    basin.Advance(.1,[&](int x,int y,double h){
        if(x==5&&y==2){out+=h*.01;return 0.;}
        assert(h==0.);return .5;
    });
    assert(std::abs(out-.005)<1.e-10&&std::abs(out+basin.Delta())<1.e-10);
    std::puts("Closed basin: rest, isolation, breach, fill, volume, cadence OK");
}

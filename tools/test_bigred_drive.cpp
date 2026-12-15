#include "../src/app/VehicleBigRedDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;
int main(){
    // One illustrative material recipe, same for both driving styles.
    const SoilMaterial mud{6000.,800.,.40,.12,450000.,90000.,1.,120000.,.13};
    SoilPatch gentle(.1,100,2.), harsh(.1,100,2.);
    AtcSoilDrive a(gentle,mud,0.,0.),b(harsh,mud,0.,0.);
    AtcDynamics g{},h{};g.x=h.x=5.;g.z=h.z=2.;g.soilDrive=&a;h.soilDrive=&b;
    double maxSlip=0.,maxHarshSink=0.;
    for(int i=0;i<1440;++i){
        const double throttle=std::min(.50,double(i)*.50/360.);
        g.Step({0.,throttle,0.,0.,AtcGear::SuperLow},-100.,100.,-100.,100.);
        h.Step({0.,1.,0.,0.,AtcGear::SuperLow},-100.,100.,-100.,100.);
        maxSlip=std::max(maxSlip,std::abs(h.rearOmega*AtcDynamics::radius-h.speed));
        maxHarshSink=std::max(maxHarshSink,b.sinkageM[1]);
    }
    assert(g.z>10.7 && !g.soilDriving);
    assert(h.z<4. && std::abs(h.speed)<.3 && h.soilDriving);
    assert(maxSlip>2. && maxHarshSink>.12);
    assert(std::abs(gentle.EditedVolumeDelta())<1e-9);
    assert(std::abs(harsh.EditedVolumeDelta())<1e-9);
    // An installed patch does not alter normal dry-road dynamics outside it.
    AtcDynamics plain{},withPatch{};plain.x=withPatch.x=-20.;withPatch.soilDrive=&a;
    for(int i=0;i<1200;++i){
        const auto command=AtcDemo(i*AtcDynamics::Tick);
        const double p=plain.Step(command,-100.,100.,-100.,100.);
        const double q=withPatch.Step(command,-100.,100.,-100.,100.);
        assert(!withPatch.soilDriving && p==q && plain.engine==withPatch.engine);
        assert(plain.x==withPatch.x && plain.z==withPatch.z && plain.yaw==withPatch.yaw);
        assert(plain.speed==withPatch.speed);
    }
    std::cout<<"gentle travel m="<<g.z-2.<<", harsh travel m="<<h.z-2.
             <<", maximum slip m/s="<<maxSlip<<", peak sinkage m="<<maxHarshSink<<'\n';
}

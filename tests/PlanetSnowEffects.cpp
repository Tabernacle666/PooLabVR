// g++ -O3 -std=c++20 -Isrc/app -Isrc/core tests/PlanetSnowEffects.cpp -o snow
#include "EarthSoilMesh.h"
#include "VehicleCabin.h"
#include "VehicleFourTraxDynamics.h"
#include <cassert>
#include <cstdio>

using namespace OASIS;
using namespace OASIS::VehicleLab;
using namespace OASIS::Matter;
static void crest(){
    EarthSoilAdmission::Leaf page{};
    for(int y=0;y<=20;++y){
        page.MarkBank(10,y,true);
        page.height[y*21+10]=y%2?.08f:.04f;
    }
    assert(std::abs(page.Crest(10,9)-.06)<1.e-7);
    assert(std::abs(page.Crest(10,10)-.06)<1.e-7);
    assert(page.Crest(10,0)==page.height[10]);
    page.height[8*21+9]=-.1f;
    assert(page.Crest(9,8)==page.height[8*21+9]);
    for(int y=0;y<=20;++y)for(int x=0;x<=20;++x)assert(std::isfinite(page.Crest(x,y)));
}
static void contact(bool four,FieldMaterial material){
    SoilPatch p(.1,400,0.);
    p.ConfigureProceduralField([&](auto,auto){return material;},true);
    p.SetPlanetTrace(material);
    AtcSoilDrive drive(p,ReceptionMud,0.,0.);
    if(four)drive.setup=FourTraxSoilSetup();
    AtcSoilMotion motion{10.,10.,0.,2.};
    const auto& s=drive.setup;
    motion.rearOmega=motion.forwardMps/s.wheelRadiusM;
    motion.frontOmega=motion.forwardMps/s.frontRadiusM;
    for(int i=0;i<10;++i)drive.Resolve(motion,0.,0.,0.,FourTraxDynamics::Tick);
    double volume=0.;
    for(unsigned i=0;i<4;++i){
        const auto& w=drive.snowAudio[i];
        assert((w.swept>0.)==(material==FieldMaterial::PlanetSnow&&(i<3||four)));
        assert(w.swept==drive.snowSpray[i].swept);
        volume+=w.swept;
    }
    auto rear=RearPowder(drive.snowSpray);
    assert(rear.swept==volume);
    assert(rear.point.y<drive.snowSpray[0].point.y);
    drive.ClearContacts();
    for(const auto& w:drive.snowAudio)assert(!w.swept&&!w.crushed);
}
static void sound(bool separate,float pan){
    VehicleCabin wet(EngineModel::FourTrax300),dry(EngineModel::FourTrax300);
    EngineTelemetry t{};
    auto& m=t.snow;
    m.separate=separate;
    m.pan=-pan;
    auto& a=m.tyres.front();
    a=SnowExcitation(.01,FourTraxDynamics::Tick,.05,1000.,PowderSnow.bulkDensityKgM3,
        .02,.2,9.81,VehicleEngineDsp::SampleRate);
    a.pan=pan;
    double energy[2]{};
    for(unsigned i=0;i<VehicleEngineDsp::SampleRate;++i){
        auto x=wet.Tick(t,0.f),y=dry.Tick({},0.f);
        for(int j=0;j<2;++j){
            assert(std::isfinite(x[j])&&std::abs(x[j])<=1.);
            energy[j]+=std::pow(x[j]-y[j],2.);
        }
    }
    printf("separate %d pan %.2f energy L %.4f R %.4f\n",separate,pan,energy[0],energy[1]);
    assert(energy[0]>0.&&energy[1]>0.);
    assert((energy[1]>energy[0])==(separate?pan>0.:pan<0.));
    for(unsigned i=0;i<VehicleEngineDsp::SampleRate;++i){
        const auto x=wet.Tick({},0.f),y=dry.Tick({},0.f);
        if(i+1==VehicleEngineDsp::SampleRate)assert(x==y);
    }
}
int main(){
    crest();
    for(bool four:{false,true}){
        for(auto f:{FieldMaterial::PlanetSnow,FieldMaterial::PlanetSand})contact(four,f);
        for(float pan:{-1.f,1.f})sound(four,pan);
    }
}

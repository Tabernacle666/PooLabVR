#include "../src/Rack.h"
#include "../src/Reprise.h"
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
using namespace fairlady;
static void check(bool ok,const std::string& why){if(!ok)throw std::runtime_error(why);}
static std::vector<float> render(const Patch& x,bool original=false){
    BankVoice voice(x.id);AudioMeters m;
    auto f=Reprise(false,8, x.drive.engineDisplacementL,x.drive.cylinderCount,x.drive.idleRpm,x.drive.redlineRpm);
    f.throttle=.86f;f.speedMps=23;f.gear=2;f.turbineRpm=1720;f.engineLoad=.6f;
    f.cylinderCount=x.drive.cylinderCount;
    std::vector<float> y(8192);
    for(int i=0;i<4;i++)voice.Render(y.data()+2048*i,1024,f,x.sound,m,nullptr,original?nullptr:&x.native);
    for(float s:y)check(std::isfinite(s)&&std::abs(s)<=1,"invalid audio");
    return y;
}
int main()try{
    const auto path=std::filesystem::temp_directory_path()/("fairlady-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".flpatch");
    for(auto id:cards){
        auto a=Patch::Factory(id);auto group=a.Modules(true);
        std::set<std::string> keys;
        for(auto& g:group)for(auto& k:g.knobs){
            if(!k.Assign(k.Value()))std::cerr<<int(id)<<" "<<k.key<<" "<<k.Value()<<" ["<<k.low<<","<<k.high<<"]\n";
            check(keys.insert(k.key).second,"duplicate field");
        }
        std::cout<<"Card "<<int(id)<<" fields "<<keys.size()<<std::endl;
        Patch b;PowertrainConfig c;AudioParameters p;BuildFactoryPreset(id,c,p);
        auto baseline=a;baseline.sound=p;
        auto y=render(baseline,true);
        check(y==render(a),"native routing changed original");
        check(a.Save(path)&&Patch::Load(path,b)&&y==render(b),"rebuild");
        check(std::any_of(y.begin(),y.end(),[](float v){return std::abs(v)>.000001f;}),"silence");
        if(Oasis(id)&&!GranTurismo(id))a.native.engine.engine.blockFrequencyHz*=1.22f;
        else a.sound.engine.blockModalFrequencyHz*=1.22f;
        auto edited=render(a);
        check(y!=edited,"block disconnected");
        if(id!=VehiclePreset::Cobra){
            auto outlet=b.Solo(2);
            auto z=render(outlet);
            check(z!=y,"solo disconnected");
            if(Oasis(id)&&!GranTurismo(id))outlet.native.engine.downpipeM+=.17f;
            else outlet.sound.exhaust.runnerLengthM+=.17f;
            check(z!=render(outlet),"exhaust disconnected");
        }
        a.SwapSlot(0);
        if(Devil(id)){a.Resize(4);a.sound.pipes.trim[1]=.11f;a.drive.turboEnabled=!a.drive.turboEnabled;}
        check(a.Save(path)&&Patch::Load(path,b)&&render(a)==render(b),"edit round-trip");
        check(a.drive.turboEnabled==b.drive.turboEnabled,"turbo state");
        PowertrainSimulation sim;b.Start(sim);sim.SetControls(.81f,0);
        for(int i=0;i<480;i++)sim.Update(1.f/240);
        check(sim.State().engineRunning&&sim.State().rpm>0,"start");
        if(Oasis(id)&&!GranTurismo(id)){
            for(auto& g:b.Modules())check(g.name!=L"Habitacle"&&g.name!=L"Deux lignes","phantom");
        }
        if(!b.drive.turboEnabled)for(auto& g:b.Modules())check(g.name!=L"Turbo","phantom turbo");
        std::ofstream(path)<<"FairladyPatch 1 DEVIL_VIPER 4\norder 1 1 3 4\n";
        check(!Patch::Load(path,b)&&render(b)==render(a),"corruption");
    }
    std::filesystem::remove(path);
    auto bak=path;bak+=".bak";std::filesystem::remove(bak);
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}

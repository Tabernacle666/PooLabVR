#include "../src/Loom.h"
#include <iostream>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <chrono>
using namespace fairlady;
using namespace fairlady::wiring;
void check(bool ok,std::string msg){if(!ok)throw std::runtime_error(msg);}
int main()try{
    auto path=std::filesystem::temp_directory_path()/("loom"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".flwire");
    int misses=0;
    for(bool modified:{false,true})for(int i=0;i<stocks;i++){
        std::cout<<"Stock "<<i<<std::endl;
        Source ref=Source::Stock(i);
        if(modified){
            if(Devil(ref.patch.id))ref.patch.Resize(7);
            for(int slot=0;slot<Slots;slot++)if(slot!=Branch&&Board::Supports(slot,i))
                for(auto& k:ref.Controls(slot)){
                    if(k.target.index()==0&&!k.key.starts_with("rpm"))k.Move(.99f*k.Position()+.004f);
                }
            if(ref.Studio())std::swap(ref.spec.order[0],ref.spec.order[1]);
            else ref.patch.SwapSlot(0);
        }
        Board b;
        for(int k=Slots-1;k>=0;k--)if(k!=Branch&&Board::Supports(k,i)){
            if(k==Boost&&!ref.Studio()&&!ref.patch.drive.turboEnabled&&!modified)continue;
            b.Fit(k,i,modified?&ref:nullptr);
            b.parts[k].Resolve(k);
        }
        b.Direct();check(b.Save(path),"save");
        Board disk;check(Board::Load(path,disk),"load");std::filesystem::remove(path);
        Program p(disk);Bench bench;bench.Reset(p);Player player(p);
        PowertrainSimulation sim;studio::Motion motion;
        std::unique_ptr<BankVoice> bank;std::unique_ptr<studio::Synth> synth;
        if(ref.Studio())synth=std::make_unique<studio::Synth>();
        else {ref.patch.Start(sim);bank=std::make_unique<BankVoice>(ref.patch.id);}
        constexpr float dt=1.f/240;
        for(int j=0;j<1200;j++){
            float gas=j<120?0:j<800?.85f:.25f,brake=j>=1030?.6f:0,grade=j>=520?6.f:0,dyno=j>650?150.f:0;
            bench.Step(p,dt,gas,brake,grade,dyno);
            if(bank){
                sim.Config().roadGradePercent=grade;sim.Config().dynoLoadForceN=dyno;
                sim.SetControls(gas,brake);sim.Update(dt);
            }else motion.Step(ref.spec,dt,gas,brake,grade,dyno);
            if(j%(modified?120:24))continue;
            std::array<float,2048> u{},v{};AudioMeters levels;studio::Levels meters;
            const auto a=Capture(sim);
            auto& clock=bench.clock;
            check(clock.audio.rpm==(bank?a.rpm:motion.rpm)&&clock.audio.speedMps==(bank?a.speedMps:motion.speed),"bench");
            if(bank)bank->Render(u.data(),1024,a,ref.patch.sound,levels,nullptr,&ref.patch.native);
            else synth->Render({ref.spec,motion},u.data(),1024,meters);
            player.Render(p,clock,v.data(),1024,levels);
            if(u!=v){
                auto n=std::mismatch(u.begin(),u.end(),v.begin()).first-u.begin();
                std::cerr<<i<<" step "<<j<<" sample "<<n<<" "<<u[n]<<" vs "<<v[n]<<"\n";misses++;break;
            }
        }
    }
    check(!misses,"reference");
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}

#include "../src/Bank.h"
#include "../src/Reprise.h"
#include "../src/UserLibrary.h"
#include "../src/Workshop.h"
#include <chrono>
#include <stdexcept>
#include <set>
#include <iostream>
using namespace fairlady;
static void check(bool ok,int line){
    if(!ok)throw std::runtime_error("Devil test at "+std::to_string(line));
}
#define CHECK(x) check((x),__LINE__)
int main(){
    namespace fs=std::filesystem;
    const auto root=fs::temp_directory_path()/("FairladyTest-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    UserLibrary library;
    CHECK(library.Initialize(root));
    CHECK(std::set<VehiclePreset>(std::begin(cards),std::end(cards)).size()==std::size(cards));
    for(auto id:cards){
        CHECK(id!=VehiclePreset::Fairlady300ZX);
        if(!Devil(id))continue;
        AudioParameters p;
        PowertrainConfig c;
        BuildFactoryPreset(id,c,p);
        const auto key=Entry(id).key;
        CHECK(p.cylinders==c.cylinderCount);
        CHECK(p.isolated==(id==VehiclePreset::Cobra));
        CHECK(library.SaveWorkshop(key,0,p,c));
        if(id==VehiclePreset::Viper||id==VehiclePreset::Gallardo){
            auto& e=p.engine;
            float last=0;
            for(int i=0;i<=10;i++){
                int cylinder=e.firingOrder[i%10]-1;
                CHECK(e.cylinderBank[cylinder]==i%2);
                float phase=i*72.f+e.ignitionPhaseTrimDegrees[cylinder];
                if(i)CHECK(phase-last==(id==VehiclePreset::Viper?(i%2?54:90):72));
                last=phase;
            }
        }
        const auto order=p.engine.firingOrder;
        const int count=c.cylinderCount;
        for(int n:{4,2,9,12,1,11,5,7,10,3,8,6}){
            ResizeEngine(p,c,n);
            CHECK(c.cylinderCount==n&&p.cylinders==n);
            auto sorted=p.engine.firingOrder;
            std::sort(sorted.begin(),sorted.begin()+n);
            for(int i=0;i<n;i++)CHECK(sorted[i]==i+1);
        }
        ResizeEngine(p,c,4);
        p.engine.cylinderBank[2]=1;
        p.engine.ignitionPhaseTrimDegrees[2]=-18;
        p.pipes.trim[2]=.35f;
        p.pipes.reflection=-.45f;
        CHECK(library.SaveWorkshop(key,1,p,c));
        CHECK(library.LoadWorkshop(key,0,p,c));
        CHECK(p.engine.firingOrder==order && c.cylinderCount==count);
        CHECK(library.LoadWorkshop(key,1,p,c));
        CHECK(c.cylinderCount==4&&p.engine.cylinderBank[2]==1&&p.pipes.trim[2]==.35f);
        CHECK(p.engine.ignitionPhaseTrimDegrees[2]==-18&&p.pipes.reflection==-.45f);
        CHECK(!library.LoadWorkshop(key,2,p,c));
        CHECK(library.SaveWorkshop(key,1,p,c));
        CHECK(fs::exists(library.ReferencesRoot()/key/"Devil-v1-1.bin.bak"));
        BuildFactoryPreset(id,c,p);
        CHECK(p.engine.firingOrder==order && c.cylinderCount==count);
        BankVoice v(id);
        AudioMeters meters{};
        std::array<float,2048> samples{};
        double diff=0,power=0;
        for(int i=0;i<40;i++){
            auto f=Reprise(id==VehiclePreset::Gallardo,8+i*1024.f/48000,
                           c.engineDisplacementL,c.cylinderCount,c.idleRpm,c.redlineRpm);
            v.Render(samples.data(),1024,f,p,meters,nullptr);
            for(int j=0;j<2048;j+=2){
                diff+=std::abs(samples[j]-samples[j+1]);
                power+=samples[j]*samples[j];
            }
        }
        CHECK(power>1 && (p.isolated?diff==0:diff>1));
        for(float end:{0.f,1.f}){
            for(auto k:Workshop(p,c))k.Move(end);
            SyncEngine(p,c);
            CHECK(library.SaveWorkshop(key,2,p,c));
            CHECK(library.LoadWorkshop(key,2,p,c));
            for(int n:{1,4,12}){
                ResizeEngine(p,c,n);
                v.Render(samples.data(),1024,FourthPass(2,c.engineDisplacementL,n),p,meters,nullptr);
                for(float x:samples)CHECK(std::isfinite(x)&&std::abs(x)<=1);
            }
        }
    }
    fs::remove_all(root);
}

#include "../src/Loom.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <fstream>
#include <chrono>

using namespace fairlady;
using namespace fairlady::wiring;
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int indexOf(VehiclePreset id){
    return int(std::find(std::begin(cards),std::end(cards),id)-std::begin(cards))+2;
}
auto hear(const Board& b,int samples=8192){
    Program p(b);Bench sim;sim.Reset(p);Player player(p);
    for(int i=0;i<680;i++)sim.Step(p,1.f/240,.8f,0,1,0);
    std::vector<float> output(samples*2);
    AudioMeters meters;
    player.Render(p,sim.clock,output.data(),samples,meters);
    for(auto y:output)require(std::isfinite(y)&&std::abs(y)<=1,"invalid PCM");
    return output;
}
float peak(const std::vector<float>& v){
    float m=0;for(auto x:v)m=std::max(m,std::abs(x));return m;
}
int main()try{
    Board b;
    require(!peak(hear(b)),"empty bench");
    const int truck=indexOf(VehiclePreset::ChevyK10_1978),atc=indexOf(VehiclePreset::BigRed);
    for(int slot:{Motor,Metering,Desk})b.Fit(slot,truck);
    b.Direct();require(b.Ready()&&!Program(b).rolling&&peak(hear(b))>0,"stationary");
    b.parts[Metering].connected=false;require(!peak(hear(b)),"fuel cut");
    b.Populate(1);b.LongBlock(truck);b.Direct();
    Program p(b);
    require(p.studioBox&&p.vehicle.Gears()==5&&p.vehicle.mass==1395&&p.vehicle.axle==3.9f&&
        p.drive.cylinderCount==8&&p.drive.fuelMetering==FuelMeteringType::Carburetor&&!p.drive.turboEnabled,"mixed mechanics");
    Bench bench;bench.Reset(p);
    for(int i=0;i<3600;i++)bench.Step(p,1.f/240,.92f,0,0,0);
    std::cout<<"8 cyl, 5MT at 15s: "<<bench.clock.audio.speedMps*3.6f<<" km/h in "<<bench.clock.audio.gear<<std::endl;
    require(bench.clock.audio.speedMps>15&&bench.clock.audio.gear>1&&bench.clock.audio.fuelFlowGps>0,"driving");
    b.cords.clear();require(!peak(hear(b)),"no sends");
    b.Connect(Tail,Tail);auto y=hear(b);
    std::cout<<"tail peak "<<peak(y)<<std::endl;
    require(peak(y)>.01f,"foreign line");
    b.parts[Header].connected=false;require(!peak(hear(b)),"detached header");
    b.parts[Header].connected=true;
    b.parts[Line].values["pipe"]=3.7f;
    require(hear(b)!=y,"line geometry");
    b.parts[Line].values["pipe"]=1.48f;
    b.parts[Motor].values["pipe7"]=2400000;
    require(hear(b)!=y,"donor line must hear its actual source");
    b.Populate(atc);b.Fit(Branch,0);b.feed[1]=3;
    b.cords={{Return,Tail}};auto series=hear(b);
    require(peak(series)>0,"series");
    b.parts[Line].values["o.tailpipeM"]=4;
    require(hear(b)!=series,"series depends on upstream pipe");
    b.feed[1]=0;auto parallel=hear(b);
    b.parts[Line].values["o.tailpipeM"]=1;
    require(hear(b)==parallel,"parallel independence");
    b.feed[0]=3;b.feed[1]=3;
    auto path=std::filesystem::temp_directory_path()/("wire-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    require(!b.Save(path),"cycle");std::filesystem::remove(path.string()+".tmp");
    b.feed={};b.cords={{Return,Block},{Return,Tail,-6,true}};
    require(b.Save(path),"save");Board loaded;
    require(Board::Load(path,loaded)&&hear(b)==hear(loaded),"wire recall");
    {std::ofstream out(path);out<<"FairladyWire 1\ntrim 1\nfeed 0 0\nwire 3 500 1 0\nend\n";}
    require(!Board::Load(path,loaded)&&hear(loaded)==hear(b),"invalid wire must not clear bench");
    std::filesystem::remove(path);
    b.Populate(1);b.cords={{Block,Block},{Block,Intake}};
    auto two=hear(b);b.Connect(Block,Intake);
    require(two!=hear(b),"fan out");
    b.cords={{Block,Block},{Intake,Block}};
    auto mix=hear(b);b.Connect(Intake,Block);
    require(mix!=hear(b),"sum");
    for(int i=0;i<stocks;i++){
        for(int j=0;j<stocks;j++){
            b.Populate(i);b.LongBlock(j);b.Direct();
            auto result=hear(b,1024);
            require(peak(result)>0,"mixed block unexpectedly silent");
            b.Populate(i);b.Fit(Line,j);b.Fit(Desk,1);b.cords={{Tail,Tail}};
            auto line=hear(b,3072);
            if(peak(line)==0)std::cerr<<"Body "<<i<<" line "<<j<<std::endl;
            require(peak(line)>0,"isolated tail unexpectedly silent");
        }
        std::cout<<"Body "<<i<<" OK"<<std::endl;
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}

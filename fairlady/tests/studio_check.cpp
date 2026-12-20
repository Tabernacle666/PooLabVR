#include "../src/Studio.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace fairlady::studio;
namespace fs=std::filesystem;
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::vector<float> steady(Spec s,int seconds=1){
    Frame f{s,{}};
    for(int i=0;i<960;i++)f.state.Step(s,1.f/240,0,1,0);
    require(std::abs(f.state.rpm-s.idle)<5,"idle");
    Synth voice;Levels levels;
    std::vector<float> result(96000*seconds);
    voice.Render(f,result.data(),24000,levels);
    voice.Render(f,result.data(),result.size()/2,levels);
    return result;
}
double amplitude(const std::vector<float>& stereo,double hz){
    double a=0,b=0;
    for(size_t i=0;i<stereo.size()/2;i++){
        const double w=6.283185307179586*hz*i/48000;
        const float v=stereo[2*i]+stereo[2*i+1];
        a+=v*std::sin(w);b+=v*std::cos(w);
    }
    return std::hypot(a,b)*2/stereo.size();
}
void fileCheck(bool truck){
    auto p=fs::temp_directory_path()/("studio-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".flrig");
    Spec a=Factory(truck),b=Factory(!truck);
    a.strips[Tail].solo=true;a.strips[Tail].gain=-1.257f;
    a.strips[Tail].route=Direct;a.tap=2;a.equal=true;a.tube[2]=.738f;
    a.torque[1]+=12.25f;a.rpm[1]+=30;
    std::swap(a.order[0],a.order[1]);
    std::wstring error;
    require(Save(p,a)&&Load(p,b,error),"round trip");
    auto wave=steady(b);
    require(steady(a)==wave&&a.torque==b.torque&&a.rpm==b.rpm&&a.order==b.order,"signal after reload");
    require(Save(p,b)&&fs::exists(p.string()+".bak"),"backup");
    for(auto bad:{"order 1 3 1 4","rpm 2 1 3 4 5 6 7 8 9 10","bus7 33 0 20 19000 1 0 0","idle 800\nidle 801","tap 4","unknown 1"}){
        std::ofstream(p)<<"FairladyRig 1 WRX02\n"<<bad<<"\n";
        require(!Load(p,b,error)&&!error.empty()&&b.tap==2&&b.order==a.order,"reject invalid without replacing previous rig");
    }
    std::ofstream(p)<<"FairladyRig 1 WRX02\npipe 1.2 # custom\n";
    require(Load(p,b,error)&&!b.diesel&&b.pipe==1.2f&&b.order==Factory(false).order,"inheritance");
    fs::remove(p);fs::remove(p.string()+".bak");
}
void drive(bool truck,const char* folder){
    Frame f{Factory(truck),{}};
    auto& s=f.rig;auto& m=f.state;
    Synth voice;
    std::ofstream out;
    if(folder)out.open(fs::path(folder)/(truck?"Ford66.f32":"WRX02.f32"),std::ios::binary);
    float peak=0,pre=0;
    int highest=1;
    for(int n=0;n<32*120;n++){
        const float t=n/120.f;
        const float gas=t<4?0:t<6?(t-4)*.44f:t<14?.88f:t<17?.17f:t<25?1.f:0;
        const float brake=t<4?1.f:t>=27?.84f:0;
        s.outside=t<2||(t>=19&&t<25);
        for(int i=0;i<2;i++)m.Step(s,1.f/240,gas,brake,t>=17&&t<23?4:0);
        require(m.gear>=1&&m.gear<=s.Gears()&&m.rpm>0&&m.rpm<=s.limit*1.12f,"powertrain");
        if(n==16*120)require(m.gear==4,"cruise");
        if(n==20*120)require(m.gear==3,"kickdown");
        highest=std::max(highest,m.gear);
        float y[800];Levels l;
        voice.Render(f,y,400,l);
        for(float x:y)require(std::isfinite(x)&&std::abs(x)<=1,"invalid audio");
        peak=std::max(peak,l.output);pre=std::max(pre,l.pre);
        if(folder)require(bool(out.write(reinterpret_cast<const char*>(y),sizeof y)),"export");
    }
    std::cout<<(truck?"Ford ":"WRX ")<<"pre "<<pre<<" peak "<<peak<<"\n";
    require(highest==s.Gears()&&peak>.1f,"range");
}
}
int main(int argc,char** argv)try{
    auto ford=Factory(true),wrx=Factory(false);
    require(std::abs(ford.Litres()-6.6f)<.05f&&std::abs(wrx.Litres()-1.994f)<.001f,"geometry");
    require(ford.Torque(1800)==546.4f&&ford.Torque(2600)==457.4f&&wrx.Torque(4000)==294&&wrx.Torque(6000)==269,"net torque");
    auto cab=steady(ford,3);
    auto rumble=amplitude(cab,700./30);
    require(rumble>.005&&amplitude(cab,35)>.005,"idle spectrum");
    auto early=ford;
    early.torsion=early.branches=early.lash=early.rack=0;
    require(amplitude(cab,52.5)>amplitude(steady(early,3),52.5)*1.5,"different cylinder groups");
    ford.colour=false;
    require(amplitude(steady(ford,3),700./30)<rumble*.65,"mount calibration");
    for(auto& strip:ford.strips)strip.mute=true;
    auto muted=steady(ford);
    require(std::all_of(muted.begin(),muted.end(),[](float x){return x==0;}),"mute");
    wrx.strips[Tail].solo=true;
    auto stock=steady(wrx);
    wrx.equal=true;
    require(steady(wrx)!=stock,"unequal runners");
    wrx.equal=false;
    for(int tap=1;tap<=3;tap++){wrx.tap=tap;require(steady(wrx)!=stock,"monitor");}
    for(bool truck:{true,false}){
        fileCheck(truck);
        for(float n:{0.f,1.f}){
            Frame f{Factory(truck),{}};
            for(int i=0;i<8;i++)for(auto k:Controls(f.rig,i))k.Set(n);
            Synth synth;Levels levels;float y[400];
            for(int i=0;i<480;i++){
                f.state.Step(f.rig,1.f/240,1,0,-10);
                synth.Render(f,y,200,levels);
                for(float x:y)require(std::isfinite(x)&&std::abs(x)<=1,"extreme controls");
            }
        }
        drive(truck,argc==2?argv[1]:nullptr);
    }
    std::cout<<"Studio OK\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}

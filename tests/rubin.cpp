#include "../rubin/Audio.h"
#include "../rubin/Geometry.h"
#include <cassert>
#include <iostream>

int main(){
    namespace R=OASIS::Rubin;
    using OASIS::Maree::Input;
    auto game=std::make_unique<R::Race>();
    auto& g=*game;
    double distance=0;
    float sharp=0;
    for(int i=0;i<R::circuit;i++){
        auto& p=g.course.get(i);
        distance+=(g.course.get(i+1).p-p.p).len();
        sharp=std::max(sharp,std::abs(g.course.bend(i)));
        assert(std::abs(dot(p.n,p.f))<1.e-4);
    }
    std::cout<<"Loop "<<distance<<" m, tightest radius "<<1/sharp<<" m\n";
    assert(std::abs(distance-12000)<.15);
    Input in{};in.focus=true;
    in.a=true;g.controls(in,1,1680,1760);assert(!g.menu);
    in.a=false;g.controls(in,1.01,1680,1760);
    in.a=true;g.controls(in,1.02,1680,1760);assert(g.player.cruise);
    in.y=true;g.controls(in,1.03,1680,1760);assert(g.menu);
    in={};in.focus=true;
    auto stopped=g.player.s;
    g.controls(in,1.08,1680,1760);assert(stopped==g.player.s);
    in.lift=1;
    g.player.move(g.course,in,.5f);assert(!g.player.cruise&&g.player.speed==100);
    in.lift=0;in.gas=1;
    for(auto pad:R::ramps){
        R::Ship ship;
        ship.s=pad.start-1;ship.speed=830;ship.x=pad.lane;
        ship.move(g.course,in,.04f);
        assert(ship.bursts==1&&ship.peak==pad.peak);
        ship.move(g.course,in,.04f);assert(ship.bursts==1);
        R::Ship miss;
        miss.s=pad.start-1;miss.speed=830;miss.x=pad.lane>0?-10:10;
        miss.move(g.course,in,.04f);assert(!miss.bursts);
    }
    R::Ship ship;
    int peak=0;
    // A closed-loop steering controller seeks the next lane and counters the bend.
    for(int frame=0;ship.lap==1&&frame<60000;frame++){
        float lane=0;
        for(auto r:R::ramps)if(r.start+R::rampLength>ship.s){lane=r.lane;break;}
        float v=ship.speed/3.6f;
        in.lx=std::clamp(((lane-ship.x)*2.8f+g.course.bend(int(ship.s))*v*v*.067f)/(10+.092f*v),-1.f,1.f);
        ship.move(g.course,in,1/120.f);
        peak=std::max(peak,int(ship.speed));
        assert(ship.speed>=100&&ship.speed<=1200&&std::abs(ship.x)<=R::limit);
    }
    std::cout<<"Lap "<<ship.lastLap<<" s, "<<peak<<" km/h, ramps "<<ship.bursts<<", contacts "<<ship.hits<<"\n";
    assert(ship.lap==2&&ship.lastLap==ship.best&&ship.best>36&&peak==1200&&ship.bursts>=15);
    in.lx=1;
    ship.move(g.course,in,3.f);assert(ship.hits>0);
    R::Geometry geo;
    g.options.layers=3;
    for(int i=0;i<12000;i+=97){
        g.ship.s=i;
        geo.build(g);assert(geo.mesh.size()%3==0&&geo.mesh.size()>10000);
    }
    auto& b=g.bench;
    b.begin();
    for(int i=0;i<19;i++){
        assert(b.active&&b.level==i&&b.frame==0);
        auto q=b.quality();
        for(int f=0;f<390;f++){
            auto p=b.replay();assert(p.speed<=1200&&p.s>=40);
            b.submitted(i*10.+double(f)/(i==3?60:120),i==2?90:120,{1,i==5?-1.:4.,6700},1680*q.scale/100,1760*q.scale/100);
        }
    }
    assert(!b.active&&b.passed==17);
    assert(b.csv.find(",rate\n")!=std::string::npos&&b.csv.find(",slow\n")!=std::string::npos);
    auto dir=std::filesystem::temp_directory_path()/("rubin-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(dir);g.folder=dir;g.palette=3;g.filter=2;g.dirty=true;
    g.save();assert(!g.error&&std::filesystem::file_size(dir/"rubin.csv")==b.csv.size());
    g.palette=0;g.load(dir);assert(g.palette==3&&g.filter==2);
    std::filesystem::remove_all(dir);
    b.begin();b.finish(1176,1232,true);assert(!b.active&&b.csv.ends_with(",cancel\n"));
    for(int mode=0;mode<4;mode++){
        R::Synth audio;
        g.filter=mode;audio.update(g,true);
        std::vector<float> wave(640000);
        audio.mix(wave.data(),320000);
        double sum=0;
        for(float x:wave){assert(std::isfinite(x)&&std::abs(x)<1);sum+=x*x;}
        assert(sum>5);
    }
    std::cout<<"Rubin OK\n";
}

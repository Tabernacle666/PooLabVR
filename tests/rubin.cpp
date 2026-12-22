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
    auto& b=g.bench;
    // Use the same controller as the headset. Never restart the trajectory
    // at a sector boundary, under overload, or after a focus interruption.
    int firstFrames=0;
    for(int run=0;run<5;run++){
        b.begin();double now=0,lastS=-1;
        int peak=0,maxTaps=0;
        while(b.active){
            assert(b.frame<6000&&b.pilot.s>lastS&&b.pilot.s<=R::circuit);
            lastS=b.pilot.s;
            peak=std::max(peak,int(b.pilot.speed));
            auto q=b.quality();
            maxTaps=std::max(maxTaps,q.taps);
            double rate=run==2?90:120;
            double fps=(run==1&&q.taps>=8&&q.scale==100)?60:run==4?100:rate;
            if(run==3&&b.window==45)now+=.075;
            if(run==1&&b.frame==500){b.pause();now+=20;}
            now+=1/fps;
            b.submitted(g.course,now,rate,{1,run==3?-1.:5.,18500,run==3?-1.:2.},
                        1680*q.scale/100,1760*q.scale/100);
        }
        std::cout<<"Run "<<run<<", "<<b.pilot.lastLap<<" s, "<<peak<<" km/h, "<<b.pilot.bursts
                 <<" pads, "<<b.pilot.hits<<" hits, "<<b.saturatedCount<<" saturated, "<<b.passed<<" stable\n";
        assert(b.pilot.lap==2&&b.pilot.s==R::circuit&&b.sector==24);
        assert(b.pilot.bursts==20&&b.pilot.hits==0&&peak==1200);
        assert(std::count(b.csv.begin(),b.csv.end(),'\n')==26);
        if(run==0){firstFrames=b.frame;assert(b.passed==24&&maxTaps==256);}
        assert(b.frame==firstFrames);
        if(run==1){
            assert(b.saturatedCount>0&&b.passed>0&&b.interruptions==1);
            assert(b.csv.find(",85,2,3,8,")!=std::string::npos);
            assert(b.csv.find(",20008.")==std::string::npos);
            std::ofstream("build/rubin-sim.csv")<<b.csv;
        }
        if(run==2)assert(b.rateCount==24&&!b.saturatedCount&&!b.passed);
        if(run==3)assert(!b.saturatedCount&&!b.passed&&b.csv.find(",marginal\n")!=std::string::npos);
        if(run==4)assert(b.saturatedCount==24);
    }
    R::Ship ship;
    in.lx=1;
    ship.move(g.course,in,3.f);assert(ship.hits>0);
    R::Geometry geo;
    g.options.layers=3;
    size_t maxPoints=0;
    for(int i=0;i<=12000;i+=4){
        g.ship.s=i;
        geo.build(g);assert(geo.mesh.size()%3==0&&geo.mesh.size()>10000);
        maxPoints=std::max(maxPoints,geo.mesh.size());
    }
    std::cout<<"Peak vertices "<<maxPoints<<" / "<<geo.capacity<<"\n";
    auto dir=std::filesystem::temp_directory_path()/("rubin-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(dir);g.folder=dir;g.palette=3;g.filter=2;g.options.taps=16;g.dirty=true;
    g.save();assert(!g.error&&std::filesystem::file_size(dir/"rubin.csv")==b.csv.size());
    g.palette=0;g.options.taps=0;g.load(dir);assert(g.palette==3&&g.filter==2&&g.options.taps==16);
    std::ofstream(dir/"rubin.cfg")<<"2 1 3 0 85 3 42.55";
    g.load(dir);assert(g.palette==2&&g.options.taps==4&&g.player.best==42.55);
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

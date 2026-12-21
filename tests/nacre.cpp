#include "../nacre/Save.h"
#include <cassert>
#include <iostream>

using namespace OASIS::Nacre;
int main(){
    // Each chart has four seams. Cross each with a real finite step then reverse it.
    for(int f=0;f<6;f++)for(int side:{-1,1})for(bool vertical:{false,true}){
        double edge=side*(Terra::R-.02);
        double x=Terra::stride*f+(vertical?31.:edge),z=vertical?edge:31.;
        Terra start(x,z);
        double a=vertical?(side>0?3.141592653589793:0.):side*1.5707963267948966;
        auto v=start.east*std::sin(a)-start.south*std::cos(a);
        start.move(x,z,a,.12*std::sin(a),-.12*std::cos(a));
        Terra end(x,z);
        assert(end.f!=f);
        auto w=end.east*std::sin(a)-end.south*std::cos(a);
        assert(Terra::dot(v,w)>.9999999);
        end.move(x,z,a,-.12*std::sin(a),.12*std::cos(a));
        assert(Distance2(start.up-Terra(x,z).up)<1e-20);
    }
    std::cout<<"24 directed face crossings OK\n";
    Ride r;
    auto folder=fs::temp_directory_path()/("nacre-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Save journal;
    journal.open(r,folder);
    Input in{},prev{};
    in.focus=true;
    auto frame=[&](){r.controls(in,prev,1./72);prev=in;};
    frame();
    in.gas=1;
    for(int i=0;i<1440;i++){
        frame();
        journal.sync(r,i/72.);
    }
    double distance=r.red.z;
    std::cout<<distance<<" m, "<<r.red.speed<<" m/s, "<<r.ground.tiles.size()<<" tiles\n";
    assert(distance>41);
    assert(r.ground.sample(0,-600)==0); // deep water at 24 m
    assert(r.ground.sample(0,-125)<0&&r.ground.sample(0,-1000)<0);
    for(int z=-40;z>Surface::cell(-distance+1.);z--){
        auto h=Terra::height(Terra::sphere(0,0,z*Surface::pitch));
        if(h<.05)continue;
        for(int x:{-10,0,10})assert(r.ground.sample(x,z)<0);
        assert(r.ground.sample(5,z)==0);
    }
    in.gas=0;in.lift=1;
    for(int i=0;i<300;i++)frame();
    assert(r.red.speed<0);
    in.lift=0;in.lx=-.74;in.gas=.8;
    for(int i=0;i<230;i++)frame();
    assert(r.red.x<0&&r.red.speed>0);
    in={};in.focus=true;in.y=true;frame();
    assert(r.menu);
    double z=r.red.z;
    in.y=false;frame();
    in.rx=1;frame();
    assert(r.value[Ride::Palette]==1&&r.red.z==z);
    journal.sync(r,20,true);
    assert(!r.saveError&&r.ground.dirty.empty());
    Ride restored;Save reader;
    reader.open(restored,folder);
    assert(restored.ground.tiles==r.ground.tiles);
    assert(restored.ground.coarse==r.ground.coarse);
    assert(restored.value==r.value&&restored.red.x==r.red.x&&restored.red.z==r.red.z);
    assert(restored.red.speed==0);
    // Circumnavigate along a great circle, return to the same centimetre.
    auto origin=restored.chart().up;
    double yaw=restored.red.yaw;
    double step=Terra::R*std::tan(2*restored.red.Pi/4096.);
    for(int j=0;j<4096;j++)restored.travel(step*std::sin(restored.red.yaw),-step*std::cos(restored.red.yaw));
    assert((origin-restored.chart().up).Length()*Terra::R<.001);
    assert(std::abs(restored.red.yaw-yaw)<.00001);
    std::cout<<"6.434 km round trip OK\n";
    in={};in.focus=true;in.grip=1;
    for(int i=0;i<360;i++)restored.controls(in,in,1./72);
    assert(restored.altitude>1900);
    in.grip=0;in.ly=1;
    for(int i=0;i<90;i++)restored.controls(in,in,1./72);
    assert((origin-restored.chart().up).Length()>1);
    in.ly=0;in.bank=1;
    for(int i=0;i<380;i++)restored.controls(in,in,1./72);
    assert(restored.altitude==0);
    restored.home();
    assert(restored.ground.sample(0,-125)<0);
    assert(restored.ground.tiles==r.ground.tiles);
    std::vector<int8_t> data(Surface::storage);
    restored.ground.window(data.data(),-256,-256);
    for(int i=0;i<512;i++)for(int j=0;j<512;j++)assert(data[i*512+j]==r.ground.sample(j-256,i-256));
    std::cout<<"3 tracks, reverse, steering, live menu, save, restore, window OK\n";
    fs::remove_all(folder);
}

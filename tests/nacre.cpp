#include "../nacre/Save.h"
#include <cassert>
#include <iostream>

using namespace OASIS::Nacre;
int main(){
    Ride r;
    auto folder=fs::temp_directory_path()/("nacre-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Save journal;
    journal.open(r,folder);
    Input in{},prev{};
    in.focus=true;
    auto frame=[&](){r.controls(in,prev,1./72);prev=in;};
    frame();
    in.gas=1;
    for(int i=0;i<720;i++){
        frame();
        journal.sync(r,i/72.);
    }
    double distance=r.red.z;
    std::cout<<distance<<" m, "<<r.red.speed<<" m/s, "<<r.ground.tiles.size()<<" tiles\n";
    assert(distance>22);
    for(int z=-40;z>Surface::cell(-distance+1.);z--){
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
    std::vector<int8_t> data(Surface::storage);
    restored.ground.window(data.data(),-256,-256);
    for(int i=0;i<512;i++)for(int j=0;j<512;j++)assert(data[i*512+j]==r.ground.sample(j-256,i-256));
    std::cout<<"3 tracks, reverse, steering, live menu, save, restore, window OK\n";
    fs::remove_all(folder);
}

#include "../src/forest/PlantStream.h"
#include <cassert>
#include <set>
#include <iostream>
using namespace OASIS;
using namespace OASIS::Forest;
int main(){
    PlantStock stock{{},-5000,-5000,10};
    float vp[2][16]{};
    auto camera=[&](int axis,float sign,float farPlane){
        for(int eye=0;eye<2;++eye){
            auto& m=vp[eye];
            std::fill_n(m,16,0.f);
            m[0]=1;m[axis==2?5:9]=1;
            m[axis*4+3]=sign;
            m[axis*4+2]=-sign*.04f/(farPlane-.04f);
            m[14]=.04f*farPlane/(farPlane-.04f);
            m[12]=eye?.032f:-.032f;
        }
        return PlantView(vp);
    };
    auto view=camera(2,1,8192);
    assert(view.Visible({10.02,0,10},0)&&view.Visible({-10.02,0,10},0));
    assert(!view.Visible({0,0,-10},0)&&!view.Visible({0,0,8200},0));
    std::set<GpuTileKey> keys;
    view.Configure(stock,{0,2,0},50);
    view.Visit(stock,{0,2,0},[&](auto k){return keys.insert(k).second;});
    assert(keys.contains(*stock.Owner(500,1280,0)));
    assert(!keys.contains(*stock.Owner(500,100,0)));
    std::cout<<"ground "<<keys.size()<<'\n';
    auto down=camera(1,-1,524288);
    keys.clear();
    down.Configure(stock,{0,10000,0},50);
    down.Visit(stock,{0,10000,0},[&](auto k){return keys.insert(k).second;});
    assert(keys.contains(*stock.Owner(500,1400,0)));
    assert(!keys.contains(*stock.Owner(500,1800,0)));
    std::cout<<"descending "<<keys.size()<<'\n';
    auto up=camera(1,1,524288);
    up.Configure(stock,{0,10000,0},50);
    up.Visit(stock,{0,10000,0},[](auto){assert(false);return false;});

    PlantStream stream;
    stream.stock=stock;
    stream.prepare=[](PlantPage& p,uint32_t base){p.plants.push_back({0,0,1,0,0,base});};
    size_t active=0;
    auto add=[&](GpuTileKey,const PlantPage&){++active;};
    auto remove=[&](GpuTileKey,const PlantPage&){--active;};
    auto drain=[&](WorldPoint pos,const PlantView& v){
        do{
            stream.Advance(pos,remove,add,v);
            if(stream.pending.valid())stream.pending.wait();
        }while(stream.pending.valid());
        assert(active==stream.pages.size());
    };
    drain({0,2,0},view);
    const auto reserve=stream.submittedView.value();
    assert(!stream.prepared.empty());
    assert(reserve.Covers(view,{.02,0,0},stock.Width()*.5));
    for(const auto& [key,page]:stream.prepared)assert(!stream.handles.Handle({key,0}));
    auto shifted=view;
    shifted.Configure(stock,{.02,2,0},50);
    stream.Advance({.02,2,0},remove,add,shifted);
    assert(!stream.pending.valid());
    const auto contact=stream.handles.Handle({*stock.Owner(500,500,0),0});
    assert(contact&&stream.pages.contains(*stock.Owner(500,1280,0)));
    auto back=camera(2,-1,8192);
    back.Configure(stock,{0,2,0},50);
    assert(!reserve.Covers(back,{},stock.Width()*.5));
    drain({0,2,0},back);
    assert(!stream.pages.contains(*stock.Owner(500,1280,0)));
    assert(stream.handles.Handle({*stock.Owner(500,500,0),0})==contact);
    drain({0,10000,0},down);
    assert(active==keys.size());
    drain({0,10000,0},up);
    assert(!active);
    stream.Advance({0,2,0},remove,add,view,0);
    assert(!active);
    drain({0,2,0},view);
    assert(stream.pages.contains(*stock.Owner(500,1280,0)));
}

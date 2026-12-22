#include "../rubin/Renderer.h"
#include <cassert>
#include <iostream>
int main(int argc,char** argv){
    using namespace OASIS;
    bool lap=argc>1&&std::string(argv[1])=="--lap";
    Raster::RubinRenderer g;g.open();
    g.width=lap?128:960;g.height=lap?128:900;
    g.prepare({},VK_FORMAT_R8G8B8A8_SRGB);
    auto game=std::make_unique<Rubin::Race>();
    auto& r=*game;
    if(lap)r.bench.begin();
    else{
        r.menu=argc<2;
        r.ship.s=argc>1?std::atof(argv[1]):0;
        r.options.sky=argc>2?std::atoi(argv[2]):1;
        r.palette=argc>3?std::atoi(argv[3]):0;
        r.options.scale=100;
        r.options.taps=argc>4?std::atoi(argv[4]):8;
        r.ship.speed=1080;r.ship.boost=1;
        r.options.layers=argc>5?std::atoi(argv[5]):1;
    }
    // Offscreen regression only. The synthetic clock exercises the entire
    // quality ladder even on a software Vulkan device. Never export this CSV.
    do{
        auto& b=r.bench;
        if(lap)r.ship=b.pilot;
        r.display();
        auto& geo=g.geometryData;
        geo.build(r);
        auto size=g.extentFor(r);
        Raster::Eyes eyes;
        for(int i=0;i<2;i++)
            eyes.eye[i].set(geo.camera+geo.rig.turn({i?.032f:-.032f,0,0}),geo.rig,-1,1,-.94f,.94f,size.width,size.height,.015f);
        g.render(0,eyes,r);
        if(lap){
            if(!b.window)std::cout<<"Sector "<<b.sector+1<<" at "<<b.pilot.s<<" m, "<<b.quality().taps<<" taps"<<std::endl;
            b.submitted(r.course,b.frame/120.,120,{g.recordMs,g.gpuMs,int(geo.mesh.size()/3+1),g.postMs},size.width,size.height);
        }
    }while(r.bench.active);
    g.readback=g.buffer(g.width*g.height*8,VK_BUFFER_USAGE_TRANSFER_DST_BIT,true);
    vkDeviceWaitIdle(g.device);
    g.capture(lap?0:1);
    if(lap){
        assert(r.bench.pilot.s==12000&&r.bench.sector==24);
        auto pixels=static_cast<const uint32_t*>(g.readback.map);
        size_t count=g.width*g.height;
        assert(!std::equal(pixels,pixels+count,pixels+count));
        std::cout<<r.bench.frame+1<<" stereo submissions, one full lap"<<std::endl;
    }
    g.releaseResources();
}

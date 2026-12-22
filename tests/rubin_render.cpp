#include "../rubin/Renderer.h"
#include <iostream>
int main(int argc,char** argv){
    using namespace OASIS;
    Raster::RubinRenderer g;g.open();
    g.width=960;g.height=900;
    g.prepare({},VK_FORMAT_R8G8B8A8_SRGB);
    Rubin::Race r;
    r.menu=argc<2;
    r.ship.s=argc>1?std::atof(argv[1]):0;
    r.options.sky=argc>2?std::atoi(argv[2]):1;
    r.palette=argc>3?std::atoi(argv[3]):0;
    r.options.scale=100;
    r.display();
    auto& geo=g.geometryData;
    geo.build(r);
    Raster::Eyes eyes;
    for(int i=0;i<2;i++)eyes.eye[i].set(geo.camera+Maree::V{i?.032f:-.032f,0,0},geo.rig,-1,1,-.94f,.94f,g.width,g.height,.015f);
    g.render(0,eyes,r);
    g.readback=g.buffer(g.width*g.height*8,VK_BUFFER_USAGE_TRANSFER_DST_BIT,true);
    vkDeviceWaitIdle(g.device);
    g.capture(1);
}

#pragma once
// A camera-local opacity field for the terrain only, shared by both eyes.
// One byte per texel, packed four per uint in the display storage buffer.
namespace OASIS::Raster {
struct GroundShade {
    static constexpr unsigned maxSize=512;
    static constexpr size_t capacity=maxSize*maxSize;
    std::vector<uint8_t> texels;
    int level{},rate{};
    uint32_t seed{};
    double due{};
    Console::Row mapping{};
    bool update(const Game& game,const MG2::Population& pop){
        int quality=game.outside()?game.setting(Shadow):0;
        if(!quality){ level=0; mapping={}; return false; }
        const int hz=game.setting(ShadowsHz);
        const int side=quality==4?512:quality==3?384:256;
        const float span=game.mode==Strategy?std::clamp(game.zoom*3.f,80.f,440.f):128.f;
        V focus=game.mode==Strategy?game.pivot:game.camera;
        float cell=span/side;
        float x0=std::floor(focus.x/cell)*cell-span*.5f;
        float z0=std::floor(focus.z/cell)*cell-span*.5f;
        if(level==quality && seed==game.w.seed && hz==rate && game.last+.00001<due &&
           std::abs(mapping.v.x-x0)<span*.05f && std::abs(mapping.v.y-z0)<span*.05f) return false;
        due=(rate==hz?std::clamp(due,game.last-.5/hz,game.last):game.last)+1./hz;
        level=quality; seed=game.w.seed; rate=hz;
        mapping={{x0,z0,1.f/cell},float(side)};
        texels.assign(side*side,0);
        auto stamp=[&](V p,float radius,float length){
            float x=(p.x-x0)/cell, z=(p.z-z0)/cell;
            float r=std::max(1.2f,radius/cell);
            float along=length/cell*.5f;
            x+=along*.955f; z+=along*.296f;
            float reach=r+along;
            if(x < -reach || z < -reach || x>=side+reach || z>=side+reach) return;
            int x1=std::min(side,int(x+reach)+1), z1=std::min(side,int(z+reach)+1);
            float a=1.f/(reach*reach), b=1.f/(r*r);
            for(int j=std::max(0,int(z-reach));j<z1;j++)
                for(int i=std::max(0,int(x-reach));i<x1;i++){
                    float u=i+.5f-x,v=j+.5f-z;
                    float l=.955f*u+.296f*v, w=.955f*v-.296f*u;
                    float opacity=sat((1-l*l*a-w*w*b)*1.55f);
                    auto& t=texels[j*side+i];
                    t=std::max(t,uint8_t(opacity*170));
                }
        };
        for(const auto& u:game.w.units) if(u.alive()){
            float r=u.building()?3.8f:u.k==Guard?.7f:u.k==Ore?1.15f:1.85f;
            r*=.15f+.85f*u.progress;
            V p=u.moving && size_t(u.id)<game.motion.samples.size()?game.motion.samples[u.id].p:u.p;
            stamp(p,r,quality>=2?r*1.6f:0.f);
        }
        if(game.mode!=Flight) stamp(game.pilot.ship,3.4f,quality>=2?3.5f:0.f);
        if(quality>=3){
            const auto& land=pop.pages.at({0,0,-4,0});
            for(const auto& i:land.objects) if(i.species==Fan || i.species==Rock){
                float r=std::min(10.f,i.scale*(i.species==Fan?1.25f:.9f));
                stamp({i.x,i.y,i.z},r,r*(i.species==Fan?2.3f:.8f));
            }
        }
        return true;
    }
};
}

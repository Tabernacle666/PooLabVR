// Offline XInput replay. Run from the repo root with the same Bullet headers as OASIS.
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
#include "../../src/app/LaraWalk.h"
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace OASIS::Social::Review;
static void check(bool ok,const char* msg){
    if(!ok)throw std::runtime_error(msg);
}
static void loadRig(const std::string& dir){
    Walk::beginSkin();
    std::ifstream rig(dir+"/Lara17.rig",std::ios::binary);
    auto read=[](std::ifstream& s,void* ptr,size_t n){
        check(bool(s.read(static_cast<char*>(ptr),n)),"incomplete asset");
    };
    auto word=[&](std::ifstream& s){uint32_t u;read(s,&u,4);return u;};
    check(word(rig)==0x41373152u,"wrong rig");
    for(auto& row:anchors)for(auto& a:row){
        float p[3];read(rig,p,sizeof p);a=metric*Vec(p[0],p[1],p[2]);
    }
    for(auto ext:{".bin",".face"}){
        std::ifstream model(dir+"/Lara17"+ext,std::ios::binary);
        auto magic=word(model);
        check(magic==0x4137314cu||magic==0x41373146u,"wrong mesh");
        for(;;){
            int group=model.get();
            check(group>=0,"missing end marker");
            if(group>=254)break;
            auto color=word(model)&0xffffffu,count=word(model),indices=word(model);
            check(word(rig)==count,"mesh and weights disagree");
            model.ignore(indices*2);
            const int variants[]={1,9,21,1};
            if(group>1||color!=0x5679b8u){
                rig.ignore(count*8);model.ignore(count*9*variants[group&3]);continue;
            }
            for(unsigned i=0;i<count;i++){
                uint8_t w[8];int16_t p[3];
                read(rig,w,8);read(model,p,6);model.ignore(3);
                if(w[4]<std::max({w[5],w[6],w[7]}))continue;
                float thigh=0;
                for(int k=0;k<4;k++)if(w[k]==4)thigh=float(w[k+4])/(w[4]+w[5]+w[6]+w[7]);
                Walk::sampleSkin(metric*Vec(p[0],p[1],p[2])/16000.f,w[0],thigh);
            }
            model.ignore(count*9*(variants[group]-1));
        }
    }
    check(!Walk::supports[6].empty()&&!Walk::supports[9].empty()&&!Walk::cap.empty(),"missing contacts");
}
int main(int argc,char** argv){
    loadRig(argc>1?argv[1]:"art/social");
    Walk walk;
    Tr pose[countBones];
    int frames=0;
    const auto pivot=[](int i){return base(0)+anchors[0][i];};
    // Compare against one quantization step in the source mesh.
    constexpr float tolerance=metric/16000.f;
    auto play=[&](int n,short x,short y,short forward=0){
        XINPUT_GAMEPAD pad{};
        pad.sThumbRX=x;pad.sThumbRY=y;pad.sThumbLY=forward;
        while(n--){
            walk.animate(pad,1.f/72,pose);
            ++frames;
            for(int k=0;k<countBones;k++){
                auto p=pose[k]*pivot(k);
                check(std::isfinite(p.length2()),"non-finite joint");
                if(k)check((p-pose[parent[k]]*pivot(k)).length()<tolerance,"disconnected chain");
            }
        }
    };
    auto gap=[&](int k){return (pose[k]*pivot(k)).y()-.16f-Walk::clearance(k,pose[k].getRotation());};
    play(1,0,0);play(72,21000,0);
    check(walk.heading==0&&walk.look!=0,"glance moved feet");
    play(72,0,32767);
    check(walk.toes>.99f&&std::abs(gap(6))<tolerance&&std::abs(gap(12))<tolerance,"toe contact");
    play(20,23170,23170);
    check(walk.heading==0,"premature pivot");
    play(72,23170,23170);
    check(walk.heading>0&&walk.toes>.99f,"missing toe pivot");
    play(72,0,0);
    for(int stance=2;stance>=0;--stance){
        play(26,0,-32768);play(72,0,0);
        check(walk.level==stance,"missed stance");
        if(stance<=1)check(std::abs(gap(9))<tolerance&&std::abs(gap(15))<tolerance,"palm contact");
        auto start=walk.location;
        play(72,0,0,32767);
        check((walk.location-start).length()>tolerance,"no locomotion");
    }
    play(220,0,32767);play(72,0,0);
    check(walk.level==3,"did not stand");
    auto yaw=walk.heading;
    play(20,-32767,0);
    check(walk.heading==yaw,"short glance turned");
    play(52,-32767,0);
    check(walk.heading<yaw,"held turn did not engage");
    std::cout<<"Lara17 walk OK, "<<frames<<" frames\n";
}

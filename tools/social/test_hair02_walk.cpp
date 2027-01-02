// Offline XInput replay. Run from the repo root with the same Bullet headers as OASIS.
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
#include "../../src/app/LaraWalk.h"
#include "../../src/app/LaraPad.h"
#include "../../src/app/LaraBreath.h"
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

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
    for(auto& row:anchors){
        for(auto& a:row){
            float p[3];read(rig,p,sizeof p);a=metric*Vec(p[0],p[1],p[2]);
        }
        rig.ignore((rigBones-countBones)*3*sizeof(float));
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
static void controls(){
    LaraPad pad;
    check(BreathSound{}.profile==2,"default breath");
    for(auto key:{XINPUT_GAMEPAD_B,XINPUT_GAMEPAD_X,
                  XINPUT_GAMEPAD_LEFT_SHOULDER,XINPUT_GAMEPAD_RIGHT_SHOULDER}){
        auto e=pad.read(key);
        check(!e.show&&!e.mode&&!e.jump&&!e.reset&&!e.telemetry,"reserved button");
        pad.read(0);
    }
    check(pad.read(XINPUT_GAMEPAD_A).jump&&!pad.read(XINPUT_GAMEPAD_A).jump,"jump edge");
    pad.read(0);
    check(pad.read(XINPUT_GAMEPAD_START).mode&&!pad.read(XINPUT_GAMEPAD_START).mode,"start edge");
    pad.read(0);
    check(pad.read(XINPUT_GAMEPAD_Y).telemetry,"telemetry");
    pad.read(0);
    for(unsigned i=0;i<unsigned(LaraPad::Page::Count);++i){
        pad.read(XINPUT_GAMEPAD_BACK);
        auto change=pad.read(0);
        check(change.show&&unsigned(change.page)==(i+1)%unsigned(LaraPad::Page::Count),"page cycle");
        check(pad.read(XINPUT_GAMEPAD_LEFT_THUMB).reset&&!pad.read(XINPUT_GAMEPAD_LEFT_THUMB).reset,"one reset per L3 press");
        check(!pad.read(0).show&&pad.page==change.page,"L3 changed page");
        check(pad.read(XINPUT_GAMEPAD_DPAD_DOWN).ud==-1,"dpad down");
        pad.read(0);
        check(pad.read(XINPUT_GAMEPAD_DPAD_RIGHT).lr==1,"dpad right");
        check(!pad.read(XINPUT_GAMEPAD_DPAD_RIGHT).lr,"held dpad repeated");
        pad.read(0);
    }
    auto select=pad.read(XINPUT_GAMEPAD_DPAD_RIGHT,false);
    check(select.page==LaraPad::Page::Character&&select.lr==1,"select Lara18");
    pad.read(0,false);
    select=pad.read(XINPUT_GAMEPAD_DPAD_LEFT,false);
    check(select.page==LaraPad::Page::Character&&select.lr==-1,"select Lara17");
    pad.read(0,false);
    pad.read(XINPUT_GAMEPAD_BACK,false);
    check(!pad.read(XINPUT_GAMEPAD_BACK|XINPUT_GAMEPAD_DPAD_LEFT,false).show,"Back modifier");
    auto menu=pad.read(0,false);
    check(menu.show&&menu.page==LaraPad::Page::Style,"Back opens the menu");
}
// Reproduce the one fitted parameter on the rig at the target display rate.
// Bracket first, then bisect until there are no intervening float values.
static float fitChest(const std::vector<float>& body,float dt){
    auto excursion=[&](float rate){
        Jump::Chest response;
        float minY=0,maxY=0;
        for(float y:body){
            response.step(y,dt,rate);
            minY=std::min(minY,response.offset);
            maxY=std::max(maxY,response.offset);
        }
        return maxY-minY;
    };
    constexpr float target=.041f;
    float lo=0,hi=1;
    check(excursion(lo)>target,"insufficient motion for target");
    while(excursion(hi)>target)hi*=2;
    for(;;){
        const float mid=(lo+hi)/2;
        if(mid==lo||mid==hi)break;
        if(excursion(mid)>target)lo=mid;
        else hi=mid;
    }
    check(std::abs(excursion(Jump::Chest::omega)-target)<metric/16000.f,"refit chest");
    return hi;
}
static void jumping(int hz){
    Walk w;
    Tr d[countBones];
    XINPUT_GAMEPAD idle{};
    float dt=1.f/hz;
    w.animate(idle,dt,d);
    float low=0,high=0,speed=0,peak=0;
    std::vector<float> body;
    w.requestJump();
    const auto pivot=[](int i){return base(0)+anchors[0][i];};
    constexpr float tolerance=metric/16000.f;
    Jump::Chest reference;
    while(w.jump.queued||w.jump.active){
        float previous=reference.offset;
        body.push_back(w.animate(idle,dt,d));
        reference.step(body.back(),dt);
        float x=reference.offset;
        low=std::min(low,x);high=std::max(high,x);
        speed=std::max(speed,std::abs(x-previous)*hz);
        for(int k=1;k<countBones;++k)
            check((d[k]*pivot(k)-d[parent[k]]*pivot(k)).length()<tolerance,"jump disconnected joint");
        for(int k:{6,12}){
            float gap=(d[k]*pivot(k)).y()-.16f-Walk::clearance(k,d[k].getRotation());
            check(gap>=-tolerance,"foot through floor");
            peak=std::max(peak,gap);
        }
    }
    if(hz==72)std::cout<<"Fitted chest response "<<fitChest(body,dt)<<" rad/s\n";
    // Sampling a ballistic apex between two frames loses at most g dt² / 8.
    check(std::abs(peak-Jump::height)<Jump::gravity*dt*dt/8+tolerance,"wrong jump height");
    // Mean +/- SD, sports support on land, table 1 (PMC4519221).
    check(std::abs((high-low)-.041f)<=.016f&&std::abs(speed-.32f)<=.11f,"secondary motion");
    std::cout<<hz<<" Hz, jump "<<peak<<" m, relative travel "<<high-low<<" m, peak speed "<<speed<<" m/s\n";
}
int main(int argc,char** argv){
    loadRig(argc>1?argv[1]:"art/social");
    controls();
    for(int rate:{72,90,120})jumping(rate);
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
    check(walk.heading<0&&walk.toes>.99f,"missing toe pivot");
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
    check(walk.heading>yaw,"held turn did not engage");
    // A single press while prone must get all the way to a two-foot jump.
    Walk prone;
    prone.level=0;prone.stance=0;
    prone.animate({},1.f/72,pose);
    prone.requestJump();
    bool started=false;
    for(int i=0;i<frames;i++){
        prone.animate({},1.f/72,pose);
        if(prone.jump.active){
            check(prone.level==3,"jumped before standing");
            started=true;
        }else if(started)break;
    }
    check(started&&!prone.jump.active&&!prone.jump.queued,"jump from prone");
    std::cout<<"Lara17 walk OK, "<<frames<<" frames\n";
}

#pragma once
#include "Surface.h"
#include "atc/VehicleBigRedDynamics.h"
#include "../maree/Console.h"

namespace OASIS::Nacre {
using Maree::Input;
using Maree::Console;
using Maree::V;
using Maree::Q;
using Maree::view;
using VehicleLab::AtcGear;
struct Ride {
    enum Dial {Palette,Style,Wave,Rate,Mirror,Depth,Veins,Glow,Relief,Scale,Error,Height,Distance,Count};
    struct Range {const char* name;int low,initial,high,step;};
    static constexpr Range dial[Count]={
        {"PALETTE",0,0,2,1},{"MATIERE",0,3,3,1},{"VAGUES",0,100,250,10},
        {"VITESSE DES ONDES",0,100,250,10},{"REFLET",0,100,200,10},{"REFRACTION",0,100,200,10},
        {"VEINES",0,100,250,10},{"LUEUR DES TRACES",0,100,250,10},{"RELIEF DES TRACES",0,100,200,10},
        {"RESOLUTION",60,100,100,5},{"MG2 PX X10",6,11,30,1},{"HAUTEUR CM",-30,0,60,5},{"RECUL CM",180,350,600,10}};
    std::array<int,Count> value{};
    VehicleLab::AtcDynamics red;
    Surface ground;
    bool active{},menu{},cockpit{},changed{},saveError{},latch{},armed{};
    int selected{};
    double carry{},phase{},time=1.4,steer{},orbit{},reverseWait{},repeat{};
    float elevation{},pitch{},roll{};
    Ride(){defaults();}
    void defaults(){for(int i=0;i<Count;i++)value[i]=dial[i].initial;}
    float gain(int i) const {return value[i]*.01f;}
    struct Contact {double x,z;};
    static Contact tire(double x,double z,double yaw,int wheel){
        double u=wheel==0?0:wheel==1?-.42:.42,v=wheel==0?-.6085:.6285;
        return {x+u*std::cos(yaw)-v*std::sin(yaw),z+u*std::sin(yaw)+v*std::cos(yaw)};
    }
    void support(float blend){
        float h[3];
        for(int i=0;i<3;i++){
            auto w=tire(red.x,-red.z,red.yaw,i);
            h[i]=ground.support(w.x,w.z)*gain(Relief);
        }
        float back=(h[1]+h[2])*.5f;
        elevation+=blend*((h[0]+back)*.5f-elevation);
        pitch+=blend*((h[0]-back)/1.237f-pitch);
        roll+=blend*((h[2]-h[1])/.84f-roll);
    }
    void tick(const Input& in){
        double dt=red.Tick;
        double gas=std::clamp((in.gas-.055)/.945,0.,1.),brake=std::clamp((in.lift-.055)/.945,0.,1.);
        steer+=(in.lx*.58/(1+.006*red.speed*red.speed)-steer)*.105;
        AtcGear gear=red.gear;
        if(brake>0&&gas==0&&red.speed<.05)reverseWait+=dt;else reverseWait=0;
        if(reverseWait>.38){
            gear=AtcGear::Reverse;gas=brake*.65;brake=0;
        }else if(red.speed<-.05){
            gear=AtcGear::Reverse;brake=gas;gas=0;
        }else{
            if(gear<AtcGear::First)gear=AtcGear::First;
            if(red.shiftClutch>.94){
                if(red.Rpm()>6450&&gear<AtcGear::Fourth)gear=AtcGear(int(gear)+1);
                else if(red.Rpm()<3000&&gear>AtcGear::First)gear=AtcGear(int(gear)-1);
            }
        }
        double x=red.x,z=-red.z,yaw=red.yaw;
        red.Step({steer,gas,brake,brake,gear},-1e7,1e7,-1e7,1e7);
        double distance=red.rearWheelDelta*red.radius;
        double turn=std::remainder(red.yaw-yaw,2*red.Pi);
        if(std::abs(distance)>1.e-7){
            int steps=int(std::ceil((std::abs(distance)+std::abs(turn)*.8)/.027));
            for(int j=1;j<=steps;j++){
                double f=double(j)/steps,a=yaw+turn*f;
                for(int i=0;i<3;i++){
                    auto w=tire(x+(red.x-x)*f,z+(-red.z-z)*f,a,i);
                    ground.stamp(w.x,w.z,a+(i?0:steer),phase+distance*f,i!=0);
                }
            }
            phase+=distance;changed=true;
        }
        support(.16f);
    }
    void controls(const Input& in,const Input& prev,double dt){
        if(!in.focus){armed=false;return;}
        if(in.y&&!prev.y){
            menu=!menu;latch=true;armed=false;repeat=.32;
        }
        if(menu){
            if(in.x&&!prev.x){defaults();changed=true;}
            float x=std::abs(in.rx)>std::abs(in.lx)?in.rx:in.lx;
            float y=std::abs(in.ry)>std::abs(in.ly)?in.ry:in.ly;
            if(std::max(std::abs(x),std::abs(y))<.22f)latch=false;
            else if(std::max(std::abs(x),std::abs(y))>.55f&&(!latch||(repeat-=dt)<=0)){
                repeat=latch?.16:.4;latch=true;
                if(std::abs(y)>std::abs(x))selected=(selected+Count+(y>0?-1:1))%Count;
                else{
                    auto d=dial[selected];int& v=value[selected];
                    v=std::clamp(v+(x>0?d.step:-d.step),d.low,d.high);changed=true;
                }
            }
            support(.16f);
        }else{
            if(in.a&&!prev.a){cockpit=!cockpit;orbit=0;changed=true;}
            if(in.b&&!prev.b)orbit=0;
            orbit=std::remainder(orbit+dt*in.rx*1.85,2*red.Pi);
            if(in.gas<.06&&in.lift<.06)armed=true;
            carry+=dt;
            while(carry>=red.Tick){tick(armed?in:Input{});carry-=red.Tick;}
        }
        for(auto key:ground.refresh)ground.rebuild(key);
        ground.refresh.clear();
        time+=dt*gain(Rate);
    }
    void pose(V& camera,Q& rig,bool behind) const {
        float a=float(red.yaw+orbit+(behind?red.Pi:0));
        rig=view(-a);
        float dy=gain(Height);
        camera=cockpit?view(float(-red.yaw)).turn({0,1.35f+dy,.46f})
                      :rig.turn({0,1.73f+dy,gain(Distance)});
    }
    void panel(Console& c,double gpuMs=-1) const {
        c.pixels.fill(0);
        c.rect(0,0,1080,252,Console::Dark);
        c.rect(0,0,8,252,Console::Gold);
        auto line=[&](int y,const std::string& text,unsigned ink,int size=3){c.text(30,y,text,ink,size);};
        line(14,saveError?"NACRE   ERREUR SAUVEGARDE":"NACRE   BIG RED   1985        B   MAREE",Console::Gold);
        if(gpuMs>=0){
            char ms[48];
            std::snprintf(ms,sizeof ms,"GPU %.1f MS",gpuMs);
            c.text(790,14,ms,Console::Lit,3);
        }
        static constexpr const char* palette[]={"OPALE","AMBRE","VIOLET"};
        static constexpr const char* style[]={"APLAT","ARGILE","MIROIR","MEMBRANE"};
        int v=value[selected];
        std::string s=selected==Palette?palette[v]:selected==Style?style[v]:std::to_string(v);
        line(56,std::to_string(selected+1)+" / "+std::to_string(Count)+"   "+dial[selected].name+"   "+s,Console::Cyan,4);
        auto d=dial[selected];
        c.rect(30,100,1020,6,Console::Line);
        c.rect(30,100,1020*(v-d.low)/(d.high-d.low),6,Console::Gold);
        line(126,"HAUT BAS   CHOIX       GAUCHE DROITE   REGLAGE",Console::Lit);
        line(166,"X   DEFAUTS     Y   REPRENDRE     A   VUE EN ROUTE",Console::Lit);
        line(206,"RT   GAZ     LT   FREIN PUIS RECUL     X   RETRO",Console::Cyan);
    }
};
}

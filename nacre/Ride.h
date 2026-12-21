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
    enum Dial {Palette,Style,Wave,Rate,Mirror,Depth,Veins,Glow,Relief,Scale,Error,Height,Distance,Shell,Grass,Canopy,Breeze,Count};
    struct Range {const char* name;int low,initial,high,step;};
    static constexpr Range dial[Count]={
        {"PALETTE",0,0,2,1},{"MATIERE",0,3,3,1},{"VAGUES",0,100,250,10},
        {"VITESSE DES ONDES",0,100,250,10},{"REFLET",0,100,200,10},{"REFRACTION",0,100,200,10},
        {"VEINES",0,100,250,10},{"LUEUR DES TRACES",0,100,250,10},{"RELIEF DES TRACES",0,100,200,10},
        {"RESOLUTION",60,100,100,5},{"MG2 PX X10",6,11,30,1},{"HAUTEUR CM",-30,0,60,5},{"RECUL CM",180,350,600,10},
        {"NACRE BIG RED",0,100,100,10},{"HERBES",0,100,200,10},
        {"FEUILLAGE",0,100,180,10},{"BRISE",0,100,250,10}};
    std::array<int,Count> value{};
    VehicleLab::AtcDynamics red;
    Surface ground;
    bool active{},menu{},cockpit{},changed{},saveError{},latch{},armed{};
    int selected{};
    double carry{},phase{},time=1.4,steer{},orbit{},reverseWait{},repeat{};
    float elevation{},pitch{},roll{};
    double altitude{};
    Terra chart()const{return {red.x,-red.z};}
    void travel(double dx,double dz){
        double z=-red.z;
        chart().move(red.x,z,red.yaw,dx,dz);
        red.z=-z;
    }
    void home(){
        red={};altitude=orbit=steer=phase=carry=0;armed=false;changed=true;support(1);
    }
    Ride(){defaults();support(1);}
    void defaults(){for(int i=0;i<Count;i++)value[i]=dial[i].initial;}
    float gain(int i) const {return value[i]*.01f;}
    struct Contact {double x,z;};
    static Contact tire(double x,double z,double yaw,int wheel){
        double u=wheel==0?0:wheel==1?-.42:.42,v=wheel==0?-.6085:.6285;
        return {x+u*std::cos(yaw)-v*std::sin(yaw),z+u*std::sin(yaw)+v*std::cos(yaw)};
    }
    void support(float blend){
        auto terrain=chart();
        float h[3];
        for(int i=0;i<3;i++){
            auto w=tire(0,0,red.yaw,i);
            auto uv=terrain.offset(w.x,w.z);
            h[i]=float(std::max(-.15,Terra::height(terrain.point(w.x,w.z))+ground.support(uv.x,uv.z)*gain(Relief)));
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
        auto terrain=chart();
        double floor=Terra::height(terrain.up);
        double water=std::max(0.,-floor);
        red.Step({steer,gas,brake,brake,gear},-1e7,1e7,-1e7,1e7,water);
        double dx=red.x-x,dz=-red.z-z;
        red.x=x;red.z=-z;
        double distance=red.rearWheelDelta*red.radius;
        double turn=std::remainder(red.yaw-yaw,2*red.Pi);
        if(std::abs(distance)>1.e-7){
            int steps=int(std::ceil((std::abs(distance)+std::abs(turn)*.8)/.027));
            for(int j=1;j<=steps;j++){
                double f=double(j)/steps,a=yaw+turn*f;
                for(int i=0;i<3;i++){
                    auto w=tire(dx*f,dz*f,a,i);
                    if(water>.26)continue;
                    auto uv=terrain.offset(w.x,w.z);
                    ground.stamp(uv.x,uv.z,a+(i?0:steer),phase+distance*f,i!=0,terrain);
                }
            }
            travel(dx,dz);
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
            if(in.bank>.52||in.grip>.52||altitude>0){
                double lift=std::clamp(double(in.grip-in.bank),-1.,1.);
                if(std::abs(lift)>.35)
                    altitude=std::clamp((altitude+3.)*std::exp(1.5*lift*dt)-3.,0.,4200.);
                red.speed=0;armed=false;orbit=0;carry=0;
                if(altitude>0){
                    double scale=(3.+altitude*.66)*dt;
                    red.yaw=std::remainder(red.yaw+in.rx*dt*1.4,2*red.Pi);
                    travel(scale*(in.lx*std::cos(red.yaw)+in.ly*std::sin(red.yaw)),
                           scale*(in.lx*std::sin(red.yaw)-in.ly*std::cos(red.yaw)));
                    if(in.b&&!prev.b)home();
                    changed=true;
                }
                support(1);
            }else{
                if(in.a&&!prev.a){cockpit=!cockpit;orbit=0;changed=true;}
                if(in.b&&!prev.b)orbit=0;
                orbit=std::remainder(orbit+dt*in.rx*1.85,2*red.Pi);
                if(in.gas<.06&&in.lift<.06)armed=true;
                carry+=dt;
                while(carry>=red.Tick){tick(armed?in:Input{});carry-=red.Tick;}
            }
        }
        for(auto key:ground.refresh)ground.rebuild(key);
        ground.refresh.clear();
        time+=dt*gain(Rate);
    }
    void pose(V& camera,Q& rig,bool behind) const {
        float a=float(red.yaw+orbit+(behind?red.Pi:0));
        rig=view(-a);
        float dy=gain(Height)+elevation;
        if(altitude>0){
            float blend=float(1.-std::exp(-altitude/12.));
            rig=view(-a,-1.5707963f*blend);
            camera=view(-a).turn({0,1.73f+dy+float(altitude),gain(Distance)*(1-blend)});
            return;
        }
        camera=cockpit?view(float(-red.yaw)).turn({0,1.35f+dy,.46f})
                      :rig.turn({0,1.73f+dy,gain(Distance)});
        // Keep the chase camera above the actual slope behind the axle.
        if(!cockpit)camera.y=std::max(camera.y,.72f+float(Terra::height(chart().point(camera.x,camera.z))));
    }
    void panel(Console& c,double gpuMs=-1) const {
        c.pixels.fill(0);
        c.rect(0,0,1080,252,Console::Dark);
        c.rect(0,0,8,252,Console::Gold);
        auto line=[&](int y,const std::string& text,unsigned ink,int size=3){c.text(30,y,text,ink,size);};
        line(14,saveError?"NACRE   ERREUR SAUVEGARDE":"TERRA   BIG RED   1985        B   ACCUEIL",Console::Gold);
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
        line(206,"GRIP D   MONTER    GRIP G   DESCENDRE    B VOL   LAC",Console::Cyan);
    }
};
}

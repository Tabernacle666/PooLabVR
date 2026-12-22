#pragma once
#include <memory>
#include "../rubin/Geometry.h"
namespace OASIS::Clockwork {
using namespace Maree;
struct Room {
    using Mesh=Rubin::Geometry;
    static constexpr size_t capacity=200000;
    Mesh mesh;
    std::unique_ptr<Rubin::Race> race;
    float t{},yaw{},vy{},age{},u{},flash{};
    V eye{0,1.6f,5},gun{},axis{0,0,-1},ball{},velocity{},caught{};
    int palette{},phase{},victim=-1,score{},life=5;
    bool mood{},snap{};
    struct Creature{V p;float delay;};
    Creature mob[10]{};
    V color()const{
        constexpr V colors[]={{1,.108f,.001f},{0,.95f,1},{.54f,.016f,1},{1,.003f,.032f}};
        return colors[palette];
    }
    Room(bool drive,bool combat):mood(combat){
        mesh.mesh.reserve(capacity);
        if(drive){
            race=std::make_unique<Rubin::Race>();
            race->options={100,1,1,0};race->menu=false;race->started=true;
        }
        for(int i=0;i<10;i++)spawn(i);
    }
    void spawn(int i){
        float a=i*2.4f+t;
        mob[i]={{10*sinf(a),1.f+(i%4)*1.3f,-6-9*cosf(a)},0};
    }
    static V deck(int i){return {float(i%3-1)*7,0,float(i/3-1)*7};}
    float height(int i)const{return .12f+(i==7?0:2.4f*(1+sinf(.85f*t+i*2)));}
    float floorAt(V p)const{
        for(int i=0;i<9;i++){
            V d=p-deck(i);if(d.x*d.x+d.z*d.z<10.24f)return height(i);
        }
        return 0;
    }
    void tick(const Input& in,const Input& prev,float dt){
        if(!in.focus)return;
        t+=dt;
        if(in.x&&!prev.x)palette=(palette+1)%4;
        if(race){
            auto& r=*race;
            if(in.a&&!prev.a)r.player.cruise=!r.player.cruise;
            r.clock=t;r.player.move(r.course,in,dt);r.ship=r.player;r.palette=palette;
            mesh.build(r);eye=mesh.camera;return;
        }
        if(fabsf(in.rx)<.3f)snap=false;
        if(!snap&&fabsf(in.rx)>.7f){yaw-=copysignf(.52f,in.rx);snap=true;}
        mesh.rig=view(yaw);
        auto stick=[](float a){return fabsf(a)>.22f?a:0.f;};
        eye=eye+mesh.rig.turn({stick(in.lx),0,-stick(in.ly)})*(dt*(mood?8:4));
        eye.x=std::clamp(eye.x,-12.f,12.f);eye.z=std::clamp(eye.z,-12.f,12.f);
        float h=1.6f+floorAt(eye);
        if(!mood)eye.y=std::clamp(eye.y+stick(in.ry)*dt*5,1.6f,16.f);
        else{
            if(in.a&&!prev.a&&eye.y<h+.25f)vy=13;
            vy-=23*dt;eye.y+=vy*dt;
            if(eye.y<h){eye.y=h;vy=0;}
        }
        axis=mesh.rig.turn(in.dir).unit();gun=eye+mesh.rig.turn(in.aim)+axis*.43f;
        if(!mood)return;
        flash=std::max(0.f,flash-dt);
        for(int i=0;i<10;i++){
            if(victim==i)continue;
            auto& e=mob[i];
            if(e.delay>0){if((e.delay-=dt)<=0)spawn(i);continue;}
            V d=eye-e.p;
            e.p=e.p+(d.unit()*(2.1f+.25f*(i%5))+V{cosf(t+i),sinf(3*t+i),0})*dt;
            e.p.y=std::max(e.p.y,floorAt(e.p)+.7f);
            if(d.len()<.78f){e.delay=2;flash=.28f;if(--life==0){life=5;score=0;eye={0,1.6f,5};}}
        }
        if(!phase&&in.trigger){phase=1;age=u=0;ball=gun;velocity=axis*32;}
        if(phase==1){
            V step=velocity*dt;float first=2;
            for(int i=0;i<10;i++)if(mob[i].delay<=0){
                V d=mob[i].p-ball;
                float s=std::clamp(dot(d,step)/std::max(.00001f,step.sq()),0.f,1.f);
                if((d-step*s).len()<1.07f&&s<first){victim=i;first=s;}
            }
            ball=ball+step;age+=dt;
            if(victim>=0||age>.65f){phase=2;caught=victim>=0?mob[victim].p:ball;}
        }
        if(phase==2){
            u=std::min(1.f,u+dt*(victim>=0?1.32f:3.f));
            float f=u*u*(2-u);ball=caught*(1-f)+gun*f+up*(.6f*sinf(u*3.14159f));
            if(u>=1){if(victim>=0){mob[victim].delay=2;score++;}phase=0;victim=-1;}
        }
    }
    void orb(V p,V size,float mat,float hue=0){
        auto at=[&](int i,int j){
            float a=i*tau/12,b=(j-3)*tau/12;
            return p+V{size.x*cosf(a)*cosf(b),size.y*sinf(b),size.z*sinf(a)*cosf(b)};
        };
        for(int i=0;i<12;i++)for(int j=0;j<6;j++)
            mesh.quad(at(i,j),at(i+1,j),at(i+1,j+1),at(i,j+1),mat,hue);
    }
    void gear(V p,float r,float angle,bool flat,int teeth,bool lateral=false){
        auto at=[&](int i,float s,float z){
            float a=angle+i*tau/(4*teeth),x=r*s*cosf(a),y=r*s*sinf(a);
            return p+(flat?V{x,z,y}:lateral?V{z,y,x}:V{x,y,z});
        };
        for(int i=0;i<4*teeth;i++){
            float a=i%4<2?1.055f:.945f,b=(i+1)%4<2?1.055f:.945f;
            float inner=flat||i%8<2?0:.68f;
            for(float z:{-.36f,0.f})
                mesh.quad(at(i,inner,z),at(i+1,inner,z),at(i+1,b,z),at(i,a,z),2,0);
            mesh.quad(at(i,a,0),at(i+1,b,0),at(i+1,b,-.36f),at(i,a,-.36f),i%4==0?3:1,0);
            for(float z:{.012f,-.372f})
                mesh.quad(at(i,.82f,z),at(i+1,.82f,z),at(i+1,.85f,z),at(i,.85f,z),3,0);
        }
    }
    void creature(V p,float s,float fold){
        float w=s*(1+.22f*fold),h=s*(1-.38f*fold);
        orb(p,{w*.51f,h*.66f,w*.44f},2);
        V front=(eye-p).unit(),side=cross(up,front).unit();
        for(float k:{-1.f,1.f}){
            orb(p+front*(w*.41f)+side*(k*w*.17f)+up*(h*.13f),{s*.105f,h*.06f,s*.095f},3);
            for(int j=0;j<3;j++){
                float a=j*2.1f+t*4;
                orb(p+side*(k*s*(.66f-.38f*fold)) + up*(h*(.4f-j*.45f+.15f*sinf(a))),
                    {s*.18f,h*.26f,s*.16f},1);
            }
        }
    }
    void build(){
        if(race)return;
        mesh.mesh.clear();
        mesh.quad({-70,0,-70},{70,0,-70},{70,0,70},{-70,0,70},2,0);
        for(int i=0;i<9;i++)gear(deck(i)+up*height(i),3.5f,(i%2?-.4f:.4f)*t+(i%2?tau/32:0),true,16);
        for(int k:{-1,1})for(int i=-2;i<=2;i++)for(int j=-1;j<=2;j++){
            bool odd=(i+j)%2!=0;
            gear({i*12.f,j*12.f+4,k*16.f},6,(odd?-.32f:.32f)*t+(odd?tau/24:0),false,12);
            if(abs(i)<2)gear({k*17.f,j*12.f+4,i*12.f},6,(odd?-.32f:.32f)*t+(odd?tau/24:0),false,12,true);
        }
        for(int i=-24;i<24;i++)for(int j=-24;j<24;j++){
            auto node=[](int x,int z){return V{x*.65f+.21f*sinf(x*71+z*17),.008f,z*.65f+.22f*cosf(z*23+x*31)};};
            V p=node(i,j);
            for(V q:{node(i+1,j),node(i,j+1)}){
                V d=cross(up,q-p).unit()*(.008f+.006f*sinf(i*j+t));
                mesh.face(p-d,p+d,q,3,0);
            }
        }
        if(!mood)return;
        for(int i=0;i<10;i++)if(i!=victim&&mob[i].delay<=0)creature(mob[i].p,1,0);
        V side=cross(axis,up).unit(),top=cross(side,axis);
        for(int i=0;i<9;i++){
            float r=.105f+.024f*cosf(i*1.6f);
            orb(gun-axis*(i*.042f),{r,r,r},i%3==0?3:2);
        }
        for(int i=0;i<6;i++){
            float a=t*3+i*tau/6;
            V d=side*cosf(a)+top*sinf(a);
            for(int j=0;j<5;j++){
                float r=.038f-j*.005f;
                orb(gun+d*(.13f+.028f*sinf(j)) +axis*(j*.038f),{r,r,r},j==4?3:1);
            }
        }
        for(int i=0;i<life;i++)orb(gun-axis*.22f+top*.15f+side*((i-2)*.035f),{.013f,.013f,.013f},3);
        if(phase){
            float r=victim<0?.28f*(1-u):.96f*(1-u);
            if(victim>=0){
                if(u<.59f)creature(ball,r,u/.59f);
                else for(int i=0;i<27;i++){
                    float a=i*2.4f+u*16,f=std::min(1.f,(u-.59f)*12);
                    V p=ball+V{cosf(a)*.6f,sinf(i*7+u*9)*.28f-(u-.59f),sinf(a)*.58f}*(r*f);
                    orb(p,{r*.09f,r*(.11f+.09f*f),r*.09f},3);
                }
            }
            orb(ball,{r,r,r},6);
        }
        if(mesh.mesh.size()>capacity)throw std::runtime_error("Clockwork mesh capacity");
    }
};
}

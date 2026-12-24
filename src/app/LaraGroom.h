#pragma once
#include "SocialGroom.h"
#include "LaraPhysics.h"
#include <cstring>
namespace OASIS::Social::Review {
struct Groom {
    struct Short {Vec p;unsigned char bone[4],weight[4];};
    struct Node {Vec rest,now,old;};
    std::vector<Vec> paths;
    std::vector<Node> points;
    std::vector<Short> eyebrows,pits;
    std::vector<SocialGroom::Point> out;
    Vec last{0,0,0};
    struct Plait { Vec now[25],old[25]; };
    Plait plaits[2];
    float previousStep=0;
    bool fresh=true;
    void reset(){
        fresh=true;paths.clear();eyebrows.clear();pits.clear();points.clear();
        std::lock_guard lock(SocialGroom::mutex);SocialGroom::packet.clear();SocialGroom::active.store(false);
    }
    bool read(unsigned rgb,unsigned n,const unsigned char* data,const unsigned char* weights){
        auto vertex=[&](unsigned k){
            int16_t v[3];std::memcpy(v,data+9*k,6);
            return Vec(v[0],v[1],v[2])*(metric/16000.f);
        };
        auto center=[&](unsigned k){return (vertex(k)+vertex(k+1)+vertex(k+2))/3.f;};
        if(rgb==0x502c1a&&(n==2250||n==3540)){
            auto& a=n==2250?eyebrows:pits;
            for(unsigned k=0;k<n;k+=3){
                Short b{};b.p=center(k);
                std::memcpy(b.bone,weights+8*k,4);std::memcpy(b.weight,weights+8*k+4,4);
                a.push_back(b);
            }
            return true;
        }
        if(n==34428||n==14478){
            for(unsigned k=0;k<n;k+=3)paths.push_back(center(k));
            return true;
        }
        return (rgb==0x44271c&&(n==54388||n==1216))||(rgb==0x74432c&&n==8736)||(rgb==0x301911&&n==5040);
    }
    void build(){
        using namespace SocialGroom;
        if(paths.size()!=1033*38||eyebrows.size()!=brows*5||pits.size()!=axilla*5)
            throw AssetImportError("Lara groom source count mismatch");
        unsigned seed=23461;
        auto randf=[&](){seed=1664525u*seed+1013904223u;return float(seed>>8)/16777216.f-.5f;};
        auto put=[&](Vec v){points.push_back({v,v,v});};
        for(unsigned i=0;i<guides;i++){
            auto p=paths.data()+38*((i*397)%1033);
            float side=p[19].x()>0?1.f:-1.f;
            float a=randf()*6.28f,amp=.004f+randf()*.005f;
            Vec offset(randf()*.012f,randf()*.009f,randf()*.01f);
            // Distribute the lock around the braid axis instead of a pinched point.
            float angle=2.39996323f*i;
            float radius=std::sqrt(randf()+.5f)*.0125f;
            Vec bundle(radius*std::cos(angle),0,radius*std::sin(angle));
            bool braid=i>=guides-longGuides;
            const bool loose=!braid&&i%5==0;
            Vec tie=metric*Vec(.055f*side,1.627f,.051f);
            for(int j=0;j<=16;j++){
                float u=j/16.f,t=37*u;int k=std::min(36,int(t));
                Vec v=p[k].lerp(p[k+1],t-k);
                Vec normal=(v-metric*Vec(0,1.683f,-.05f)).normalized();
                v+=offset+normal*(amp*std::sin(17*u+a)*std::sin(3.141593f*u));
                float crown=std::sin(3.141593f*u);
                v+=normal*(crown*(.0035f+.002f*std::sin(a+12*u)));
                // Sweep over the ear instead of forming a wide loop around it.
                float sweep=std::clamp((u-.26f)/.39f,0.f,1.f);
                float lateral=std::min(std::abs(v.x()),metric*(.103f+.003f*std::sin(a)));
                v.setX(v.x()*(1-sweep)+side*lateral*sweep);
                if(loose&&j>8){
                    float tFall=(j-8)/8.f;
                    Vec from=points[points.size()-(j-8)].rest;
                    Vec tip=metric*Vec(side*(.096f+.009f*std::sin(a)),1.50f+.042f*std::cos(a),-.052f+.042f*std::sin(a));
                    v=from.lerp(tip,tFall)+Vec(.005f*std::sin(6*tFall+a),0,.009f*side)*std::sin(3.141593f*tFall);
                    put(v);
                    continue;
                }
                float gather=std::clamp((u-.72f)/.28f,0.f,1.f);
                v=v.lerp(tie+bundle,gather*gather*(3.f-2.f*gather));
                put(v);
            }
            if(braid){
                float phase=(i%3)*2.0943951f+randf()*.45f;
                for(int j=1;j<=24;j++){
                    float u=j/24.f,theta=phase+u*24.f;
                    Vec v=metric*Vec(side*(.052f+.05f*u+.009f*std::sin(theta)),1.627f-.436f*u,
                         .051f+.061f*std::min(1.f,4*u)+.007f*std::sin(2*theta));
                    put(v+bundle*(1.f-.64f*u)+offset*.35f);
                }
            }
        }
        if(points.size()!=guidePoints)throw AssetImportError("Hair guide topology mismatch");
        out.resize(nodes);
    }
    void update(Vec root,const Tr* delta,float dt,const Grip* hands){
        using namespace SocialGroom;
        if(points.empty())return;
        const Vec head=delta[3]*(root+metric*Vec(0,1.688f,-.048f));
        bool snap=fresh||(head-last).length2()>.0625f;
        if(dt<=0&&!fresh)return;
        last=head;fresh=false;
        const Tr frame=delta[3]*at(root+metric*Vec(0,1.688f,-.048f));
        const Tr inverse=frame.inverse();
        auto store=[&](unsigned i,Vec p,float r){
            Vec local=inverse*p;out[i]={local.x(),local.y(),local.z(),r};
        };
        unsigned idx=0;
        float step=std::clamp(dt,.001f,.025f);
        auto project=[](Vec& p,Vec c,float r){
            Vec v=p-c;float d=v.length2();
            if(d<r*r&&d>1.e-12f)p=c+v*(r/std::sqrt(d));
        };
        const Vec shoulderL=delta[7]*(root+anchors[0][7]),shoulderR=delta[13]*(root+anchors[0][13]);
        const Vec elbowL=delta[8]*(root+anchors[0][8]),elbowR=delta[14]*(root+anchors[0][14]);
        const Vec neck=delta[1]*(root+metric*Vec(0,1.48f,-.035f));
        const Vec back=delta[1]*(root+metric*Vec(0,1.30f,-.023f));
        auto capsule=[&](Vec& p,Vec a,Vec b,float radius){
            const Vec d=b-a;
            Vec c=a+d*std::clamp((p-a).dot(d)/std::max(1.e-8f,d.length2()),0.f,1.f);
            if((p-c).length2()<1.e-12f)p=c+Vec(0,0,radius);
            else project(p,c,radius);
        };
        auto contact=[&](Vec& x,float pad){
            capsule(x,neck,back,.092f+pad);
            capsule(x,neck,shoulderL,.065f+pad);
            capsule(x,neck,shoulderR,.065f+pad);
            capsule(x,shoulderL,elbowL,.059f+pad);
            capsule(x,shoulderR,elbowR,.059f+pad);
            capsule(x,neck,head,.051f+pad);
            project(x,head,.082f+pad);
            project(x,hands[0].p,.047f+pad);
            project(x,hands[1].p,.047f+pad);
        };
        // One flexible centreline per braid. Only the ties follow the skull rigidly.
        Vec restAxis[2][25];
        btQuaternion spin[2][25];
        const int steps=std::clamp(int(std::ceil(dt*120.f)),1,8);
        const float h=std::clamp(dt/steps,.001f,1.f/90.f);
        for(int b=0;b<2;b++){
            auto& chain=plaits[b];
            const float sign=b?1.f:-1.f;
            float lengths[25]{};
            for(int j=0;j<=24;j++){
                float u=j/24.f;
                restAxis[b][j]=metric*Vec(sign*(.055f+.047f*u),1.627f-.436f*u,.051f+.061f*std::min(1.f,4*u));
                if(j)lengths[j]=(restAxis[b][j]-restAxis[b][j-1]).length();
                if(snap)chain.now[j]=chain.old[j]=delta[3]*(root+restAxis[b][j]);
            }
            const Vec start=chain.now[0],tie=delta[3]*(root+restAxis[b][0]);
            for(int sub=0;sub<steps;sub++){
                chain.now[0]=start.lerp(tie,float(sub+1)/steps);
                float damping=std::exp(-3.8f*h);
                if(!sub&&previousStep>0)damping*=h/previousStep;
                for(int j=1;j<=24;j++){
                    Vec& x=chain.now[j];
                    Vec velocity=(x-chain.old[j])*damping;
                    if(velocity.length2()>36*h*h)velocity=velocity.normalized()*(6*h);
                    chain.old[j]=x;
                    x+=velocity+Vec(0,-9.81f*h*h,0);
                }
                for(int it=0;it<10;it++){
                    for(int j=1;j<24;j++){
                        Vec mid=(chain.now[j-1]+chain.now[j+1])*.5f;
                        chain.now[j]+=(mid-chain.now[j])*.07f;
                    }
                    for(int j=1;j<=24;j++){
                        Vec d=chain.now[j]-chain.now[j-1];
                        float len=d.length();
                        if(len>.00001f){
                            Vec correction=d*((len-lengths[j])/len);
                            if(j>1)chain.now[j-1]+=correction*.5f;
                            chain.now[j]-=correction*(j==1?1.f:.5f);
                        }
                        contact(chain.now[j],.027f-.011f*(j/24.f));
                    }
                }
            }
            // Parallel transport the woven cross section as the chain swings.
            btQuaternion q=delta[3].getRotation();
            for(int j=1;j<=24;j++){
                Vec d=chain.now[j]-chain.now[j-1];
                if(d.length2()>1.e-10f){
                    Vec from=quatRotate(q,(restAxis[b][j]-restAxis[b][j-1]).normalized());
                    q=(shortestArcQuat(from,d.normalized())*q).normalized();
                }
                spin[b][j]=q;
            }
        }
        previousStep=h;
        for(unsigned i=0;i<guides;i++){
            unsigned len=i<guides-longGuides?16:40;
            const bool loose=len==16&&i%5==0;
            Vec prev(0,0,0);
            for(unsigned j=0;j<=len;j++,idx++){
                auto& p=points[idx];Vec target=delta[3]*(root+p.rest);
                if(j>16){
                    int b=points[idx-(j-16)].rest.x()>0?1:0;
                    int k=int(j)-16;
                    Vec center=plaits[b].now[k];
                    p.now=center+quatRotate(spin[b][k],p.rest-restAxis[b][k]);
                    p.old=p.now;
                    store(idx,p.now,.000047f);
                    continue;
                }
                if(loose&&j>8){
                    // Keep the temple anchored. Blend the tail toward world gravity.
                    Vec origin=delta[3]*(root+points[idx-(j-8)].rest);
                    float fraction=(j-8)/8.f;
                    Vec down=origin-Vec(0,(target-origin).length(),0);
                    target=target.lerp(down,.78f*fraction);
                }
                if(snap||j==0||(!loose&&j==16))p.now=p.old=target;
                else{
                    Vec v=(p.now-p.old)*std::exp(-14.f*step);p.old=p.now;
                    float stiffness=loose&&j>8?110.f:1100.f;
                    p.now+=(v+Vec(0,-9.81f*step*step,0)+(target-p.now)*(stiffness*step*step))/(1+stiffness*step*step);
                    Vec link=p.now-points[idx-1].now;
                    float size=link.length();
                    if(size>.00001f)p.now-=link*((size-(target-prev).length())*.87f/size);
                    project(p.now,head,.068f);
                }
                if(!loose&&j>=12&&j<16){
                    project(p.now,shoulderL,.059f);project(p.now,shoulderR,.059f);
                    project(p.now,hands[0].p,.047f);project(p.now,hands[1].p,.047f);
                }
                if(loose&&j>8){
                    Vec before=p.now;
                    contact(p.now,.009f);
                    p.old+=p.now-before;
                }
                store(idx,p.now,.000047f);prev=target;
            }
        }
        for(auto list:{&eyebrows,&pits})for(auto& s:*list){
            Vec p(0,0,0);float total=0;
            for(int j=0;j<4;j++)if(s.weight[j]){
                p+=delta[s.bone[j]]*(root+s.p)*s.weight[j];total+=s.weight[j];
            }
            store(idx++,p/std::max(1.f,total),list==&eyebrows?.000095f:.000057f);
        }
        std::lock_guard lock(SocialGroom::mutex);
        for(int r=0;r<3;r++){
            for(int c=0;c<3;c++)SocialGroom::headFrame[4*r+c]=frame.getBasis()[r][c];
            SocialGroom::headFrame[4*r+3]=frame.getOrigin()[r];
        }
        SocialGroom::packet=out;SocialGroom::active.store(true,std::memory_order_release);
    }
};
inline Groom groom;
}

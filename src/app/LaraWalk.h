#pragma once
#include <Xinput.h>
#include "LaraPhysics.h"

namespace OASIS::Social::Review {
struct Walk {
    Vec location{0,0,0},velocity{0,0,0};
    float heading=0,look=0,tilt=0,stride=0,weight=0;
    int stance=3; // prone, all fours, stealth, standing
    float level=3,hold=0,pause=0,toes=0;
    int edge=0;
    void posture(float y,float dt){
        int sign=y>.965f?1:y<-.965f?-1:0;
        if(std::abs(y)<.84f||edge*y<0){edge=0;hold=0;}
        if(sign)edge=sign;
        pause=std::max(0.f,pause-dt);
        level+=std::clamp(float(stance)-level,-dt*2.6f,dt*2.6f);
        if(edge&&pause==0&&std::abs(level-stance)<.001f){
            hold+=dt;
            if(hold>.34f){
                int desired=std::clamp(stance+edge,0,3);
                if(desired!=stance){stance=desired;hold=0;pause=.56f;}
            }
        }
        toes+=((stance==3&&edge==1&&hold>.34f?1.f:0.f)-toes)*(1-std::exp(-9.f*dt));
    }
    static float smooth(float x){x=std::clamp(x,0.f,1.f);return x*x*(3-2*x);}
    static float axis(int raw){
        const float x=std::clamp(float(raw)/32767.f,-1.f,1.f);
        return std::copysign(std::max(0.f,std::abs(x)-.17f)/.83f,x);
    }
    void animate(const XINPUT_GAMEPAD& pad,float dt,Tr* d){
        const float gain=1-std::exp(-11.f*dt);
        const float steer=axis(pad.sThumbRX);
        look+=gain*(-steer*.57f-look);
        float vertical=axis(pad.sThumbRY);
        posture(vertical,dt);
        tilt+=gain*(std::clamp(vertical* .82f,-.7854f,.7854f)-tilt);
        float low=1-smooth(level-1),prone=1-smooth(level);
        float crouch=1-smooth(level-2);
        heading=std::remainder(heading-1.72f*dt*steer,6.2831853f);
        Vec input(axis(pad.sThumbLX),0,-axis(pad.sThumbLY));
        input/=std::max(1.f,input.length());
        input.setX(input.x()*.79f);
        input.setZ(input.z()*(input.z()<0?1.14f:.72f));
        input*=1-.31f*crouch-.26f*low-.16f*prone-.25f*toes;
        velocity+=(input-velocity)*gain;
        const btQuaternion facing(Vec(0,1,0),heading);
        location+=quatRotate(facing,velocity)*dt;
        const float speed=velocity.length();
        weight+=gain*(std::min(1.f,speed*3.f+std::abs(steer)*.32f)-weight);
        const float rate=.63f+.25f*speed;
        stride=std::fmod(stride+dt*rate,1.f);
        const float sway=weight*std::sin(stride*6.2831853f);
        const Vec root=base(0);
        auto pivot=[&](int k){return root+anchors[0][k];};
        auto turn=[&](int k,Vec axis,float angle){return at(pivot(k))*Tr(btQuaternion(axis,angle))*at(-pivot(k));};
        const Vec pelvis(.018f*sway,-weight*(.027f+.016f*std::cos(stride*12.56637f))-.207f*crouch+.075f*toes,0);
        d[0]=at(root+location)*Tr(facing)*at(pelvis-root)*turn(0,{0,0,1},.031f*sway)*turn(0,{0,1,0},.084f*sway);
        d[1]=d[0]*turn(1,{1,0,0},-.40f*crouch)*turn(1,{0,1,0},-.155f*sway)*turn(1,{0,0,1},-.064f*sway);
        d[2]=d[1]*turn(2,{0,1,0},look*.34f)*turn(2,{1,0,0},tilt*.32f+.14f*crouch);
        d[3]=d[2]*turn(3,{0,1,0},look*.66f)*turn(3,{1,0,0},tilt*.68f+.13f*crouch);
        for(int side=0;side<2;side++){
            int leg=4+side*6,arm=leg+3;
            float sign=side?1.f:-1.f;
            const float phase=std::fmod(stride+.5f*side,1.f);
            float swing=std::max(0.f,(phase-.5f)*2);
            float along=phase<.5f?.25f-phase:-.25f+.5f*swing*swing*(3-2*swing);
            Vec foot=pivot(leg+2)-root+velocity*(along/rate);
            foot.setY(foot.y()+.075f*toes+weight*.064f*std::pow(std::sin(swing*3.14159265f),2.f));
            foot.setX(foot.x()-sign*(.032f+.009f*weight));
            Vec hip=d[0]*pivot(leg);
            Vec line=root+location+quatRotate(facing,foot)-hip;
            float upper=(pivot(leg+1)-pivot(leg)).length(),lower=(pivot(leg+2)-pivot(leg+1)).length();
            float length=std::clamp(line.length(),.15f,upper+lower-.0001f);
            Vec dir=line.normalized(),pole=quatRotate(facing,Vec(.045f*sign,0,-1));
            pole=(pole-dir*dir.dot(pole)).normalized();
            float mid=(upper*upper-lower*lower+length*length)/(2*length);
            Vec knee=hip+dir*mid+pole*std::sqrt(std::max(0.f,upper*upper-mid*mid));
            Vec ankle=hip+dir*length;
            auto align=[&](int k,Vec a,Vec b){
                Vec rest=quatRotate(facing,(pivot(k+1)-pivot(k)).normalized());
                return at(a)*Tr(shortestArcQuat(rest,(b-a).normalized())*facing)*at(-pivot(k));
            };
            d[leg]=align(leg,hip,knee);d[leg+1]=align(leg+1,knee,ankle);
            d[leg+2]=at(ankle)*Tr(facing*btQuaternion(Vec(1,0,0),-.55f*toes))*at(-pivot(leg+2));
            d[arm]=d[1]*turn(arm,{0,0,1},-.055f*sign)*turn(arm,{1,0,0},-.066f+along*velocity.z()*.83f);
            d[arm+1]=d[arm]*turn(arm+1,{1,0,0},-.225f+.065f*weight);
            d[arm+2]=d[arm+1]*turn(arm+2,{0,1,0},sign*.15f);
        }
        if(low>0){
            // Floor-relative targets, followed by forward reconstruction to keep bone lengths.
            Vec up(0,1,0),right(1,0,0);
            Vec ground=root+location+Vec(0,.16f-root.y(),0);
            float y=.411f-.264f*prone;
            Vec centre=ground+quatRotate(facing,Vec(.023f*sway,y,.03f));
            btQuaternion q[countBones];
            q[0]=facing*btQuaternion(right,-1.22f-.30f*prone);
            q[1]=facing*btQuaternion(right,-1.40f-.024f*prone);
            q[2]=q[1]*btQuaternion(right,.45f+.33f*tilt)*btQuaternion(up,.4f*look);
            q[3]=q[2]*btQuaternion(right,.43f+.52f*tilt)*btQuaternion(up,.6f*look);
            for(int side=0;side<2;side++){
                int leg=4+6*side,arm=leg+3;
                float sign=side?1.f:-1.f;
                float ph=6.2831853f*stride+side*3.14159265f;
                Vec drive=velocity*std::cos(ph)*.24f;
                auto orient=[&](int i,Vec direction){
                    return facing*shortestArcQuat((pivot(i+1)-pivot(i)).normalized(),direction.normalized());
                };
                Vec thigh=Vec(.055f*sign,-.36f+.30f*prone,.019f+.345f*prone)+drive;
                Vec shin=Vec(.014f*sign,-.019f,.405f);
                q[leg]=orient(leg,thigh);
                q[leg+1]=orient(leg+1,shin);
                q[leg+2]=facing*btQuaternion(right,-2.81f);
                // Opposite arm and knee advance together. Elbows stay outboard.
                Vec upper(.055f*sign,-.222f+.08f*prone,.045f-.20f*prone);
                Vec lower(-.031f*sign,-.196f+.132f*prone,-.076f-.13f*prone);
                float lift=std::max(0.f,std::sin(ph))*weight;
                upper-=drive*.55f;lower-=drive*.45f;
                lower.setZ(lower.z()-.075f*lift);
                q[arm]=orient(arm,upper);q[arm+1]=orient(arm+1,lower);
                q[arm+2]=facing*btQuaternion(right,1.035f);
            }
            for(int k=0;k<16;k++){
                auto rot=d[k].getRotation().slerp(q[k],low).normalized();
                Vec anchor=pivot(k);
                Vec point=k?d[parent[k]]*anchor:(d[0]*anchor).lerp(centre,low);
                d[k]=at(point)*Tr(rot)*at(-anchor);
            }
        }
        for(int k=16;k<21;k++)d[k]=d[k==16?3:k-1]*turn(k,{0,0,1},.028f*weight*std::sin(6.2831853f*stride-.48f*(k-16)));
    }
};
}

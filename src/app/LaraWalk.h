#pragma once
#include <Xinput.h>
#include "LaraPhysics.h"

namespace OASIS::Social::Review {
struct Walk {
    Vec location{0,0,0},velocity{0,0,0};
    float heading=0,look=0,tilt=0,stride=0,weight=0;
    static float axis(int raw){
        const float x=std::clamp(float(raw)/32767.f,-1.f,1.f);
        return std::copysign(std::max(0.f,std::abs(x)-.17f)/.83f,x);
    }
    void animate(const XINPUT_GAMEPAD& pad,float dt,Tr* d){
        const float gain=1-std::exp(-11.f*dt);
        const float steer=axis(pad.sThumbRX);
        look+=gain*(-steer*.57f-look);
        tilt+=gain*(axis(pad.sThumbRY)*.41f-tilt);
        heading=std::remainder(heading-1.72f*dt*steer,6.2831853f);
        Vec input(axis(pad.sThumbLX),0,-axis(pad.sThumbLY));
        input/=std::max(1.f,input.length());
        input.setX(input.x()*.79f);
        input.setZ(input.z()*(input.z()<0?1.14f:.72f));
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
        const Vec pelvis(.024f*sway,-weight*(.034f+.019f*std::cos(stride*12.56637f)),0);
        d[0]=at(root+location)*Tr(facing)*at(pelvis-root)*turn(0,{0,0,1},.045f*sway)*turn(0,{0,1,0},.084f*sway);
        d[1]=d[0]*turn(1,{0,1,0},-.155f*sway)*turn(1,{0,0,1},-.064f*sway);
        d[2]=d[1]*turn(2,{0,1,0},look*.34f)*turn(2,{1,0,0},tilt*.32f);
        d[3]=d[2]*turn(3,{0,1,0},look*.66f)*turn(3,{1,0,0},tilt*.68f);
        for(int side=0;side<2;side++){
            int leg=4+side*6,arm=leg+3;
            float sign=side?1.f:-1.f;
            const float phase=std::fmod(stride+.5f*side,1.f);
            float swing=std::max(0.f,(phase-.5f)*2);
            float along=phase<.5f?.25f-phase:-.25f+.5f*swing*swing*(3-2*swing);
            Vec foot=pivot(leg+2)-root+velocity*(along/rate);
            foot.setY(foot.y()+weight*.064f*std::pow(std::sin(swing*3.14159265f),2.f));
            foot.setX(foot.x()-sign*.021f*weight);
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
            d[leg+2]=at(ankle)*Tr(facing)*at(-pivot(leg+2));
            d[arm]=d[1]*turn(arm,{0,0,1},-.042f*sign)*turn(arm,{1,0,0},along*velocity.z()*.83f);
            d[arm+1]=d[arm]*turn(arm+1,{1,0,0},.08f+.046f*weight);
            d[arm+2]=d[arm+1]*turn(arm+2,{0,1,0},sign*.15f);
        }
        for(int k=16;k<21;k++)d[k]=d[k==16?3:k-1]*turn(k,{0,0,1},.028f*weight*std::sin(6.2831853f*stride-.48f*(k-16)));
    }
};
}

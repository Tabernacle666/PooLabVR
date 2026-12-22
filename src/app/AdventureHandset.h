#pragma once
#include "AdventureControls.h"

namespace OASIS::VehicleLab {
// All positions stay in cab space, before the planetary transform.
struct AdventureHandset {
    static constexpr int turns=22;
    static constexpr auto clip=AdventureCab::dock;
    static constexpr Pose home{{float(clip.x),float(clip.y),float(clip.z)}};
    Pose pose=home,from=home,reference{},hand{},head{};
    XMFLOAT3 tip{};
    CbTarget sound{};
    float progress=1.f,duration=.3f,button{};
    bool carried{},sampled{},wired{};

    void Antenna(XMFLOAT3 end,float dt){
        const float speed=sampled&&dt>0.f?Length(Sub(end,tip))/dt:0.f;
        sound.whip+=(speed-sound.whip)*(1.f-std::exp(-28.f*dt));
        sampled=true;tip=end;
    }

    bool Step(const AdventureControls& controls,float dt){
        const bool grab=controls.held[1]==AdventureControls::Handset;
        const bool moving=!wired||grab||carried||progress<1.f;
        if(grab!=carried){
            carried=grab;from=pose;progress=0.f;
            duration=.21f+std::min(.29f,.34f*Length(Sub(from.p,home.p)));
            reference=hand;reference.p={};
        }
        if(grab){
            // Keep the original palm-to-shell orientation through pickup.
            Pose wrist=hand;wrist.p={};
            auto goal=FromMatrix(XMMatrixInverse(nullptr,Matrix(reference))*Matrix(wrist));
            goal.p=TransformPoint({0,.019f,0},Matrix(goal));
            goal.p=Add(goal.p,hand.p);
            progress=float(controls.travel[1]);
            const float u=progress*progress*(3.f-2.f*progress);
            if(progress<1.f){
                pose=Blend(from,goal,u);
                pose.p.z-=.048f*4.f*u*(1.f-u);
            }else pose=Blend(pose,goal,1.f-std::exp(-52.f*dt));
        }else if(progress<1.f){
            progress=std::min(1.f,progress+dt/duration);
            const float u=progress*progress*(3.f-2.f*progress);
            pose=Blend(from,home,u);
            // Approach from the driver side, then seat the clip in the last 12 mm.
            const float arc=4.f*u*(1.f-u);
            pose.p.y+=.064f*arc;
            pose.p.z-=.114f*arc;
            if(progress>.86f)pose.p.z+=.012f*std::sin((progress-.86f)*22.44f);
            if(progress>=1.f)pose=home;
        }
        button+=(float(controls.transmitting)-button)*std::min(1.f,dt*38.f);
        sound.mode=grab?(controls.transmitting?CbTarget::Keyed:CbTarget::Listen):CbTarget::Off;
        if(grab){
            const auto ear=TransformPoint({0,.018f,-.025f},Matrix(pose)*XMMatrixInverse(nullptr,Matrix(head)));
            sound.x=ear.x;sound.y=ear.y;sound.z=ear.z;
        }
        return moving;
    }

    // Resample a hanging quadratic by arc length. Adjacent turns share
    // endpoints and transport the transverse axes around the lower bend.
    template<class Place> void Wire(Place place){
        const XMFLOAT3 start{.166f,1.0085f,.1847f};
        const auto end=TransformPoint({0,-.080f,0},Matrix(pose));
        const auto span=Sub(end,start);
        const float slack=std::clamp(1.f-Length(span),0.f,1.f);
        const XMFLOAT3 sag{.076f*slack,-.06f-.194f*slack,-.042f-.044f*slack};
        constexpr int steps=turns*3;
        XMFLOAT3 path[steps+1]{start};
        float distance[steps+1]{};
        for(int i=1;i<=steps;++i){
            const float t=float(i)/steps;
            path[i]=Add(Add(start,Scale(span,t)),Scale(sag,4.f*t*(1.f-t)));
            distance[i]=distance[i-1]+Length(Sub(path[i],path[i-1]));
        }
        const float radius=std::clamp(1.18f-.27f*distance[steps],.74f,1.f);
        XMFLOAT3 p=start,x{1,0,0};
        int k=1;
        for(int i=0;i<turns;++i){
            const float s=distance[steps]*(float(i+1)/turns);
            while(k<steps&&distance[k]<s)++k;
            const float u=(s-distance[k-1])/std::max(.000001f,distance[k]-distance[k-1]);
            const auto q=Add(path[k-1],Scale(Sub(path[k],path[k-1]),u));
            const auto step=Sub(q,p);
            const auto z=Length(step)>.0001f?Unit(step):XMFLOAT3{0,1,0};
            if(std::abs(Dot(x,z))>.997f)x=std::abs(z.x)<.8f?XMFLOAT3{1,0,0}:XMFLOAT3{0,1,0};
            x=Unit(Sub(x,Scale(z,Dot(x,z))));
            const auto a=XMLoadFloat3(&x),c=XMLoadFloat3(&z);
            place(i,p,XMMATRIX(a,XMVector3Cross(c,a),c,XMVectorSet(0,0,0,1)),
                  XMFLOAT3{radius,radius,std::max(.005f,Length(step)/.04f)});
            p=q;
        }
        wired=true;
    }
};
}

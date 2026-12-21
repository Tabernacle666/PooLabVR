#pragma once
#include "GtRadioControls.h"
#include "G27Cab.h"
#include "VehicleRiderCamera.h"

namespace OASIS::VehicleLab {
struct GtRadioCab {
    using C=GtGesture;
    C control;
    XMFLOAT4 previous{0,0,0,1};
    unsigned pattern[5]{},knob{},mark{},power{},stick{},brake{},handle{},amber{},hub{};
    bool virtualBox=true;
    // Asset Z is mirrored relative to the driver's forward axis.
    void AddParts(SceneData& scene,unsigned root){
        auto finish=[&](XMFLOAT4 color,float metal){
            const auto id=G27::Material(scene,false);
            scene.materials[id].colorRoughness=color;
            scene.materials[id].emissionMetallic.w=metal;
            return id;
        };
        const auto rubber=G27::Material(scene,false);
        const auto steel=finish({.44f,.41f,.35f,.29f},.88f);
        const auto trim=finish({.205f,.094f,.044f,.46f},.08f);
        amber=G27::Material(scene,true);
        auto add=[&](unsigned mat,XMFLOAT3 size,XMFLOAT3 pos,unsigned mesh=Invalid){
            const auto id=G27::Part(scene,root,mat,size,false,mesh);
            scene.nodes[id].pose.p=pos;
            return id;
        };
        add(trim,{.255f,.137f,.64f},{0,.302f,.086f});
        add(rubber,{.196f,.013f,.21f},{-.030f,.375f,-.012f});
        const XMFLOAT2 boot[]={{0,-.5f},{.48f,-.5f},{.50f,-.38f},{.37f,-.27f},
            {.44f,-.18f},{.45f,-.10f},{.32f,0},{.38f,.10f},{.38f,.19f},
            {.27f,.26f},{.31f,.34f},{.30f,.41f},{.15f,.50f},{0,.50f}};
        const XMFLOAT2 grip[]={{0,-.5f},{.32f,-.5f},{.385f,-.46f},{.45f,-.38f},
            {.485f,-.25f},{.5f,-.09f},{.49f,.12f},{.43f,.24f},{.30f,.4f},{.21f,.49f},{0,.5f}};
        const XMFLOAT2 cylinder[]={{0,-.5f},{.43f,-.5f},{.5f,-.46f},{.5f,.46f},{.43f,.5f},{0,.5f}};
        const auto gaiter=add(rubber,{.134f,.172f,.065f},{-.058f,.409f,-.012f},AppendTurnedPart(scene,boot));
        XMStoreFloat4(&scene.nodes[gaiter].pose.q,XMQuaternionRotationRollPitchYaw(-XM_PIDIV2,0,0));
        stick=add(steel,{.018f,.018f,.161f},{},AppendTurnedPart(scene,cylinder));
        handle=add(rubber,{.063f,.063f,.066f},{},AppendTurnedPart(scene,grip));
        XMStoreFloat4(&scene.nodes[handle].pose.q,XMQuaternionRotationRollPitchYaw(XM_PIDIV2,0,0));
        for(int i=0;i<5;++i)
            pattern[i]=add(steel,i==0?XMFLOAT3{.029f,.001f,.0015f}:
                XMFLOAT3{.0015f,.001f,i==1?.010f:.020f},{});
        brake=add(rubber,{.037f,.037f,.215f},{},AppendTurnedPart(scene,cylinder,.019f));
        add(steel,{.044f,.078f,.048f},{.068f,.410f,.288f});
        // Recessed radio below the instrument binnacle, left of the CRT.
        add(rubber,{.091f,.095f,.083f},{-.117f,.638f,-.284f});
        add(steel,{.068f,.068f,.008f},{-.117f,.638f,-.242f},AppendTurnedPart(scene,cylinder));
        knob=add(rubber,{.059f,.059f,.03f},{-.117f,.638f,-.225f},AppendTurnedPart(scene,cylinder,.045f));
        mark=add(steel,{.004f,.013f,.002f},{});
        power=add(amber,{.011f,.004f,.002f},{-.117f,.677f,-.241f});
    }
    void Animate(std::vector<SceneNode>& nodes,std::vector<bool>& visible,double dt){
        auto& c=control;c.Motion(dt);
        const float x=float(c.sx),z=float(c.sz),b=float(c.lift);
        nodes[handle].pose.p={-.058f+x,.538f,-.012f-z};
        for(int i=0;i<5;++i)
            nodes[pattern[i]].pose.p={-.058f+x+(i?(i-2.5f)*.009f:0.f),.5713f,-.012f-z-(i==1?.005f:0.f)};
        auto& shaft=nodes[stick];
        shaft.pose.p={-.058f+x*.5f,.457f,-.012f-z*.5f};
        shaft.scale.z=std::hypot(.162f,x,z);
        XMStoreFloat4(&shaft.pose.q,XMQuaternionRotationRollPitchYaw(-XM_PIDIV2-std::atan2(z,std::hypot(.162f,x)),0,-std::atan2(x,.162f)));
        auto& lever=nodes[brake];
        lever.pose.p={.068f,.456f+.0475f*b,.213f+.0475f*b};
        lever.scale.z=std::hypot(.15f-.095f*b,.095f*b)+.058f;
        XMStoreFloat4(&lever.pose.q,XMQuaternionRotationRollPitchYaw(std::atan2(.095f*b,.15f-.095f*b),0,0));
        visible[power]=c.powered;
        XMStoreFloat4(&nodes[knob].pose.q,XMQuaternionRotationRollPitchYaw(0,0,float(c.dial)));
        auto& line=nodes[mark].pose;
        const float a=.28f+float(c.dial);
        line.p={-.117f-.017f*std::sin(a),.638f+.017f*std::cos(a),-.2093f};
        XMStoreFloat4(&line.q,XMQuaternionRotationRollPitchYaw(0,0,a));
    }
    unsigned Tint(unsigned id,unsigned base)const{
        const auto& c=control;
        const auto target=c.held[1]==C::Free?c.hover:c.held[1];
        const bool hot=(target==C::Main&&id==handle)||(target==C::Brake&&id==brake)||
            (target==C::Radio&&(id==mark||id==knob))||(target==C::Wheel&&id==hub&&c.held[1]==C::Free);
        return hot?amber:base;
    }
    void Read(const FrameInput& f,FXMMATRIX seat,double dt,bool allowShift,double stickAxis){
        const auto& a=StandardVrActions();
        auto hand=[&](unsigned i){
            const auto& h=f.PoseState(a.handPose,i);
            auto p=TransformPoint(h.pose.p,seat);
            return C::Hand{p.x,p.y,p.z,f.Analog(a.grab,i),h.tracked};
        };
        auto right=hand(1);
        const auto q=FromMatrix(Matrix(f.PoseState(a.handPose,1).pose)*seat).q;
        const auto delta=XMQuaternionMultiply(XMQuaternionConjugate(XMLoadFloat4(&previous)),XMLoadFloat4(&q));
        previous=q;
        const double angle=std::remainder(2.*std::atan2(XMVectorGetZ(delta),XMVectorGetW(delta)),2.*std::numbers::pi);
        if(!allowShift&&C::Distance(right,GtCab::radio)>=.125)right.tracked=false;
        control.Sample(hand(0),right,angle,stickAxis,dt);
        if(right.tracked&&control.hover==C::Free&&control.held[1]==C::Free&&
            C::Distance(right,GtCab::wheel)<.243)control.hover=C::Wheel;
    }
    void Fit(FrameInput& f,FXMMATRIX seat,double turn)const{
        const auto toHand=XMMatrixInverse(nullptr,seat);
        const auto& c=control;
        for(unsigned i=0;i<2;++i){
            const auto target=c.held[i];
            if(target==C::Free)continue;
            auto& pose=f.State(StandardVrActions().handPose).pose[i].pose;
            XMFLOAT3 p{};
            if(target==C::Wheel){
                const auto a=(i?0.:std::numbers::pi)-turn;
                p={float(-.385+.168*std::cos(a)),float(.634+.160*std::sin(a)),float(.061+.050*std::sin(a))};
            }else if(target==C::Main)p={float(-.058+c.sx),.538f,float(.012+c.sz)};
            else if(target==C::Brake)p={.068f,float(.456+.095*c.lift),float(-.138-.095*c.lift)};
            else p={-.117f,.638f,.222f};
            const double t=c.travel[i];const float w=float(t*t*(3.-2.*t));
            pose.p=Add(Scale(pose.p,1.f-w),Scale(TransformPoint(p,toHand),w));
        }
    }
};
}

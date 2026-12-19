#pragma once
#include "SpectacleSpace.h"
#include "OasisMetric.h"

namespace OASIS {
struct VrTravel { XMFLOAT3 meters{}; float yaw{},pitch{}; };
inline constexpr double SolarExitCarrySeconds=3.;
inline constexpr float SolarInteriorFarMeters=OasisWorldFarMeters;

// One permanent world frame. Owner 0 identifies the campus interaction
// domain; it is no longer an enclosing volume or a scaling boundary.
class SolarPassage {
    WorldPoint head_{};
    static WorldPoint Position(XMFLOAT3 p)noexcept{return {p.x,p.y,p.z};}
    XMFLOAT4 trackingRotation_{0.f,0.f,0.f,1.f};
    XMMATRIX Rotation()const noexcept{return XMMatrixRotationQuaternion(XMLoadFloat4(&trackingRotation_));}
    void SetRotation(FXMMATRIX rotation)noexcept{
        XMStoreFloat4(&trackingRotation_,XMQuaternionNormalize(XMQuaternionRotationMatrix(rotation)));
    }
    static float Yaw(const Pose& pose)noexcept{
        const auto f=TransformDirection({0.f,0.f,1.f},Matrix(pose));
        return std::atan2(f.x,f.z);
    }
    void AlignLocalUp()noexcept{
        const auto rotation=Rotation();
        const auto forward=TransformDirection({0.f,0.f,1.f},rotation);
        const auto right=TransformDirection({1.f,0.f,0.f},rotation);
        const float yaw=std::hypot(forward.x,forward.z)>.001f?std::atan2(forward.x,forward.z):std::atan2(-right.z,right.x);
        SetRotation(XMMatrixRotationY(yaw));
    }
public:
    XMFLOAT3 LocalHead()const noexcept{return {float(head_.x),float(head_.y),float(head_.z)};}
    void SetLocalHead(XMFLOAT3 p)noexcept{head_=Position(p);}
    WorldPoint TrackingOrigin(const Pose& raw)const noexcept{
        return head_-Position(TransformDirection(raw.p,Rotation()));
    }
    WorldPoint TrackedHead(const Pose& previous,const Pose& raw)const noexcept{
        return head_+Position(TransformDirection(Sub(raw.p,previous.p),Rotation()));
    }
    WorldPoint WorldHead()const noexcept{return head_;}
    void SetWorldHead(WorldPoint p)noexcept{head_=p;}
    XMFLOAT3 RigUp()const noexcept{return TransformDirection({0.f,1.f,0.f},Rotation());}
    void FollowUp(XMFLOAT3 target)noexcept{
        // Shortest rotation transports the existing heading, including at
        // the poles where a heading derived from global north is singular.
        const auto current=RigUp();
        auto axis=XMVector3Cross(XMLoadFloat3(&current),XMLoadFloat3(&target));
        const float sine=XMVectorGetX(XMVector3Length(axis)),cosine=Dot(current,target);
        if(sine<1.e-7f){
            if(cosine>=0.f)return;
            axis=Rotation().r[0];
        }
        SetRotation(Rotation()*XMMatrixRotationAxis(axis,std::atan2(sine,cosine)));
    }
    bool Inside()const noexcept{return true;}
    uint32_t Sphere()const noexcept{return 0u;}
    float UnitsPerMeter()const noexcept{return 1.f;}
    void SetTrackingToFrame(FXMMATRIX tracking,const Pose& raw,WorldPoint residual={}) noexcept {
        SetRotation(tracking);
        const auto row=tracking.r[3];
        head_=WorldPoint{XMVectorGetX(row),XMVectorGetY(row),XMVectorGetZ(row)}+
            residual+Position(TransformDirection(raw.p,tracking));
    }
    void Start(const Pose& spawn,const Pose& raw,double)noexcept{
        SetLocalHead(spawn.p);SetRotation(XMMatrixRotationY(Yaw(spawn)-Yaw(raw)));
    }
    void Scripted(const Pose& spawn,const Pose& raw,FrameInput&,bool)noexcept{
        SetLocalHead(spawn.p);
        SetRotation(XMMatrixTranspose(XMMatrixRotationQuaternion(XMLoadFloat4(&raw.q)))*
                    XMMatrixRotationQuaternion(XMLoadFloat4(&spawn.q)));
    }
    // Pitch belongs to the observer only. The walking/transport frame
    // remains level so that looking around cannot reverse an ascent.
    XMMATRIX ViewRotation(float pitch,float heading)const noexcept{
        if(pitch==0.f)return Rotation();
        return XMMatrixRotationY(-heading)*XMMatrixRotationX(pitch)*XMMatrixRotationY(heading)*Rotation();
    }
    void Resume(const Pose& previous,const Pose& raw,FrameInput&,bool recenter,bool level=true,
                bool unknownSpaceChange=false,float pitch=0.f,float heading=0.f)noexcept{
        // Focus loss, slow frames and tracking gaps are not changes of basis.
        // A known OpenXR space change is already normalized by XR before here.
        if(!unknownSpaceChange)
            head_=head_+Position(TransformDirection(Sub(raw.p,previous.p),ViewRotation(pitch,heading)));
        if(recenter)SetRotation(XMMatrixRotationY(-Yaw(raw)));
        else if(unknownSpaceChange){
            // No runtime transform exists: keep position, recover heading only
            // for a pedestrian. Never bake physical head tilt into its rig.
            if(level)SetRotation(XMMatrixRotationY(Yaw(previous)-Yaw(raw))*Rotation());
            else{
                const auto prior=XMMatrixRotationQuaternion(XMLoadFloat4(&previous.q));
                const auto next=XMMatrixRotationQuaternion(XMLoadFloat4(&raw.q));
                SetRotation(XMMatrixTranspose(next)*prior*Rotation());
            }
        }
        if(recenter&&level)AlignLocalUp();
    }
    void LevelRig()noexcept{AlignLocalUp();}
    XMMATRIX RigRotation()const noexcept{return Rotation();}
    void RebaseHeading(float delta)noexcept{
        if(delta!=0.f)SetRotation(XMMatrixRotationY(delta)*Rotation());
    }
    void RotateRig(XMFLOAT3 headFromPivot,FXMMATRIX delta)noexcept{
        const auto before=Rotation();const auto after=delta*before;
        head_=head_+Position(Sub(TransformDirection(headFromPivot,after),TransformDirection(headFromPivot,before)));
        SetRotation(after);
    }
    XMMATRIX TrackingToFrame(const Pose& raw)const noexcept{
        return XMMatrixTranslation(-raw.p.x,-raw.p.y,-raw.p.z)*
            Rotation()*XMMatrixTranslation(float(head_.x),float(head_.y),float(head_.z));
    }
    XMMATRIX TrackingToCosmos(const Pose& raw,double)const noexcept{return TrackingToFrame(raw);}
    void Advance(const VrTravel& travel,XMFLOAT3 rawMeters,double begin,FrameInput& input,bool keepRig=false,bool walk=false,
                 float pitch=0.f,float heading=0.f)noexcept{
        if(input.solarTime<=begin)return;
        const auto physical=TransformDirection(rawMeters,ViewRotation(pitch,heading));
        head_=head_+Position(Add(travel.meters,physical));
        if(travel.yaw!=0.f||(!keepRig&&travel.pitch!=0.f))
            SetRotation(walk?XMMatrixRotationY(travel.yaw)*Rotation():
                XMMatrixRotationX(keepRig?0.f:travel.pitch)*Rotation()*XMMatrixRotationY(travel.yaw));
    }
    void Publish(const Pose& raw,FrameInput& input,XMFLOAT4X4& trackingToWorld,float posture=0.f,
                 float pitch=0.f,float heading=0.f)const noexcept{
        const auto view=ViewRotation(pitch,heading);
        const auto published=head_+Position(RigUp())*posture;
        const auto tracking=XMMatrixTranslation(-raw.p.x,-raw.p.y,-raw.p.z)*view*
            XMMatrixTranslation(float(published.x),float(published.y),float(published.z));
        XMStoreFloat4x4(&trackingToWorld,tracking);
        const auto rotated=TransformDirection(raw.p,view);
        input.trackingResidual=published-Position(rotated)-WorldPoint{trackingToWorld._41,trackingToWorld._42,trackingToWorld._43};
        input.head=FromMatrix(Matrix(raw)*tracking);
        input.head.p={float(published.x),float(published.y),float(published.z)};
        input.headResidual=published-Position(input.head.p);
        input.sceneUnitsPerMeter=1.f;input.insideSphere=0u;
        input.farClipMeters=OasisWorldFarMeters;
    }
};
}

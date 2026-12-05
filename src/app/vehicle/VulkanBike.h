#pragma once

#include "VehicleBikeDynamics.h"
#include "VehicleEngineAudio.h"
#include "VehicleInteraction.h"
#include "VehicleRiderCamera.h"
#include "XL500R82Rig.h"
#include "ATC250ES85Rig.h"
#include "VehicleBigRedDynamics.h"
#include <string>
#include <memory>
#include <unordered_map>

namespace OASIS {
class VulkanBike final : private Oasis::XL500R82::RigSink,private BigRed85::RigSink {
    struct Node {Pose rest,live;XMFLOAT3 restScale,scale;int parent;};
    std::vector<Node> nodes_;
    std::vector<XMFLOAT4X4> poses_;
    std::unordered_map<std::string_view,size_t> names_;
    std::vector<std::unique_ptr<std::string>> nodeNames_;
    Oasis::XL500R82::GripRest grips_;
    Oasis::XL500R82::Controls controls_;
    Oasis::XL500R82::Rig rig_;
    const bool bigRed_;
    BigRed85::Rig atcRig_;
    BigRed85::Bind atcBind_;
    VehicleLab::AtcDynamics atc_;
    VehicleLab::AtcCommand atcDemand_;
    BigRed85::Pose atcBeam_{};
    int atcBeamLevel_{};
    VehicleLab::BikeDynamics bike_;
    VehicleLab::BikeCommand demand_;
    VehicleLab::StickShift shift_;
    VehicleLab::ThrottleArm throttle_;
    VehicleLab::RiderCamera camera_;
    VehicleInteraction rider_;
    std::unique_ptr<VehicleLab::VehicleEngineAudio> audio_;
    std::array<float,2> stalledGrips_{};
    size_t headlampNode_{},steeringNode_{};
    double remainder_{};
    bool enabled_{},curved_{},headlamp_{},stalled_{},clutchReady_{true};
    unsigned haptic_{};
    XMFLOAT4X4 boardFrom_{},exitFrom_{},exitTo_{};
    double exitTime_{},boardTime_{};

    double X()const{return bigRed_?atc_.x:bike_.x;}
    double Z()const{return bigRed_?atc_.z:bike_.z;}
    double Yaw()const{return bigRed_?atc_.yaw:bike_.yaw;}
    bool EngineRunning()const{return bigRed_?atc_.engineRunning:bike_.engineRunning;}
    void ParkAtSpawn();
    void PublishNodes();
    BigRed85::Vehicle AtcFeedback(double radians=0.)const;
    void UpdateAtcRig(const BigRed85::Inputs&,double radians,double dt,VehicleLab::AtcGear);
    void LocalRotation(std::string_view,BigRed85::Quat) override;
    void LocalOffset(std::string_view,BigRed85::Vec) override;
    void LocalScale(std::string_view,BigRed85::Vec) override;
    void RootSpace(std::string_view,BigRed85::Pose,BigRed85::Vec) override;
    void Headlamp(std::string_view,BigRed85::Pose,int) override;

    Node& Find(std::string_view name);
    void LocalRotation(std::string_view,Oasis::XL500R82::Quat) override;
    void LocalOffset(std::string_view,Oasis::XL500R82::Vec) override;
    void LocalScale(std::string_view,Oasis::XL500R82::Vec) override;
    void RootPose(std::string_view,Oasis::XL500R82::Pose) override;
    XMMATRIX Root()const;
    void UpdateRig(const Oasis::XL500R82::Inputs&,double radians,double dt,VehicleLab::Gear previousGear);
public:
    explicit VulkanBike(bool bigRed=false):bigRed_(bigRed){}
    XMFLOAT3 WorldCenter()const{return TransformPoint({0,1.f,0},Root());}
    size_t AddNode(std::string_view name,int parent,Pose rest,XMFLOAT3 scale);
    void FinishLoad();
    bool Occupied()const{return rider_.Occupied()||exitTime_>0.;}
    void LeaveSeat();
    void TrackingChanged(TrackingEvent e){camera_.ResetTracking(e);}
    bool Frame(FrameInput&,const Pose&,XMFLOAT4X4& tracking,bool enabled,bool curved,bool menu,double dt,bool allowBoard=true);
    unsigned Haptic()const{return haptic_;}
    const XMFLOAT4X4& PoseAt(size_t i)const{return poses_[i];}
    void Light(XMFLOAT4& origin,XMFLOAT4& direction,double time)const;
};
}

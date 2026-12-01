#pragma once

#include "Core.h"
#include "../../patches/PATCH-020-rue-1994/StreetProfile.h"

namespace OASIS::VehicleLab {

// Kinematic support for the vehicle lab. This poses the chassis on the sampled
// road; gear, steering and suspension dynamics still belong to each vehicle.
struct VehicleStreetContact {
    struct WheelFootprint {float front,rear,frontTrack,rearTrack;};
    float height{},pitch{},roll{};

    static VehicleStreetContact Sample(const StreetProfile* street,float base,double x,double z,
                                       double yaw,WheelFootprint wheels) {
        if(!street)return {base,0.f,0.f};
        const double fx=std::sin(yaw),fz=std::cos(yaw);
        const auto height=[&](float fore,float side){
            return street->Height(x+fx*fore+fz*side,z+fz*fore-fx*side);
        };
        const float frontLeft=height(wheels.front,-wheels.frontTrack*.5f);
        const float frontRight=height(wheels.front,wheels.frontTrack*.5f);
        const float rearLeft=height(wheels.rear,-wheels.rearTrack*.5f);
        const float rearRight=height(wheels.rear,wheels.rearTrack*.5f);
        const float front=(frontLeft+frontRight)*.5f,rear=(rearLeft+rearRight)*.5f;
        const float wheelbase=wheels.front-wheels.rear;
        const float track=wheels.frontTrack+wheels.rearTrack;
        return {base+std::lerp(rear,front,-wheels.rear/wheelbase),std::atan2(rear-front,wheelbase),
                track>0.f?std::atan2(frontRight+rearRight-frontLeft-rearLeft,track):0.f};
    }

    XMMATRIX Rotation(float yaw) const {return XMMatrixRotationRollPitchYaw(pitch,yaw,roll);}
    XMFLOAT4 GltfRotation(float yaw) const {
        XMFLOAT4 q;
        XMStoreFloat4(&q,XMQuaternionRotationRollPitchYaw(pitch,yaw,roll));
        return {-q.x,-q.y,q.z,q.w};
    }
};

}

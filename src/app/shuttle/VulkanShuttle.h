#pragma once
#include "ShuttlePilot.h"
#include "ShuttleLights.h"
#include <memory>

namespace OASIS {
class XR;
class VulkanShuttle {
    struct Audio;
    std::unique_ptr<Audio> audio_;
    std::filesystem::path profile_;
    ShuttlePilot pilot_;
    SolarPassage passage_;
    Pose previousRaw_{};
    XMFLOAT4X4 boardFrom_{},exitFrom_{},exitTo_{};
    double exitRemaining_{},saveAt_{},previousTime_{};
    float altitudeFloor_{};
    bool enabled_{},seated_{};
    XMFLOAT3 roofLamp_{1.f,1.1f,.55f};
    void StartExit(const Pose& raw,const XMFLOAT4X4& tracking);
public:
    explicit VulkanShuttle(const std::filesystem::path& profile);
    ~VulkanShuttle();
    bool Occupied()const{return pilot_.Active()||exitRemaining_>0.;}
    void Release();
    void LostTracking(){previousTime_=0.;}
    bool Frame(FrameInput&,const Pose&,XMFLOAT4X4&,bool enabled,bool curved,bool allowBoard,bool toolOpen);
    void UpdateAudio(const FrameInput&,XR* xr,bool haptics);
    void Flush();
    ShuttlePilot& Pilot(){return pilot_;}
    const ShuttlePilot& Pilot()const{return pilot_;}
    XMMATRIX Root(double time)const{return pilot_.HasValidWorldPose()&&pilot_.Active()?pilot_.ModelToWorld():pilot_.ParkedRoot(time);}
    void Lights(FXMMATRIX root,ShuttleLights&)const;
    void SetRoofLamp(XMFLOAT3 position){roofLamp_=position;}
};
}

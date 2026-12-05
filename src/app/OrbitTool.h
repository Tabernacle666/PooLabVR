#pragma once
#include "PhosphorOrbit.h"
namespace OASIS {
class Graphics;
struct XRFrame;
class OrbitTool {
    OrbitDisplay display_{};
    unsigned row_{},view_{},next_{},count_{};
    bool awaitNeutral_{},armed_{};
    int64_t lastSubmit_{},binStart_{};
    unsigned submits_{};
    float peakFrame_{-1.f},peakCpu_{-1.f};
    XMFLOAT4 peakGpu_{-1.f,-1.f,-1.f,0.f};
    std::array<XMFLOAT4,80> history_{},gpuHistory_{};
    void UpdatePointer(const PoseActionState&,FXMMATRIX);
    void Refresh();
public:
    OrbitTool();
    bool ReadInput(const FrameInput&);
    void RecordFrame(Graphics&,const XRFrame&,float);
    const OrbitDisplay& Display()const noexcept{return display_;}
};
}

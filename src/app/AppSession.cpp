#include "AppSession.h"
#include "VulkanRenderer.h"
#include "VrInputMapping.h"

namespace OASIS {
int Run(bool night){
    InputSystem input;DeclareStandardVrInputActions(input);
    const auto config=RuntimeFile(L"input.ini").wstring();
    if(!input.LoadConfiguration(config))Fail("input.ini");
    const auto canopy=Forest::BuildCanopy();
    StandardVrInput mapping(canopy);mapping.LoadConfiguration(config);
    XR xr;xr.InitializeInstance({"OASIS","OASIS",1},input,mapping.Mapping());xr.InitializeSession();
    VulkanRenderer renderer(xr,canopy,night);
    bool exitRequested=false;
    while(!xr.ExitRequested()){
        xr.PollEvents();if(xr.ExitRequested())break;
        if((GetAsyncKeyState(VK_ESCAPE)&0x8000)&&!exitRequested){
            if(!xr.Running())break;
            xr.RequestExit();exitRequested=true;
        }
        if(!xr.Running()){Sleep(5);continue;}
        XRFrame frame;
        if(!xr.BeginFrame(frame))continue;
        for(uint32_t hand=0;hand<HandCount;++hand)
            frame.glovePoses[hand]=VrGlovePose(frame.input.PoseState(StandardVrActions().handPose,hand),hand);
        mapping.ApplyGloves(frame.glovePoses);
        if(frame.input.Pressed(StandardVrActions().capture,0))renderer.RequestScreenshot();
        if(frame.render){xr.LocateLate(frame);if(frame.tracked&&xr.AcquireSwapchains(frame))renderer.Render(frame,mapping.Tool().Presence());}
        xr.EndFrame(frame);
        renderer.SaveScreenshot();
        renderer.ObserveFrame(frame,mapping.Tool());
    }
    renderer.FinishTelemetry();
    return 0;
}
}

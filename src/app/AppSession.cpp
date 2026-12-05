#include "AppSession.h"
#include "VulkanRenderer.h"
#include "VrInputMapping.h"
#include "WorldProfile.h"
#include "vehicle/VulkanBike.h"
#include "shuttle/VulkanShuttle.h"

namespace OASIS {
int Run(bool night){
    InputSystem input;DeclareStandardVrInputActions(input);
    const auto config=RuntimeFile(L"input.ini").wstring();
    if(!input.LoadConfiguration(config))Fail("input.ini");
    const auto canopy=Forest::BuildCanopy();
    StandardVrInput mapping(canopy);mapping.LoadConfiguration(config);
    WorldClock clock;
    WorldSettings settings;
    const auto settingsPath=WorldProfilePath(RuntimeFile(L"vulkan.local.ini"));
    LoadWorldProfile(settingsPath,settings,clock);
    if(night&&!settings.cycle.paused&&settings.cycle.share[1]>0)
        clock.SetPhase((settings.cycle.share[0]+settings.cycle.share[1]*.5)/100.);
    mapping.SetWorldSettings(settings);
    XR xr;xr.InitializeInstance({"OASIS","OASIS",1},input,mapping.Mapping());xr.InitializeSession();
    VulkanBike bike,bigRed(true);
    VulkanShuttle shuttle(settingsPath.parent_path()/L"shuttle.vulkan.ini");
    VulkanRenderer renderer(xr,canopy,bike,bigRed,shuttle);
    mapping.SetShuttle(shuttle);
    mapping.SetVehicles(bike,bigRed);
    double previousFrame=QpcNowSeconds(),saveAfter=0.;
    auto save=[&]{
        if(!SaveWorldProfile(settingsPath,settings,clock))
            OutputDebugStringA("OASIS: sauvegarde des reglages Vulkan impossible\n");
    };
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
        const double now=QpcNowSeconds();
        clock.Advance(std::clamp(now-previousFrame,0.,.25),settings.cycle);
        previousFrame=now;
        const auto next=mapping.Tool().Settings();
        const bool changed=next!=settings;
        if(changed){settings=next;saveAfter=now+.50;}
        if(saveAfter&&now>=saveAfter){save();saveAfter=0.;}
        for(uint32_t hand=0;hand<HandCount;++hand){
            frame.glovePoses[hand]=VrGlovePose(frame.input.PoseState(StandardVrActions().handPose,hand),hand);
            if(settings.haptics&&(mapping.HapticGrips()&(1u<<hand)))xr.Pulse(hand,.30f,25000000);
        }
        if(changed&&settings.haptics)xr.Pulse(1,.24f,18000000);
        mapping.ApplyGloves(frame.glovePoses);
        if(frame.input.Pressed(StandardVrActions().capture,0))renderer.RequestScreenshot();
        if(frame.render){xr.LocateLate(frame);if(frame.tracked&&xr.AcquireSwapchains(frame))renderer.Render(frame,settings,clock.Light(settings.cycle));}
        xr.EndFrame(frame);
        shuttle.UpdateAudio(frame.input,&xr,settings.haptics);
        renderer.SaveScreenshot();
        renderer.ObserveFrame(frame,mapping.Tool());
    }
    save();
    renderer.FinishTelemetry();
    return 0;
}
}

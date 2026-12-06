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
    bool exitRequested=false,basaltArmed=false,basaltEquipped=true;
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
        const auto& tool=mapping.Tool();
        const auto& actions=StandardVrActions();
        if(frame.input.focused&&!tool.Open()&&frame.input.Pressed(actions.basaltEquip,1)){
            basaltEquipped=!basaltEquipped;
            basaltArmed=false;
        }
        if(basaltEquipped&&tool.Presence().Has(SceneSet::Basalt)&&!mapping.Climbing())
            frame.basaltPose=BasaltYard::EquippedPose(frame.input.PoseState(actions.handPose,1),frame.input.PoseState(actions.aimPose,1));
        const bool trigger=frame.input.Down(actions.toolChange,1);
        if(!frame.input.focused||!frame.basaltPose||tool.Open())basaltArmed=false;
        else if(!trigger)basaltArmed=true;
        frame.basaltFiring=basaltArmed&&trigger;
        if(!basaltEquipped&&frame.input.focused&&!tool.Open()&&!mapping.Climbing()&&frame.glovePoses[1])
            frame.basaltPalm=Transform({0,.015f,.055f},*frame.glovePoses[1]);
        if(frame.input.Pressed(StandardVrActions().capture,0))renderer.RequestScreenshot();
        if(frame.render){xr.LocateLate(frame);if(frame.tracked&&xr.AcquireSwapchains(frame))renderer.Render(frame,tool.Presence());}
        mapping.SetSectionedTree(renderer.SectionedTree());
        xr.EndFrame(frame);
        renderer.SaveScreenshot();
        renderer.ObserveFrame(frame,tool);
    }
    renderer.FinishTelemetry();
    return 0;
}
}

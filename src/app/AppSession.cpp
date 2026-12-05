#include "AppSession.h"
#include "Assets.h"
#include "Graphics.h"
#include "Jobs.h"
#include "OrbitTool.h"
#include "VrInputMapping.h"
#include <objbase.h>
namespace OASIS {
void DiagnosticLine(const char* text) noexcept {OutputDebugStringA(text);}
bool RtxVerboseEnabled() noexcept{return false;}
bool RtxTimelineEnabled() noexcept{return false;}
void RtxTimelineRecord(const char*) noexcept{}
void MarkDiagnosticStartupProgress() noexcept{}
namespace {
struct ComScope {ComScope(){Hr(CoInitializeEx(nullptr,COINIT_MULTITHREADED),"COM");}~ComScope(){CoUninitialize();}};
SceneData Ground(){
    SceneData scene;
    auto& m=scene.meshes;
    // 10 x 10 km; one metre = one world unit. Two meshes, no overlapping quads.
    // Alternating kilometre squares and a central 10 m grid give real motion cues.
    for(unsigned shade=0;shade<2;++shade){
        MeshRange range{};range.firstVertex=uint32_t(m.vertices.size());range.firstIndex=uint32_t(m.indices.size());range.firstMeshlet=uint32_t(m.meshlets.size());
        auto quad=[&](float x,float z,float side){
            const auto n=uint32_t(m.vertices.size());
            m.vertices.push_back({{x,0,z},{0,1,0},{0,0}});
            m.vertices.push_back({{x,0,z+side},{0,1,0},{0,1}});
            m.vertices.push_back({{x+side,0,z+side},{0,1,0},{1,1}});
            m.vertices.push_back({{x+side,0,z},{0,1,0},{1,0}});
            for(uint32_t j:{0u,1u,2u,0u,2u,3u})m.indices.push_back(n+j);
        };
        for(int z=-5;z<5;++z)for(int x=-5;x<5;++x){
            if(x>=-1&&x<=0&&z>=-1&&z<=0)continue;
            if(unsigned((x+z+10)%2)==shade)quad(float(x)*1000.f,float(z)*1000.f,1000.f);
        }
        // Central 2 x 2 km: 100 m squares. Central 200 x 200 m: 10 m squares.
        for(int z=-10;z<10;++z)for(int x=-10;x<10;++x){
            if(x>=-1&&x<=0&&z>=-1&&z<=0)continue;
            if(unsigned((x+z+20)%2)==shade)quad(float(x)*100.f,float(z)*100.f,100.f);
        }
        for(int z=-10;z<10;++z)for(int x=-10;x<10;++x)
            if(unsigned((x+z+20)%2)==shade)quad(float(x)*10.f,float(z)*10.f,10.f);
        FinishRange(m,range);m.ranges.push_back(range);m.motions.emplace_back();m.deformations.emplace_back();
        AssetMaterial mat{};const float v=shade?.31f:.25f;mat.colorRoughness={v,v,v,.95f};mat.unlit=1;mat.doubleSided=1;
        scene.materials.push_back(mat);scene.materialNames.emplace_back("Ground");
        RenderObject object{};object.mesh=shade;object.material=shade;object.flags=NoShadow|NoRayTracing;scene.objects.push_back(object);
    }
    m.skin.resize(m.vertices.size());
    return scene;
}
}
int Run(){
    ComScope com;JobSystem jobs;jobs.Start();
    InputSystem input;DeclareStandardVrInputActions(input);
    const auto config=AssetPath(L"input.ini");
    if(!input.LoadConfiguration(config))Fail("input.ini");
    OrbitTool tool;StandardVrInput mapping;mapping.SetOrbitTool(&tool);mapping.LoadConfiguration(config);
    Graphics graphics;XR xr;
    xr.InitializeInstance({"OASIS","OASIS",1},input,mapping.Mapping());
    graphics.Initialize(xr.GraphicsRequirements());
    xr.InitializeSession(graphics.Device(),graphics.Queue());
    auto scene=Ground();
    AtmosphereSettings air{};air.forestFog=air.forestDew=air.forestInsects=air.weatherIntensity=0.f;
    graphics.SetAtmosphere(air);
    graphics.Configure(xr,scene,jobs);
    auto options=graphics.GetRenderingOptions();options.reflections=SceneReflections::Ambient;options.solarVisibility=SceneSolarVisibility::NoShadows;options.peripheral=PeripheralShading::FullRate;
    graphics.SetRenderingOptions(options);graphics.SetGpuTimestampTiming(true);
    bool exitRequested=false;
    bool captureRequested=false;
    while(!xr.ExitRequested()){
        xr.PollEvents();
        if(xr.ExitRequested())break;
        if((GetAsyncKeyState(VK_ESCAPE)&0x8000)&&xr.Running()&&!exitRequested){xr.RequestExit();exitRequested=true;}
        if(!xr.Running()){Sleep(5);continue;}
        XRFrame frame;
        if(!xr.BeginFrame(frame))continue;
        const auto start=QpcCounter();
        if(frame.input.focused&&frame.input.Pressed(StandardVrActions().capture,0u)&&!captureRequested){
            graphics.RequestCapture(AssetPath((L"capture-"+std::to_wstring(GetTickCount64())+L".png").c_str()));captureRequested=true;
        }
        frame.orbit=tool.Display();
        for(uint32_t hand=0;hand<2;++hand)frame.glovePoses[hand]=VrGlovePose(frame.input.PoseState(StandardVrActions().handPose,hand),hand);
        if(frame.render&&graphics.Prepare(frame.input)){
            xr.LocateLate(frame);
            if(frame.tracked&&xr.AcquireSwapchains(frame))graphics.Render(frame);
        }
        const float renderCpuMs=float(1000.*QpcSeconds(QpcCounter()-start));
        xr.EndFrame(frame);
        tool.RecordFrame(graphics,frame,renderCpuMs);
        if(captureRequested&&graphics.CaptureDone()){graphics.SaveCapture();captureRequested=false;}
        if(captureRequested&&graphics.CaptureFailed())captureRequested=false;
    }
    graphics.WaitIdle();graphics.ReleaseOutput();jobs.Stop();
    return 0;
}
}

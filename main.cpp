#include "Render.h"
#include "Cube.h"
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <cstdio>
#include "maree/Touch.h"
#include "maree/Save.h"
#include "maree/Audio.h"
#include "maree/FrameCost.h"

extern "C" {
__declspec(dllexport) extern const UINT D3D12SDKVersion=620;
__declspec(dllexport) extern const char* D3D12SDKPath=".\\D3D12\\";
}

namespace OASIS {
void Xr(XrResult r,const char* op){
    if(XR_FAILED(r))throw std::runtime_error(std::string(op)+" OpenXR "+std::to_string(r));
}

void Camera(MG2::Mg2RayFrame& frame,int eye,const XrView& view){
    const auto& p=view.pose.position;
    const auto& q=view.pose.orientation;
    const auto& f=view.fov;
    const float l=std::tan(f.angleLeft),r=std::tan(f.angleRight),b=std::tan(f.angleDown),t=std::tan(f.angleUp);
    const float n=frame.params[3],z=frame.params[2];
    auto* pos=frame.eyes[eye];
    pos[0]=p.x;pos[1]=p.y;pos[2]=p.z;
    pos[3]=std::max(frame.dimensions[0]/(r-l),frame.dimensions[1]/(t-b));
    const float x=q.x,y=q.y,a=q.z,w=q.w;
    const float right[]{1-2*(y*y+a*a),2*(x*y+w*a),2*(x*a-w*y)};
    const float up[]{2*(x*y-w*a),1-2*(x*x+a*a),2*(y*a+w*x)};
    const float forward[]{-2*(x*a+w*y),-2*(y*a-w*x),2*(x*x+y*y)-1};
    auto* m=frame.vp[eye];
    for(int j=0;j<3;++j){
        m[j*4]=(2*right[j]-(r+l)*forward[j])/(r-l);
        m[j*4+1]=(2*up[j]-(t+b)*forward[j])/(t-b);
        m[j*4+2]=forward[j]*n/(n-z);
        m[j*4+3]=forward[j];
    }
    for(int j=0;j<4;++j)m[12+j]=-p.x*m[j]-p.y*m[4+j]-p.z*m[8+j];
    m[14]+=n*z/(z-n);
}

struct Headset {
    Renderer gpu;
    Maree::Touch touch;
    Maree::FrameCost cost;
    XrInstance instance{};
    XrSystemId system{};
    XrSession session{};
    XrSpace local{};
    XrSwapchain chain{};
    bool running{},exiting{},focused{};
    XrActionSet controls{};
    XrAction slider{};
    XrPath Path(const char* name){
        XrPath path{};
        Xr(xrStringToPath(instance,name,&path),"Input path");
        return path;
    }
    void Input(){
        XrActionSetCreateInfo set{XR_TYPE_ACTION_SET_CREATE_INFO};
        std::strcpy(set.actionSetName,"torque");std::strcpy(set.localizedActionSetName,"Torque");
        Xr(xrCreateActionSet(instance,&set,&controls),"Controls");
        XrActionCreateInfo action{XR_TYPE_ACTION_CREATE_INFO};
        action.actionType=XR_ACTION_TYPE_VECTOR2F_INPUT;
        std::strcpy(action.actionName,"charge");std::strcpy(action.localizedActionName,"Charge");
        Xr(xrCreateAction(controls,&action,&slider),"Slider");
        XrActionSuggestedBinding bindings[]{{slider,Path("/user/hand/right/input/thumbstick")},{slider,Path("/user/hand/left/input/thumbstick")}};
        XrInteractionProfileSuggestedBinding suggestion{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        suggestion.interactionProfile=Path("/interaction_profiles/oculus/touch_controller");
        suggestion.countSuggestedBindings=2;suggestion.suggestedBindings=bindings;
        const auto result=xrSuggestInteractionProfileBindings(instance,&suggestion);
        if(result!=XR_ERROR_PATH_UNSUPPORTED)Xr(result,"Touch");
        XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        attach.countActionSets=1;attach.actionSets=&controls;
        Xr(xrAttachSessionActionSets(session,&attach),"Attach");
    }
    void Adjust(Torque::Meter& meter,float dt){
        float axis=0;
        if(focused){
            XrActiveActionSet active{controls,XR_NULL_PATH};
            XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};sync.countActiveActionSets=1;sync.activeActionSets=&active;
            if(xrSyncActions(session,&sync)==XR_SUCCESS){
                XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};get.action=slider;
                XrActionStateVector2f state{XR_TYPE_ACTION_STATE_VECTOR2F};
                Xr(xrGetActionStateVector2f(session,&get,&state),"Slider");
                if(state.isActive)axis=state.currentState.x;
            }
        }
        if(GetAsyncKeyState(VK_LEFT)&0x8000)axis=-1;
        if(GetAsyncKeyState(VK_RIGHT)&0x8000)axis=1;
        meter.Move(axis,std::min(.05f,dt));
    }
    static constexpr auto stereo=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    ~Headset(){
        if(gpu.fence&&gpu.serial&&gpu.fence->GetCompletedValue()<gpu.serial)gpu.fence->SetEventOnCompletion(gpu.serial,nullptr);
        if(chain)xrDestroySwapchain(chain);
        if(touch.pointer)xrDestroySpace(touch.pointer);
        if(local)xrDestroySpace(local);
        if(session)xrDestroySession(session);
        if(touch.set)xrDestroyActionSet(touch.set);
        if(controls)xrDestroyActionSet(controls);
        if(instance)xrDestroyInstance(instance);
    }
    void Open(Scene& scene){
        const char* extension=XR_KHR_D3D12_ENABLE_EXTENSION_NAME;
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        std::strcpy(ci.applicationInfo.applicationName,"OASIS");
        ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
        ci.enabledExtensionCount=1;ci.enabledExtensionNames=&extension;
        Xr(xrCreateInstance(&ci,&instance),"xrCreateInstance");
        XrSystemGetInfo info{XR_TYPE_SYSTEM_GET_INFO};
        info.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        Xr(xrGetSystem(instance,&info,&system),"xrGetSystem");
        PFN_xrGetD3D12GraphicsRequirementsKHR requirements{};
        Xr(xrGetInstanceProcAddr(instance,"xrGetD3D12GraphicsRequirementsKHR",reinterpret_cast<PFN_xrVoidFunction*>(&requirements)),"D3D12 extension");
        XrGraphicsRequirementsD3D12KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D12_KHR};
        Xr(requirements(instance,system,&req),"D3D12 requirements");
        gpu.Open(req.adapterLuid,req.minFeatureLevel);
        XrGraphicsBindingD3D12KHR binding{XR_TYPE_GRAPHICS_BINDING_D3D12_KHR};
        binding.device=gpu.device.Get();binding.queue=gpu.queue.Get();
        XrSessionCreateInfo sc{XR_TYPE_SESSION_CREATE_INFO};sc.next=&binding;sc.systemId=system;
        Xr(xrCreateSession(instance,&sc,&session),"xrCreateSession");
        XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;
        space.poseInReferenceSpace.orientation.w=1;
        Xr(xrCreateReferenceSpace(session,&space,&local),"Local space");
        uint32_t count{};
        XrViewConfigurationView configs[2]{{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}};
        Xr(xrEnumerateViewConfigurationViews(instance,system,stereo,2,&count,configs),"Stereo");
        if(count!=2)throw std::runtime_error("Two views required");
        gpu.width=std::max(configs[0].recommendedImageRectWidth,configs[1].recommendedImageRectWidth);
        gpu.height=std::max(configs[0].recommendedImageRectHeight,configs[1].recommendedImageRectHeight);
        Xr(xrEnumerateSwapchainFormats(session,0,&count,nullptr),"Formats");
        std::vector<int64_t> formats(count);
        Xr(xrEnumerateSwapchainFormats(session,count,&count,formats.data()),"Formats");
        for(auto f:formats)if(f==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB||f==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB){gpu.format=DXGI_FORMAT(f);break;}
        if(!gpu.format)throw std::runtime_error("sRGB swapchain required");
        XrSwapchainCreateInfo swap{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        swap.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        swap.format=gpu.format;swap.width=gpu.width;swap.height=gpu.height;
        swap.arraySize=2;swap.mipCount=swap.faceCount=swap.sampleCount=1;
        Xr(xrCreateSwapchain(session,&swap,&chain),"Stereo swapchain");
        Xr(xrEnumerateSwapchainImages(chain,0,&count,nullptr),"Images");
        std::vector<XrSwapchainImageD3D12KHR> images(count,{XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
        Xr(xrEnumerateSwapchainImages(chain,count,&count,reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())),"D3D12 images");
        std::vector<ID3D12Resource*> textures;
        for(auto& image:images)textures.push_back(image.texture);
        if(scene.meter)Input();
        if(scene.game){touch.open(instance,session);cost.open();}
        gpu.Init(scene,textures);
    }
    XrTime changeTime{};
    bool Poll(){
        for(;;){
            XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
            auto r=xrPollEvent(instance,&event);
            if(r==XR_EVENT_UNAVAILABLE)break;
            Xr(r,"Poll");
            if(event.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)return false;
            if(event.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING){
                auto& change=reinterpret_cast<const XrEventDataReferenceSpaceChangePending&>(event);
                if(change.referenceSpaceType==XR_REFERENCE_SPACE_TYPE_LOCAL)changeTime=change.changeTime;
            }
            if(event.type!=XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED)continue;
            auto state=reinterpret_cast<const XrEventDataSessionStateChanged&>(event).state;
            focused=state==XR_SESSION_STATE_FOCUSED;
            if(state==XR_SESSION_STATE_EXITING||state==XR_SESSION_STATE_LOSS_PENDING)return false;
            if(state==XR_SESSION_STATE_READY&&!running){
                XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO};begin.primaryViewConfigurationType=stereo;
                Xr(xrBeginSession(session,&begin),"Begin session");running=true;
            }
            if(state==XR_SESSION_STATE_STOPPING){
                Xr(xrEndSession(session),"End session");running=false;
                if(exiting)return false;
            }
        }
        if(!exiting&&(GetAsyncKeyState(VK_ESCAPE)&0x8000)){
            if(!running)return false;
            Xr(xrRequestExitSession(session),"Exit session");exiting=true;
        }
        return true;
    }
    void Frame(Scene& scene){
        XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};
        XrFrameState state{XR_TYPE_FRAME_STATE};
        Xr(xrWaitFrame(session,&wait,&state),"Wait frame");
        XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};
        Xr(xrBeginFrame(session,&begin),"Begin frame");
        XrCompositionLayerProjectionView submitted[2]{{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
        XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        layer.space=local;layer.views=submitted;layer.viewCount=2;
        auto* base=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
        XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
        end.displayTime=state.predictedDisplayTime;end.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        bool tracked=false;
        if(state.shouldRender){
            XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
            locate.viewConfigurationType=stereo;locate.displayTime=end.displayTime;locate.space=local;
            XrViewState tracking{XR_TYPE_VIEW_STATE};
            XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
            uint32_t count{};
            Xr(xrLocateViews(session,&locate,&tracking,2,&count,views),"Locate eyes");
            constexpr auto valid=XR_VIEW_STATE_POSITION_VALID_BIT|XR_VIEW_STATE_ORIENTATION_VALID_BIT;
            if(count==2&&(tracking.viewStateFlags&valid)==valid){
                if(scene.meter)Adjust(*scene.meter,float(state.predictedDisplayPeriod*1.e-9));
                MG2::Mg2RayFrame frame{};
                frame.dimensions[0]=gpu.width;frame.dimensions[1]=gpu.height;
                frame.dimensions[2]=2;frame.dimensions[3]=uint32_t(gpu.serial+1);
                frame.params[0]=scene.error;frame.params[2]=100000000.f;frame.params[3]=.035f;
                XrView renderEyes[2]{views[0],views[1]};
                if(scene.game){
                    tracked=true;
                    if(changeTime&&end.displayTime>=changeTime){
                        scene.game->seat.pending=true;
                        changeTime=0;
                    }
                    cost.begin();
                    touch.update(scene,session,local,end.displayTime,focused,renderEyes);
                    frame.params[3]*=scene.game->scale;
                }
                auto sun=RelativeTo(scene.light,scene.origin);
                frame.sunPosition[0]=sun.x;frame.sunPosition[1]=sun.y;frame.sunPosition[2]=sun.z;frame.sunPosition[3]=.84f;
                frame.illumination[3]=.16f;
                if(scene.fog>0){
                    auto& body=scene.world->stock.body;
                    auto up=body.Up(scene.origin);
                    frame.fogAir[0]=float(up.x);frame.fogAir[1]=float(up.y);frame.fogAir[2]=float(up.z);
                    frame.fogAir[3]=float(body.Altitude(scene.origin));
                    frame.fogOptics[0]=scene.fog;frame.fogOptics[1]=scene.fogAltitude;
                }
                for(uint32_t i=0;i<2;++i){
                    Camera(frame,i,renderEyes[i]);
                    if(scene.meter){
                        auto& f=views[i].fov;
                        auto* v=gpu.display.tangent[i];
                        v[0]=std::tan(f.angleLeft);v[1]=std::tan(f.angleRight);
                        v[2]=std::tan(f.angleDown);v[3]=std::tan(f.angleUp);
                    }
                    submitted[i].pose=views[i].pose;submitted[i].fov=views[i].fov;
                    submitted[i].subImage={chain,{{0,0},{int32_t(gpu.width),int32_t(gpu.height)}},i};
                }
                uint32_t index{};
                if(scene.game)cost.prepared();
                XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
                Xr(xrAcquireSwapchainImage(chain,&acquire,&index),"Acquire");
                XrSwapchainImageWaitInfo ready{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};ready.timeout=XR_INFINITE_DURATION;
                Xr(xrWaitSwapchainImage(chain,&ready),"Wait image");
                if(scene.game)cost.acquired();
                gpu.Draw(scene,index,frame,end.displayTime);
                if(scene.game)cost.submitted(scene.game->mode);
                XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
                Xr(xrReleaseSwapchainImage(chain,&release),"Release");
                end.layers=&base;end.layerCount=1;
            }
        }
        if(scene.game&&!tracked)scene.game->seat.suspend();
        Xr(xrEndFrame(session,&end),"End frame");
    }
};
}

int main(int argc,char** argv){
    try{
        using namespace OASIS::Maree;
        std::string name=argc>1?argv[1]:"cube";
        OASIS::Scene scene;
        if(name=="cube")scene=OASIS::CreateScene();
        else if(name=="torque")scene=OASIS::Torque::Exhibit(std::make_shared<OASIS::Torque::Meter>());
        else{
            const std::map<std::string,Mode> modes{{"strategie",Strategy},{"marche",Walk},{"tactique",Tactics}};
            if(!modes.contains(name))throw std::invalid_argument("cube | torque | strategie | marche | tactique");
            uint32_t seed=argc>2?uint32_t(std::stoul(argv[2])):1993u;
            stage(scene,std::make_shared<Game>(modes.at(name),seed));
        }
        std::filesystem::path save;
        Sound sound;
        if(scene.game){
            save="maree-"+std::to_string(scene.game->w.seed)+".sav";
            Archive::restore(*scene.game,save);
            scene.game->prefs.read("maree-interface.cfg");
            sound.open();
        }
        OASIS::Headset headset;
        headset.Open(scene);
        while(headset.Poll()){
            if(headset.running){
                headset.Frame(scene);
                if(scene.game&&headset.focused)sound.play(*scene.game);
                if(scene.game&&scene.game->quit&&!headset.exiting){
                    OASIS::Xr(xrRequestExitSession(headset.session),"Exit session");headset.exiting=true;
                }
            }
            else Sleep(10);
        }
        if(scene.game){
            Archive::save(*scene.game,save);
            scene.game->prefs.write("maree-interface.cfg");
        }
    }catch(const std::exception& e){
        std::fprintf(stderr,"%s\n",e.what());
        return 1;
    }
}

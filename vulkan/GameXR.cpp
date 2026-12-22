#ifdef __ANDROID__
#include "../android/Quest.h"
#endif
#ifdef OASIS_RUBIN
#include "../rubin/Renderer.h"
#include "../rubin/Audio.h"
#else
#include "Live.h"
#endif
#include "../nacre/Save.h"
#include "../strates/Journal.h"
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "../maree/Touch.h"
#include "../maree/FrameCost.h"
#include "../museum/Report.h"
#include <thread>
#ifdef _WIN32
#include "../maree/Audio.h"
#elif defined(__ANDROID__)
#include "../android/QuestAudio.h"
#endif

namespace OASIS::Raster {
void Xr(XrResult r,const char* op){
    if(XR_FAILED(r)) throw std::runtime_error(std::string(op)+" OpenXR "+std::to_string(r));
}
struct Headset final : Stereo::Runtime {
#ifdef __ANDROID__
    Quest* mobile{};
    bool refresh{};
    bool firstImage=true,fastRoom=false;
#endif
#ifdef OASIS_RUBIN
    RubinRenderer gpu;
    float displayHz{};
    PFN_xrGetDisplayRefreshRateFB readHz{};
    void request120(){
        displayHz=0;
        if(!refresh){QUEST_LOG("Rubin refresh extension unavailable");return;}
        auto list=proc<PFN_xrEnumerateDisplayRefreshRatesFB>("xrEnumerateDisplayRefreshRatesFB");
        readHz=proc<PFN_xrGetDisplayRefreshRateFB>("xrGetDisplayRefreshRateFB");
        auto request=proc<PFN_xrRequestDisplayRefreshRateFB>("xrRequestDisplayRefreshRateFB");
        uint32_t count{};
        if(XR_SUCCEEDED(list(session,0,&count,nullptr))&&count){
            std::vector<float> rates(count);
            if(XR_SUCCEEDED(list(session,count,&count,rates.data()))){
                for(float rate:rates)QUEST_LOG("Rubin available %.2f Hz",rate);
                if(std::find(rates.begin(),rates.end(),120.f)!=rates.end()){
                    auto result=request(session,120.f);
                    QUEST_LOG("Rubin request 120 Hz result %d",int(result));
                }
            }
        }
        readHz(session,&displayHz);
    }
#else
    Live gpu;
#endif
    double cpuMs{};
    TerrainCache terrain;
    Touch touch;
    FrameCost cost;
    XrInstance instance{};
    XrSystemId system{};
    XrSession session{};
    XrSpace local{},viewer{};
    bool locked{};
    XrView still[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
    XrSwapchain chain{};
    XrTime changeTime{};
    uint32_t api=VK_API_VERSION_1_1;
    bool running{},focused{},exiting{},modern{};
    static constexpr auto stereo=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    ~Headset(){
        // Release image views before OpenXR frees its images. The Vulkan
        // device stays alive until after destruction of the bound session.
        gpu.releaseResources();
        if(chain) xrDestroySwapchain(chain);
        if(touch.pointer) xrDestroySpace(touch.pointer);
        if(viewer) xrDestroySpace(viewer);
        if(local) xrDestroySpace(local);
        if(session) xrDestroySession(session);
        if(touch.set) xrDestroyActionSet(touch.set);
        if(instance) xrDestroyInstance(instance);
    }
    template<class F> F proc(const char* name){
        PFN_xrVoidFunction fn{};
        Xr(xrGetInstanceProcAddr(instance,name,&fn),name);
        if(!fn) throw std::runtime_error(name);
        return reinterpret_cast<F>(fn);
    }
    // Keep the names alive for the duration of each legacy Vulkan create call.
    template<class F,class Info,class Call> void extensions(F fn,Info& ci,Call call){
        uint32_t n=0;
        Xr(fn(instance,system,0,&n,nullptr),"extension count");
        std::vector<char> buf(n+1);
        if(n) Xr(fn(instance,system,n,&n,buf.data()),"extensions");
        std::istringstream tokens(buf.data());
        std::vector<std::string> names;
        for(std::string s;tokens>>s;) names.push_back(s);
        std::vector<const char*> pointers;
        for(auto& name:names) pointers.push_back(name.c_str());
        ci.enabledExtensionCount=uint32_t(pointers.size());
        ci.ppEnabledExtensionNames=pointers.data();
        call();
    }
    void create(VkInstanceCreateInfo& source,VkInstance& vk,VkPhysicalDevice& chosen) override {
        auto ci=source;
        VkApplicationInfo app=*ci.pApplicationInfo;
        app.apiVersion=api;
        ci.pApplicationInfo=&app;
        if(modern){
            XrVulkanInstanceCreateInfoKHR xr{XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR};
            xr.systemId=system; xr.pfnGetInstanceProcAddr=vkGetInstanceProcAddr; xr.vulkanCreateInfo=&ci;
            VkResult result{};
            Xr(proc<PFN_xrCreateVulkanInstanceKHR>("xrCreateVulkanInstanceKHR")(instance,&xr,&vk,&result),"XR instance binding");
            Stereo::ok(result,"Vulkan instance");
            volkLoadInstance(vk);
            XrVulkanGraphicsDeviceGetInfoKHR info{XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR};
            info.systemId=system; info.vulkanInstance=vk;
            Xr(proc<PFN_xrGetVulkanGraphicsDevice2KHR>("xrGetVulkanGraphicsDevice2KHR")(instance,&info,&chosen),"XR adapter");
        }else{
            extensions(proc<PFN_xrGetVulkanInstanceExtensionsKHR>("xrGetVulkanInstanceExtensionsKHR"),ci,[&]{
                Stereo::ok(vkCreateInstance(&ci,nullptr,&vk),"Vulkan instance");
            });
            volkLoadInstance(vk);
            Xr(proc<PFN_xrGetVulkanGraphicsDeviceKHR>("xrGetVulkanGraphicsDeviceKHR")(instance,system,vk,&chosen),"XR adapter");
        }
    }
    void createDevice(VkPhysicalDevice adapter,VkDeviceCreateInfo& ci,VkDevice& device) override {
        if(modern){
            XrVulkanDeviceCreateInfoKHR xr{XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR};
            xr.systemId=system; xr.pfnGetInstanceProcAddr=vkGetInstanceProcAddr;
            xr.vulkanPhysicalDevice=adapter; xr.vulkanCreateInfo=&ci;
            VkResult result{};
            Xr(proc<PFN_xrCreateVulkanDeviceKHR>("xrCreateVulkanDeviceKHR")(instance,&xr,&device,&result),"XR device binding");
            Stereo::ok(result,"Vulkan device");
        }else{
            extensions(proc<PFN_xrGetVulkanDeviceExtensionsKHR>("xrGetVulkanDeviceExtensionsKHR"),ci,[&]{
                Stereo::ok(vkCreateDevice(adapter,&ci,nullptr,&device),"Vulkan device");
            });
        }
    }
    void open(const Pack* pack=nullptr){
#ifdef __ANDROID__
        auto* activity=mobile->activity;
        XrLoaderInitInfoAndroidKHR androidInit{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
        androidInit.applicationVM=activity->vm;
        androidInit.applicationContext=activity->clazz;
        auto init=proc<PFN_xrInitializeLoaderKHR>("xrInitializeLoaderKHR");
        Xr(init(reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&androidInit)),"Android loader");
#endif
        uint32_t n=0;
        Xr(xrEnumerateInstanceExtensionProperties(nullptr,0,&n,nullptr),"OpenXR runtime");
        std::vector<XrExtensionProperties> available(n,{XR_TYPE_EXTENSION_PROPERTIES});
        Xr(xrEnumerateInstanceExtensionProperties(nullptr,n,&n,available.data()),"OpenXR extensions");
        auto has=[&](const char* name){
            return std::any_of(available.begin(),available.end(),[&](const auto& a){return !std::strcmp(name,a.extensionName);});
        };
        modern=has(XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME);
        const char* ext=modern?XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME:XR_KHR_VULKAN_ENABLE_EXTENSION_NAME;
        if(!has(ext)) throw std::runtime_error("Active OpenXR runtime does not expose Vulkan");
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        std::strcpy(ci.applicationInfo.applicationName,"OASIS Vulkan");
        ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
        std::vector<const char*> extensions{ext};
#ifdef __ANDROID__
        XrInstanceCreateInfoAndroidKHR androidInfo{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
        androidInfo.applicationVM=activity->vm;
        androidInfo.applicationActivity=activity->clazz;
        ci.next=&androidInfo;
        extensions.push_back(XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME);
        refresh=has(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
        if(refresh) extensions.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
#endif
        ci.enabledExtensionCount=uint32_t(extensions.size()); ci.enabledExtensionNames=extensions.data();
        Xr(xrCreateInstance(&ci,&instance),"xrCreateInstance");
        XrInstanceProperties props{XR_TYPE_INSTANCE_PROPERTIES};
        Xr(xrGetInstanceProperties(instance,&props),"runtime");
        std::cout<<props.runtimeName<<" "<<ext<<std::endl;
        XrSystemGetInfo info{XR_TYPE_SYSTEM_GET_INFO};
        info.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        Xr(xrGetSystem(instance,&info,&system),"Headset");
        auto req=proc<PFN_xrGetVulkanGraphicsRequirementsKHR>(modern?
            "xrGetVulkanGraphicsRequirements2KHR":"xrGetVulkanGraphicsRequirementsKHR");
        XrGraphicsRequirementsVulkanKHR requirements{XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN_KHR};
        Xr(req(instance,system,&requirements),"Vulkan requirements");
        if(requirements.maxApiVersionSupported<XR_MAKE_VERSION(1,1,0))
            throw std::runtime_error("Runtime requires an older Vulkan version than 1.1");
        auto minimum=requirements.minApiVersionSupported;
        if(minimum>XR_MAKE_VERSION(1,1,0))
            api=VK_MAKE_VERSION(uint32_t(XR_VERSION_MAJOR(minimum)),uint32_t(XR_VERSION_MINOR(minimum)),
                                uint32_t(XR_VERSION_PATCH(minimum)));
        XrViewConfigurationView views[2]{{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}};
        Xr(xrEnumerateViewConfigurationViews(instance,system,stereo,2,&n,views),"views");
        if(n!=2) throw std::runtime_error("Stereo required");
        gpu.width=std::max(views[0].recommendedImageRectWidth,views[1].recommendedImageRectWidth);
        gpu.height=std::max(views[0].recommendedImageRectHeight,views[1].recommendedImageRectHeight);
        gpu.open(this);
        XrGraphicsBindingVulkanKHR link{XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR};
        link.instance=gpu.instance; link.physicalDevice=gpu.physical;
        link.device=gpu.device; link.queueFamilyIndex=gpu.family;
        XrSessionCreateInfo sessionInfo{XR_TYPE_SESSION_CREATE_INFO,&link};
        sessionInfo.systemId=system;
        Xr(xrCreateSession(instance,&sessionInfo,&session),"xrCreateSession");
        XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL; space.poseInReferenceSpace.orientation.w=1;
        Xr(xrCreateReferenceSpace(session,&space,&local),"Local space");
        space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_VIEW;
        Xr(xrCreateReferenceSpace(session,&space,&viewer),"View space");
        touch.open(instance,session);
        Xr(xrEnumerateSwapchainFormats(session,0,&n,nullptr),"formats");
        std::vector<int64_t> formats(n);
        Xr(xrEnumerateSwapchainFormats(session,n,&n,formats.data()),"formats");
        VkFormat format=VK_FORMAT_UNDEFINED;
        for(auto f:formats) if(f==VK_FORMAT_R8G8B8A8_SRGB||f==VK_FORMAT_B8G8R8A8_SRGB){
            format=VkFormat(f);break;
        }
        if(!format) throw std::runtime_error("No sRGB swapchain");
        XrSwapchainCreateInfo sc{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        sc.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        sc.format=format; sc.width=gpu.width; sc.height=gpu.height;
        sc.arraySize=2; sc.sampleCount=sc.faceCount=sc.mipCount=1;
        Xr(xrCreateSwapchain(session,&sc,&chain),"stereo swapchain");
        Xr(xrEnumerateSwapchainImages(chain,0,&n,nullptr),"images");
        std::vector<XrSwapchainImageVulkanKHR> images(n,{XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
        Xr(xrEnumerateSwapchainImages(chain,n,&n,reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())),"images");
        std::vector<VkImage> targets;
        for(auto& im:images) targets.push_back(im.image);
#ifdef OASIS_RUBIN
        gpu.prepare(targets,format);
#else
        gpu.prepare(*pack,targets,format);
#endif
#ifdef __ANDROID__
#ifdef OASIS_RUBIN
        QUEST_LOG("Rubin OpenXR %s %s %ux%u x2",props.runtimeName,ext,gpu.width,gpu.height);
#else
        auto log=std::filesystem::path(activity->internalDataPath)/"vulkan-xr.csv";
        cost.open(log.c_str());
        QUEST_LOG("OpenXR %s %s %ux%u x2 MG2 1.1px",props.runtimeName,ext,gpu.width,gpu.height);
#endif
#else
        cost.open("build/bin/vulkan-xr.csv");
#endif
        std::cout<<"OpenXR ready, "<<n<<" stereo images"<<std::endl;
    }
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
#ifdef OASIS_RUBIN
            if(event.type==XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB){
                displayHz=reinterpret_cast<const XrEventDataDisplayRefreshRateChangedFB&>(event).toDisplayRefreshRate;
                QUEST_LOG("Rubin refresh %.2f Hz",displayHz);
            }
#endif
            if(event.type!=XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED)continue;
            auto state=reinterpret_cast<const XrEventDataSessionStateChanged&>(event).state;
            focused=state==XR_SESSION_STATE_FOCUSED;
            if(state==XR_SESSION_STATE_EXITING||state==XR_SESSION_STATE_LOSS_PENDING)return false;
            if(state==XR_SESSION_STATE_READY&&!running){
                XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO};begin.primaryViewConfigurationType=stereo;
                Xr(xrBeginSession(session,&begin),"Begin session");running=true;
#ifdef __ANDROID__
#ifdef OASIS_RUBIN
                request120();
#else
                if(refresh){
                    auto request=proc<PFN_xrRequestDisplayRefreshRateFB>("xrRequestDisplayRefreshRateFB");
                    fastRoom=false;auto status=request(session,72.f);
                    QUEST_LOG("Request 72 Hz result %d",int(status));
                }
#endif
#endif
            }
            if(state==XR_SESSION_STATE_STOPPING){
                Xr(xrEndSession(session),"End session");running=false;
                if(exiting)return false;
            }
        }
#ifdef _WIN32
        if(!exiting&&(GetAsyncKeyState(VK_ESCAPE)&0x8000)){
            if(!running)return false;
            Xr(xrRequestExitSession(session),"Exit session");exiting=true;
        }
#endif
        return true;
    }
#ifdef OASIS_RUBIN
    void tick(Rubin::Race& game){
        VkExtent2D measured{};
        bool sample=false;
#else
    std::vector<uint32_t> retired;
    void tick(Scene& scene,MG2::PartitionedPopulation& pool,const MG2::Cuts& cuts,const Pack& pack){
#endif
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
        bool visible=state.shouldRender;
#ifdef __ANDROID__
        visible=visible && mobile->ready();
#endif
        if(visible){
            XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
            locate.viewConfigurationType=stereo;locate.displayTime=end.displayTime;locate.space=local;
            XrViewState tracking{XR_TYPE_VIEW_STATE};
            XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
            uint32_t count{};
            Xr(xrLocateViews(session,&locate,&tracking,2,&count,views),"Locate eyes");
            constexpr auto valid=XR_VIEW_STATE_POSITION_VALID_BIT|XR_VIEW_STATE_ORIENTATION_VALID_BIT;
            if(count==2&&(tracking.viewStateFlags&valid)==valid){

                tracked=true;
                if(changeTime&&end.displayTime>=changeTime){
#ifdef OASIS_RUBIN
                    game.seat.pending=true;
#else
                    scene.game->seat.pending=true;
#endif
                    changeTime=0;
                }
                cost.begin();
                XrView renderEyes[2]{views[0],views[1]};
                auto cpuStart=Museum::clock();
#ifdef OASIS_RUBIN
                bool reset=false;
                Q head;
                auto in=touch.read(session,local,end.displayTime,focused,views,game.prev,reset,head);
                double now=end.displayTime*1.e-9;
                game.seat.track(now,in.focus,reset,in.head,head);
                if(readHz&&XR_FAILED(readHz(session,&displayHz)))displayHz=0;
                game.hz=displayHz;
                game.controls(in,now,gpu.width,gpu.height);
                game.display();
                auto& geometry=gpu.geometryData;
                geometry.build(game);
                for(auto& eye:renderEyes){
                    auto p=geometry.rig.turn(game.seat.position(Touch::vec(eye.pose.position)));
                    auto q=geometry.rig*game.seat.inverse*Touch::quat(eye.pose.orientation);
                    eye.pose={{q.x,q.y,q.z,q.w},{p.x,p.y,p.z}};
                }
                Eyes eyes{};
                auto rect=measured=gpu.extentFor(game);
                sample=game.bench.active&&in.focus;
                if(!game.bench.active)locked=false;
#else
                touch.update(scene,session,local,end.displayTime,focused,renderEyes,gpu.gpuMs,cpuMs);
                Eyes eyes{};
                auto& game=*scene.game;
#ifdef __ANDROID__
                if(refresh&&fastRoom!=bool(game.portal.room)){
                    fastRoom=bool(game.portal.room);
                    auto changeRate=proc<PFN_xrRequestDisplayRefreshRateFB>("xrRequestDisplayRefreshRateFB");
                    auto result=changeRate(session,fastRoom?120.f:72.f);
                    QUEST_LOG("Portal refresh result %d",int(result));
                }
#endif
                const auto rect=gpu.extentFor(game);
                auto& m=game.museum;
                scene.error=game.setting(Geometry)*.1f;
                if(!m.fixed()&&!game.portal.trial())locked=false;
#endif
                else if(!locked){
                    // Capture the runtime's stereo calibration once, independent of head motion.
                    locate.space=viewer;
                    locked=XR_SUCCEEDED(xrLocateViews(session,&locate,&tracking,2,&count,still)) &&
                           count==2 && (tracking.viewStateFlags&valid)==valid;
                    if(!locked){
                        // Relative eye poses derived from the tracked pair if VIEW is momentarily unavailable.
                        auto center=(Touch::vec(views[0].pose.position)+Touch::vec(views[1].pose.position))*.5f;
                        auto inverse=Seat::middle(Touch::quat(views[0].pose.orientation),Touch::quat(views[1].pose.orientation)).inv();
                        for(int i=0;i<2;++i){
                            auto p=inverse.turn(Touch::vec(views[i].pose.position)-center);
                            auto q=inverse*Touch::quat(views[i].pose.orientation);
                            still[i]=views[i];
                            still[i].pose={{q.x,q.y,q.z,q.w},{p.x,p.y,p.z}};
                        }
                        locked=true;
                    }
                }
                if(locked)layer.space=viewer;
                for(uint32_t i=0;i<2;++i){
                    const auto& pose=locked?still[i].pose:renderEyes[i].pose;
                    const auto& f=locked?still[i].fov:views[i].fov;
#ifdef OASIS_RUBIN
                    auto position=Touch::vec(pose.position);
                    auto rotation=Touch::quat(pose.orientation);
                    if(locked){position=geometry.rig.turn(position);rotation=geometry.rig*rotation;}
                    eyes.eye[i].set(geometry.camera+position,rotation,
                        std::tan(f.angleLeft),std::tan(f.angleRight),std::tan(f.angleDown),std::tan(f.angleUp),
                        float(rect.width),float(rect.height),.015f);
#else
                    eyes.eye[i].set(game.camera+Touch::vec(pose.position),Touch::quat(pose.orientation),
                        std::tan(f.angleLeft),std::tan(f.angleRight),std::tan(f.angleDown),std::tan(f.angleUp),
                        float(rect.width),float(rect.height),.015f*game.scale);
#endif
                    submitted[i].pose=locked?still[i].pose:views[i].pose; submitted[i].fov=f;
                    submitted[i].subImage={chain,{{0,0},{int32_t(rect.width),int32_t(rect.height)}},i};
                }
#ifndef OASIS_RUBIN
                Frame batch;
                bool shadows=false;
                if(game.portal.active()){
                    terrain.count=0;
                    game.portal.bench.pixelError=game.portal.bench.error(scene.error);
                    game.portal.bench.width=rect.width;game.portal.bench.height=rect.height;
                }else if(game.ride.active){
                    terrain.count=0;
                }else if(game.museum.active){
                    game.museum.report.width=rect.width;
                    game.museum.report.height=rect.height;
                    terrain.count=0;
                    gpu.prepareTrial(game,eyes,cuts,pack);
                }else{
                    pool.Recycle(retired);
                    retired.clear();
                    pool.changed.clear();
                    scene.world->populate(*scene.world,pool,cuts,retired);
                    batch=sample(game,*scene.world,cuts,pack,scene.error,false,&eyes,&terrain);
                    shadows=gpu.shade.update(game,*scene.world);
                }
#endif
                cpuMs=1000.*(Museum::clock()-cpuStart);
                cost.prepared();
                uint32_t index{};
                XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
                Xr(xrAcquireSwapchainImage(chain,&acquire,&index),"Acquire");
                XrSwapchainImageWaitInfo ready{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};ready.timeout=XR_INFINITE_DURATION;
                Xr(xrWaitSwapchainImage(chain,&ready),"Wait image");
                cost.acquired();
#ifdef OASIS_RUBIN
                gpu.render(index,eyes,game);
                cost.skip();
#else
                gpu.render(index,eyes,game,batch,shadows);
                game.portal.load=gpu.quarry.load;
                cpuMs+=gpu.recordMs;
                if(!game.museum.active && !game.ride.active && !game.portal.active()){
                    cost.measure(game,game.setting(Counter),gpu.gpuMs,batch.triangles);
                    cost.submitted(scene.game->mode);
                }else cost.skip();
#endif
                XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
                Xr(xrReleaseSwapchainImage(chain,&release),"Release");
                end.layers=&base;end.layerCount=1;
            }
        }
#ifdef OASIS_RUBIN
        if(!tracked){game.seat.suspend();game.pause();}
#else
        if(scene.game&&!tracked){
            scene.game->seat.suspend();scene.game->museum.pause();
            scene.game->portal.bench.previous=-1;
        }
#endif
        Xr(xrEndFrame(session,&end),"End frame");
#ifdef OASIS_RUBIN
        if(sample){
            auto& b=game.bench;
            b.submitted(game.course,Museum::clock(),displayHz,{cpuMs+gpu.recordMs,gpu.gpuMs,
                int(gpu.geometryData.mesh.size()/3+1),gpu.postMs},measured.width,measured.height);
            if(!b.active){
                game.cursor=Rubin::Race::Drive;
                game.message=b.summary();
            }
        }
#endif
#ifdef __ANDROID__
        if(firstImage && end.layerCount){
            QUEST_LOG("First stereo frame submitted");
            firstImage=false;
        }
#endif
    }
};
}

#ifdef OASIS_RUBIN
static int questGame(Quest& mobile){
    using namespace OASIS;
    try{
        const auto root=std::filesystem::path(mobile.activity->internalDataPath);
        std::filesystem::create_directories(root);
        auto game=std::make_unique<Rubin::Race>();
        game->load(root);
        Raster::Headset headset;
        headset.mobile=&mobile;
        headset.open();
        Rubin::Synth sound;
        sound.open();
        while(headset.Poll()&&!mobile.finish){
            if(mobile.save.exchange(false))game->seat.pending=true;
            if(!headset.running||!headset.focused||!mobile.ready()){
                sound.volume=0;
                game->pause();
            }
            if(!headset.running){
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            headset.tick(*game);
            game->save();
            sound.update(*game,headset.focused&&mobile.ready());
            if(game->quit&&!headset.exiting){
                Raster::Xr(xrRequestExitSession(headset.session),"Exit Rubin");headset.exiting=true;
            }
        }
        game->save();
        return 0;
    }catch(const std::exception& e){
        QUEST_LOG("Rubin failure %s",e.what());return 1;
    }
}
#else
#ifdef __ANDROID__
static int questGame(Quest& mobile){
    int argc=0;
    const char** argv=nullptr;
#else
int main(int argc,char** argv){
#endif
    using namespace OASIS;
    using namespace OASIS::Maree;
    try{
        std::string name=argc>1?argv[1]:"strategie";
        const std::map<std::string,Mode> modes{{"strategie",Strategy},{"marche",Walk},{"vol",Flight},{"tactique",Tactics}};
        if(!modes.contains(name))throw std::invalid_argument("strategie | marche | vol | tactique");
        uint32_t seed=argc>2?uint32_t(std::stoul(argv[2])):1993u;
#ifdef __ANDROID__
        const auto root=std::filesystem::path(mobile.activity->internalDataPath);
        std::filesystem::create_directories(root);
        const auto save=root/"maree-1993.sav";
        QUEST_LOG("Preparing campaign and MG2 catalog");
#else
        std::filesystem::create_directories("build/bin");
        const std::filesystem::path save="build/bin/maree-vulkan-"+std::to_string(seed)+".sav";
#endif
        Scene scene;
        auto game=std::make_shared<Game>(modes.at(name),seed);
        stage(scene,game,true);
        Archive::restore(*game,save);
        if(name=="vol") {game->enter(Walk); game->pilot.dismount(game->w); game->enter(Flight);}
        Nacre::Save journal;
        Strates::Journal digs;
#ifdef __ANDROID__
        digs.open(game->portal,root);
        journal.open(game->ride,root);
        QUEST_LOG("Terra ATC250ES / MG2 / %zu tiles",game->ride.ground.tiles.size());
        auto vehicle=std::async(std::launch::async,[manager=mobile.activity->assetManager]{
            std::unique_ptr<AAsset,decltype(&AAsset_close)> source(
                AAssetManager_open(manager,"red.mesh",AASSET_MODE_BUFFER),AAsset_close);
            if(!source||!AAsset_getBuffer(source.get())) throw std::runtime_error("ATC asset absent");
            return Raster::Lagoon::catalog(AAsset_getBuffer(source.get()),AAsset_getLength(source.get()));
        });
#endif
        const auto config=save.parent_path()/"quest-interface.cfg";
        game->prefs.read(config);
        auto savedPrefs=game->prefs.value;
        auto persist=[&]{
            digs.sync(game->portal,game->last,true);
            journal.sync(game->ride,game->last,true);
            if(game->prefs.value==savedPrefs) return;
            try { game->prefs.write(config); savedPrefs=game->prefs.value; }
            catch(const std::exception& e){
#ifdef __ANDROID__
                QUEST_LOG("Preferences: %s",e.what());
#endif
            }
        };
        std::cout<<"OASIS Vulkan / "<<name<<" / "<<seed<<" / MG2 "<<scene.error<<" px"<<std::endl;
        auto catalog=MG2::BuildCatalog(scene.models);
        MG2::Residency residency;
        residency.Init(catalog.groups,catalog.clusters,catalog.vertices.size(),catalog.indices.size());
        auto cuts=MG2::BuildCuts(catalog,residency);
        MG2::PartitionedPopulation pool;
        Raster::Pack pack(catalog,cuts);
        Raster::Headset headset;
#ifdef __ANDROID__
        while(!mobile.ready()&&!mobile.finish) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        if(mobile.finish) return 0;
        headset.mobile=&mobile;
#endif
        headset.open(&pack);
#if defined(_WIN32) || defined(__ANDROID__)
        Sound sound;
#ifdef __ANDROID__
        headset.gpu.lagoon.load(headset.gpu,vehicle.get(),headset.gpu.atlas);
        QUEST_LOG("OASIS ready / Maree / Terra / Strates");
        headset.gpu.audioReady=sound.open(mobile.activity->assetManager,headset.gpu.choir);
#else
        sound.open();
#endif
#endif
        MuseumWriter reports;
        const auto reportFolder=save.parent_path();
        MuseumWriter::restore(game->museum,reportFolder);
        while(headset.Poll()){
#ifdef __ANDROID__
            if(mobile.finish) break;
            if(mobile.save.exchange(false)){
                persist();
                Archive::save(*game,save);
                game->seat.pending=true;
            }
            if(!headset.running || !headset.focused || !mobile.ready()){
                sound.pause();
                game->museum.pause();
                game->portal.bench.previous=-1;
            }
#endif
            if(!headset.running){
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            const bool editing=game->menu!=Playing;
            headset.tick(scene,pool,cuts,pack);
            digs.sync(game->portal,game->last);
            journal.sync(game->ride,game->last);
            reports.collect(game->museum,reportFolder);
            if(editing && game->menu==Playing) persist();
#if defined(_WIN32) || defined(__ANDROID__)
            if(headset.focused) sound.play(*game);
#endif
            if(game->quit&&!headset.exiting){
                Raster::Xr(xrRequestExitSession(headset.session),"Exit session");
                headset.exiting=true;
            }
        }
        // An OS/session shutdown preserves the last restart point. B/Y explicitly cancels it.
        reports.collect(game->museum,reportFolder);
        persist();
        Archive::save(*game,save);
    }catch(const std::exception& e){
#ifdef __ANDROID__
        __android_log_print(ANDROID_LOG_ERROR,"OASIS","%s",e.what());
#endif
        std::cerr<<"OASIS Vulkan: "<<e.what()<<std::endl;
        return 1;
    }
    return 0;
}

#endif

#ifdef __ANDROID__
// Keep native_app_glue responsive during catalog generation and xrWaitFrame.
extern "C" void android_main(android_app* app){
    Quest mobile;
    mobile.activity=app->activity;
    app->userData=&mobile;
    app->onAppCmd=Quest::event;
    std::thread engine;
    bool closing=false;
    while(!app->destroyRequested){
        android_poll_source* src=nullptr;
        int events=0;
        int id=ALooper_pollOnce(30,nullptr,&events,reinterpret_cast<void**>(&src));
        if(id>=0 && src) src->process(app,src);
        if(!engine.joinable() && mobile.ready()){
            engine=std::thread([&]{
                JNIEnv* env=nullptr;
                auto vm=mobile.activity->vm;
                if(vm->AttachCurrentThread(&env,nullptr)==JNI_OK){
                    int rc=questGame(mobile);
                    QUEST_LOG("Session ended %d",rc);
                    vm->DetachCurrentThread();
                }else QUEST_LOG("JNI attach failed");
                mobile.done=true;
            });
        }
        if(mobile.done&&!closing&&!app->destroyRequested){
            closing=true;
            ANativeActivity_finish(mobile.activity);
        }
    }
    mobile.finish=true;
    if(engine.joinable()) engine.join();
}
#endif

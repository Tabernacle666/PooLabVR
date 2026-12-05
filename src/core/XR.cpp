#include "XR.h"
#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>
namespace OASIS {
namespace {
void Xr(XrResult r,const char* s){if(XR_FAILED(r)){char message[768];snprintf(message,sizeof(message),"%s (XrResult %d)",s,int(r));Fail(message);}}
Pose Convert(const XrPosef& p){return {{p.position.x,p.position.y,-p.position.z},{-p.orientation.x,-p.orientation.y,p.orientation.z,p.orientation.w}};}
XMMATRIX Projection(const XrFovf& f,float nearZ,float farZ){float l=std::tan(f.angleLeft),r=std::tan(f.angleRight),b=std::tan(f.angleDown),t=std::tan(f.angleUp);return XMMatrixSet(2/(r-l),0,0,0,0,2/(t-b),0,0,-(r+l)/(r-l),-(t+b)/(t-b),nearZ/(nearZ-farZ),1,0,0,nearZ*farZ/(farZ-nearZ),0);}
bool Valid(XrSpaceLocationFlags flags){return (flags&(XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT))==(XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);}
}
XrPath XR::Path(const char* p){XrPath r;Xr(xrStringToPath(instance_,p,&r),p);return r;}
std::string XR::PathString(XrPath path)const{if(path==XR_NULL_PATH)return {};uint32_t size=0;if(XR_FAILED(xrPathToString(instance_,path,0,&size,nullptr))||!size)return {};std::string out(size,'\0');if(XR_FAILED(xrPathToString(instance_,path,size,&size,out.data())))return {};if(!out.empty()&&out.back()=='\0')out.pop_back();return out;}
LARGE_INTEGER XR::ToQpc(XrTime time)const{LARGE_INTEGER qpc{};Xr(timeToQpc_(instance_,time,&qpc),"xrConvertTimeToWin32PerformanceCounterKHR");return qpc;}
template<class T> T Proc(XrInstance instance,const char* name){
    PFN_xrVoidFunction p{};Xr(xrGetInstanceProcAddr(instance,name,&p),name);
    if(!p)Fail(name);return reinterpret_cast<T>(p);
}
void XR::InitializeInstance(XRIdentity identity,InputSystem& inputSystem,TrackingMapping mapping){
    identity_=identity;inputSystem_=&inputSystem;mapping_=mapping;
    uint32_t n=0;Xr(xrEnumerateInstanceExtensionProperties(nullptr,0,&n,nullptr),"OpenXR extensions");
    std::vector<XrExtensionProperties> props(n,{XR_TYPE_EXTENSION_PROPERTIES});
    Xr(xrEnumerateInstanceExtensionProperties(nullptr,n,&n,props.data()),"OpenXR extensions");
    auto has=[&](const char* name){return std::any_of(props.begin(),props.end(),[&](const auto& p){return !std::strcmp(name,p.extensionName);});};
    std::vector<const char*> extensions={XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME,XR_KHR_COMPOSITION_LAYER_DEPTH_EXTENSION_NAME,XR_KHR_WIN32_CONVERT_PERFORMANCE_COUNTER_TIME_EXTENSION_NAME};
    for(auto name:extensions)if(!has(name))Fail(name);
    if(has(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME))extensions.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
#ifdef XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME
    touchPlusExtension_=has(XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME);
    if(touchPlusExtension_)extensions.push_back(XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME);
#endif
    XrInstanceCreateInfo c{XR_TYPE_INSTANCE_CREATE_INFO};
    strcpy_s(c.applicationInfo.applicationName,identity_.application);strcpy_s(c.applicationInfo.engineName,identity_.engine);
    c.applicationInfo.applicationVersion=identity_.version;c.applicationInfo.engineVersion=identity_.version;
    c.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
    c.enabledExtensionCount=uint32_t(extensions.size());c.enabledExtensionNames=extensions.data();
    Xr(xrCreateInstance(&c,&instance_),"xrCreateInstance");
    timeToQpc_=Proc<PFN_xrConvertTimeToWin32PerformanceCounterKHR>(instance_,"xrConvertTimeToWin32PerformanceCounterKHR");
    XrSystemGetInfo s{XR_TYPE_SYSTEM_GET_INFO};s.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    Xr(xrGetSystem(instance_,&s,&system_),"xrGetSystem");
    if(has(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME)){
        refresh_=Proc<PFN_xrRequestDisplayRefreshRateFB>(instance_,"xrRequestDisplayRefreshRateFB");
        getRefresh_=Proc<PFN_xrGetDisplayRefreshRateFB>(instance_,"xrGetDisplayRefreshRateFB");
    }
    XMStoreFloat4x4(&trackingToWorld_,XMMatrixIdentity());XMStoreFloat4x4(&rawToStable_,XMMatrixIdentity());
}
void XR::InitializeSession(){
    if(!inputSystem_||!inputSystem_->FreezePhysicalControls())Fail("OpenXR input registry");
    XrGraphicsRequirementsVulkan2KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN2_KHR};
    Xr(Proc<PFN_xrGetVulkanGraphicsRequirements2KHR>(instance_,"xrGetVulkanGraphicsRequirements2KHR")(instance_,system_,&req),"Vulkan graphics requirements");
    // The runtime determines the supported API range and the physical device.
    const XrVersion preferred=XR_MAKE_VERSION(1,3,0);
    const XrVersion version=std::clamp(preferred,req.minApiVersionSupported,req.maxApiVersionSupported);
    if(version<XR_MAKE_VERSION(1,2,0))Fail("Forest ray queries require OpenXR Vulkan 1.2 or newer");
    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};ai.pApplicationName="OASIS";ai.applicationVersion=1;
    ai.pEngineName="OASIS";ai.engineVersion=1;
    ai.apiVersion=VK_MAKE_API_VERSION(0,XR_VERSION_MAJOR(version),XR_VERSION_MINOR(version),XR_VERSION_PATCH(version));
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};ci.pApplicationInfo=&ai;
    XrVulkanInstanceCreateInfoKHR xi{XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR};xi.systemId=system_;
    xi.pfnGetInstanceProcAddr=vkGetInstanceProcAddr;xi.vulkanCreateInfo=&ci;
    VkResult vr=VK_SUCCESS;
    Xr(Proc<PFN_xrCreateVulkanInstanceKHR>(instance_,"xrCreateVulkanInstanceKHR")(instance_,&xi,&vkInstance_,&vr),"xrCreateVulkanInstanceKHR");Vk(vr,"vkCreateInstance");
    XrVulkanGraphicsDeviceGetInfoKHR gi{XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR};gi.systemId=system_;gi.vulkanInstance=vkInstance_;
    Xr(Proc<PFN_xrGetVulkanGraphicsDevice2KHR>(instance_,"xrGetVulkanGraphicsDevice2KHR")(instance_,&gi,&physical_),"xrGetVulkanGraphicsDevice2KHR");
    uint32_t n=0;vkGetPhysicalDeviceQueueFamilyProperties(physical_,&n,nullptr);
    std::vector<VkQueueFamilyProperties> queues(n);vkGetPhysicalDeviceQueueFamilyProperties(physical_,&n,queues.data());
    auto q=std::find_if(queues.begin(),queues.end(),[](auto& p){return p.queueCount&&((p.queueFlags&(VK_QUEUE_GRAPHICS_BIT|VK_QUEUE_COMPUTE_BIT))==(VK_QUEUE_GRAPHICS_BIT|VK_QUEUE_COMPUTE_BIT));});
    if(q==queues.end())Fail("Vulkan graphics queue unavailable");queueFamily_=uint32_t(q-queues.begin());
    // Sparse binding may use the graphics queue or a dedicated family.
    auto sq=q;
    if(!(q->queueFlags&VK_QUEUE_SPARSE_BINDING_BIT))sq=std::find_if(queues.begin(),queues.end(),[](const auto& p){return p.queueCount&&(p.queueFlags&VK_QUEUE_SPARSE_BINDING_BIT);});
    if(sq==queues.end())Fail("Vulkan sparse binding queue unavailable");
    sparseQueueFamily_=uint32_t(sq-queues.begin());
    float priority=1.f;
    VkDeviceQueueCreateInfo qi[2]{};
    qi[0]={VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};qi[0].queueFamilyIndex=queueFamily_;qi[0].queueCount=1;qi[0].pQueuePriorities=&priority;
    qi[1]=qi[0];qi[1].queueFamilyIndex=sparseQueueFamily_;
    uint32_t extensionCount=0;Vk(vkEnumerateDeviceExtensionProperties(physical_,nullptr,&extensionCount,nullptr),"Vulkan device extensions");
    std::vector<VkExtensionProperties> extensions(extensionCount);
    Vk(vkEnumerateDeviceExtensionProperties(physical_,nullptr,&extensionCount,extensions.data()),"Vulkan device extensions");
    const char* required[]={
        VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME,
        VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,
        VK_NV_CLUSTER_ACCELERATION_STRUCTURE_EXTENSION_NAME,
        VK_KHR_RAY_QUERY_EXTENSION_NAME,
        VK_NV_PARTITIONED_ACCELERATION_STRUCTURE_EXTENSION_NAME
    };
    for(const auto* name:required)
        if(std::none_of(extensions.begin(),extensions.end(),[&](const auto& p){return std::strcmp(p.extensionName,name)==0;}))Fail(name);
    VkPhysicalDeviceBufferDeviceAddressFeatures bda{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR as{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
    VkPhysicalDeviceClusterAccelerationStructureFeaturesNV clas{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CLUSTER_ACCELERATION_STRUCTURE_FEATURES_NV};
    VkPhysicalDeviceRayQueryFeaturesKHR ray{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    VkPhysicalDevicePartitionedAccelerationStructureFeaturesNV ptlas{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PARTITIONED_ACCELERATION_STRUCTURE_FEATURES_NV};
    bda.pNext=&as;as.pNext=&clas;clas.pNext=&ray;ray.pNext=&ptlas;
    VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};features.pNext=&bda;
    vkGetPhysicalDeviceFeatures2(physical_,&features);
    if(!bda.bufferDeviceAddress||!as.accelerationStructure||!clas.clusterAccelerationStructure||!ray.rayQuery||!ptlas.partitionedAccelerationStructure||!features.features.shaderInt64||!features.features.fragmentStoresAndAtomics||!features.features.sparseBinding||!features.features.sparseResidencyBuffer)
        Fail("Required Vulkan cluster acceleration structure/ray query features unavailable");
    bda={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
    as={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
    clas={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CLUSTER_ACCELERATION_STRUCTURE_FEATURES_NV};
    ray={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    ptlas={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PARTITIONED_ACCELERATION_STRUCTURE_FEATURES_NV};
    bda.pNext=&as;as.pNext=&clas;clas.pNext=&ray;ray.pNext=&ptlas;
    bda.bufferDeviceAddress=VK_TRUE;as.accelerationStructure=VK_TRUE;clas.clusterAccelerationStructure=VK_TRUE;ray.rayQuery=VK_TRUE;ptlas.partitionedAccelerationStructure=VK_TRUE;
    VkPhysicalDeviceFeatures enabled{};enabled.shaderInt64=VK_TRUE;enabled.fragmentStoresAndAtomics=VK_TRUE;enabled.sparseBinding=VK_TRUE;enabled.sparseResidencyBuffer=VK_TRUE;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};di.queueCreateInfoCount=sparseQueueFamily_==queueFamily_?1u:2u;di.pQueueCreateInfos=qi;
    di.pNext=&bda;di.pEnabledFeatures=&enabled;di.enabledExtensionCount=uint32_t(sizeof(required)/sizeof(required[0]));di.ppEnabledExtensionNames=required;
    XrVulkanDeviceCreateInfoKHR xd{XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR};xd.systemId=system_;xd.pfnGetInstanceProcAddr=vkGetInstanceProcAddr;
    xd.vulkanPhysicalDevice=physical_;xd.vulkanCreateInfo=&di;
    Xr(Proc<PFN_xrCreateVulkanDeviceKHR>(instance_,"xrCreateVulkanDeviceKHR")(instance_,&xd,&device_,&vr),"xrCreateVulkanDeviceKHR");Vk(vr,"vkCreateDevice");
    vkGetDeviceQueue(device_,queueFamily_,0,&queue_);
    vkGetDeviceQueue(device_,sparseQueueFamily_,0,&sparseQueue_);
    XrGraphicsBindingVulkan2KHR binding{XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR};
    binding.instance=vkInstance_;binding.physicalDevice=physical_;binding.device=device_;binding.queueFamilyIndex=queueFamily_;binding.queueIndex=0;
    XrSessionCreateInfo c{XR_TYPE_SESSION_CREATE_INFO};c.next=&binding;c.systemId=system_;
    Xr(xrCreateSession(instance_,&c,&session_),"xrCreateSession Vulkan");
    Xr(xrEnumerateReferenceSpaces(session_,0,&n,nullptr),"reference spaces");
    std::vector<XrReferenceSpaceType> types(n);Xr(xrEnumerateReferenceSpaces(session_,n,&n,types.data()),"reference spaces");
    stage_=std::find(types.begin(),types.end(),XR_REFERENCE_SPACE_TYPE_STAGE)!=types.end();
    XrReferenceSpaceCreateInfo s{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};s.referenceSpaceType=stage_?XR_REFERENCE_SPACE_TYPE_STAGE:XR_REFERENCE_SPACE_TYPE_LOCAL;s.poseInReferenceSpace.orientation.w=1;
    Xr(xrCreateReferenceSpace(session_,&s,&space_),"tracking space");s.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_VIEW;
    Xr(xrCreateReferenceSpace(session_,&s,&viewSpace_),"view space");
    hands_={Path("/user/hand/left"),Path("/user/hand/right")};Actions();Swapchains();
}
XrAction XR::Action(const char* name,XrActionType type){XrAction a{};XrActionCreateInfo c{XR_TYPE_ACTION_CREATE_INFO};strcpy_s(c.actionName,name);strcpy_s(c.localizedActionName,name);c.actionType=type;c.countSubactionPaths=HandCount;c.subactionPaths=hands_.data();Xr(xrCreateAction(physicalActionsSet_,&c,&a),name);return a;}
void XR::SuggestProfile(const char* profile,uint32_t){
    std::vector<XrActionSuggestedBinding> bindings;
    std::array<std::vector<PhysicalControlId>,HandCount> available;
    auto add=[&](const char* control,uint32_t hand,const char* suffix){
        auto id=inputSystem_->FindPhysicalControl(control);if(!id)return;
        std::string path=hand?"/user/hand/right":"/user/hand/left";path+=suffix;
        bindings.push_back({physicalActions_[id.value],Path(path.c_str())});available[hand].push_back(id);
    };
    for(uint32_t hand=0;hand<HandCount;++hand){
        add("thumbstick",hand,"/input/thumbstick");
        add("thumbstick_click",hand,"/input/thumbstick/click");
        add("grip_pose",hand,"/input/grip/pose");
        add("squeeze",hand,"/input/squeeze/value");
        add("haptic",hand,"/output/haptic");
    }
    add("primary_click",0,"/input/x/click");
    add("primary_click",1,"/input/a/click");
    add("trigger_value",0,"/input/trigger/value");
    add("secondary_click",1,"/input/b/click");
    add("trigger_value",1,"/input/trigger/value");
    add("secondary_click",0,"/input/y/click");
    add("menu_click",0,"/input/menu/click");
    XrInteractionProfileSuggestedBinding suggested{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    suggested.interactionProfile=Path(profile);suggested.countSuggestedBindings=uint32_t(bindings.size());suggested.suggestedBindings=bindings.data();
    const auto result=xrSuggestInteractionProfileBindings(instance_,&suggested);
    if(result==XR_ERROR_PATH_UNSUPPORTED)return;
    Xr(result,"xrSuggestInteractionProfileBindings");suggestedProfiles_.push_back({profile,std::move(available)});
}
void XR::Pulse(uint32_t hand,float amplitude,XrDuration duration){
    const auto id=inputSystem_->FindPhysicalControl("haptic");
    if(!id||hand>=hands_.size())return;
    XrHapticActionInfo action{XR_TYPE_HAPTIC_ACTION_INFO};
    action.action=physicalActions_[id.value];action.subactionPath=hands_[hand];
    XrHapticVibration vibration{XR_TYPE_HAPTIC_VIBRATION};
    vibration.duration=duration;vibration.frequency=XR_FREQUENCY_UNSPECIFIED;
    vibration.amplitude=std::clamp(amplitude,0.f,1.f);
    const auto result=xrApplyHapticFeedback(session_,&action,reinterpret_cast<const XrHapticBaseHeader*>(&vibration));
    if(result!=XR_SUCCESS&&result!=XR_SESSION_NOT_FOCUSED&&result!=XR_ERROR_PATH_UNSUPPORTED)
        OutputDebugStringA("OASIS: OpenXR haptic output rejected\n");
}
void XR::Actions(){if(!inputSystem_)Fail("InputSystem is required before OpenXR actions");if(!inputSystem_->PhysicalControlsFrozen())Fail("Physical input registry must be frozen before OpenXR action creation");const uint32_t expectedPhysicalControls=inputSystem_->PhysicalCount();if(expectedPhysicalControls>physicalActions_.size())Fail("Physical input registry exceeds OpenXR action capacity");XrActionSetCreateInfo c{XR_TYPE_ACTION_SET_CREATE_INFO};strcpy_s(c.actionSetName,"physical");strcpy_s(c.localizedActionSetName,"Physical");Xr(xrCreateActionSet(instance_,&c,&physicalActionsSet_),"physical action set");auto xrType=[](InputActionType type){switch(type){case InputActionType::Boolean:return XR_ACTION_TYPE_BOOLEAN_INPUT;case InputActionType::Float:return XR_ACTION_TYPE_FLOAT_INPUT;case InputActionType::Vector2:return XR_ACTION_TYPE_VECTOR2F_INPUT;case InputActionType::Pose:return XR_ACTION_TYPE_POSE_INPUT;case InputActionType::Haptic:return XR_ACTION_TYPE_VIBRATION_OUTPUT;}Fail("Invalid physical input type");};uint32_t createdPhysicalControls=0;for(const auto& info:inputSystem_->PhysicalControls()){if(info.id.value!=createdPhysicalControls)Fail("Physical input registry must be contiguous before OpenXR action creation");physicalActions_[info.id.value]=Action(info.name.c_str(),xrType(info.type));++createdPhysicalControls;}suggestedProfiles_.clear();if(touchPlusExtension_)SuggestProfile("/interaction_profiles/meta/touch_controller_plus",1);SuggestProfile("/interaction_profiles/oculus/touch_controller",2);if(createdPhysicalControls!=expectedPhysicalControls||inputSystem_->PhysicalCount()!=expectedPhysicalControls)Fail("Physical input registry changed while building OpenXR action catalog");XrSessionActionSetsAttachInfo attached{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};attached.countActionSets=1;attached.actionSets=&physicalActionsSet_;Xr(xrAttachSessionActionSets(session_,&attached),"attach physical action set");for(const auto& info:inputSystem_->PhysicalControls())if(info.type==InputActionType::Pose)for(uint32_t hand=0;hand<HandCount;hand++){XrActionSpaceCreateInfo pose{XR_TYPE_ACTION_SPACE_CREATE_INFO};pose.subactionPath=hands_[hand];pose.poseInActionSpace.orientation.w=1;pose.action=physicalActions_[info.id.value];Xr(xrCreateActionSpace(session_,&pose,&poseSpaces_[info.id.value][hand]),"physical pose action space");}}
void XR::UpdateInteractionProfiles(){if(!inputSystem_||!session_)return;for(uint32_t hand=0;hand<HandCount;hand++){XrInteractionProfileState state{XR_TYPE_INTERACTION_PROFILE_STATE};XrResult result=xrGetCurrentInteractionProfile(session_,hands_[hand],&state);if(XR_FAILED(result)){if(result==XR_ERROR_SESSION_NOT_RUNNING)continue;Xr(result,"xrGetCurrentInteractionProfile");}std::string profile=PathString(state.interactionProfile);std::vector<PhysicalControlId> available;for(const auto& p:suggestedProfiles_)if(p.path==profile){available=p.available[hand];break;}
    inputSystem_->SetInteractionProfile(hand,profile,available);}}
void XR::Swapchains(){
    uint32_t n=0;Xr(xrEnumerateViewConfigurationViews(instance_,system_,viewConfigurationType_,0,&n,nullptr),"stereo views");
    if(n!=MaxViews)Fail("OpenXR stereo required");viewCount_=n;
    std::array<XrViewConfigurationView,MaxViews> views{};for(auto& v:views)v={XR_TYPE_VIEW_CONFIGURATION_VIEW};
    Xr(xrEnumerateViewConfigurationViews(instance_,system_,viewConfigurationType_,n,&n,views.data()),"stereo views");
    width_=std::min(std::max(views[0].recommendedImageRectWidth,views[1].recommendedImageRectWidth),std::min(views[0].maxImageRectWidth,views[1].maxImageRectWidth));
    height_=std::min(std::max(views[0].recommendedImageRectHeight,views[1].recommendedImageRectHeight),std::min(views[0].maxImageRectHeight,views[1].maxImageRectHeight));
    Xr(xrEnumerateSwapchainFormats(session_,0,&n,nullptr),"swapchain formats");std::vector<int64_t> formats(n);
    Xr(xrEnumerateSwapchainFormats(session_,n,&n,formats.data()),"swapchain formats");
    auto choose=[&](std::initializer_list<VkFormat> choices,VkFormatFeatureFlags feature){
        for(auto f:choices){VkFormatProperties p{};vkGetPhysicalDeviceFormatProperties(physical_,f,&p);
            if(std::find(formats.begin(),formats.end(),int64_t(f))!=formats.end()&&(p.optimalTilingFeatures&feature)==feature)return f;}
        Fail("No compatible OpenXR Vulkan swapchain format");
    };
    format_=choose({VK_FORMAT_R8G8B8A8_SRGB,VK_FORMAT_B8G8R8A8_SRGB},VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT);
    depthFormat_=choose({VK_FORMAT_D32_SFLOAT,VK_FORMAT_D16_UNORM},VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);
    auto create=[&](XrSwapchain& sc,std::vector<XrSwapchainImageVulkan2KHR>& images,VkFormat f,XrSwapchainUsageFlags usage){
        XrSwapchainCreateInfo c{XR_TYPE_SWAPCHAIN_CREATE_INFO};c.usageFlags=usage;c.format=f;c.sampleCount=1;c.width=width_;c.height=height_;
        c.faceCount=1;c.arraySize=viewCount_;c.mipCount=1;Xr(xrCreateSwapchain(session_,&c,&sc),"Vulkan swapchain");
        uint32_t count=0;Xr(xrEnumerateSwapchainImages(sc,0,&count,nullptr),"swapchain images");
        images.resize(count,{XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR});
        Xr(xrEnumerateSwapchainImages(sc,count,&count,reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())),"swapchain images");
    };
    create(color_,colors_,format_,XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT);
    create(depth_,depths_,depthFormat_,XR_SWAPCHAIN_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
}
void XR::PollEvents(){XrEventDataBuffer e{XR_TYPE_EVENT_DATA_BUFFER};while(xrPollEvent(instance_,&e)==XR_SUCCESS){if(e.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED){state_=reinterpret_cast<XrEventDataSessionStateChanged*>(&e)->state;if(state_==XR_SESSION_STATE_READY){XrSessionBeginInfo b{XR_TYPE_SESSION_BEGIN_INFO};b.primaryViewConfigurationType=viewConfigurationType_;Xr(xrBeginSession(session_,&b),"begin session");running_=true;UpdateInteractionProfiles();if(refresh_)refresh_(session_,RequestedHeadsetHz);
        headsetTargetHz_=RequestedHeadsetHz;
        float activeHz{};
        if(getRefresh_&&XR_SUCCEEDED(getRefresh_(session_,&activeHz))&&std::isfinite(activeHz)&&activeHz>0.f)
            headsetTargetHz_=activeHz;
    }else if(state_==XR_SESSION_STATE_STOPPING){ReleaseHeldSwapchains();Xr(xrEndSession(session_),"end session");running_=false;for(uint32_t h=0;h<HandCount;h++)inputSystem_->SetInteractionProfile(h,{},{});if(mapping_.event)mapping_.event(mapping_.context,TrackingEvent::SessionStopped);}else if(state_==XR_SESSION_STATE_EXITING||state_==XR_SESSION_STATE_LOSS_PENDING)exit_=true;}else if(e.type==XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB){
        const auto activeHz=reinterpret_cast<const XrEventDataDisplayRefreshRateChangedFB*>(&e)->toDisplayRefreshRate;
        if(std::isfinite(activeHz)&&activeHz>0.f)headsetTargetHz_=activeHz;
    }else if(e.type==XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED)UpdateInteractionProfiles();else if(e.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)exit_=true;else if(e.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING){
        const auto change=*reinterpret_cast<const XrEventDataReferenceSpaceChangePending*>(&e);
        if(change.session==session_&&change.referenceSpaceType==(stage_?XR_REFERENCE_SPACE_TYPE_STAGE:XR_REFERENCE_SPACE_TYPE_LOCAL)){
            const auto where=std::upper_bound(pendingSpaceChanges_.begin(),pendingSpaceChanges_.end(),change.changeTime,
                [](XrTime time,const auto& item){return time<item.changeTime;});
            pendingSpaceChanges_.insert(where,change);
        }
    }e={XR_TYPE_EVENT_DATA_BUFFER};}}
void XR::ApplyReferenceSpaceChanges(XrTime time){
    while(!pendingSpaceChanges_.empty()&&pendingSpaceChanges_.front().changeTime<=time){
        const auto change=pendingSpaceChanges_.front();pendingSpaceChanges_.erase(pendingSpaceChanges_.begin());
        
        if(change.poseValid){
            // OpenXR gives the new origin in the previous space. Row-vector
            // composition keeps all tracked poses in one stable tracking basis.
            XMStoreFloat4x4(&rawToStable_,Matrix(Convert(change.poseInPreviousSpace))*XMLoadFloat4x4(&rawToStable_));
            if(mapping_.event)mapping_.event(mapping_.context,TrackingEvent::ReferenceSpaceRebased);
        }else{
            if(mapping_.event)mapping_.event(mapping_.context,TrackingEvent::ReferenceSpaceChanged);
        }
    }
}
void XR::RequestExit(){if(running_)Xr(xrRequestExitSession(session_),"request session exit");}
void XR::LocateInput(XRFrame& f,bool pollControllers){
    ApplyReferenceSpaceChanges(f.displayTime);
    const auto rawToStable=XMLoadFloat4x4(&rawToStable_);
    PhysicalFrame physical{};physical.frameId=f.input.frameId;physical.targetDisplayTime=f.input.targetDisplayTime;physical.targetDisplayQpc=f.input.targetDisplayQpc;physical.time=f.input.time;physical.focused=state_==XR_SESSION_STATE_FOCUSED;physical.controlCount=inputSystem_->PhysicalCount();
    if(pollControllers){
        for(const auto& info:inputSystem_->PhysicalControls()){
            if(info.type==InputActionType::Pose||info.type==InputActionType::Haptic)continue;
            for(uint32_t hand=0;hand<HandCount;hand++){
                XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO};g.action=physicalActions_[info.id.value];g.subactionPath=hands_[hand];auto& out=physical.State(info.id);
                if(info.type==InputActionType::Boolean){XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};Xr(xrGetActionStateBoolean(session_,&g,&state),"physical boolean action");out.active[hand]=physical.focused&&state.isActive;out.down[hand]=out.active[hand]&&state.currentState;}
                else if(info.type==InputActionType::Float){XrActionStateFloat state{XR_TYPE_ACTION_STATE_FLOAT};Xr(xrGetActionStateFloat(session_,&g,&state),"physical float action");out.active[hand]=physical.focused&&state.isActive;out.scalar[hand]=out.active[hand]?state.currentState:0.f;}
                else if(info.type==InputActionType::Vector2){XrActionStateVector2f state{XR_TYPE_ACTION_STATE_VECTOR2F};Xr(xrGetActionStateVector2f(session_,&g,&state),"physical vector action");out.active[hand]=physical.focused&&state.isActive;out.vector[hand]=out.active[hand]?XMFLOAT2{state.currentState.x,state.currentState.y}:XMFLOAT2{};}
                inputSystem_->ObservePhysicalActivity(info.id,hand,out.active[hand]);
            }
        }
        inputSystem_->ResolveFrame(physical,f.input);
    }else{
        f.input.focused=physical.focused;
    }
    XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};Xr(xrLocateSpace(viewSpace_,space_,f.displayTime,&head),"head pose");bool headValid=Valid(head.locationFlags);f.headValid=headValid;Pose raw;if(headValid)raw=FromMatrix(Matrix(Convert(head.pose))*rawToStable);
    if(pollControllers){
        for(const auto& info:inputSystem_->PhysicalControls())if(info.type==InputActionType::Pose)for(uint32_t hand=0;hand<HandCount;hand++){
            XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO};g.action=physicalActions_[info.id.value];g.subactionPath=hands_[hand];XrActionStatePose active{XR_TYPE_ACTION_STATE_POSE};Xr(xrGetActionStatePose(session_,&g,&active),"physical pose action");
            XrSpaceVelocity velocity{XR_TYPE_SPACE_VELOCITY};XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};location.next=&velocity;Xr(xrLocateSpace(poseSpaces_[info.id.value][hand],space_,f.displayTime,&location),"physical action pose");
            auto& out=physical.State(info.id);auto& pose=out.pose[hand];pose.tracked=physical.focused&&active.isActive&&Valid(location.locationFlags);out.active[hand]=pose.tracked;inputSystem_->ObservePhysicalActivity(info.id,hand,active.isActive);if(!pose.tracked)continue;
            pose.pose=FromMatrix(Matrix(Convert(location.pose))*rawToStable);
            pose.velocity=(velocity.velocityFlags&XR_SPACE_VELOCITY_LINEAR_VALID_BIT)?XMFLOAT3{velocity.linearVelocity.x,velocity.linearVelocity.y,-velocity.linearVelocity.z}:XMFLOAT3{};
            pose.angularVelocity=(velocity.velocityFlags&XR_SPACE_VELOCITY_ANGULAR_VALID_BIT)?XMFLOAT3{-velocity.angularVelocity.x,-velocity.angularVelocity.y,velocity.angularVelocity.z}:XMFLOAT3{};
            pose.velocity=TransformDirection(pose.velocity,rawToStable);
            pose.angularVelocity=TransformDirection(pose.angularVelocity,rawToStable);
        }
        inputSystem_->ResolvePoses(physical,f.input);
    }
    if(mapping_.frame&&mapping_.frame(mapping_.context,f.input,headValid?&raw:nullptr,stage_,trackingToWorld_))xrRequestExitSession(session_);
    else if(!mapping_.frame&&headValid)f.input.head=FromMatrix(Matrix(raw)*XMLoadFloat4x4(&trackingToWorld_));
    if(!pollControllers)return;
    auto tracking=XMLoadFloat4x4(&trackingToWorld_);
    for(const auto& info:inputSystem_->PhysicalControls())if(info.type==InputActionType::Pose)for(auto& pose:physical.State(info.id).pose)if(pose.tracked){
        pose.pose=FromMatrix(Matrix(pose.pose)*tracking);
        XMStoreFloat3(&pose.velocity,XMVector3TransformNormal(XMLoadFloat3(&pose.velocity),tracking));
        const auto angular=XMVector3TransformNormal(XMLoadFloat3(&pose.angularVelocity),tracking);
        XMStoreFloat3(&pose.angularVelocity,XMVectorScale(angular,1.f/f.input.sceneUnitsPerMeter));
    }
    inputSystem_->ResolvePoses(physical,f.input);
}
bool XR::BeginFrame(XRFrame& f,double* waitMilliseconds,bool pollControllers){f={};if(!running_)return false;XrFrameWaitInfo w{XR_TYPE_FRAME_WAIT_INFO};XrFrameState s{XR_TYPE_FRAME_STATE};{
        const int64_t start=waitMilliseconds?QpcCounter():0;
        XrResult result=xrWaitFrame(session_,&w,&s);
        if(waitMilliseconds)*waitMilliseconds=1000.0*QpcSeconds(QpcCounter()-start);
        Xr(result,"xrWaitFrame");
    }XrFrameBeginInfo b{XR_TYPE_FRAME_BEGIN_INFO};{
        XrResult result=xrBeginFrame(session_,&b);
        Xr(result,"xrBeginFrame");
    }f.begun=true;f.viewCount=viewCount_;f.input.actionCount=inputSystem_->ActionCount();f.input.frameId=++frameSerial_;f.displayTime=s.predictedDisplayTime;f.displayPeriod=s.predictedDisplayPeriod>0?s.predictedDisplayPeriod:13888889;f.render=s.shouldRender;LARGE_INTEGER targetQpc=ToQpc(f.displayTime);f.input.targetDisplayTime=static_cast<int64_t>(f.displayTime);f.input.targetDisplayQpc=targetQpc.QuadPart;f.input.time=QpcSeconds(targetQpc.QuadPart);
    if(pollControllers){
        XrActiveActionSet a{physicalActionsSet_,XR_NULL_PATH};
        XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};sync.countActiveActionSets=1;sync.activeActionSets=&a;
        const XrResult synced=xrSyncActions(session_,&sync);
        if(XR_FAILED(synced)&&synced!=XR_SESSION_NOT_FOCUSED)Xr(synced,"xrSyncActions");
    }
    LocateInput(f,pollControllers);
    return true;
}
bool XR::AcquireSwapchains(XRFrame& f){
    if(!f.begun||!f.render||f.ready)return f.ready;
    // A rejected render never submitted writes to these images. Reuse the
    // already-waited pair instead of acquiring a second pair.
    if(!swapchainsHeld_){
        XrSwapchainImageAcquireInfo ainfo{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wi.timeout=XR_INFINITE_DURATION;
        Xr(xrAcquireSwapchainImage(color_,&ainfo,&heldColor_),"acquire color");
        Xr(xrWaitSwapchainImage(color_,&wi),"wait color");
        Xr(xrAcquireSwapchainImage(depth_,&ainfo,&heldDepth_),"acquire depth");
        Xr(xrWaitSwapchainImage(depth_,&wi),"wait depth");
        swapchainsHeld_=true;
    }
    f.color=heldColor_;f.depth=heldDepth_;f.ready=true;
    return true;
}
void XR::ReleaseHeldSwapchains(){
    if(!swapchainsHeld_)return;
    XrSwapchainImageReleaseInfo r{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    Xr(xrReleaseSwapchainImage(color_,&r),"release color");
    Xr(xrReleaseSwapchainImage(depth_,&r),"release depth");
    swapchainsHeld_=false;
}
void XR::LocateLate(XRFrame& f){
    XrViewLocateInfo l{XR_TYPE_VIEW_LOCATE_INFO};l.viewConfigurationType=viewConfigurationType_;l.displayTime=f.displayTime;l.space=space_;
    XrViewState state{XR_TYPE_VIEW_STATE};uint32_t n=0;for(auto& v:views_)v={XR_TYPE_VIEW};
    Xr(xrLocateViews(session_,&l,&state,viewCount_,&n,views_.data()),"xrLocateViews");
    f.tracked=n==viewCount_&&(state.viewStateFlags&XR_VIEW_STATE_POSITION_VALID_BIT)&&(state.viewStateFlags&XR_VIEW_STATE_ORIENTATION_VALID_BIT);
    if(!f.tracked)return;
    const auto tracking=XMLoadFloat4x4(&rawToStable_)*XMLoadFloat4x4(&trackingToWorld_);
    XMFLOAT3 correction{};
    if(mapping_.constrainCamera){
        const auto left=TransformPoint(Convert(views_[0].pose).p,tracking);
        const auto right=TransformPoint(Convert(views_[1].pose).p,tracking);
        const auto center=Scale(Add(left,right),.5f);
        auto safe=center;
        if(!mapping_.constrainCamera(mapping_.context,safe,.16f+.5f*Length(Sub(left,right)))){
            f.tracked=false;return;
        }
        correction=Sub(safe,center);
    }
    for(uint32_t i=0;i<viewCount_;++i){
        const auto eye=Matrix(Convert(views_[i].pose))*tracking*XMMatrixTranslation(correction.x,correction.y,correction.z);
        const auto projection=Projection(views_[i].fov,NearZ,f.input.farClipMeters);
        XMStoreFloat4x4(&f.vp[i],XMMatrixInverse(nullptr,eye)*projection);
        const auto pose=FromMatrix(eye);const float pixels=std::max(float(width_)*XMVectorGetX(projection.r[0]),float(height_)*XMVectorGetY(projection.r[1]))*.5f;
        f.eyePixels[i]={pose.p.x,pose.p.y,pose.p.z,pixels};
        if(i==0)XMStoreFloat3(&f.viewForward,eye.r[2]);
    }
}
void XR::EndFrame(const XRFrame& f){
    if(!f.begun)return;
    const bool fresh=f.render&&f.ready&&f.tracked&&f.submitted;
    if(swapchainsHeld_)ReleaseHeldSwapchains();
    std::array<XrCompositionLayerProjectionView,MaxViews> p{};
    std::array<XrCompositionLayerDepthInfoKHR,MaxViews> d{};
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    const XrCompositionLayerBaseHeader* layers[]={reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer)};
    if(fresh){
        for(uint32_t i=0;i<viewCount_;++i){
            d[i]={XR_TYPE_COMPOSITION_LAYER_DEPTH_INFO_KHR};
            d[i].subImage={depth_,{{0,0},{int32_t(width_),int32_t(height_)}},i};
            d[i].minDepth=0.f;d[i].maxDepth=1.f;d[i].nearZ=f.input.farClipMeters;d[i].farZ=NearZ;
            p[i]={XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};p[i].next=&d[i];p[i].pose=views_[i].pose;p[i].fov=views_[i].fov;
            p[i].subImage={color_,{{0,0},{int32_t(width_),int32_t(height_)}},i};
        }
        layer.space=space_;layer.viewCount=viewCount_;layer.views=p.data();
    }
    XrFrameEndInfo e{XR_TYPE_FRAME_END_INFO};e.displayTime=f.displayTime;e.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    e.layerCount=fresh?1u:0u;e.layers=fresh?layers:nullptr;Xr(xrEndFrame(session_,&e),"xrEndFrame");
}
XR::~XR(){
    if(device_)vkDeviceWaitIdle(device_);
    if(color_)xrDestroySwapchain(color_);if(depth_)xrDestroySwapchain(depth_);
    for(auto& action:poseSpaces_)for(auto space:action)if(space)xrDestroySpace(space);
    if(viewSpace_)xrDestroySpace(viewSpace_);if(space_)xrDestroySpace(space_);
    if(session_)xrDestroySession(session_);if(physicalActionsSet_)xrDestroyActionSet(physicalActionsSet_);
    if(device_)vkDestroyDevice(device_,nullptr);if(vkInstance_)vkDestroyInstance(vkInstance_,nullptr);
    if(instance_)xrDestroyInstance(instance_);
}
}

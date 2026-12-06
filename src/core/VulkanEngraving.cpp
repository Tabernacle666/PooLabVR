#include "VulkanRenderer.h"
#include "ForestRenderer.h"
#include <cstring>

namespace OASIS {
namespace {
constexpr uint32_t MarkCapacity=4096,SmokeCapacity=24,ContourCapacity=256,CutCapacity=512;
// std430 layout in basalt_engrave.glsl, starting with VkDrawIndirectCommand.
constexpr VkDeviceSize YardMetadataOffset=144+80*MarkCapacity+32*SmokeCapacity+48+64*ContourCapacity;
struct YardMetadata {
    std::array<XMFLOAT4,2> section;
    std::array<uint32_t,4> slots;
    XMFLOAT4 tree, treeInfo;
    std::array<uint32_t,4> treeSlot;
};
static_assert(sizeof(YardMetadata)==96);
constexpr VkDeviceSize EngravingHeaderBytes=YardMetadataOffset+sizeof(YardMetadata)+16;
constexpr VkDeviceSize CutCandidateBytes=48+16*(2*ContourCapacity+2)+4*12*ContourCapacity;
constexpr VkDeviceSize EngravingBytes=EngravingHeaderBytes+CutCapacity*CutCandidateBytes;

struct Shot {
    XMFLOAT4 origin,direction;
    std::array<uint32_t,4> flags{};
};
struct Eye {
    XMFLOAT4X4 vp;
    XMFLOAT4 eyeTime;
    std::array<uint32_t,4> flags{};
};
static_assert(sizeof(Shot)==48&&sizeof(Eye)==96);

uint32_t PresenceMask(const ScenePresence& presence){
    return (presence.Has(SceneSet::Forest)?1u:0u)|
           (presence.Has(SceneSet::Lamp)?2u:0u)|
           (presence.Has(SceneSet::Hydrant)?4u:0u);
}
}

void VulkanRenderer::CreateEngravingTargets(std::span<const EngravingProp> props,
                                            std::span<const EngravingTriangle> triangles){
    engravingBytes_=EngravingBytes;
    const auto bytes=props.size_bytes()+triangles.size_bytes();
    std::copy(props.begin(),props.end(),engravingProps_.begin());
    Buffer(sizeof(YardMetadata),VK_BUFFER_USAGE_TRANSFER_DST_BIT,
           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,yardReadback_,yardReadbackMemory_);
    void* yardMap{};
    Vk(vkMapMemory(device_,yardReadbackMemory_,0,sizeof(YardMetadata),0,&yardMap),"BASALT yard summary map");
    yardReadbackMap_=yardMap;
    VkBuffer staging{};
    VkDeviceMemory stagingMemory{};
    Buffer(bytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,staging,stagingMemory);
    void* mapped{};
    Vk(vkMapMemory(device_,stagingMemory,0,bytes,0,&mapped),"BASALT target upload");
    std::memcpy(mapped,props.data(),props.size_bytes());
    std::memcpy(static_cast<char*>(mapped)+props.size_bytes(),triangles.data(),triangles.size_bytes());
    vkUnmapMemory(device_,stagingMemory);

    Buffer(bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,engravingTargets_,engravingTargetMemory_);
    Buffer(EngravingBytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
           VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,engravingState_,engravingStateMemory_);
    BeginCommands();
    const VkBufferCopy copy{0,0,bytes};
    vkCmdCopyBuffer(command_,staging,engravingTargets_,1,&copy);
    vkCmdFillBuffer(command_,engravingState_,0,EngravingHeaderBytes,0);
    VkMemoryBarrier ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    ready.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    ready.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(command_,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0,1,&ready,0,nullptr,0,nullptr);
    SubmitAndWait();
    vkDestroyBuffer(device_,staging,nullptr);
    vkFreeMemory(device_,stagingMemory,nullptr);
}

void VulkanRenderer::CreateEngravingPipelines(){
    const VkDescriptorSetLayoutBinding bindings[]={
        {0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT|VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}
    };
    VkDescriptorSetLayoutCreateInfo setLayout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setLayout.bindingCount=2;
    setLayout.pBindings=bindings;
    Vk(vkCreateDescriptorSetLayout(device_,&setLayout,nullptr,&engravingSetLayout_),"BASALT descriptor layout");
    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,2};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets=1;
    pool.poolSizeCount=1;
    pool.pPoolSizes=&size;
    Vk(vkCreateDescriptorPool(device_,&pool,nullptr,&engravingPool_),"BASALT descriptor pool");
    VkDescriptorSetAllocateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    set.descriptorPool=engravingPool_;
    set.descriptorSetCount=1;
    set.pSetLayouts=&engravingSetLayout_;
    Vk(vkAllocateDescriptorSets(device_,&set,&engravingSet_),"BASALT descriptor set");
    const VkDescriptorBufferInfo infos[]={{engravingState_,0,EngravingBytes},{engravingTargets_,0,VK_WHOLE_SIZE}};
    VkWriteDescriptorSet writes[2]{};
    for(uint32_t i=0;i<2;++i){
        auto& write=writes[i];
        write.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet=engravingSet_;
        write.dstBinding=i;
        write.descriptorCount=1;
        write.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo=&infos[i];
    }
    vkUpdateDescriptorSets(device_,2,writes,0,nullptr);

    const VkDescriptorSetLayout layouts[]={forest_->RaySceneLayout(),engravingSetLayout_};
    const VkPushConstantRange shot{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Shot)};
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount=2;
    layout.pSetLayouts=layouts;
    layout.pushConstantRangeCount=1;
    layout.pPushConstantRanges=&shot;
    Vk(vkCreatePipelineLayout(device_,&layout,nullptr,&engravingPickLayout_),"BASALT pick layout");
    const auto cs=Shader(L"shaders/basalt_pick.comp.spv");
    VkComputePipelineCreateInfo pick{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pick.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pick.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
    pick.stage.module=cs;
    pick.stage.pName="main";
    pick.layout=engravingPickLayout_;
    Vk(vkCreateComputePipelines(device_,VK_NULL_HANDLE,1,&pick,nullptr,&engravingPick_),"BASALT pick pipeline");
    vkDestroyShaderModule(device_,cs,nullptr);

    const VkPushConstantRange eye{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Eye)};
    layout.setLayoutCount=1;
    layout.pSetLayouts=&engravingSetLayout_;
    layout.pPushConstantRanges=&eye;
    Vk(vkCreatePipelineLayout(device_,&layout,nullptr,&engravingDrawLayout_),"BASALT effect layout");
    const auto vs=Shader(L"shaders/basalt_effect.vert.spv"),fs=Shader(L"shaders/basalt_effect.frag.spv");
    engravingDraw_=Pipeline(vs,fs,BlendMode::Alpha,engravingDrawLayout_,false);
    vkDestroyShaderModule(device_,vs,nullptr);
    vkDestroyShaderModule(device_,fs,nullptr);

    const VkDescriptorSetLayout yardLayouts[]={surfaceLayout_,engravingSetLayout_};
    const VkPushConstantRange yardPush{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Push)};
    layout.setLayoutCount=2;
    layout.pSetLayouts=yardLayouts;
    layout.pPushConstantRanges=&yardPush;
    Vk(vkCreatePipelineLayout(device_,&layout,nullptr,&yardCutLayout_),"BASALT yard cut layout");
    const auto yardVs=Shader(L"shaders/basalt_section.vert.spv"),yardFs=Shader(L"shaders/basalt_section.frag.spv");
    const auto capVs=Shader(L"shaders/basalt_cap.vert.spv"),capFs=Shader(L"shaders/basalt_cap.frag.spv");
    yardCutSolid_=Pipeline(yardVs,yardFs,BlendMode::Opaque,yardCutLayout_);
    yardCutGlass_=Pipeline(yardVs,yardFs,BlendMode::Alpha,yardCutLayout_);
    yardCutCap_=Pipeline(capVs,capFs,BlendMode::Opaque,yardCutLayout_,false);
    for(const auto module:{yardVs,yardFs,capVs,capFs})vkDestroyShaderModule(device_,module,nullptr);
}

void VulkanRenderer::UpdateEngraving(const XRFrame& frame,const ScenePresence& presence){
    const bool firing=frame.basaltFiring&&frame.basaltPose.has_value();
    if(!firing&&!engravingFiring_)return;

    Shot shot{};
    const auto now=frame.input.time;
    if(firing){
        if(!engravingUsed_)engravingEpoch_=now;
        engravingUsed_=true;
        engravingLastShot_=now;
        const auto& pose=*frame.basaltPose;
        const auto axis=Unit(TransformDirection({0,0,1},Matrix(pose)));
        shot.origin={pose.p.x,pose.p.y,pose.p.z,float(now-engravingEpoch_)};
        shot.direction={axis.x,axis.y,axis.z,BasaltYard::BeamReach};
    }
    shot.flags={firing?1u:0u,PresenceMask(presence),uint32_t(frame.input.frameId),uint32_t(frame.input.trackingRevision)};
    engravingFiring_=firing;
    const VkDescriptorSet sets[]={forest_->RaySceneSet(),engravingSet_};
    vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_COMPUTE,engravingPick_);
    vkCmdBindDescriptorSets(command_,VK_PIPELINE_BIND_POINT_COMPUTE,engravingPickLayout_,0,2,sets,0,nullptr);
    vkCmdPushConstants(command_,engravingPickLayout_,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(shot),&shot);
    vkCmdDispatch(command_,1,1,1);

    VkMemoryBarrier ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    ready.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
    ready.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_INDIRECT_COMMAND_READ_BIT|VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(command_,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_VERTEX_SHADER_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|
                         VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0,1,&ready,0,nullptr,0,nullptr);
    if(firing){
        const VkBufferCopy summary{YardMetadataOffset,0,sizeof(YardMetadata)};
        vkCmdCopyBuffer(command_,engravingState_,yardReadback_,1,&summary);
    }
}

void VulkanRenderer::DrawEngraving(const XRFrame& frame,uint32_t eye,const ScenePresence& presence){
    if(!engravingUsed_||(!PresenceMask(presence)&&!engravingFiring_))return;
    const auto& viewer=frame.eyePixels[eye];
    Eye push{frame.vp[eye],{viewer.x,viewer.y,viewer.z,float(frame.input.time-engravingEpoch_)},
             {0,PresenceMask(presence),0,0}};
    vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,engravingDraw_);
    vkCmdBindDescriptorSets(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,engravingDrawLayout_,0,1,&engravingSet_,0,nullptr);
    vkCmdPushConstants(command_,engravingDrawLayout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
    vkCmdDrawIndirect(command_,engravingState_,0,1,sizeof(VkDrawIndirectCommand));
    if(presence.Has(SceneSet::Basalt)&&frame.input.time-engravingLastShot_<0.4){
        push.flags[0]=1;
        vkCmdPushConstants(command_,engravingDrawLayout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
        vkCmdDraw(command_,6,SmokeCapacity,0,0);
    }
    if(engravingFiring_){
        push.flags[0]=2;
        vkCmdPushConstants(command_,engravingDrawLayout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
        vkCmdDraw(command_,6,1,0,0);
    }
}

void VulkanRenderer::ReadYardCuts(){
    YardMetadata metadata{};
    std::memcpy(&metadata,yardReadbackMap_,sizeof(metadata));
    for(size_t i=0;i<yardCuts_.size();++i){
        auto& cut=yardCuts_[i];
        if(cut.capCount||!metadata.slots[i])continue;
        const auto& plane=metadata.section[i];
        const auto& prop=engravingProps_[i];
        if(!std::isfinite(plane.x)||plane.x<=prop.low.y||plane.x>=prop.high.y||
           plane.w<6||plane.w>float(6*ContourCapacity))continue;

        const Pose initial{BasaltYard::Targets[i].position};
        const float upperHalf=(prop.high.y-plane.x)*.5f;
        const float lowerHalf=(plane.x-prop.low.y)*.5f;
        const float width=i==0?.055f:.10f;
        const uint64_t upperId=2u*i+1u;
        BasaltBodies::Fragment lower{upperId+1u,initial,{plane.y,plane.x-lowerHalf,plane.z},
                                     {width,lowerHalf,width},8.f,true};
        BasaltBodies::Fragment upper{upperId,initial,{plane.y,plane.x+upperHalf,plane.z},
                                     {width,upperHalf,width},std::max(2.f,upperHalf*18.f)};
        if(!basaltBodies_.Insert(lower)||!basaltBodies_.Insert(upper))continue;
        cut={initial,uint32_t(plane.w)};
    }
    if(treeSection_.capCount||!metadata.treeSlot[0])return;
    const auto tree=Forest::TreeById(metadata.treeSlot[2]);
    if(!tree)return;
    const auto& model=canopy_.assemblies[tree->species];
    const float cutY=metadata.tree.x;
    float top=0, radius=.075f;
    for(const auto& placement:model.placements){
        top=std::max(top,std::max(placement.root.y,placement.tip.y)*tree->scale);
        const float a=placement.root.y*tree->scale,b=placement.tip.y*tree->scale;
        if(canopy_.parts[placement.part].kind==Forest::CanopyPartKind::Trunk&&cutY>=std::min(a,b)&&cutY<=std::max(a,b))
            radius=std::max(radius,placement.radius0*tree->scale);
    }
    if(top<=cutY||metadata.tree.w<6||metadata.tree.w>float(6*ContourCapacity))return;
    const auto root=Forest::TreePose(*tree);
    constexpr uint64_t FreeTree=5,FixedStump=6;
    const float stumpHalf=cutY*.5f,upperHalf=(top-cutY)*.5f;
    const BasaltBodies::Fragment stump{FixedStump,root,{metadata.tree.y,stumpHalf,metadata.tree.z},
                                       {radius,stumpHalf,radius},40.f,true};
    const BasaltBodies::Fragment topBody{FreeTree,root,{metadata.tree.y,cutY+upperHalf,metadata.tree.z},
                                         {radius,upperHalf,radius},std::max(10.f,upperHalf*radius*260.f)};
    if(!basaltBodies_.Insert(stump)||!basaltBodies_.Insert(topBody))return;
    treeSection_={root,root,metadata.treeSlot[1],uint32_t(metadata.tree.w),tree->id,tree->scale};
    forest_->SetTreeSection(treeSection_.source,treeSection_.scale,root);

}

void VulkanRenderer::UpdateYardBodies(const XRFrame& frame){
    if(!basaltBodies_.Count())return;
    basaltBodies_.Step(frame.input.time,frame.input.trackingRevision,frame.basaltPalm);
    for(const auto& movement:basaltBodies_.Movements()){
        if(movement.id==5&&treeSection_.capCount){
            treeSection_.upper=movement.pose;
            forest_->SetTreeSection(treeSection_.source,treeSection_.scale,movement.pose);
        }else if((movement.id&1u)&&movement.id<=yardCuts_.size()*2u)
            yardCuts_[(movement.id-1u)/2u].upper=movement.pose;
    }
}

void VulkanRenderer::DrawYardCut(size_t index,bool glass,FXMMATRIX vp){
    const auto& cut=yardCuts_[index];
    const auto& model=targets_[index];
    const auto range=glass?model.glass:model.solid;
    const VkDescriptorSet sets[]={surfaceSet_,engravingSet_};
    vkCmdBindDescriptorSets(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,yardCutLayout_,0,2,sets,0,nullptr);
    const Pose fixed{BasaltYard::Targets[index].position};
    for(int side:{-1,1}){
        const auto pose=side<0?fixed:cut.upper;
        const auto transform=Matrix(pose);
        Push push{};
        XMStoreFloat4x4(&push.mvp,transform*vp);
        XMStoreFloat4x4(&push.model,transform);
        // Use an unused component of the affine transform for the draw
        // selector. XYZ positions and normals retain their model transform.
        push.model._14=float(side*int(index+1));
        vkCmdPushConstants(command_,yardCutLayout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
        if(range.count){
            vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,glass?yardCutGlass_:yardCutSolid_);
            vkCmdDrawIndexed(command_,range.count,1,range.first,0,0);
        }
        if(!glass){
            vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,yardCutCap_);
            vkCmdDraw(command_,cut.capCount,1,0,0);
        }
    }
}

void VulkanRenderer::DrawTreeSection(FXMMATRIX vp){
    if(!treeSection_.capCount)return;
    const VkDescriptorSet sets[]={surfaceSet_,engravingSet_};
    vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,yardCutCap_);
    vkCmdBindDescriptorSets(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,yardCutLayout_,0,2,sets,0,nullptr);
    for(int side:{-1,1}){
        const auto transform=Matrix(side<0?treeSection_.stump:treeSection_.upper);
        Push push{};
        XMStoreFloat4x4(&push.mvp,transform*vp);
        XMStoreFloat4x4(&push.model,transform);
        push.model._14=float(side*3);
        vkCmdPushConstants(command_,yardCutLayout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
        vkCmdDraw(command_,treeSection_.capCount,1,0,0);
    }
}

void VulkanRenderer::DestroyEngraving(){
    for(const auto pipeline:{yardCutSolid_,yardCutGlass_,yardCutCap_})
        if(pipeline)vkDestroyPipeline(device_,pipeline,nullptr);
    if(yardCutLayout_)vkDestroyPipelineLayout(device_,yardCutLayout_,nullptr);
    if(yardReadbackMap_)vkUnmapMemory(device_,yardReadbackMemory_);
    if(yardReadback_)vkDestroyBuffer(device_,yardReadback_,nullptr);
    if(yardReadbackMemory_)vkFreeMemory(device_,yardReadbackMemory_,nullptr);
    if(engravingDraw_)vkDestroyPipeline(device_,engravingDraw_,nullptr);
    if(engravingPick_)vkDestroyPipeline(device_,engravingPick_,nullptr);
    if(engravingDrawLayout_)vkDestroyPipelineLayout(device_,engravingDrawLayout_,nullptr);
    if(engravingPickLayout_)vkDestroyPipelineLayout(device_,engravingPickLayout_,nullptr);
    if(engravingPool_)vkDestroyDescriptorPool(device_,engravingPool_,nullptr);
    if(engravingSetLayout_)vkDestroyDescriptorSetLayout(device_,engravingSetLayout_,nullptr);
    if(engravingState_)vkDestroyBuffer(device_,engravingState_,nullptr);
    if(engravingTargets_)vkDestroyBuffer(device_,engravingTargets_,nullptr);
    if(engravingStateMemory_)vkFreeMemory(device_,engravingStateMemory_,nullptr);
    if(engravingTargetMemory_)vkFreeMemory(device_,engravingTargetMemory_,nullptr);
}
}

#include "VulkanRenderer.h"
#include "ForestRenderer.h"
#include "OasisCampus.h"
#include "building/BuildingMaterials.h"
#include "vehicle/VulkanBike.h"
#include "shuttle/VulkanShuttle.h"
#include "shuttle/ShuttleLayout.h"
#include <charconv>
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#include <fstream>
#include <memory>
#include <functional>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <string_view>

namespace OASIS {
std::filesystem::path RuntimeFile(const wchar_t* relative){
    wchar_t path[32768];const auto n=GetModuleFileNameW(nullptr,path,DWORD(std::size(path)));
    if(!n||n>=std::size(path))Fail("Executable path");
    return std::filesystem::path(std::wstring(path,n)).parent_path()/relative;
}
namespace {
std::vector<char> Bytes(const std::filesystem::path& path){
    std::ifstream stream(path,std::ios::binary|std::ios::ate);
    if(!stream)Fail("Missing Vulkan runtime file");
    const auto end=stream.tellg();if(end<=0)Fail("Empty Vulkan runtime file");
    std::vector<char> bytes(static_cast<size_t>(end));stream.seekg(0);
    if(!stream.read(bytes.data(),std::streamsize(bytes.size())))Fail("Read Vulkan runtime file");
    return bytes;
}
}
VulkanRenderer::VulkanRenderer(XR& xr,const Forest::CanopyLibrary& canopy,VulkanBike& bike,VulkanBike& bigRed,VulkanShuttle& shuttle)
    :xr_(xr),device_(xr.Device()),vehicles_{&bike,&bigRed},shuttle_(shuttle),fireflies_(canopy){
    VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};cp.queueFamilyIndex=xr_.QueueFamily();
    Vk(vkCreateCommandPool(device_,&cp,nullptr,&commands_),"Vulkan command pool");
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ca.commandPool=commands_;ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ca.commandBufferCount=1;
    Vk(vkAllocateCommandBuffers(device_,&ca,&command_),"Vulkan command buffer");
    VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};fc.flags=VK_FENCE_CREATE_SIGNALED_BIT;
    Vk(vkCreateFence(device_,&fc,nullptr,&fence_),"Vulkan fence");
    CreateGeometry();CreateTargets();
    forest_=std::make_unique<Forest::Renderer>(xr_,pass_,commands_,command_,fence_);
    CreatePipelines();
    {
        Buffer(Fireflies::Count*6*sizeof(Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,fireflyBuffer_,fireflyMemory_);
        void* mapped{};
        Vk(vkMapMemory(device_,fireflyMemory_,0,VK_WHOLE_SIZE,0,&mapped),"Firefly vertex map");
        fireflyMap_=static_cast<Vertex*>(mapped);
    }
    CreateTelemetry();
}
uint32_t VulkanRenderer::MemoryType(uint32_t bits,VkMemoryPropertyFlags flags)const{
    VkPhysicalDeviceMemoryProperties props{};vkGetPhysicalDeviceMemoryProperties(xr_.PhysicalDevice(),&props);
    for(uint32_t i=0;i<props.memoryTypeCount;++i)
        if((bits&(1u<<i))&&(props.memoryTypes[i].propertyFlags&flags)==flags)return i;
    Fail("Vulkan memory type unavailable");
}
void VulkanRenderer::Buffer(VkDeviceSize size,VkBufferUsageFlags usage,VkMemoryPropertyFlags flags,VkBuffer& buffer,VkDeviceMemory& memory){
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};ci.size=size;ci.usage=usage;ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
    Vk(vkCreateBuffer(device_,&ci,nullptr,&buffer),"Vulkan buffer");
    VkMemoryRequirements req{};vkGetBufferMemoryRequirements(device_,buffer,&req);
    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};a.allocationSize=req.size;a.memoryTypeIndex=MemoryType(req.memoryTypeBits,flags);
    Vk(vkAllocateMemory(device_,&a,nullptr,&memory),"Vulkan buffer memory");
    Vk(vkBindBufferMemory(device_,buffer,memory,0),"Vulkan bind buffer");
}
void VulkanRenderer::BeginCommands(){
    Vk(vkWaitForFences(device_,1,&fence_,VK_TRUE,UINT64_MAX),"Wait frame fence");
    Vk(vkResetFences(device_,1,&fence_),"Reset frame fence");
    Vk(vkResetCommandPool(device_,commands_,0),"Reset Vulkan command pool");
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Vk(vkBeginCommandBuffer(command_,&bi),"Begin Vulkan commands");
}
void VulkanRenderer::SubmitAndWait(){
    Vk(vkEndCommandBuffer(command_),"End Vulkan commands");
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=1;si.pCommandBuffers=&command_;
    Vk(vkQueueSubmit(xr_.Queue(),1,&si,fence_),"Submit Vulkan frame");
    // The XR runtime owns the images again after release. Finish the submitted
    // work before returning them; no queue-wide idle in the frame loop.
    Vk(vkWaitForFences(device_,1,&fence_,VK_TRUE,UINT64_MAX),"Finish Vulkan frame");
}
void VulkanRenderer::CreateGeometry(){
    constexpr float half=Campus::TerritoryHalf;
    std::vector<Vertex> vertices={
        {{-half,0,-half},{0,1,0},{.19f,.22f,.19f,-1.f},{}},
        {{-half,0, half},{0,1,0},{.19f,.22f,.19f,-1.f},{}},
        {{ half,0, half},{0,1,0},{.19f,.22f,.19f,-1.f},{}},
        {{ half,0,-half},{0,1,0},{.19f,.22f,.19f,-1.f},{}}
    };
    std::vector<uint32_t> indices={0,1,2,0,2,3};ground_[0]={0,6};
    // A 100 m grid keeps the chord error below 0.4 mm.
    constexpr uint32_t cells=100;
    const auto curvedStart=uint32_t(indices.size()),curvedBase=uint32_t(vertices.size());
    for(uint32_t z=0;z<=cells;++z)for(uint32_t x=0;x<=cells;++x){
        const float px=-half+2.f*half*x/cells,pz=-half+2.f*half*z/cells;
        vertices.push_back({{px,Campus::GroundY(px,pz,true),pz},{0,1,0},{.19f,.22f,.19f,-1.f},{}});
        if(x<cells&&z<cells){
            const uint32_t a=curvedBase+z*(cells+1)+x,b=a+cells+1;
            indices.insert(indices.end(),{a,b,b+1,a,b+1,a+1});
        }
    }
    ground_[1]={curvedStart,uint32_t(indices.size())-curvedStart};
    auto load=[&](const wchar_t* file,Model& model,bool streetLamp=false,int vehicleIndex=-1,bool shuttleCatalog=false,bool shuttleHull=false){
        const bool motorcycle=vehicleIndex>=0;
        const auto bytes=Bytes(RuntimeFile(file));
        cgltf_options options{};cgltf_data* raw{};
        if(cgltf_parse(&options,bytes.data(),bytes.size(),&raw)!=cgltf_result_success)Fail("GLB parse");
        std::unique_ptr<cgltf_data,decltype(&cgltf_free)> data(raw,cgltf_free);
        if(cgltf_load_buffers(&options,data.get(),nullptr)!=cgltf_result_success)Fail("GLB buffer load");
        std::vector<uint32_t> opaque,transparent;
        auto appendNode=[&](const cgltf_node* node){
            float matrix[16];cgltf_node_transform_world(node,matrix);
            XMFLOAT4X4 gltfMatrix{};std::memcpy(&gltfMatrix,matrix,sizeof(matrix));
            // Preserve the original OASIS model basis: glTF RH -> world LH.
            const auto world=motorcycle?XMMatrixIdentity():XMLoadFloat4x4(&gltfMatrix)*XMMatrixScaling(1,1,-1);
            const std::string_view name=node->name?node->name:"";
            if(streetLamp&&name=="socket_light_amber")
                lampSocket_=TransformPoint({0,0,0},world);
            if(!node->mesh)return;
            const auto normals=XMMatrixTranspose(XMMatrixInverse(nullptr,world));
            for(cgltf_size i=0;i<node->mesh->primitives_count;++i){
                const auto& p=node->mesh->primitives[i];
                if(p.type!=cgltf_primitive_type_triangles)Fail("GLB primitive is not triangles");
                const cgltf_accessor* pos=nullptr;const cgltf_accessor* normal=nullptr;
                for(cgltf_size a=0;a<p.attributes_count;++a){
                    if(p.attributes[a].type==cgltf_attribute_type_position)pos=p.attributes[a].data;
                    if(p.attributes[a].type==cgltf_attribute_type_normal)normal=p.attributes[a].data;
                }
                if(!pos||pos->count==0)Fail("GLB positions missing");
                const auto* material=p.material;
                XMFLOAT4 color{.7f,.7f,.7f,1.f};XMFLOAT3 emission{};XMFLOAT2 optics{1.f,0.f};
                const bool blend=material&&material->alpha_mode==cgltf_alpha_mode_blend;
                if(material){
                    if(material->has_pbr_metallic_roughness){
                        const auto& pbr=material->pbr_metallic_roughness;
                        const auto* c=pbr.base_color_factor;color={c[0],c[1],c[2],c[3]};
                        optics={pbr.roughness_factor,pbr.metallic_factor};
                    }
                    emission={material->emissive_factor[0],material->emissive_factor[1],material->emissive_factor[2]};
                }
                if(!blend)color.w=1.f;
                if(streetLamp&&name=="ampoule_ambre_mobile"){
                    color.w=2.f;emission={1.6f,.68f,.13f};
                }
                if(motorcycle&&(name=="HIGH_BEAM_PILOT_LAMP_GLOW"))emission={.025f,.25f,2.1f};
                if(motorcycle&&(name=="NEUTRAL_PILOT_LAMP_GLOW"||name=="ATC_NEUTRAL_FILAMENT_LOW"))emission={.10f,1.9f,.32f};
                if(motorcycle&&name=="ATC_REVERSE_FILAMENT_LOW")emission={2.1f,.05f,.012f};
                const uint32_t base=uint32_t(vertices.size());
                if(pos->count>UINT32_MAX-base)Fail("GLB vertex count");
                for(cgltf_size v=0;v<pos->count;++v){
                    float xyz[3]{},n[3]{0,1,0};
                    if(!cgltf_accessor_read_float(pos,v,xyz,3))Fail("GLB vertex read");
                    if(normal&&!cgltf_accessor_read_float(normal,v,n,3))Fail("GLB normal read");
                    vertices.push_back({TransformPoint({xyz[0],xyz[1],xyz[2]},world),Unit(TransformDirection({n[0],n[1],n[2]},normals)),color,emission,optics});
                }
                auto& out=blend?transparent:opaque;
                const auto first=out.size();
                const auto count=p.indices?p.indices->count:pos->count;
                if(count%3!=0)Fail("GLB triangle indices");
                for(cgltf_size j=0;j<count;++j){
                    const auto index=p.indices?cgltf_accessor_read_index(p.indices,j):j;
                    if(index>=pos->count)Fail("GLB index out of range");
                    out.push_back(base+uint32_t(index));
                }
                const bool originalGlass=shuttleCatalog&&name=="Organe_2";
                const bool z31Glass=shuttleHull&&(name=="Z31_Glass"||name.starts_with("Z31_TTopGlass"));
                if(originalGlass||z31Glass){
                    auto& canopy=shuttleCanopies_[z31Glass?1:0];
                    for(size_t k=first;k+2<out.size();k+=3)
                        canopy.push_back({vertices[out[k]].position,vertices[out[k+1]].position,vertices[out[k+2]].position});
                }
            }
        };
        auto store=[&](Model& target){
            target.solid={uint32_t(indices.size()),uint32_t(opaque.size())};
            indices.insert(indices.end(),opaque.begin(),opaque.end());
            target.glass={uint32_t(indices.size()),uint32_t(transparent.size())};
            indices.insert(indices.end(),transparent.begin(),transparent.end());
            opaque.clear();transparent.clear();
        };
        std::function<void(const cgltf_node*,int)> visit=[&](const cgltf_node* node,int parent){
            int index=parent;
            if(motorcycle){
                XMFLOAT4X4 local;cgltf_node_transform_local(node,&local._11);
                const auto matrix=XMLoadFloat4x4(&local);
                XMVECTOR scale,rotation,translation;
                if(!XMMatrixDecompose(&scale,&rotation,&translation,matrix))Fail("Bike rig transform");
                Pose rest;XMFLOAT3 dimensions;
                XMStoreFloat3(&rest.p,translation);XMStoreFloat4(&rest.q,rotation);XMStoreFloat3(&dimensions,scale);
                index=int(vehicles_[vehicleIndex]->AddNode(node->name?node->name:"",parent,rest,dimensions));
                vehicleModels_[vehicleIndex].emplace_back();
            }
            appendNode(node);
            if(motorcycle)store(vehicleModels_[vehicleIndex].back());
            if(shuttleCatalog&&node->mesh){
                const std::string_view label=node->name?node->name:"";
                constexpr std::string_view prefix="Organe_";
                size_t module{};
                if(!label.starts_with(prefix))Fail("Shuttle module name");
                const auto number=std::from_chars(label.data()+prefix.size(),label.data()+label.size(),module);
                if(number.ec!=std::errc{}||number.ptr!=label.data()+label.size()||module>=shuttleModules_.size())Fail("Shuttle module index");
                store(shuttleModules_[module]);
            }
            for(cgltf_size i=0;i<node->children_count;++i)visit(node->children[i],index);
        };
        const auto* scene=data->scene?data->scene:(data->scenes_count?data->scenes:nullptr);
        if(scene)for(cgltf_size i=0;i<scene->nodes_count;++i)visit(scene->nodes[i],-1);
        else for(cgltf_size i=0;i<data->nodes_count;++i)if(!data->nodes[i].parent)visit(&data->nodes[i],-1);
        if(motorcycle)vehicles_[vehicleIndex]->FinishLoad();
        else if(!shuttleCatalog){
            if(opaque.empty()&&transparent.empty())Fail("GLB has no renderable geometry");
            store(model);
        }
    };
    load(L"phosphor_orbit.glb",tool_);load(L"glove_left.glb",left_);load(L"glove_right.glb",right_);
    load(L"CRT14_Vista_Ivoire.glb",furniture_[size_t(Furniture::Monitor)]);
    load(L"chair_ergonomic01.glb",furniture_[size_t(Furniture::DeskChair)]);
    load(L"armchair_lounge02.glb",furniture_[size_t(Furniture::Armchair)]);
    load(L"coffee_table_round01.glb",furniture_[size_t(Furniture::CoffeeTable)]);
    load(L"lampadaire_ambre01.glb",exterior_[0],true);
    load(L"borne_fontaine_rouge01.glb",exterior_[1]);
    Model animated;
    load(L"xl500r-1982.glb",animated,false,0);
    load(L"atc250es-1985.glb",animated,false,1);
    load(L"vaisseau2_z31.glb",shuttleHull_,false,-1,false,true);
    load(L"navette_organes.glb",animated,false,-1,true);
    const auto& canopy=shuttleCanopies_[shuttle_.Pilot().Craft()==2u?1:0];
    if(!canopy.empty()){
        float front=-FLT_MAX,y=-FLT_MAX,lateral=0.f;
        for(const auto& triangle:canopy)for(const auto& p:triangle)y=std::max(y,p.y);
        for(const auto& triangle:canopy)for(const auto& p:triangle)if(p.y>=y-.18f){
            front=std::max(front,p.x);lateral=std::max(lateral,std::abs(p.z));
        }
        shuttle_.SetRoofLamp({front+.035f,y+.055f,std::clamp(lateral*.8f,.30f,.85f)});
        shuttle_.Pilot().SetCanopy(canopy);
    }
    AppendCampus(vertices,indices);
    AppendCampusRooms(vertices,indices);
    const VkDeviceSize vertexBytes=vertices.size()*sizeof(Vertex),indexBytes=indices.size()*sizeof(uint32_t);
    indexOffset_=(vertexBytes+3u)&~VkDeviceSize(3u);const auto total=indexOffset_+indexBytes;
    VkBuffer staging{};VkDeviceMemory stagingMemory{};
    Buffer(total,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,staging,stagingMemory);
    void* mapped{};Vk(vkMapMemory(device_,stagingMemory,0,total,0,&mapped),"Map geometry staging");
    std::memcpy(mapped,vertices.data(),size_t(vertexBytes));std::memcpy(static_cast<char*>(mapped)+indexOffset_,indices.data(),size_t(indexBytes));
    vkUnmapMemory(device_,stagingMemory);
    Buffer(total,VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,geometry_,memory_);
    BeginCommands();
    const VkBufferCopy copy{0,0,total};vkCmdCopyBuffer(command_,staging,geometry_,1,&copy);
    VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask=VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_INDEX_READ_BIT;barrier.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer=geometry_;barrier.offset=0;barrier.size=VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(command_,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,0,0,nullptr,1,&barrier,0,nullptr);
    SubmitAndWait();vkDestroyBuffer(device_,staging,nullptr);vkFreeMemory(device_,stagingMemory,nullptr);
}
void VulkanRenderer::AppendCampus(std::vector<Vertex>& vertices,std::vector<uint32_t>& indices){
    // The exterior uses the same glyph bands, floor spacing and facade bay
    // widths as main. Only visible faces are baked into this static draw.
    const XMFLOAT4 metal={.13f,.16f,.19f,1.f};
    const XMFLOAT4 concrete={.34f,.34f,.32f,1.f};
    const XMFLOAT4 glass={.12f,.19f,.21f,1.f};
    for(size_t index=0;index<Campus::Sites.size();++index){
        const auto& site=Campus::Sites[index];
        const auto first=uint32_t(indices.size());
        auto quad=[&](XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c,XMFLOAT3 d,XMFLOAT3 normal,XMFLOAT4 color,XMFLOAT3 emission={}){
            const auto base=uint32_t(vertices.size());
            const auto worldNormal=site.Direction(normal);
            for(const auto p:{a,b,c,d})vertices.push_back({site.Point(p.x,p.y,p.z),worldNormal,color,emission});
            indices.insert(indices.end(),{base,base+1,base+2,base,base+2,base+3});
        };
        auto horizontal=[&](float left,float right,float y,float front,float back,float normal){
            if(left>=right)return;
            quad({left,y,front},{right,y,front},{right,y,back},{left,y,back},{0,normal,0},concrete);
        };
        auto exposed=[&](Campus::Band band,const std::array<Campus::Band,2>& covered,float y,float normal){
            float x=band.left;
            for(const auto cover:covered){
                if(cover.left>=cover.right)continue;
                horizontal(x,std::min(band.right,cover.left),y,0.f,site.depth,normal);
                x=std::max(x,cover.right);
            }
            horizontal(x,band.right,y,0.f,site.depth,normal);
        };
        const float bay=site.glyph=='I'?3.25f:site.glyph=='A'?2.70f:2.25f;
        for(int floor=0;floor<Campus::Floors;++floor){
            const float low=Campus::Elevation(floor),high=Campus::Elevation(floor+1);
            const auto above=Campus::GlyphBands(site.glyph,floor+1),below=Campus::GlyphBands(site.glyph,floor-1);
            for(const auto band:Campus::GlyphBands(site.glyph,floor)){
                const auto [left,right]=band;
                if(left>=right)continue;
                exposed(band,above,high,1.f);
                if(floor)exposed(band,below,low,-1.f);
                quad({left,low,0},{left,low,site.depth},{left,high,site.depth},{left,high,0},{-1,0,0},metal);
                quad({right,low,0},{right,low,site.depth},{right,high,site.depth},{right,high,0},{1,0,0},metal);
                for(unsigned face=0;face<2;++face){
                    const float z=face?site.depth:0.f;
                    const XMFLOAT3 normal{0,0,face?1.f:-1.f};
                    auto panel=[&](float l,float r,float y0,float y1,XMFLOAT4 color,XMFLOAT3 emissive={}){
                        if(l>=r)return;
                        quad({l,y0,z},{r,y0,z},{r,y1,z},{l,y1,z},normal,color,emissive);
                    };
                    const bool storefront=floor==0&&face==0;
                    const float sill=low+(storefront?.22f:.82f),lintel=low+(storefront?2.72f:2.38f);
                    panel(left,right,low,sill,metal);
                    panel(left,right,lintel,high-.23f,metal);
                    panel(left,right,high-.23f,high,concrete);
                    const float stride=storefront?3.65f:bay;
                    for(unsigned col=0;left+col*stride<right-.01f;++col){
                        const float start=left+col*stride,end=std::min(right,start+stride);
                        const float mullion=std::min(end,start+.10f);
                        panel(start,mullion,sill,lintel,metal);
                        const bool lit=((index*11+unsigned(floor)*17+col*7+face*3)%13)<3;
                        panel(mullion,end,sill,lintel,glass,lit?XMFLOAT3{.39f,.30f,.18f}:XMFLOAT3{});
                    }
                }
            }
        }
        if(site.glyph=='O'){
            const float y=Campus::Elevation(15);
            horizontal(11.3467f,22.4033f,y,4.02f,6.02f,1.f);
            horizontal(11.3467f,22.4033f,y-.23f,4.02f,6.02f,-1.f);
        }
        campus_[index].distant={first,uint32_t(indices.size())-first};
    }
}
void VulkanRenderer::AppendCampusRooms(std::vector<Vertex>& vertices,std::vector<uint32_t>& indices){
    constexpr const wchar_t* profiles[]{
        L"buildings/oasis/pilot.json",L"buildings/oasis/a.json",L"buildings/oasis/s-west.json",
        L"buildings/oasis/i.json",L"buildings/oasis/s-east.json"
    };
    for(size_t i=0;i<campus_.size();++i){
        const auto& site=Campus::Sites[i];
        auto& destination=campus_[i];
        const auto definition=Buildings::ReadDefinition(RuntimeFile(profiles[i]));
        const auto plan=Buildings::Generate(definition);
        const float yaw=std::atan2(site.s,site.c);
        auto prop=[&](Furniture type,float x,float y,float z,float turn=0.f){
            destination.props.push_back({site.Point(x,y,z),yaw+turn,type});
        };
        std::vector<uint32_t> glass;
        destination.rooms.solid.first=uint32_t(indices.size());
        for(int floor=0;floor<definition.floors;++floor){
            const auto sector=Buildings::BuildSector(definition,plan,floor);
            const float y=definition.Elevation(floor);
            std::vector<uint64_t> displays;
            for(const auto& mount:sector.mounts){
                if(mount.surface!=Buildings::MountSurface::OfficeDesktop)continue;
                const auto& desk=mount.support;
                const float x=(desk.left+desk.right)*.5f;
                prop(Furniture::Monitor,x,mount.height,desk.front+.17f,DirectX::XM_PI);
                prop(Furniture::DeskChair,x,y,desk.back+.32f);
                displays.push_back(mount.detailPlaceholder);
            }
            for(const auto& room:sector.rooms){
                if(room.use!=Buildings::Use::Lobby&&room.use!=Buildings::Use::Lounge)continue;
                const auto& r=room.bounds;
                if((r.right-r.left)*site.widthScale<3.5f||r.back-r.front<2.f)continue;
                const float x=(r.left+r.right)*.5f,z=(r.front+r.back)*.5f;
                prop(Furniture::CoffeeTable,x,y,z);
                prop(Furniture::Armchair,x-1.1f/site.widthScale,y,z,-DirectX::XM_PIDIV2);
                prop(Furniture::Armchair,x+1.1f/site.widthScale,y,z,DirectX::XM_PIDIV2);
            }
            for(const auto& part:sector.parts){
                if(std::find(displays.begin(),displays.end(),part.id)!=displays.end())continue;
                const auto& material=Buildings::Describe(part.material);
                const bool transparent=part.material==Buildings::Material::Glass;
                const XMFLOAT4 color{material.color[0],material.color[1],material.color[2],transparent?.22f:1.f};
                const XMFLOAT3 emission{material.emission[0],material.emission[1],material.emission[2]};
                auto& target=transparent?glass:indices;
                auto quad=[&](XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c,XMFLOAT3 d,XMFLOAT3 n){
                    const auto base=uint32_t(vertices.size());
                    const auto normal=site.Direction(n);
                    for(const auto p:{a,b,c,d})
                        vertices.push_back({site.Point(p.x,p.y,p.z),normal,color,emission});
                    target.insert(target.end(),{base,base+1,base+2,base,base+2,base+3});
                };
                const auto& a=part.bounds.lo;
                const auto& b=part.bounds.hi;
                if(transparent){
                    if((b.x-a.x)*site.widthScale<b.z-a.z){
                        const float x=(a.x+b.x)*.5f;
                        quad({x,a.y,a.z},{x,a.y,b.z},{x,b.y,b.z},{x,b.y,a.z},{1,0,0});
                    }else{
                        const float z=(a.z+b.z)*.5f;
                        quad({a.x,a.y,z},{b.x,a.y,z},{b.x,b.y,z},{a.x,b.y,z},{0,0,-1});
                    }
                }else{
                    quad({a.x,a.y,a.z},{a.x,a.y,b.z},{a.x,b.y,b.z},{a.x,b.y,a.z},{-1,0,0});
                    quad({b.x,a.y,a.z},{b.x,a.y,b.z},{b.x,b.y,b.z},{b.x,b.y,a.z},{1,0,0});
                    quad({a.x,a.y,a.z},{b.x,a.y,a.z},{b.x,b.y,a.z},{a.x,b.y,a.z},{0,0,-1});
                    quad({a.x,a.y,b.z},{b.x,a.y,b.z},{b.x,b.y,b.z},{a.x,b.y,b.z},{0,0,1});
                    quad({a.x,a.y,a.z},{b.x,a.y,a.z},{b.x,a.y,b.z},{a.x,a.y,b.z},{0,-1,0});
                    quad({a.x,b.y,a.z},{b.x,b.y,a.z},{b.x,b.y,b.z},{a.x,b.y,b.z},{0,1,0});
                }
            }
        }
        destination.rooms.solid.count=uint32_t(indices.size())-destination.rooms.solid.first;
        destination.rooms.glass={uint32_t(indices.size()),uint32_t(glass.size())};
        indices.insert(indices.end(),glass.begin(),glass.end());
    }
}
void VulkanRenderer::CreateTargets(){
    VkAttachmentDescription attachments[2]{};
    attachments[0].format=xr_.Format();attachments[0].samples=VK_SAMPLE_COUNT_1_BIT;
    attachments[0].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;attachments[0].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;attachments[0].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout=attachments[0].finalLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachments[1].format=xr_.DepthFormat();attachments[1].samples=VK_SAMPLE_COUNT_1_BIT;
    attachments[1].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;attachments[1].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    attachments[1].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;attachments[1].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].initialLayout=attachments[1].finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    const VkAttachmentReference color{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},depth{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sub.colorAttachmentCount=1;sub.pColorAttachments=&color;sub.pDepthStencilAttachment=&depth;
    VkSubpassDependency dependency{};dependency.srcSubpass=VK_SUBPASS_EXTERNAL;dependency.dstSubpass=0;
    dependency.srcStageMask=dependency.dstStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependency.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;dependency.dependencyFlags=VK_DEPENDENCY_BY_REGION_BIT;
    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};rp.attachmentCount=2;rp.pAttachments=attachments;
    rp.subpassCount=1;rp.pSubpasses=&sub;rp.dependencyCount=1;rp.pDependencies=&dependency;
    Vk(vkCreateRenderPass(device_,&rp,nullptr,&pass_),"Vulkan render pass");
    auto views=[&](const auto& images,VkFormat format,VkImageAspectFlags aspect,std::vector<VkImageView>& output){
        for(const auto& image:images)for(uint32_t eye=0;eye<xr_.ViewCount();++eye){
            VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};ci.image=image.image;ci.viewType=VK_IMAGE_VIEW_TYPE_2D;ci.format=format;
            ci.subresourceRange={aspect,0,1,eye,1};
            VkImageView v{};Vk(vkCreateImageView(device_,&ci,nullptr,&v),"Vulkan eye image view");output.push_back(v);
        }
    };
    views(xr_.Colors(),xr_.Format(),VK_IMAGE_ASPECT_COLOR_BIT,colorViews_);
    views(xr_.Depths(),xr_.DepthFormat(),VK_IMAGE_ASPECT_DEPTH_BIT,depthViews_);
    for(size_t c=0;c<xr_.Colors().size();++c)for(size_t d=0;d<xr_.Depths().size();++d)for(uint32_t e=0;e<xr_.ViewCount();++e){
        const VkImageView pair[]={colorViews_[c*xr_.ViewCount()+e],depthViews_[d*xr_.ViewCount()+e]};
        VkFramebufferCreateInfo f{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};f.renderPass=pass_;f.attachmentCount=2;f.pAttachments=pair;
        f.width=xr_.Width();f.height=xr_.Height();f.layers=1;VkFramebuffer fb{};
        Vk(vkCreateFramebuffer(device_,&f,nullptr,&fb),"Vulkan eye framebuffer");framebuffers_.push_back(fb);
    }
}
VkShaderModule VulkanRenderer::Shader(const wchar_t* name){
    const auto bytes=Bytes(RuntimeFile(name));if(bytes.size()%4)Fail("Invalid SPIR-V length");
    std::vector<uint32_t> words(bytes.size()/4);std::memcpy(words.data(),bytes.data(),bytes.size());
    if(words.empty()||words[0]!=0x07230203u)Fail("Invalid SPIR-V header");
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};ci.codeSize=bytes.size();ci.pCode=words.data();
    VkShaderModule s{};Vk(vkCreateShaderModule(device_,&ci,nullptr,&s),"Vulkan shader");return s;
}
VkPipeline VulkanRenderer::Pipeline(VkShaderModule vs,VkShaderModule fs,BlendMode mode){
    const bool transparent=mode!=BlendMode::Opaque;
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType=stages[1].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vs;stages[0].pName="main";
    stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=fs;stages[1].pName="main";
    const VkVertexInputBindingDescription binding{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription attrs[]={
        {0,0,VK_FORMAT_R32G32B32_SFLOAT,uint32_t(offsetof(Vertex,position))},
        {1,0,VK_FORMAT_R32G32B32_SFLOAT,uint32_t(offsetof(Vertex,normal))},
        {2,0,VK_FORMAT_R32G32B32A32_SFLOAT,uint32_t(offsetof(Vertex,color))},
        {3,0,VK_FORMAT_R32G32B32_SFLOAT,uint32_t(offsetof(Vertex,emission))},
        {4,0,VK_FORMAT_R32G32_SFLOAT,uint32_t(offsetof(Vertex,optics))}
    };
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};vi.vertexBindingDescriptionCount=1;vi.pVertexBindingDescriptions=&binding;vi.vertexAttributeDescriptionCount=uint32_t(std::size(attrs));vi.pVertexAttributeDescriptions=attrs;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    const VkViewport viewport{0,0,float(xr_.Width()),float(xr_.Height()),0,1};
    const VkRect2D scissor{{0,0},{xr_.Width(),xr_.Height()}};
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};vp.viewportCount=1;vp.pViewports=&viewport;vp.scissorCount=1;vp.pScissors=&scissor;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};rs.polygonMode=VK_POLYGON_MODE_FILL;rs.cullMode=VK_CULL_MODE_NONE;rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;rs.lineWidth=1.f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};ds.depthTestEnable=VK_TRUE;ds.depthWriteEnable=transparent?VK_FALSE:VK_TRUE;ds.depthCompareOp=VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkPipelineColorBlendAttachmentState ba{};ba.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT|VK_COLOR_COMPONENT_A_BIT;
    ba.blendEnable=transparent?VK_TRUE:VK_FALSE;ba.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;
    ba.dstColorBlendFactor=mode==BlendMode::Additive?VK_BLEND_FACTOR_ONE:VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.colorBlendOp=VK_BLEND_OP_ADD;
    ba.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;ba.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;ba.alphaBlendOp=VK_BLEND_OP_ADD;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};cb.attachmentCount=1;cb.pAttachments=&ba;
    VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};ci.stageCount=2;ci.pStages=stages;
    ci.pVertexInputState=&vi;ci.pInputAssemblyState=&ia;ci.pViewportState=&vp;ci.pRasterizationState=&rs;ci.pMultisampleState=&ms;ci.pDepthStencilState=&ds;ci.pColorBlendState=&cb;ci.layout=layout_;ci.renderPass=pass_;ci.subpass=0;
    VkPipeline p{};Vk(vkCreateGraphicsPipelines(device_,VK_NULL_HANDLE,1,&ci,nullptr,&p),"Vulkan graphics pipeline");return p;
}
void VulkanRenderer::CreatePipelines(){
    Buffer(sizeof(SceneLight),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,lightBuffer_,lightMemory_);
    void* mapped{};
    Vk(vkMapMemory(device_,lightMemory_,0,VK_WHOLE_SIZE,0,&mapped),"Scene light map");
    lightMap_=static_cast<SceneLight*>(mapped);
    const VkDescriptorSetLayoutBinding bindings[]{
        {0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {1,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}
    };
    VkDescriptorSetLayoutCreateInfo setLayout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setLayout.bindingCount=uint32_t(std::size(bindings));setLayout.pBindings=bindings;
    Vk(vkCreateDescriptorSetLayout(device_,&setLayout,nullptr,&surfaceLayout_),"Surface descriptor layout");
    const VkDescriptorPoolSize sizes[]{{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1}};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets=1;pool.poolSizeCount=uint32_t(std::size(sizes));pool.pPoolSizes=sizes;
    Vk(vkCreateDescriptorPool(device_,&pool,nullptr,&surfacePool_),"Surface descriptor pool");
    VkDescriptorSetAllocateInfo allocation{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocation.descriptorPool=surfacePool_;allocation.descriptorSetCount=1;allocation.pSetLayouts=&surfaceLayout_;
    Vk(vkAllocateDescriptorSets(device_,&allocation,&surfaceSet_),"Surface descriptor set");
    const auto atlas=forest_->SurfaceAtlas();
    const VkDescriptorBufferInfo lightInfo{lightBuffer_,0,sizeof(SceneLight)};
    VkWriteDescriptorSet writes[2]{};
    for(unsigned i=0;i<2;++i){
        writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;writes[i].dstSet=surfaceSet_;
        writes[i].dstBinding=i;writes[i].descriptorCount=1;writes[i].descriptorType=bindings[i].descriptorType;
    }
    writes[0].pImageInfo=&atlas;writes[1].pBufferInfo=&lightInfo;
    vkUpdateDescriptorSets(device_,uint32_t(std::size(writes)),writes,0,nullptr);

    const VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Push)};
    VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};lc.pushConstantRangeCount=1;lc.pPushConstantRanges=&push;
    const VkDescriptorSetLayout layouts[]{surfaceLayout_,forest_->SetLayout()};
    lc.setLayoutCount=uint32_t(std::size(layouts));lc.pSetLayouts=layouts;
    Vk(vkCreatePipelineLayout(device_,&lc,nullptr,&layout_),"Vulkan pipeline layout");
    const auto vs=Shader(L"shaders/basic.vert.spv"),fs=Shader(L"shaders/basic.frag.spv");
    solid_=Pipeline(vs,fs,BlendMode::Opaque);glass_=Pipeline(vs,fs,BlendMode::Alpha);
    {
        const auto glow=Shader(L"shaders/firefly.frag.spv");
        fireflyPipeline_=Pipeline(vs,glow,BlendMode::Additive);
        vkDestroyShaderModule(device_,glow,nullptr);
    }
    vkDestroyShaderModule(device_,vs,nullptr);vkDestroyShaderModule(device_,fs,nullptr);
}
void VulkanRenderer::Draw(const Range& range,FXMMATRIX model,CXMMATRIX vp){
    if(!range.count)return;
    Push p{};XMStoreFloat4x4(&p.mvp,model*vp);XMStoreFloat4x4(&p.model,model);
    // XMMATRIX stores row-vector transforms. GLSL's column-major interpretation
    // of these bytes is their transpose: column-vector GLSL multiplication is equivalent.
    vkCmdPushConstants(command_,layout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(p),&p);
    vkCmdDrawIndexed(command_,range.count,1,range.first,0,0);
}
namespace {
constexpr uint32_t TextRows=8,TextCols=25,TextCapacity=TextRows*TextCols*35*6;
uint64_t Glyph(char ch){
    // 5x7 bitmap; rows packed low to high, leftmost pixel at bit zero.
    switch(ch){
    case '0': return 0x3a33ae62eull;
    case '1': return 0x3884210c4ull;
    case '2': return 0x7c444422eull;
    case '3': return 0x3e107420full;
    case '4': return 0x211f4a988ull;
    case '5': return 0x3e107843full;
    case '6': return 0x3a317842eull;
    case '7': return 0x8422221full;
    case '8': return 0x3a317462eull;
    case '9': return 0x3a10f462eull;
    case 'A': return 0x4631fc62eull;
    case 'B': return 0x3e317c62full;
    case 'C': return 0x78210843eull;
    case 'D': return 0x3e318c62full;
    case 'E': return 0x7c217843full;
    case 'F': return 0x4217843full;
    case 'G': return 0x7a31e843eull;
    case 'H': return 0x4631fc631ull;
    case 'I': return 0x7c842109full;
    case 'J': return 0x19294211cull;
    case 'K': return 0x452519531ull;
    case 'L': return 0x7c2108421ull;
    case 'M': return 0x4631ad771ull;
    case 'N': return 0x4631cd671ull;
    case 'O': return 0x3a318c62eull;
    case 'P': return 0x4217c62full;
    case 'Q': return 0x59358c62eull;
    case 'R': return 0x45257c62full;
    case 'S': return 0x3e107043eull;
    case 'T': return 0x10842109full;
    case 'U': return 0x3a318c631ull;
    case 'V': return 0x11518c631ull;
    case 'W': return 0x4775ac631ull;
    case 'X': return 0x462a22a31ull;
    case 'Y': return 0x108422a31ull;
    case 'Z': return 0x7c222221full;
    case '.': return 0x318000000ull;
    case '-': return 0xf8000ull;
    case '/': return 0x42222210ull;
    case ':': return 0x8401080ull;
    case '%': return 0x33a21173ull;
    case '>': return 0x88882082ull;
    default:return 0;
    }
}
}
void VulkanRenderer::CreateTelemetry(){
    uint32_t count=0;vkGetPhysicalDeviceQueueFamilyProperties(xr_.PhysicalDevice(),&count,nullptr);
    std::vector<VkQueueFamilyProperties> queues(count);vkGetPhysicalDeviceQueueFamilyProperties(xr_.PhysicalDevice(),&count,queues.data());
    timestampBits_=queues.at(xr_.QueueFamily()).timestampValidBits;
    VkPhysicalDeviceProperties p{};vkGetPhysicalDeviceProperties(xr_.PhysicalDevice(),&p);
    timestampPeriod_=p.limits.timestampPeriod;
    if(timestampBits_&&timestampPeriod_>0.f){
        VkQueryPoolCreateInfo q{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};q.queryType=VK_QUERY_TYPE_TIMESTAMP;q.queryCount=3;
        Vk(vkCreateQueryPool(device_,&q,nullptr,&timestamps_),"Forest timestamp pool");
    }
    Buffer(VkDeviceSize(TextCapacity)*sizeof(Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,textBuffer_,textMemory_);
    void* mapped{};Vk(vkMapMemory(device_,textMemory_,0,VK_WHOLE_SIZE,0,&mapped),"Tool text map");
    textMap_=static_cast<Vertex*>(mapped);
    const auto& info=forest_->Info();
    telemetry_.Configure(info.instanceCount,info.clusterCount,info.groupCount,forest_->ResidentBytes());
    UpdateTool(displayedMenu_);
}
void VulkanRenderer::UpdateTool(const PresenceMenu& menu){
    auto lines=telemetry_.Lines();
    if(menu.Open()){
        const auto performance=lines;
        auto label=[&](size_t row,const char* value){
            std::snprintf(lines[row].data(),lines[row].size(),"%s",value);
        };
        lines={};
        if(menu.Selected()<PresenceMenu::Day){
            label(0,"PRESENCE");
            constexpr size_t visibleSets=2;
            const size_t first=menu.Selected()<visibleSets?0:menu.Selected()-visibleSets+1;
            for(size_t i=first;i<std::min(first+visibleSets,SceneSetLabels.size());++i){
                auto& row=lines[i-first+1];
                std::snprintf(row.data(),row.size(),"%c %-13s %s",menu.Selected()==i?'>':' ',SceneSetLabels[i],menu.Presence().enabled[i]?"ON":"OFF");
            }
            label(6,"STICK HAUT/BAS");
            label(7,"RT CHANGER  A RETOUR");
        }else if(menu.Selected()>=PresenceMenu::FogLow){
            const auto& fog=menu.Settings().fog;
            label(0,"BRUME / STICK AJUSTE");
            const char* const titles[]{"MIN M","MAX M","DENSITE","ROUGE","VERT","BLEU"};
            const int values[]{fog.low,fog.high,fog.density,fog.color[0],fog.color[1],fog.color[2]};
            for(size_t i=0;i<std::size(titles);++i)
                std::snprintf(lines[i+1].data(),lines[i+1].size(),"%c %-10s %d",
                    menu.Selected()==PresenceMenu::FogLow+i?'>':' ',titles[i],values[i]);
            label(7,"A RETOUR");
        }else{
            const auto& settings=menu.Settings();
            const char* const modes[]{"JOUR","NUIT","NUIT NOIRE"};
            std::snprintf(lines[0].data(),lines[0].size(),"CYCLE / %s",modes[cycleLight_.phase]);
            auto row=[&](size_t line,size_t choice,const char* title,const char* value){
                std::snprintf(lines[line].data(),lines[line].size(),"%c %-12s %s",menu.Selected()==choice?'>':' ',title,value);
            };
            char value[16]{};
            for(size_t i=0;i<std::size(modes);++i){
                std::snprintf(value,sizeof(value),"%d%%",settings.cycle.share[i]);
                row(i+1,PresenceMenu::Day+i,modes[i],value);
            }
            std::snprintf(value,sizeof(value),"%d S",settings.cycle.seconds);
            row(4,PresenceMenu::Period,"DUREE",value);
            row(5,PresenceMenu::Pause,"PAUSE",settings.cycle.paused?"ON":"OFF");
            row(6,PresenceMenu::Haptics,"HAPTIQUE",settings.haptics?"ON":"OFF");
            label(7,"STICK AJUSTE  RT ON/OFF");
        }
        if(menu.Selected()==size_t(SceneSet::Curvature)||menu.Selected()==size_t(SceneSet::Fog)||menu.Selected()==size_t(SceneSet::Shadows)){
            const auto sample=telemetry_.CurvatureLines();
            for(size_t row=3;row<=5;++row)lines[row]=sample[row];
        }else if(menu.Selected()<PresenceMenu::Day){
            lines[3]=performance[1];
            lines[4]=performance[2];
            lines[5]=performance[7];
            const size_t selected=menu.Selected();
            if((selected==size_t(SceneSet::Bike)||selected==size_t(SceneSet::BigRed))&&menu.Presence().enabled[selected]){
                const auto center=vehicles_[selected==size_t(SceneSet::BigRed)?1:0]->WorldCenter();
                std::snprintf(lines[5].data(),lines[5].size(),"%.0F M / X%.0F Z%.0F",
                    double(Length(Sub(center,toolViewer_))),double(center.x),double(center.z));
            }
        }
    }else{
        if(shuttle_.Pilot().Active()){
            const auto& pilot=shuttle_.Pilot();
            const char* mode=pilot.Sneaking()?"SNEAK":pilot.LightbeamActive()?"SEEK":"TRAVEL";
            std::snprintf(lines[6].data(),lines[6].size(),"%s %.1F M/S",mode,double(pilot.Speed()));
            std::snprintf(lines[7].data(),lines[7].size(),"A MODE / X PRESENCE");
        }else{
            const auto altitude=lines[7];
            std::snprintf(lines[7].data(),lines[7].size(),"%s / A PRESENCE",altitude.data());
        }
    }
    textVertices_=0;
    constexpr float pitch=.035f,side=.029f,depth=-.565f;
    auto put=[&](float x,float y){
        const XMFLOAT4 black{0,0,0,1};const XMFLOAT3 green{.16f,.9f,.35f};
        const auto vertex=[&](float a,float b){return Vertex{{a,b,depth},{0,0,-1},black,green};};
        const Vertex a=vertex(x,y),b=vertex(x+side,y),c=vertex(x+side,y-side),d=vertex(x,y-side);
        if(textVertices_+6>TextCapacity)return;
        for(const auto& v:{a,b,c,a,c,d})textMap_[textVertices_++]=v;
    };
    for(uint32_t row=0;row<TextRows;++row){
        for(uint32_t col=0;col<TextCols&&lines[row][col];++col){
            const uint64_t glyph=Glyph(lines[row][col]);
            for(uint32_t y=0;y<7;++y)for(uint32_t x=0;x<5;++x)if((glyph>>(y*5+x))&1ull)
                put(-2.57f+(col*6+x)*pitch,1.31f-(row*9+y)*pitch);
        }
    }
}
void VulkanRenderer::DrawToolText(FXMMATRIX model,CXMMATRIX vp){
    if(!textVertices_)return;
    const VkDeviceSize offset=0;
    vkCmdBindVertexBuffers(command_,0,1,&textBuffer_,&offset);
    Push p{};XMStoreFloat4x4(&p.mvp,model*vp);XMStoreFloat4x4(&p.model,model);
    vkCmdPushConstants(command_,layout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(p),&p);
    vkCmdDraw(command_,textVertices_,1,0,0);
    vkCmdBindVertexBuffers(command_,0,1,&geometry_,&offset);
}
void VulkanRenderer::UpdateFireflies(const XRFrame& frame,bool curved){
    fireflyVertices_=0;
    auto viewer=frame.input.head;
    const auto& l=frame.eyePixels[0];const auto& r=frame.eyePixels[1];
    viewer.p={(l.x+r.x)*.5f,(l.y+r.y)*.5f,(l.z+r.z)*.5f};
    const auto basis=Matrix(viewer);
    const auto right=Scale(TransformDirection({1,0,0},basis),Fireflies::GlowReach);
    const auto up=Scale(TransformDirection({0,1,0},basis),Fireflies::GlowReach);
    constexpr XMFLOAT2 quad[]={{-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1}};
    for(const auto& fly:fireflies_.Update(viewer,frame.input.time,curved)){
        if(std::abs(fly.w)<=.0001f)continue;
        const XMFLOAT4 color=fly.w<0.f?XMFLOAT4{.66f,.025f,1.f,-fly.w}:XMFLOAT4{.035f,.36f,1.f,fly.w};
        for(const auto uv:quad){
            const auto position=Add(XMFLOAT3{fly.x,fly.y,fly.z},Add(Scale(right,uv.x),Scale(up,uv.y)));
            fireflyMap_[fireflyVertices_++]={position,{0,1,0},color,{uv.x,uv.y,0}};
        }
    }
}
void VulkanRenderer::DrawFireflies(FXMMATRIX vp){
    if(!fireflyVertices_)return;
    const VkDeviceSize offset=0;
    vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,fireflyPipeline_);
    vkCmdBindVertexBuffers(command_,0,1,&fireflyBuffer_,&offset);
    Push push{};XMStoreFloat4x4(&push.mvp,vp);XMStoreFloat4x4(&push.model,XMMatrixIdentity());
    vkCmdPushConstants(command_,layout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
    vkCmdDraw(command_,fireflyVertices_,1,0,0);
    vkCmdBindVertexBuffers(command_,0,1,&geometry_,&offset);
}
void VulkanRenderer::ReadTiming(){
    measurement_.gpuMs=measurement_.selectMs=-1.f;
    if(!timestamps_)return;
    uint64_t q[3]{};
    // The existing frame fence has completed: no WAIT_BIT or extra GPU wait.
    if(vkGetQueryPoolResults(device_,timestamps_,0,3,sizeof(q),q,sizeof(uint64_t),VK_QUERY_RESULT_64_BIT)!=VK_SUCCESS)return;
    const uint64_t mask=timestampBits_>=64?UINT64_MAX:((uint64_t(1)<<timestampBits_)-1);
    auto ms=[&](uint64_t a,uint64_t b){return float(double((b-a)&mask)*double(timestampPeriod_)*1e-6);};
    measurement_.selectMs=ms(q[0],q[1]);measurement_.gpuMs=ms(q[0],q[2]);
}
void VulkanRenderer::ObserveFrame(const XRFrame& f,const PresenceMenu& menu){
    const bool telemetryUpdated=telemetry_.Observe(f,measurement_,menu.Presence());
    if(telemetryUpdated||displayedMenu_!=menu){
        displayedMenu_=menu;
        UpdateTool(menu);
    }
}
void VulkanRenderer::FinishTelemetry(){telemetry_.Save();}
void VulkanRenderer::Render(XRFrame& f,const WorldSettings& settings,CycleLight light){
    const auto& presence=settings.presence;
    if(!f.ready||!f.tracked)return;
    const double start=QpcNowSeconds();
    const bool forest=presence.Has(SceneSet::Forest),oasis=presence.Has(SceneSet::Oasis);
    const bool curved=presence.Has(SceneSet::Curvature);
    const bool curveChanged=curved!=curvedWasDrawn_;
    struct CampusDraw { Range solid,glass; float y{}; };
    std::array<CampusDraw,Campus::Sites.size()> buildings{};
    const auto head=f.input.head.p;
    cycleLight_=light;toolViewer_=head;
    constexpr SceneSet exteriorSets[]{SceneSet::StreetLamp,SceneSet::Hydrant};
    auto exteriorPose=[&](size_t i){
        const auto pad=Campus::PropPads[i];
        return XMFLOAT3{pad.x,Campus::GroundY(pad.x,pad.z,curved),pad.z};
    };
    const auto pole=Add(exteriorPose(0),lampSocket_);
    const float lampLevel=presence.Has(SceneSet::StreetLamp)?1.f-light.daylight:0.f;
    const XMFLOAT4 lamp{pole.x,pole.y,pole.z,lampLevel*20.f};
    SceneLight world{{light.daylight,light.moonlight,
        forest&&presence.Has(SceneSet::Shadows)?1.f:0.f,lampLevel},{head.x,head.y,head.z,0.f},lamp};
    const auto& fog=settings.fog;
    world.fogLayer={float(fog.low),float(fog.high),presence.Has(SceneSet::Fog)?float(fog.density)*.0001f:0.f,
                    curved?Campus::EarthCurvature:0.f};
    auto linear=[](int v){const float s=float(v)/255.f;return s<=.04045f?s/12.92f:std::pow((s+.055f)/1.055f,2.4f);};
    world.fogTint={linear(fog.color[0]),linear(fog.color[1]),linear(fog.color[2]),0.f};
    auto ship=shuttle_.Root(f.input.time);
    if(presence.Has(SceneSet::Shuttle))shuttle_.Lights(ship,world.shuttle);
    if(presence.Has(SceneSet::BigRed))vehicles_[1]->Light(world.atcLamp,world.atcAxis,f.input.time);
    if(presence.Has(SceneSet::Bike))vehicles_[0]->Light(world.bikeLamp,world.bikeAxis,f.input.time);
    uint32_t oasisTriangles=0;
    auto drawProps=[&](size_t site,FXMMATRIX vp,bool transparent,bool count){
        const float y=buildings[site].y;
        for(const auto& item:campus_[site].props){
            const XMFLOAT3 pos{item.position.x,y+item.position.y,item.position.z};
            const auto d=Sub(pos,head);
            const float distance=item.type==Furniture::Monitor?12.f:18.f;
            if(Dot(d,d)>=distance*distance)continue;
            const auto& model=furniture_[size_t(item.type)];
            const auto range=transparent?model.glass:model.solid;
            if(count)oasisTriangles+=range.count/3;
            Draw(range,
                 XMMatrixRotationY(item.yaw)*XMMatrixTranslation(pos.x,pos.y,pos.z),vp);
        }
    };
    if(oasis)for(size_t i=0;i<buildings.size();++i){
        const auto& site=Campus::Sites[i];
        const auto& source=campus_[i];
        auto& draw=buildings[i];
        draw.y=Campus::GroundY(site.x,site.z,curved);
        const auto delta=Sub(head,{site.x,draw.y,site.z});
        const float above=delta.y-std::clamp(delta.y,0.f,Campus::Height);
        const bool nearby=delta.x*delta.x+delta.z*delta.z+above*above<125.f*125.f;
        draw.solid=nearby?source.rooms.solid:source.distant;
        if(nearby)draw.glass=source.rooms.glass;
        oasisTriangles+=(draw.solid.count+draw.glass.count)/3;
    }
    const bool flies=forest&&light.daylight<.05f;
    if(flies)UpdateFireflies(f,curved);
    BeginCommands();
    *lightMap_=world;
    if(timestamps_){
        vkCmdResetQueryPool(command_,timestamps_,0,3);
        vkCmdWriteTimestamp(command_,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,timestamps_,0);
    }
    if(forest)forest_->Select(command_,f,!forestWasDrawn_||curveChanged,curved,light,lamp,world.bikeLamp,world.bikeAxis,world.fogLayer,world.fogTint,world.atcLamp,world.atcAxis,world.shuttle);
    if(timestamps_)vkCmdWriteTimestamp(command_,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps_,1);
    const VkDeviceSize offset=0;
    vkCmdBindVertexBuffers(command_,0,1,&geometry_,&offset);vkCmdBindIndexBuffer(command_,geometry_,indexOffset_,VK_INDEX_TYPE_UINT32);
    const VkDescriptorSet descriptors[]{surfaceSet_,forest_->Set()};
    auto bindScene=[&]{
        vkCmdBindDescriptorSets(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,layout_,0,
            uint32_t(std::size(descriptors)),descriptors,0,nullptr);
    };
    auto drawExterior=[&](FXMMATRIX vp,bool glass){
        for(size_t i=0;i<exterior_.size();++i){
            if(!presence.Has(exteriorSets[i]))continue;
            const auto pos=exteriorPose(i);
            const auto range=glass?exterior_[i].glass:exterior_[i].solid;
            Draw(range,XMMatrixTranslation(pos.x,pos.y,pos.z),vp);
        }
    };
    auto drawVehicles=[&](FXMMATRIX vp,bool glass){
        constexpr SceneSet sets[]{SceneSet::Bike,SceneSet::BigRed};
        const auto mirror=XMMatrixScaling(1,1,-1);
        for(size_t v=0;v<vehicles_.size();++v){
            if(!presence.Has(sets[v]))continue;
            // A conservative box covers the body and articulated parts.
            // Skip all node draws when it falls outside an eye's frustum.
            const auto center=vehicles_[v]->WorldCenter();
            unsigned common=0x3fu;
            for(float x:{-2.5f,2.5f})for(float y:{-2.5f,2.5f})for(float z:{-2.5f,2.5f}){
                XMFLOAT4 clip;
                XMStoreFloat4(&clip,XMVector4Transform(XMVectorSet(center.x+x,center.y+y,center.z+z,1.f),vp));
                common&=unsigned(clip.x< -clip.w)|(unsigned(clip.x>clip.w)<<1)|
                        (unsigned(clip.y< -clip.w)<<2)|(unsigned(clip.y>clip.w)<<3)|
                        (unsigned(clip.z<0.f)<<4)|(unsigned(clip.z>clip.w)<<5);
            }
            if(common)continue;
            const auto& models=vehicleModels_[v];
            for(size_t i=0;i<models.size();++i){
                const auto range=glass?models[i].glass:models[i].solid;
                if(range.count)Draw(range,XMLoadFloat4x4(&vehicles_[v]->PoseAt(i))*mirror,vp);
            }
        }
    };
    std::array<XMFLOAT4X4,ShuttleLayout::Parts.size()> organs;
    const bool shipVisible=presence.Has(SceneSet::Shuttle);
    if(shipVisible){
        const auto& pilot=shuttle_.Pilot();
        using ShuttleLayout::Motion;
        for(size_t i=0;i<organs.size();++i){
            const auto& part=ShuttleLayout::Parts[i];
            const auto parent=part.parent==ShuttleLayout::None?ship:XMLoadFloat4x4(&organs[part.parent]);
            const auto local=XMMatrixScaling(part.scale.x,part.scale.y,part.scale.z)*Matrix(part.local)*parent;
            auto delta=XMMatrixIdentity();
            if(pilot.Active()){
                const auto slot=part.slot;
                switch(part.motion){
                case Motion::Nozzle:delta=XMMatrixRotationY(-float(pilot.Loads()[slot].gimbalRad));break;
                case Motion::Rotor:delta=XMMatrixRotationY(-float(pilot.Loads()[slot].rotorPhaseRad));break;
                case Motion::Blade:delta=XMMatrixRotationX(-float(pilot.Loads()[slot].pitchRad)*float(Vaisseaux::Lunaire::Mounts[slot].direction));break;
                case Motion::Grip:delta=XMMatrixRotationY(pilot.HandleAngles(slot).z);break;
                case Motion::Brake:delta=XMMatrixRotationX((slot==0u?1.f:-1.f)*pilot.Brake(slot)*.85f);break;
                default:break;
                }
                if(i==121||i==131)delta=XMMatrixRotationZ(-pilot.HandleAngles(i==121?0u:1u).x);
                if(i==123||i==133)delta=XMMatrixRotationX(pilot.HandleAngles(i==123?0u:1u).y);
            }
            XMStoreFloat4x4(&organs[i],delta*local);
        }
    }
    auto drawShuttle=[&](FXMMATRIX vp,bool glass){
        if(!shipVisible)return;
        auto draw=[&](const Model& mesh,FXMMATRIX model){Draw(glass?mesh.glass:mesh.solid,model,vp);};
        if(shuttle_.Pilot().Craft()==2u)draw(shuttleHull_,ship);
        else for(const auto module:ShuttleLayout::HullModules)draw(shuttleModules_[module],ship);
        for(size_t i=0;i<organs.size();++i){
            const auto module=ShuttleLayout::Parts[i].module;
            if(module==ShuttleLayout::None||module<3)continue;
            draw(shuttleModules_[module],XMLoadFloat4x4(&organs[i]));
        }
    };
    for(uint32_t eye=0;eye<f.viewCount;++eye){
        VkClearValue clears[2]{};
        clears[0].color={{.001f+.199f*light.daylight+.008f*light.moonlight,
            .0016f+.3384f*light.daylight+.0144f*light.moonlight,
            .003f+.487f*light.daylight+.032f*light.moonlight,1.f}};
        clears[1].depthStencil={0.f,0};
        VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};begin.renderPass=pass_;
        begin.framebuffer=framebuffers_.at((size_t(f.color)*xr_.Depths().size()+f.depth)*xr_.ViewCount()+eye);
        begin.renderArea={{0,0},{xr_.Width(),xr_.Height()}};begin.clearValueCount=2;begin.pClearValues=clears;
        vkCmdBeginRenderPass(command_,&begin,VK_SUBPASS_CONTENTS_INLINE);
        const auto vp=XMLoadFloat4x4(&f.vp[eye]);
        const auto handScale=XMMatrixIdentity();
        vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,solid_);
        bindScene();
        drawExterior(vp,false);
        drawVehicles(vp,false);
        drawShuttle(vp,false);
        if(oasis)for(size_t i=0;i<buildings.size();++i){
            const auto& building=buildings[i];
            Draw(building.solid,XMMatrixTranslation(0.f,building.y,0.f),vp);
            if(building.glass.count)drawProps(i,vp,false,eye==0);
        }
        if(forest){
            forest_->Draw(command_,eye);
            vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,solid_);
            bindScene();
        }
        Draw(ground_[curved],XMMatrixIdentity(),vp);
        if(f.glovePoses[0]){
            Draw(left_.solid,handScale*Matrix(*f.glovePoses[0]),vp);
            Draw(tool_.solid,PhosphorOrbitModel(*f.glovePoses[0]),vp);
            DrawToolText(PhosphorOrbitModel(*f.glovePoses[0]),vp);
        }
        if(f.glovePoses[1])Draw(right_.solid,handScale*Matrix(*f.glovePoses[1]),vp);
        vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,glass_);
        if(f.glovePoses[0]){
            Draw(left_.glass,handScale*Matrix(*f.glovePoses[0]),vp);
            Draw(tool_.glass,PhosphorOrbitModel(*f.glovePoses[0]),vp);
        }
        if(f.glovePoses[1])Draw(right_.glass,handScale*Matrix(*f.glovePoses[1]),vp);
        if(oasis)for(size_t i=0;i<buildings.size();++i){
            const auto& building=buildings[i];
            Draw(building.glass,XMMatrixTranslation(0.f,building.y,0.f),vp);
            if(building.glass.count)drawProps(i,vp,true,eye==0);
        }
        drawExterior(vp,true);
        drawVehicles(vp,true);
        drawShuttle(vp,true);
        if(flies)DrawFireflies(vp);
        vkCmdEndRenderPass(command_);
    }
    if(forest)forest_->ReadStatus(command_);
    if(timestamps_)vkCmdWriteTimestamp(command_,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps_,2);
    if(captureRequested_)RecordScreenshot(f);
    measurement_.recordMs=float((QpcNowSeconds()-start)*1000.);
    SubmitAndWait();
    if(captureRequested_){captureRequested_=false;captureReady_=true;}
    CollectForestMeasurement(forest);
    measurement_.oasisTriangles=oasisTriangles;
    measurement_.groundTriangles=ground_[curved].count/3;
    measurement_.curveChanged=curveChanged;
    ReadTiming();
    if(!forest&&measurement_.selectMs>=0.f)measurement_.selectMs=0.f;
    forestWasDrawn_=forest;curvedWasDrawn_=curved;f.submitted=true;
}
void VulkanRenderer::CollectForestMeasurement(bool enabled){
    measurement_.residentGroups=forest_->ResidentGroups();
    measurement_.loadedGroups=enabled?forest_->GroupsLoaded():0;
    measurement_.unloadedGroups=enabled?forest_->GroupsUnloaded():0;
    measurement_.residentPayloadBytes=forest_->ResidentPayloadBytes();
    measurement_.uploadedGroupBytes=enabled?forest_->UploadedGroupBytes():0;
    measurement_.residentClas=forest_->ResidentClas();measurement_.builtClas=enabled?forest_->BuiltClas():0;
    measurement_.clasAllocationBytes=forest_->ClasAllocationBytes();
    measurement_.residentBlas=forest_->ResidentBlas();measurement_.builtBlas=enabled?forest_->BuiltBlas():0;
    measurement_.blasAllocationBytes=forest_->BlasAllocationBytes();
    measurement_.residentMerged=forest_->ResidentMerged();measurement_.builtMerged=enabled?forest_->BuiltMerged():0;
    measurement_.tlasInstances=enabled?forest_->TlasInstances():0;measurement_.tlasBuilds=enabled?2u:0u;
    if(enabled)forest_->CheckStatus();
    measurement_.deviceAllocationBytes=forest_->ResidentBytes();measurement_.tlasAllocationBytes=forest_->TlasAllocationBytes();
    measurement_.clasUsedBytes=forest_->ClasUsedBytes();measurement_.clasVirtualBytes=forest_->ClasVirtualBytes();
    measurement_.ptlasUpdates=enabled?forest_->PtlasUpdates():0;measurement_.partitions=forest_->Partitions();
    measurement_.activePartitions=enabled?forest_->ActivePartitions():0;
    measurement_.activeInstances=enabled?forest_->ActiveInstances():0;
    measurement_.hitGroups=enabled?forest_->HitGroups():0;
    measurement_.hitEligibleGroups=enabled?forest_->HitEligibleGroups():0;
    measurement_.selected=enabled?forest_->SelectedClusters():0;
}
VulkanRenderer::~VulkanRenderer(){
    if(!device_)return;vkDeviceWaitIdle(device_);
    if(surfacePool_)vkDestroyDescriptorPool(device_,surfacePool_,nullptr);
    if(lightMap_)vkUnmapMemory(device_,lightMemory_);
    if(lightBuffer_)vkDestroyBuffer(device_,lightBuffer_,nullptr);
    if(lightMemory_)vkFreeMemory(device_,lightMemory_,nullptr);
    forest_.reset();
    if(captureBuffer_)vkDestroyBuffer(device_,captureBuffer_,nullptr);
    if(captureMemory_)vkFreeMemory(device_,captureMemory_,nullptr);
    if(timestamps_)vkDestroyQueryPool(device_,timestamps_,nullptr);
    if(textMap_)vkUnmapMemory(device_,textMemory_);
    if(fireflyMap_)vkUnmapMemory(device_,fireflyMemory_);
    if(fireflyBuffer_)vkDestroyBuffer(device_,fireflyBuffer_,nullptr);
    if(fireflyMemory_)vkFreeMemory(device_,fireflyMemory_,nullptr);
    if(fireflyPipeline_)vkDestroyPipeline(device_,fireflyPipeline_,nullptr);
    if(textBuffer_)vkDestroyBuffer(device_,textBuffer_,nullptr);
    if(textMemory_)vkFreeMemory(device_,textMemory_,nullptr);
    for(auto f:framebuffers_)vkDestroyFramebuffer(device_,f,nullptr);
    for(auto v:colorViews_)vkDestroyImageView(device_,v,nullptr);
    for(auto v:depthViews_)vkDestroyImageView(device_,v,nullptr);
    if(solid_)vkDestroyPipeline(device_,solid_,nullptr);if(glass_)vkDestroyPipeline(device_,glass_,nullptr);
    if(layout_)vkDestroyPipelineLayout(device_,layout_,nullptr);if(pass_)vkDestroyRenderPass(device_,pass_,nullptr);
    if(surfaceLayout_)vkDestroyDescriptorSetLayout(device_,surfaceLayout_,nullptr);
    if(geometry_)vkDestroyBuffer(device_,geometry_,nullptr);if(memory_)vkFreeMemory(device_,memory_,nullptr);
    if(fence_)vkDestroyFence(device_,fence_,nullptr);if(commands_)vkDestroyCommandPool(device_,commands_,nullptr);
}
}

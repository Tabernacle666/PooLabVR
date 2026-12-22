#include "GraphicsInternal.h"
#include "../app/AppSession.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string_view>

namespace OASIS {
namespace {

enum class ViewModelSurface : uint32_t { Metal, Housing, Display, Glass, Fabric, BasaltHousing, Detail };

struct OrbitVertex {
    XMFLOAT3 position;
    XMFLOAT3 normal;
    XMFLOAT2 uv;
    XMFLOAT4 colorRoughness;
    XMFLOAT4 emissionMetallic;
    uint32_t surface{},part{};
    XMFLOAT4 opticalPolicy;
};
static_assert(sizeof(OrbitVertex)==88);

struct alignas(256) OrbitConstants {
    XMFLOAT4X4 viewProjection[MaxViews];
    XMFLOAT4 eye[MaxViews];
    XMFLOAT4 metrics;
    XMFLOAT4 needleDirections;
    XMUINT4 controls;
    XMUINT4 features;
    XMFLOAT4 knobCenters;
    XMFLOAT4 knobDirections;
    XMFLOAT4 travelAndContext;
    XMFLOAT4 marks;
    XMFLOAT4 pointer;
    std::array<XMUINT4,6> buildingText;
    std::array<XMUINT4,4> graphicsText;
    std::array<XMFLOAT4,8> jointWire;
    XMUINT4 shellMeta,shellContext;
    std::array<XMUINT4,8> shellRows;
    std::array<XMUINT4,4> shellInfo,shellRight;
    std::array<XMFLOAT4,80> shellHistory;
    XMFLOAT4 shellTelemetry;
    std::array<XMFLOAT4,80> shellGpuHistory;
    XMFLOAT4 shellSky;
    std::array<XMFLOAT4,3> shellVehiclePoints;
    std::array<XMFLOAT4,40> shellVehicleGraph;
    XMFLOAT4 shellVehicleState;
    XMFLOAT4X4 organicModel;
    XMFLOAT4 organicParams,organicOptics;
    XMFLOAT4 gpuTiming; // x: calibrated GPU frame ms; y: right-hand soil projector mode.
    XMUINT4 urbanMeta;
    std::array<XMUINT4,5> urbanText;
    std::array<XMUINT4,288> urbanPixels;
};
static_assert(MaxViews==4&&sizeof(OrbitConstants)%256==0&&sizeof(OrbitConstants)<=10240);
static_assert(offsetof(OrbitConstants,urbanPixels)==offsetof(OrbitConstants,urbanMeta)+96);

XMFLOAT2 NeedleDirection(float percent){
    constexpr float pi=3.14159265f;
    const auto value=std::clamp(percent,0.f,1000.f);
    const auto angle=pi+pi*std::log2(1.f+.08f*value)/std::log2(81.f);
    return {std::cos(angle),std::sin(angle)};
}

uint32_t OrbitPartFor(std::string_view name){
    if(name=="Raised set key"||name=="Set engraving")return uint32_t(OrbitControl::Set);
    if(name=="Accent cycle switch")return uint32_t(OrbitControl::Color);
    if(name=="Sound and haptic toggle")return uint32_t(OrbitControl::Aux);
    if(name.starts_with("Accent lamp ")&&name.back()>='1'&&name.back()<='5')
        return uint32_t(OrbitControl::Set)+uint32_t(name.back()-'0');
    if(name.ends_with(" knurl")||name.ends_with(" inlay")||
       name.ends_with(" cap")||name.ends_with(" index")){
        if(name.starts_with("Select "))return uint32_t(OrbitControl::Select);
        if(name.starts_with("Adjust "))return uint32_t(OrbitControl::Adjust);
    }
    return 0u;
}

void AppendViewModel(const SceneData& asset,std::vector<OrbitVertex>& vertices,
                     std::vector<uint32_t>& opaque,std::vector<uint32_t>* glass=nullptr){
    const auto vertexBase=uint32_t(vertices.size());
    vertices.resize(vertices.size()+asset.meshes.vertices.size());
    for(const auto& object:asset.objects){
        const auto& range=asset.meshes.ranges[object.mesh];
        const auto& material=asset.materials[object.material];
        const auto surface=ViewModelSurface(material.viewRole);
        const auto name=asset.meshNodeNames.empty()?std::string_view{}:std::string_view(asset.meshNodeNames[object.mesh]);
        if(name=="Feedback label")continue; // Replaced by the dynamic backlit AUX glyph.
        const uint32_t part=OrbitPartFor(name);
        for(uint32_t i=range.firstVertex;i<range.firstVertex+range.vertexCount;++i){
            const auto& vertex=asset.meshes.vertices[i];
            vertices[vertexBase+i]={vertex.position,vertex.normal,vertex.uv,material.colorRoughness,
                                    material.emissionMetallic,uint32_t(surface),part,material.opticalPolicy};
        }
        auto& target=glass&&surface==ViewModelSurface::Glass?*glass:opaque;
        for(uint32_t i=range.firstIndex;i<range.firstIndex+range.indexCount;++i)
            target.push_back(vertexBase+asset.meshes.indices[i]);
    }
}

}

void Graphics::Impl::ConfigurePhosphorOrbit(){
    if(outputSurface.desktop)return;
    std::vector<OrbitVertex> vertices;
    std::vector<uint32_t> indices,glassIndices;
    try{AppendViewModel(LoadSceneGLTF(AssetPath(L"phosphor_orbit.glb"),true),vertices,indices,&glassIndices);}
    catch(const AssetImportError& error){const auto line=std::string("asset_unavailable source=phosphor_orbit.glb reason=")+error.what()+"\r\n";DiagnosticLine(line.c_str());}
    phosphorOrbit.opaqueIndexCount=uint32_t(indices.size());
    phosphorOrbit.glassIndexCount=uint32_t(glassIndices.size());
    indices.insert(indices.end(),glassIndices.begin(),glassIndices.end());

    auto append=[&](const wchar_t* name,ViewModelRange& model){
        model.firstIndex=uint32_t(indices.size());
        try{AppendViewModel(LoadSceneGLTF(AssetPath(name)),vertices,indices);}
        catch(const AssetImportError& error){const auto line=std::string("asset_unavailable viewmodel=")+std::filesystem::path(name).string()+" reason="+error.what()+"\r\n";DiagnosticLine(line.c_str());}
        model.indexCount=uint32_t(indices.size())-model.firstIndex;
    };
    append(L"glove_left.glb",phosphorOrbit.leftGlove);
    append(L"glove_right.glb",phosphorOrbit.rightGlove);
    append(L"basalt_equipped.glb",phosphorOrbit.basalt);
    append(L"scoria_equipped.glb",phosphorOrbit.scoria);

    // Survey/parcel projector: reuse the Scoria grip and covering glove,
    // but replace the visual silhouette with a wide orange rectangular head.
    const auto cube=[&](XMFLOAT3 center,XMFLOAT3 extent,XMFLOAT4 color,XMFLOAT4 emission,uint32_t surface){
        const std::array<XMFLOAT3,8> corners{{
            {-1,-1,-1},{1,-1,-1},{-1,1,-1},{1,1,-1},
            {-1,-1,1},{1,-1,1},{-1,1,1},{1,1,1}}};
        const std::array<std::array<unsigned,4>,6> sides{{{{0,2,3,1}},{{4,5,7,6}},{{0,4,6,2}},{{1,3,7,5}},{{0,1,5,4}},{{2,6,7,3}}}};
        const std::array<XMFLOAT3,6> normals{{{0,0,-1},{0,0,1},{-1,0,0},{1,0,0},{0,-1,0},{0,1,0}}};
        for(unsigned i=0;i<6;++i){
            const auto base=uint32_t(vertices.size());
            for(auto j:sides[i]){
                auto p=corners[j];p={center.x+p.x*extent.x*.5f,center.y+p.y*extent.y*.5f,center.z+p.z*extent.z*.5f};
                vertices.push_back({p,normals[i],{},color,emission,surface,0,{1,.06f,.10f,1}});
            }
            indices.insert(indices.end(),{base,base+1,base+2,base,base+2,base+3});
        }
    };
    phosphorOrbit.urban.firstIndex=uint32_t(indices.size());
    const auto scoriaStart=phosphorOrbit.scoria.firstIndex,scoriaCount=phosphorOrbit.scoria.indexCount;
    // Source range may alias the vector; use a copy before extending it.
    const std::vector<uint32_t> grip(indices.begin()+scoriaStart,indices.begin()+scoriaStart+scoriaCount);
    indices.insert(indices.end(),grip.begin(),grip.end());
    cube({0,.005f,-.065f},{.155f,.103f,.115f},{.86f,.36f,.05f,.58f},{0,0,0,.05f},6);
    cube({0,.005f,-.008f},{.125f,.076f,.012f},{.06f,.07f,.075f,.5f},{0,0,0,.2f},6);
    for(float x:{-.049f,.049f})cube({x,.005f,0},{.018f,.058f,.012f},{.16f,.55f,.27f,.3f},{.1f,.46f,.17f,0},6);
    phosphorOrbit.urban.indexCount=uint32_t(indices.size())-phosphorOrbit.urban.firstIndex;
    auto edge=[&](ViewModelRange& range,XMFLOAT4 color){
        range.firstIndex=uint32_t(indices.size());
        cube({0,0,0},{1,1,1},color,color,7);
        range.indexCount=uint32_t(indices.size())-range.firstIndex;
    };
    edge(phosphorOrbit.urbanEdge,{.10f,.85f,.25f,1.f});
    edge(phosphorOrbit.urbanEdgeDenied,{.90f,.16f,.04f,1.f});

    // D grip, socket, ash handle and stamped scoop in controller aim space.
    auto& spade=phosphorOrbit.shovel;
    spade.firstIndex=uint32_t(indices.size());
    const auto box=[&](float x,float y,float z,float w,float h,float length,XMFLOAT4 color){
        const XMFLOAT3 axes[]={{1,0,0},{0,1,0},{0,0,1}};
        for(int axis=0;axis<3;++axis)for(int sign:{-1,1}){
            const uint32_t base=uint32_t(vertices.size());
            const auto n=axes[axis];
            for(int i=0;i<4;++i){
                float d[3]{};
                d[axis]=float(sign);d[(axis+1)%3]=(i==1||i==2)?1.f:-1.f;d[(axis+2)%3]=i>=2?1.f:-1.f;
                vertices.push_back({{x+w*d[0]*.5f,y+h*d[1]*.5f,z+length*d[2]*.5f},
                    {n.x*sign,n.y*sign,n.z*sign},{0,0},color,{0,0,0,.24f},0,0,{}});
            }
            for(unsigned i:{0u,1u,2u,0u,2u,3u})indices.push_back(base+i);
        }
    };
    const XMFLOAT4 steel{.18f,.22f,.25f,.34f},gripColor{.64f,.055f,.012f,.56f};
    box(0,0,0,.168f,.035f,.035f,gripColor);
    for(float x:{-.073f,.073f})box(x,0,.071f,.022f,.027f,.148f,gripColor);
    box(0,0,.14f,.16f,.032f,.026f,gripColor);
    box(0,0,.608f,.035f,.035f,.944f,{.44f,.22f,.075f,.52f});
    box(0,0,1.02f,.052f,.054f,.18f,steel);
    box(0,-.021f,1.215f,.304f,.009f,.33f,steel);
    box(0,.022f,1.056f,.30f,.08f,.012f,steel);
    for(float x:{-.148f,.148f})box(x,.008f,1.195f,.008f,.06f,.286f,steel);
    box(0,-.016f,1.367f,.305f,.012f,.026f,{.54f,.57f,.60f,.22f});
    spade.indexCount=uint32_t(indices.size())-spade.firstIndex;
    const auto scoopStart=vertices.size();
    box(0,.024f,1.211f,.28f,.077f,.28f,{.19f,.115f,.053f,.96f});
    box(0,.083f,1.19f,.21f,.042f,.18f,{.24f,.148f,.074f,.95f});
    for(size_t i=scoopStart;i<vertices.size();++i)vertices[i].surface=6u;
    phosphorOrbit.loadedShovel={spade.firstIndex,uint32_t(indices.size())-spade.firstIndex};

    if(vertices.empty()||indices.empty())return;
    phosphorOrbit.vertices=UploadVector(vertices);
    phosphorOrbit.indices=UploadVector(indices);
    phosphorOrbit.vertexSrv=Srv(phosphorOrbit.vertices.Get(),uint32_t(vertices.size()),sizeof(OrbitVertex));
    phosphorOrbit.indexSrv=Srv(phosphorOrbit.indices.Get(),uint32_t(indices.size()),sizeof(uint32_t));

    const auto vs=Shader(L"PhosphorOrbitVertex"),ps=Shader(L"PhosphorOrbitPixel");
    std::array<D3D12_VIEW_INSTANCE_LOCATION,MaxViews> views{};
    for(uint32_t view=0;view<viewCount;++view)views[view]={view,view};
    PresentPipeline pipeline{};
    pipeline.root.data=root.Get();
    pipeline.vs.data={vs.data(),vs.size()};
    pipeline.ps.data={ps.data(),ps.size()};
    pipeline.mask.data=UINT_MAX;
    pipeline.raster.data.FillMode=D3D12_FILL_MODE_SOLID;
    pipeline.raster.data.CullMode=D3D12_CULL_MODE_NONE;
    pipeline.raster.data.DepthClipEnable=TRUE;
    pipeline.depth.data.DepthEnable=TRUE;
    pipeline.depth.data.DepthFunc=D3D12_COMPARISON_FUNC_GREATER_EQUAL;
    pipeline.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
    pipeline.topology.data=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pipeline.formats.data.NumRenderTargets=1;
    pipeline.formats.data.RTFormats[0]=colorFormat;
    pipeline.depthFormat.data=DXGI_FORMAT_D32_FLOAT;
    pipeline.samples.data={1,0};
    pipeline.views.data={viewCount,views.data(),D3D12_VIEW_INSTANCING_FLAG_NONE};
    auto& blend=pipeline.blend.data.RenderTarget[0];
    blend.SrcBlend=D3D12_BLEND_ONE;
    blend.DestBlend=D3D12_BLEND_ZERO;
    blend.BlendOp=D3D12_BLEND_OP_ADD;
    blend.SrcBlendAlpha=D3D12_BLEND_ONE;
    blend.DestBlendAlpha=D3D12_BLEND_ZERO;
    blend.BlendOpAlpha=D3D12_BLEND_OP_ADD;
    blend.LogicOp=D3D12_LOGIC_OP_NOOP;
    blend.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
    const D3D12_PIPELINE_STATE_STREAM_DESC stream{sizeof(pipeline),&pipeline};
    const auto hash=Hash(ps,Hash(vs));
    phosphorOrbit.opaquePSO=Pipeline(L"phosphor_orbit_rect",stream,hash);
    pipeline.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
    blend.BlendEnable=TRUE;
    blend.SrcBlend=D3D12_BLEND_SRC_ALPHA;
    blend.DestBlend=D3D12_BLEND_INV_SRC_ALPHA;
    blend.SrcBlendAlpha=D3D12_BLEND_ZERO;
    blend.DestBlendAlpha=D3D12_BLEND_ONE;
    phosphorOrbit.glassPSO=Pipeline(L"phosphor_orbit_glass_rect",stream,hash);
    BakePhosphorOrbitPlate();
}

void Graphics::Impl::BakePhosphorOrbitPlate(){
    constexpr UINT plateWidth=1200,plateHeight=612;
    constexpr auto format=DXGI_FORMAT_R16G16_FLOAT;
    auto& plate=phosphorOrbit.plate;
    const auto heap=Heap(D3D12_HEAP_TYPE_DEFAULT);
    const auto desc=Texture(plateWidth,plateHeight,format,1,1,1,
                            D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    Hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
        D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(&plate.resource)),"Phosphor Orbit plate");
    phosphorOrbit.plateSrv=TextureSrv(plate.resource.Get(),format);
    phosphorOrbit.plateUav=TextureUav(plate.resource.Get(),format);

    const auto cs=Shader(L"PhosphorOrbitPlate");
    ComputePipeline pipeline{};
    pipeline.root.data=root.Get();
    pipeline.cs.data={cs.data(),cs.size()};
    const D3D12_PIPELINE_STATE_STREAM_DESC stream{sizeof(pipeline),&pipeline};
    phosphorOrbit.platePSO=Pipeline(L"phosphor_orbit_plate",stream,Hash(cs));

    auto* list=startup.list.Get();
    StartupTransition(list,plate,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,
                      D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING);
    ID3D12DescriptorHeap* heaps[]{descriptors.Get(),samplers.Get()};
    list->SetDescriptorHeaps(2,heaps);
    list->SetComputeRootSignature(root.Get());
    const uint32_t draws[]{0u,0u,Physical(phosphorOrbit.plateUav)};
    list->SetComputeRoot32BitConstants(1,3,draws,0);
    list->SetPipelineState(phosphorOrbit.platePSO.Get());
    list->Dispatch((plateWidth+7)/8,(plateHeight+7)/8,1);
    StartupTransition(list,plate,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,
                      D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING);
}

void Graphics::Impl::ResetPhosphorOrbit(){
    passGraph.Forget(phosphorOrbit.vertices.Get());
    passGraph.Forget(phosphorOrbit.indices.Get());
    if(phosphorOrbit.vertexSrv.Valid())ReleaseDescriptor(phosphorOrbit.vertexSrv);
    if(phosphorOrbit.indexSrv.Valid())ReleaseDescriptor(phosphorOrbit.indexSrv);
    if(phosphorOrbit.plateSrv.Valid())ReleaseDescriptor(phosphorOrbit.plateSrv);
    if(phosphorOrbit.plateUav.Valid())ReleaseDescriptor(phosphorOrbit.plateUav);
    phosphorOrbit={};
}

Graphics::Impl::VrViewModelDraws Graphics::Impl::PrepareVrViewModels(Frame& frame,const XRFrame& xr){
    VrViewModelDraws result{};
    if(!phosphorOrbit.opaquePSO||!xr.tracked)return result;
    auto write=[&](const XMMATRIX& model,OrbitConstants& constants,WorldPoint origin){
        auto centered=model;
        if(xr.worldEyesValid)centered.r[3]=XMVectorSet(0,0,0,1);
        const auto local=XMMatrixInverse(nullptr,centered);
        XMStoreFloat4x4(&constants.organicModel,model);
        if(xr.input.organicTubeMode==2u){
            constants.organicParams=frame.constants->organicParams;
            constants.organicOptics=frame.constants->organicOptics;
            constants.organicOptics.z=1.f;
        }
        for(uint32_t view=0;view<xr.viewCount;++view){
            auto vp=XMLoadFloat4x4(&xr.vp[view]);
            auto eye=XMLoadFloat3(&xr.eyes[view]);
            if(xr.worldEyesValid){
                const auto delta=RelativeTo(xr.worldEyes[view],origin);
                eye=XMVectorSet(delta.x,delta.y,delta.z,0);
                const float zn=xr.input.SceneNearZ(),zf=xr.input.SceneFarZ();
                vp.r[3]=XMVectorSet(0,0,zn*zf/(zf-zn),0);
                vp=XMMatrixTranslation(-delta.x,-delta.y,-delta.z)*vp;
            }
            XMStoreFloat4x4(&constants.viewProjection[view],centered*vp);
            XMStoreFloat4(&constants.eye[view],XMVector3TransformCoord(eye,local));
        }
        const auto offset=Reserve(frame,sizeof(constants),256);
        std::memcpy(frame.uploadGeneration->mapped+offset,&constants,sizeof(constants));
        return frame.uploadGeneration->resource->GetGPUVirtualAddress()+offset;
    };
    OrbitConstants constants{};
    const auto& left=xr.glovePoses[0];
    const auto& right=xr.glovePoses[1];
    const float units=xr.input.sceneUnitsPerMeter;
    const auto modelScale=XMMatrixScaling(units,units,units);
    const auto gloveOrigin=[&](uint32_t hand){
        const auto p=xr.glovePoses[hand]->p;
        const auto low=xr.gloveLow[hand];
        return WorldPoint{p.x,p.y,p.z}+WorldPoint{low.x,low.y,low.z};
    };
    if(left)result.left=write(modelScale*Matrix(*left),constants,gloveOrigin(0));
    if(xr.shovelPose){
        result.shovel=true;result.loaded=xr.shovelLoaded;
        const auto p=xr.shovelPose->p;
        constants.gpuTiming={0.f,-1.f-xr.shovelColor.x,xr.shovelColor.y,xr.shovelColor.z};
        const auto low=xr.gloveLow[1];
        result.right=write(modelScale*Matrix(*xr.shovelPose),constants,WorldPoint{p.x,p.y,p.z}+WorldPoint{low.x,low.y,low.z});
        constants.gpuTiming={};
    }else if(right){
        result.rightTool=xr.toolExit?xr.rightTool:RightHandTool::Empty;
        const auto& modelPose=xr.toolExit?*xr.toolExit:*right;
        const auto p=modelPose.p;
        if(result.rightTool==RightHandTool::Scoria)constants.gpuTiming.y=float(xr.soilProjectorMode);
        const auto lo=xr.toolExitLow;
        const auto exitOrigin=WorldPoint{p.x,p.y,p.z}+WorldPoint{lo.x,lo.y,lo.z};
        result.right=write(modelScale*Matrix(modelPose),constants,xr.toolExit?exitOrigin:gloveOrigin(1));
        constants.gpuTiming.y=0.f;
    }
    if(xr.urbanFootprint){
        result.urbanFootprintValid=xr.urbanFootprintValid;
        for(unsigned i=0;i<4;++i){
            const auto a=(*xr.urbanFootprint)[i],b=(*xr.urbanFootprint)[(i+1)%4];
            const auto d=Sub(b,a),p=Scale(Add(a,b),.5f);
            const float size=Length(d);
            if(size<.01f)continue;
            const auto model=XMMatrixScaling(.065f,.035f,size)*
                XMMatrixRotationRollPitchYaw(-std::atan2(d.y,std::hypot(d.x,d.z)),std::atan2(d.x,d.z),0)*
                XMMatrixTranslation(p.x,p.y,p.z);
            result.urbanFootprint[i]=write(model,constants,{p.x,p.y,p.z});
        }
    }
    if((!left||xr.earthInHand)&&spectator.mode!=2u)return result;

    const auto& hud=frame.constants->hud;
    const auto renderPercent=hud.x>=0.f?100.f*hud.x/xr.headsetTargetHz:-1000.f;
    const auto& sample=orbitGpuMetrics;
    const float gpuMs=gpuTimestampTiming&&sample.frame&&frameNumber>=sample.frame&&
        frameNumber-sample.frame<=120u&&std::isfinite(sample.frameSpanMs)&&sample.frameSpanMs>0.f?
        sample.frameSpanMs:-1.f;
    const float budget=xr.headsetTargetHz>0.f?1000.f/xr.headsetTargetHz:0.f;
    // Preserve the dial's existing throughput headroom convention, but
    // derive it only from GPU timestamps and the headset's target budget.
    const float margin=gpuMs>0.f&&budget>0.f?100.f*std::max(0.f,budget/gpuMs-1.f):-1000.f;
    const auto renderDirection=NeedleDirection(renderPercent);
    const auto marginDirection=NeedleDirection(margin);
    const auto& display=xr.orbit;
    constants.metrics={hud.x,renderPercent,margin,budget};
    constants.gpuTiming={gpuMs,0.f,0.f,0.f};
    constants.needleDirections={renderDirection.x,renderDirection.y,marginDirection.x,marginDirection.y};
    constants.controls={uint32_t(display.hover),uint32_t(display.locked),display.color,display.pointer?1u:0u};
    constants.features={display.rows,uint32_t(display.selected),uint32_t(display.lastTouched),
                        (display.rangeKnown?1u:0u)|(display.buildingPage?2u:0u)|(display.plasterPage?4u:0u)|(display.jointPreview?8u:0u)|(display.rowsHigh<<8u)};
    const auto selectCenter=OrbitControlZones[0].center,adjustCenter=OrbitControlZones[1].center;
    constants.knobCenters={selectCenter.x,selectCenter.y,adjustCenter.x,adjustCenter.y};
    constants.knobDirections={std::cos(display.selectAngle),-std::sin(display.selectAngle),
                              std::cos(display.adjustAngle),-std::sin(display.adjustAngle)};
    constants.travelAndContext={display.colorTravel,display.setTravel,0.f,0.f};
    if(display.lastTouched==OrbitFeature::FogDensity){
        // Reference transmission at unit density weighting in the fog model.
        const auto density=frame.constants->atmosphereColor.w;
        constants.travelAndContext.z=100.f*std::exp(-density);
        constants.travelAndContext.w=100.f*std::exp(-5.f*density);
    }
    constants.marks={display.liveMark,display.factoryMark,display.userMark,display.value};
    if(display.pointer)constants.pointer=*display.pointer;
    constants.buildingText=display.buildingText;
    constants.graphicsText=display.graphicsText;
    constants.jointWire=display.jointWire;
    constants.shellMeta=display.shellMeta;constants.shellContext=display.shellContext;
    constants.shellRows=display.shellRows;constants.shellInfo=display.shellInfo;constants.shellRight=display.shellRight;
    constants.shellHistory=display.shellHistory;constants.shellTelemetry=display.shellTelemetry;
    constants.shellGpuHistory=display.shellGpuHistory;constants.shellSky=display.shellSky;
    constants.shellVehiclePoints=display.shellVehiclePoints;constants.shellVehicleGraph=display.shellVehicleGraph;
    constants.shellVehicleState=display.shellVehicleState;
    if(display.urbanPage){constants.urbanMeta=display.urbanMeta;constants.urbanText=display.urbanText;constants.urbanPixels=display.urbanPixels;}
    if(left&&!xr.earthInHand){
        Pose wrist=*left;wrist.p={};
        const auto offset=TransformPoint({0,0,0},PhosphorOrbitModel(wrist,units));
        result.orbit=write(PhosphorOrbitModel(*left,units),constants,
            gloveOrigin(0)+WorldPoint{offset.x,offset.y,offset.z});
    }
    if(spectator.mode==2u)result.spectatorOrbit=result.orbit?result.orbit:write(XMMatrixIdentity(),constants,{});
    return result;
}

void Graphics::Impl::DrawVrViewModels(ID3D12GraphicsCommandList7* list,const VrViewModelDraws& models){
    if(!phosphorOrbit.opaquePSO)return;
    const uint32_t draws[]{Physical(phosphorOrbit.vertexSrv),Physical(phosphorOrbit.indexSrv),
                           Physical(phosphorOrbit.plateSrv)};
    list->SetGraphicsRoot32BitConstants(1,3,draws,0);
    list->SetPipelineState(phosphorOrbit.opaquePSO.Get());
    auto draw=[&](D3D12_GPU_VIRTUAL_ADDRESS constants,ViewModelRange model){
        if(!constants||!model.indexCount)return;
        list->SetGraphicsRootConstantBufferView(0,constants);
        // SV_VertexID starts at zero for a non-indexed draw. The shader
        // applies the range offset before reading the shared index buffer.
        list->SetGraphicsRoot32BitConstant(1,model.firstIndex,3);
        list->DrawInstanced(model.indexCount,1,0,0);
    };
    draw(models.left,phosphorOrbit.leftGlove);
    const auto& right=models.shovel?(models.loaded?phosphorOrbit.loadedShovel:phosphorOrbit.shovel):
        models.rightTool==RightHandTool::Basalt?phosphorOrbit.basalt:
        models.rightTool==RightHandTool::Scoria?phosphorOrbit.scoria:
        models.rightTool==RightHandTool::Urban?phosphorOrbit.urban:phosphorOrbit.rightGlove;
    draw(models.right,right);
    for(auto edge:models.urbanFootprint)draw(edge,models.urbanFootprintValid?phosphorOrbit.urbanEdge:phosphorOrbit.urbanEdgeDenied);
    if(!models.orbit)return;
    draw(models.orbit,{0,phosphorOrbit.opaqueIndexCount});
    list->SetPipelineState(phosphorOrbit.glassPSO.Get());
    draw(models.orbit,{phosphorOrbit.opaqueIndexCount,phosphorOrbit.glassIndexCount});
}

}

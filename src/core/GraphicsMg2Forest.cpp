#include "GraphicsInternal.h"
#include <numeric>
#include <bit>
#include <cfloat>
#include <string_view>
#include <unordered_map>
#include <limits>
#include <algorithm>
#include <stdexcept>
#include <cstdio>
#include <iterator>
#include <nvapi.h>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
namespace {
constexpr auto ShaderRead=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE|
    D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
constexpr auto AsState=D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
constexpr auto UavState=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;


struct ClusterLimits {
    uint32_t clusters,parts,totalTriangles,totalVertices;
    uint32_t maxTriangleCount{},maxVertexCount{},maxPrimitiveBase{},maxClustersPerBlas{},totalClasCount{};
    bool omm{};
};
// Each source range produces either a DAG predicate mask or one explicit
// structural page. Identical masks/pages share one representative BLAS.
// The number of instance routes is not a BLAS allocation requirement.
constexpr uint32_t Mg2VariantBound(uint32_t copies,uint32_t predicates,uint32_t structural){
    if(predicates>=32)return copies;
    return uint32_t(std::min<uint64_t>(copies,(1ull<<predicates)+structural));
}
static_assert(Mg2VariantBound(1000,0,0)==1);
static_assert(Mg2VariantBound(1000,2,3)==7);
static_assert(Mg2VariantBound(3,2,3)==3);
static_assert(Mg2VariantBound(UINT32_MAX,31,UINT32_MAX)==UINT32_MAX);
static_assert(Mg2VariantBound(UINT32_MAX,32,0)==UINT32_MAX);
// Bounds describe addressability; actual GPU demand controls backing.
constexpr uint32_t Mg2Admitted(uint32_t coarse,uint32_t observed,uint32_t bound){
    const uint64_t n=std::max<uint64_t>({1,coarse,observed});
    return uint32_t(std::min<uint64_t>(bound,n+std::max<uint64_t>(1,n/8)));
}
static_assert(Mg2Admitted(1,100,10000)==112);
static_assert(Mg2Admitted(1,100,100)==100);
constexpr UINT Mg2CopySlots[]{1,2,3,4,5,6,7,13};
struct ClusterRequirements {UINT64 result{},scratch{};};
struct ClusterBuffers {
    UINT64 result,scratch;
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE addresses,args;
    UINT64 count;
};

struct NvapiSession {
    const NvAPI_Status status{NvAPI_Initialize()};
    ~NvapiSession(){if(status==NVAPI_OK)NvAPI_Unload();}
};

NvAPI_Status NvapiClusterPipelines(ID3D12Device5* device,bool enable,bool omm=false){
    const NVAPI_D3D12_SET_CREATE_PIPELINE_STATE_OPTIONS_PARAMS options{
        NVAPI_D3D12_SET_CREATE_PIPELINE_STATE_OPTIONS_PARAMS_VER,
        enable?(NVAPI_D3D12_PIPELINE_CREATION_STATE_FLAGS_ENABLE_CLUSTER_SUPPORT|
                (omm?NVAPI_D3D12_PIPELINE_CREATION_STATE_FLAGS_ENABLE_OMM_SUPPORT:0u)):
               NVAPI_D3D12_PIPELINE_CREATION_STATE_FLAGS_NONE};
    return NvAPI_D3D12_SetCreatePipelineStateOptions(device,&options);
}

struct NvapiClusterBatch {
    using Triangle=NVAPI_D3D12_RAYTRACING_ACCELERATION_STRUCTURE_MULTI_INDIRECT_TRIANGLE_CLUSTER_ARGS;
    using Blas=NVAPI_D3D12_RAYTRACING_ACCELERATION_STRUCTURE_MULTI_INDIRECT_CLUSTER_ARGS;
    std::array<NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_INPUTS,2> inputs{};

    static Triangle TriangleArgs(const Mg2LodCluster& cluster,uint32_t primitiveBase,UINT64 vertices,UINT64 indices){
        Triangle args{};
        args.clusterId=cluster.id;
        args.triangleCount=cluster.indexCount/3u;
        args.vertexCount=cluster.vertexCount;
        args.indexFormat=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_INDEX_FORMAT_32BIT;
        args.baseGeometryIndexAndFlags=primitiveBase;
        if(cluster.opaque)args.baseGeometryIndexAndFlags|=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_GEOMETRY_FLAG_OPAQUE;
        args.vertexBufferStride=sizeof(Vertex);
        args.indexBufferStride=sizeof(uint32_t);
        args.vertexBuffer=vertices;
        args.indexBuffer=indices;
        return args;
    }
    static void AttachOmm(Triangle& args,UINT64,UINT64 vendor,UINT64 indices){
        args.opacityMicromapArray=vendor;
        args.opacityMicromapIndexBuffer=indices;
        args.opacityMicromapIndexFormat=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_INDEX_FORMAT_32BIT;
        args.opacityMicromapIndexBufferStride=sizeof(uint32_t);
    }
    static Blas BlasArgs(uint32_t count,UINT64 addresses){return {count,0,addresses};}

    int Prepare(ID3D12Device10* device,ID3D12GraphicsCommandList7*,const ClusterLimits& limits,
                std::array<ClusterRequirements,2>& requirements){
        if(limits.maxPrimitiveBase>NVAPI_D3D12_RAYTRACING_MAXIMUM_GEOMETRY_INDEX)
            return NVAPI_INVALID_ARGUMENT;
        for(auto& input:inputs){
            input.mode=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_MODE_IMPLICIT_DESTINATIONS;
            input.flags=static_cast<decltype(input.flags)>(
                NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_FLAG_FAST_TRACE|
                (limits.omm?NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_FLAG_ALLOW_OMM:0u));
        }
        auto& clas=inputs[0];
        clas.maxArgCount=limits.clusters;
        clas.type=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_TYPE_BUILD_CLAS_FROM_TRIANGLES;
        clas.trianglesDesc={DXGI_FORMAT_R32G32B32_FLOAT,limits.maxPrimitiveBase,1u,
            limits.maxTriangleCount,limits.maxVertexCount,limits.totalTriangles,limits.totalVertices,0u};
        auto& blas=inputs[1];
        blas.maxArgCount=limits.parts;
        blas.type=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_TYPE_BUILD_BLAS_FROM_CLAS;
        blas.clasDesc={limits.totalClasCount,limits.maxClustersPerBlas};
        for(size_t i=limits.clusters?0u:1u;i<inputs.size();++i){
            NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_REQUIREMENTS_INFO info{};
            const NVAPI_GET_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_REQUIREMENTS_INFO_PARAMS query{
                NVAPI_GET_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_REQUIREMENTS_INFO_PARAMS_VER,&inputs[i],&info};
            const auto status=NvAPI_D3D12_GetRaytracingMultiIndirectClusterOperationRequirementsInfo(device,&query);
            if(status!=NVAPI_OK)return status;
            requirements[i]={info.resultDataMaxSizeInBytes,info.scratchDataSizeInBytes};
        }
        return NVAPI_OK;
    }

    int Record(ID3D12GraphicsCommandList7* list,size_t operation,const ClusterBuffers& buffers){
        NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_DESC desc{};
        desc.inputs=inputs[operation];
        desc.batchResultData=buffers.result;
        desc.batchScratchData=buffers.scratch;
        desc.destinationAddressArray=buffers.addresses;
        desc.indirectArgArray=buffers.args;desc.indirectArgCount=buffers.count;
        const NVAPI_RAYTRACING_EXECUTE_MULTI_INDIRECT_CLUSTER_OPERATION_PARAMS params{
            NVAPI_RAYTRACING_EXECUTE_MULTI_INDIRECT_CLUSTER_OPERATION_PARAMS_VER,&desc};
        return NvAPI_D3D12_RaytracingExecuteMultiIndirectClusterOperation(list,&params);
    }
};

#if OASIS_MG2_PREVIEW
struct DxrClusterBatch {
    using Triangle=D3D12_RTAS_OPERATION_BUILD_CLAS_FROM_TRIANGLES_ARGS;
    using Blas=D3D12_RTAS_OPERATION_BUILD_BLAS_FROM_CLAS_ARGS;
    D3D12_RTAS_CLUSTER_TRIANGLES_INPUTS_DESC triangles{};
    D3D12_RTAS_CLAS_INPUTS_DESC assembly{};
    std::array<D3D12_RTAS_OPERATION_DESC,2> operations{};
    ComPtr<ID3D12CommandListRaytracing2> rayList;

    static Triangle TriangleArgs(const Mg2LodCluster& cluster,uint32_t primitiveBase,UINT64 vertices,UINT64 indices){
        Triangle args{};
        args.ClusterID=cluster.id;
        args.TriangleCount=uint16_t(cluster.indexCount/3u);
        args.UniqueVertexIndexCount=uint16_t(cluster.vertexCount);
        args.BaseGeometryIndexAndFlags=primitiveBase;
        if(cluster.opaque)args.BaseGeometryIndexAndFlags|=D3D12_RTAS_CLUSTERED_GEOMETRY_FLAG_OPAQUE;
        args.VertexBufferStride=sizeof(Vertex);
        args.IndexBufferStride=sizeof(uint32_t);
        args.VertexBuffer=vertices;
        args.IndexBuffer=indices;
        return args;
    }
    static void AttachOmm(Triangle& args,UINT64 native,UINT64,UINT64 indices){
        args.OpacityMicromapArray=native;
        args.OpacityMicromapIndexBuffer=indices;
        args.OpacityMicromapIndexBufferStride=sizeof(uint32_t);
    }
    static Blas BlasArgs(uint32_t count,UINT64 addresses){return {count,sizeof(UINT64),addresses};}

    int Prepare(ID3D12Device10* device,ID3D12GraphicsCommandList7* list,const ClusterLimits& limits,
                std::array<ClusterRequirements,2>& requirements){
        if(limits.maxPrimitiveBase>D3D12_RAYTRACING_MAXIMUM_GEOMETRY_INDEX)return E_INVALIDARG;
        ComPtr<ID3D12DeviceRaytracing2> rayDevice;
        if(const auto status=device->QueryInterface(IID_PPV_ARGS(&rayDevice));FAILED(status))return status;
        if(const auto status=list->QueryInterface(IID_PPV_ARGS(&rayList));FAILED(status))return status;
        triangles.Flags=D3D12_RTAS_OPERATION_FLAG_FAST_TRACE;
        if(limits.omm){
            triangles.Flags|=D3D12_RTAS_OPERATION_FLAG_ALLOW_OMM;
            triangles.OpacityMicromapIndexFormat=D3D12_INDEX_FORMAT_UINT32;
        }
        triangles.Mode=D3D12_RTAS_OPERATION_MODE_IMPLICIT_DESTINATIONS;
        triangles.VertexFormat=D3D12_VERTEX_FORMAT_FLOAT32_3;
        triangles.IndexFormat=D3D12_INDEX_FORMAT_UINT32;
        auto& bounds=triangles.ClusterLimits;
        bounds.MaxArgCount=limits.clusters;
        bounds.MaxUniqueGeometryIndexAndFlagsCountPerCluster=1;
        bounds.MaxGeometryIndexValue=limits.maxPrimitiveBase;
        bounds.MaxTriangleCountPerCluster=limits.maxTriangleCount;
        bounds.MaxUniqueVertexIndexCountPerCluster=limits.maxVertexCount;
        bounds.MaxTotalTriangleCount=limits.totalTriangles;
        bounds.MaxSumOfUniqueVertexIndexCounts=limits.totalVertices;
        assembly.Flags=D3D12_RTAS_OPERATION_FLAG_FAST_TRACE;
        if(limits.omm)assembly.Flags|=D3D12_RTAS_OPERATION_FLAG_ALLOW_OMM;
        assembly.Mode=D3D12_RTAS_OPERATION_MODE_IMPLICIT_DESTINATIONS;
        assembly.MaxArgCount=limits.parts;
        assembly.MaxTotalClasCount=limits.totalClasCount;
        assembly.MaxClasCountPerArg=limits.maxClustersPerBlas;
        operations[0].Inputs.Type=D3D12_RTAS_OPERATION_TYPE_BUILD_CLAS_FROM_TRIANGLES;
        operations[0].Inputs.pClusterTrianglesDesc=&triangles;
        operations[1].Inputs.Type=D3D12_RTAS_OPERATION_TYPE_BUILD_BLAS_FROM_CLAS;
        operations[1].Inputs.pClasDesc=&assembly;
        for(size_t i=limits.clusters?0u:1u;i<operations.size();++i){
            D3D12_RTAS_OPERATION_PREBUILD_INFO info{};
            rayDevice->GetRTASOperationPrebuildInfo(&operations[i].Inputs,&info);
            requirements[i]={info.ResultDataMaxSizeInBytes,info.ScratchDataSizeInBytes};
        }
        return 0;
    }

    int Record(ID3D12GraphicsCommandList7*,size_t operation,const ClusterBuffers& buffers){
        D3D12_RTAS_BATCHED_OPERATION_DATA data{};
        data.BatchResultData=buffers.result;
        data.BatchScratchData=buffers.scratch;
        data.ResultAddressArray=buffers.addresses;
        data.IndirectArgumentArray=buffers.args;data.IndirectArgumentArraySize=buffers.count;
        auto desc=operations[operation];
        desc.pBatchedOperationData=&data;
        rayList->ExecuteIndirectRTASOperations(1,&desc,D3D12_EXECUTE_INDIRECT_RTAS_OPERATIONS_FLAG_NONE);
        return 0;
    }
};
#endif

void Transition(ID3D12GraphicsCommandList7* list,ID3D12Resource* resource,
                D3D12_RESOURCE_STATES oldState,D3D12_RESOURCE_STATES newState){
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition={resource,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,oldState,newState};
    list->ResourceBarrier(1,&barrier);
}
void FinishUav(ID3D12GraphicsCommandList7* list,ID3D12Resource* resource){
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
    barrier.UAV.pResource=resource;
    list->ResourceBarrier(1,&barrier);
}
}

void Graphics::EnableMg2Diagnostic(){impl_->mg2Diagnostic=true;}
Mg2ClusterStatus Graphics::GetMg2ClusterStatus()const{return impl_->forestStatus;}

void Graphics::Impl::EnableClusterPreview(){
#if OASIS_MG2_PREVIEW
    static const IID features[]{D3D12ExperimentalShaderModels,D3D12RaytracingPreview};
    static const HRESULT enabled=D3D12EnableExperimentalFeatures(UINT(std::size(features)),features,nullptr,nullptr);
    clusterPreview=SUCCEEDED(enabled);
#endif
}

D3D12_PIPELINE_STATE_FLAGS Graphics::Impl::ForestPipelineFlags()const{
    auto flags=foliageOmms.empty()?D3D12_PIPELINE_STATE_FLAG_NONE:
        D3D12_PIPELINE_STATE_FLAG_RAYQUERY_ALLOW_OPACITY_MICROMAPS_ON_PRE_SM69_SHADERS;
#if OASIS_MG2_PREVIEW
    if(forestStatus.configured==Mg2RayBackend::DxrClusters)
        flags|=D3D12_PIPELINE_STATE_FLAG_RAYQUERY_ALLOW_CLUSTERED_GEOMETRY_ON_PRE_SM69_SHADERS;
#endif
    return flags;
}

uint32_t Graphics::Impl::ForestLodMask()const{
    return (prismSceneMask&16u)&&(prismSceneMask&15u)!=15u?prismSceneMask:0u;
}


void Graphics::Impl::ConfigureForest(const SceneData& assets){
    // Shared catalogue remains available for historical source accounting.
    // Botanical sources belong to the continental PTLAS.
    forestParts.clear();
    for(const auto& part:assets.mg2ForestParts)if(!part.botanical)forestParts.push_back(part);
    if(forestParts.empty())return;
    std::ranges::sort(forestParts,{},&Mg2ForestPart::mesh);
    forestParts.erase(std::unique(forestParts.begin(),forestParts.end(),
        [](const auto& a,const auto& b){return a.mesh==b.mesh;}),forestParts.end());
    // Bake architectural source geometry only once, independent of camera demand.
    // Build pages off the startup critical path; the original scene meshes
    // remain drawable until the MG2 publication is ready.
    forestBake=std::async(std::launch::async,[&assets,parts=forestParts]{
        return Mg2Pages(assets,parts);
    });
    for(const auto& part:forestParts){
        const auto& bounds=assets.meshes.ranges[part.mesh].bounds;
        forestRadius=std::max(forestRadius,Length({bounds.x,bounds.y,bounds.z})+bounds.w);
    }
    forestStatus.meshes=uint32_t(forestParts.size());
    forestStatus.selectWorkerMs=forestStatus.packWorkerMs=forestStatus.gpuSelectWorkerMs=-1.f;
    forestStatus.buildWorkerMs=forestStatus.allocateWorkerMs=forestStatus.uploadWorkerMs=-1.f;
    forestStatus.submitWorkerMs=forestStatus.waitWorkerMs=forestStatus.validateWorkerMs=-1.f;
    forestStatus.cleanupWorkerMs=forestStatus.candidateWorkerMs=forestStatus.retireWorkerMs=-1.f;
    forestStatus.sourcePages=0u; // Published when asynchronous baking completes.
    DXGI_ADAPTER_DESC1 info{};
    if(SUCCEEDED(adapter->GetDesc1(&info))){
        forestStatus.adapterVendor=info.VendorId;
        forestStatus.adapterDevice=info.DeviceId;
    }
    QueueInit(forestBuildQueue,D3D12_COMMAND_LIST_TYPE_DIRECT);
    if(SUCCEEDED(forestBuildQueue.queue->GetTimestampFrequency(&forestTimestampHz))&&forestTimestampHz){
        const D3D12_QUERY_HEAP_DESC desc{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,6u,0u};
        device->CreateQueryHeap(&desc,IID_PPV_ARGS(&forestBuildQueries));
    }
    char setting[16]{};
    const DWORD length=GetEnvironmentVariableA("OASIS_MG2_CLUSTER_API",setting,sizeof(setting));
    const std::string_view request=length>=sizeof(setting)?"invalide":std::string_view(setting,length);
    if(request=="standard"){
        forestStatus.request="standard";
        forestStatus.capability="demande";
        return;
    }
    if(request=="dxr")forestStatus.request="dxr";
    else if(request=="nvapi")forestStatus.request="nvapi";
    else if(!request.empty()&&request!="auto"){
        forestStatus.request="invalide";
        forestStatus.capability="option_invalide";
        return;
    }
#if OASIS_MG2_PREVIEW
    if(request!="nvapi"&&clusterPreview){
        ComPtr<ID3D12DeviceRaytracing2> rayDevice;
        D3D12_FEATURE_DATA_D3D12_OPTIONS_RAYTRACING2 options{};
        if(SUCCEEDED(device.As(&rayDevice))&&
           SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS_RAYTRACING2,&options,sizeof(options)))&&
           options.ClustersAndPTLASSupported){
            forestStatus.configured=forestBuildBackend=Mg2RayBackend::DxrClusters;
            forestStatus.capability="disponible";
            return;
        }
    }
#endif
    if(request=="dxr"){
        forestStatus.capability="dxr_clusters_indisponible";
        return;
    }
    if(forestStatus.adapterVendor!=0x10deu){
        forestStatus.capability="adaptateur_non_nvidia";
        return;
    }
    static const NvapiSession nvapi;
    if(nvapi.status!=NVAPI_OK){
        forestStatus.code=nvapi.status;
        forestStatus.capability="nvapi_init";
        return;
    }
    NvU32 driver{};
    NvAPI_ShortString branch{};
    if(NvAPI_SYS_GetDriverAndBranchVersion(&driver,branch)==NVAPI_OK)forestStatus.driver=driver;
    NVAPI_D3D12_RAYTRACING_CLUSTER_OPERATIONS_CAPS caps{};
    auto status=NvAPI_D3D12_GetRaytracingCaps(device.Get(),NVAPI_D3D12_RAYTRACING_CAPS_TYPE_CLUSTER_OPERATIONS,
                                             &caps,sizeof(caps));
    forestStatus.code=status;
    if(status!=NVAPI_OK||!(caps&NVAPI_D3D12_RAYTRACING_CLUSTER_OPERATIONS_CAP_STANDARD)){
        forestStatus.capability="nvapi_clusters_indisponible";
        return;
    }
    const bool omm=std::any_of(assets.materialNames.begin(),assets.materialNames.end(),
        [](const auto& name){return name=="OrganicForest OMM foliage";});
    status=NvapiClusterPipelines(device.Get(),true,omm);
    forestStatus.code=status;
    if(status!=NVAPI_OK){
        forestStatus.capability="nvapi_options_pso";
        return;
    }
    NVAPI_D3D12_RAYTRACING_PARTITIONED_TLAS_CAPS ptlasCaps{};
    const auto ptlasStatus=NvAPI_D3D12_GetRaytracingCaps(device.Get(),
        NVAPI_D3D12_RAYTRACING_CAPS_TYPE_PARTITIONED_TLAS,&ptlasCaps,sizeof(ptlasCaps));
    if(ptlasStatus!=NVAPI_OK||!(ptlasCaps&NVAPI_D3D12_RAYTRACING_PARTITIONED_TLAS_CAP_STANDARD))
        Fail("NVAPI partitioned TLAS is required for the MG2 NVAPI backend");
    partitionedTlas=true;
    forestStatus.configured=forestBuildBackend=Mg2RayBackend::Nvapi;
    forestStatus.capability="disponible";
}

void Graphics::Impl::ConfigureContinentalForest(const SceneData& assets){
    if(!assets.forestPopulation)return;
    static const NvapiSession nvapi;
    if(nvapi.status!=NVAPI_OK)Fail("Continental forest requires NVAPI");
    NVAPI_D3D12_RAYTRACING_CLUSTER_OPERATIONS_CAPS cluster{};
    NVAPI_D3D12_RAYTRACING_PARTITIONED_TLAS_CAPS ptlas{};
    if(NvAPI_D3D12_GetRaytracingCaps(device.Get(),NVAPI_D3D12_RAYTRACING_CAPS_TYPE_CLUSTER_OPERATIONS,&cluster,sizeof(cluster))!=NVAPI_OK||
       !(cluster&NVAPI_D3D12_RAYTRACING_CLUSTER_OPERATIONS_CAP_STANDARD)||
       NvAPI_D3D12_GetRaytracingCaps(device.Get(),NVAPI_D3D12_RAYTRACING_CAPS_TYPE_PARTITIONED_TLAS,&ptlas,sizeof(ptlas))!=NVAPI_OK||
       !(ptlas&NVAPI_D3D12_RAYTRACING_PARTITIONED_TLAS_CAP_STANDARD))Fail("Continental forest requires hardware CLAS and PTLAS");
    if(NvapiClusterPipelines(device.Get(),true)!=NVAPI_OK)Fail("Continental forest cluster pipeline support");
    NvU32 version{};NvAPI_ShortString branch{};
    const auto driverStatus=NvAPI_SYS_GetDriverAndBranchVersion(&version,branch);
    char caps[208];
    std::snprintf(caps,sizeof(caps),"mg2_backend scene=continent api=nvapi clusters=%u ptlas=%u driver=%u driverStatus=%d branch=%s\r\n",
        unsigned(cluster),unsigned(ptlas),version,int(driverStatus),branch);
    DiagnosticLine(caps);
    continentalForest=std::make_unique<Forest::GpuForest>();
    startup.Reset();
    auto publication=continentalForest->Initialize(device.Get(),direct.queue.Get(),startup.list.Get(),assets,
        assets.forestPopulation,[this](const wchar_t* name){return Shader(name);});
    startup.Submit(direct);WaitStartup(direct); // startup only, no render-frame wait
    Hr(device->GetDeviceRemovedReason(),"continental forest initial residency");
    const auto& pop=continentalForest->PopulationData();const auto& cat=continentalForest->Source();
    char line[320];std::snprintf(line,sizeof(line),"continental_forest cells=1000000 density=organic instances=%zu partitions=%zu models=%u groups=%zu clusters=%zu\r\n",pop.instances.size(),pop.partitions.size(),cat.modelCount,cat.groups.size(),cat.clusters.size());DiagnosticLine(line);
}

void Graphics::Impl::ContinentalPipelines(const D3D12_VIEW_INSTANCING_DESC& views){
    if(!continentalForest)return;
    if(!continentalRayRoot){
        std::array<D3D12_ROOT_PARAMETER1,13> params{};
        for(uint32_t i=0;i<10;++i){params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;params[i].Descriptor.ShaderRegister=i;}
        params[10].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;params[10].Descriptor.ShaderRegister=0;
        params[11].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;params[11].Descriptor.ShaderRegister=0;
        D3D12_DESCRIPTOR_RANGE1 range{D3D12_DESCRIPTOR_RANGE_TYPE_UAV,1,7,15,D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE,0};
        params[12].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;params[12].DescriptorTable={1,&range};
        D3D12_VERSIONED_ROOT_SIGNATURE_DESC desc{};desc.Version=D3D_ROOT_SIGNATURE_VERSION_1_1;
        desc.Desc_1_1.NumParameters=UINT(params.size());desc.Desc_1_1.pParameters=params.data();
        desc.Desc_1_1.Flags=D3D12_ROOT_SIGNATURE_FLAG_CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED|D3D12_ROOT_SIGNATURE_FLAG_SAMPLER_HEAP_DIRECTLY_INDEXED;
        for(auto& param:params)if(param.ParameterType==D3D12_ROOT_PARAMETER_TYPE_SRV||param.ParameterType==D3D12_ROOT_PARAMETER_TYPE_UAV)
            param.Descriptor.Flags=D3D12_ROOT_DESCRIPTOR_FLAG_DATA_VOLATILE;
        ComPtr<ID3DBlob> blob,error;Hr(D3D12SerializeVersionedRootSignature(&desc,&blob,&error),"forest ray root signature");
        Hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&continentalRayRoot)),"forest ray root");
        continentalNvUAV=descriptorAllocator.Allocate();
        D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};uav.ViewDimension=D3D12_UAV_DIMENSION_BUFFER;uav.Buffer.NumElements=1;uav.Buffer.StructureByteStride=256;
        device->CreateUnorderedAccessView(nullptr,nullptr,&uav,Cpu(Physical(continentalNvUAV)));
    }
    const auto vs=Shader(L"ForestRayVS");
    const wchar_t* names[]{L"ForestRayColorDepth",L"ForestRaySolarColorDepth"};
    const wchar_t* spomNames[]{L"ForestRaySpomColorDepth",L"ForestRaySpomSolarColorDepth"};
    PresentPipeline p{};p.root.data=continentalRayRoot.Get();p.vs.data={vs.data(),vs.size()};
    p.mask.data=UINT_MAX;p.raster.data.FillMode=D3D12_FILL_MODE_SOLID;p.raster.data.CullMode=D3D12_CULL_MODE_NONE;
    p.raster.data.DepthClipEnable=TRUE;p.raster.data.MultisampleEnable=MsaaSamples>1;
    p.depth.data.DepthEnable=TRUE;p.topology.data=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;p.depthFormat.data=DXGI_FORMAT_D32_FLOAT;
    p.samples.data={MsaaSamples,0};p.views.data=views;
    for(auto& b:p.blend.data.RenderTarget){b.SrcBlend=D3D12_BLEND_ONE;b.DestBlend=D3D12_BLEND_ZERO;b.BlendOp=D3D12_BLEND_OP_ADD;
        b.SrcBlendAlpha=D3D12_BLEND_ONE;b.DestBlendAlpha=D3D12_BLEND_ZERO;b.BlendOpAlpha=D3D12_BLEND_OP_ADD;
        b.LogicOp=D3D12_LOGIC_OP_NOOP;b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;}
    if(NvAPI_D3D12_SetNvShaderExtnSlotSpaceLocalThread(device.Get(),7,15)!=NVAPI_OK)Fail("forest cluster shader extension slot");
    for(uint32_t i=0;i<2;++i){
        if(i==1&&MsaaSamples>1){continentalRayPSO[i].Reset();continentalRaySpomPSO[i].Reset();continue;}
        auto ps=Shader(names[i]);p.ps.data={ps.data(),ps.size()};
        p.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        p.depth.data.DepthFunc=D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        p.formats.data={};p.formats.data.NumRenderTargets=i==0?1:2;
        p.formats.data.RTFormats[0]=DXGI_FORMAT_R16G16B16A16_FLOAT;
        if(i==1)p.formats.data.RTFormats[1]=DXGI_FORMAT_R32G32_UINT;
        D3D12_PIPELINE_STATE_STREAM_DESC desc{sizeof(p),&p};
        const char* labels[]{"forest ray color depth pipeline","forest ray solar color depth pipeline"};
        Hr(device->CreatePipelineState(&desc,IID_PPV_ARGS(&continentalRayPSO[i])),labels[i]);
        auto spom=Shader(spomNames[i]);p.ps.data={spom.data(),spom.size()};
        Hr(device->CreatePipelineState(&desc,IID_PPV_ARGS(&continentalRaySpomPSO[i])),"forest SPOM ray pipeline");
    }
    if(NvAPI_D3D12_SetNvShaderExtnSlotSpaceLocalThread(device.Get(),UINT_MAX,0)!=NVAPI_OK)Fail("forest shader extension reset");
}
void Graphics::Impl::ResetForest(){
    // The scene teardown callers have drained all render queues.
    for(auto& f:frames)f.continentalWork={};
    for(auto& p:continentalRayPSO)p.Reset();for(auto& p:continentalRaySpomPSO)p.Reset();continentalRayRoot.Reset();
    if(continentalNvUAV.Valid())ReleaseDescriptor(continentalNvUAV);
    const bool hadContinental=bool(continentalForest);continentalForest.reset();
    partitionedTlas=false;
    // A pending bake still reads the scene's immutable asset geometry. Never
    // release a scene while the worker might dereference it.
    if(forestBake.valid())forestBake.wait();
    forestBake={};
    if(forestBuildQueue.queue)WaitStartup(forestBuildQueue);
    forestBuildQueue={};forestSelection={};forestPack={};forestPublished=0;
    forestSelectRoot.Reset();forestSelectPSO.Reset();forestSelectClearPSO.Reset();forestSelectCompactPSO.Reset();forestPreparePSO.Reset();
    forestSelectRegistry.Reset();forestSelectCamera.Reset();
    forestSelectPages.Reset();forestSelectClusters.Reset();forestSelectStructural.Reset();
    forestSelectInput.Reset();forestSelectOutput.Reset();
    forestSelectNodes.Reset();forestSelectScratch.Reset();forestSelectHash.Reset();
    forestSelectDispatchPSO.Reset();
    forestSelectDispatch.Reset();
    for(auto& frame:frames){
        frame.forestRaster.reset();
        frame.forestTlas.reset();
        frame.forestPreviousTlas.reset();
        frame.forestRayReset=false;
        frame.forestDrawReadback.Reset();
        frame.forestDrawFrame=0;
        frame.forestRayProofReadback.Reset();
        frame.forestRayProofPending=false;
    }
    for(const auto& generation:forestGenerations)
        for(uint32_t i=0;i<generation->views.size();++i)
            if(generation->views[i].Valid())
                ReleaseDescriptor(generation->views[i]);
    forestGenerations.clear();

    forestResident.reset();

    forestHierarchy.reset();
    forestParts.clear();
    forestCameraSampleEyes={};
    forestCameraSampleAt=0;
    forestCameraSampleCount=0;
    forestRefreshSelection=forestRetryUsed=false;
    forestRetryAvailable=0;
    forestRetryRetired=0;
    forestSelection.requestedAt=0;
    forestSelection.eyeMotion={};
    forestShadowUsesMg2=false;
    forestRadius=0.f;
    if(hadContinental||forestStatus.configured==Mg2RayBackend::Nvapi)NvapiClusterPipelines(device.Get(),false);
    forestStatus={};
    forestBuildQueries.Reset();
    forestTimestampHz=0;
    forestBuildBackend=Mg2RayBackend::Standard;
    forestRequestFailed=false;
}

void Graphics::Impl::CollectForestAdmission(ForestGeneration& bank){
    if(!bank.fence||!bank.admission||bank.admissionConsumed)return;
    std::array<uint32_t,16> words{};
    D3D12_RANGE read{0,sizeof(words)},none{};void* ptr{};
    if(FAILED(bank.admission->Map(0,&read,&ptr)))return;
    std::memcpy(words.data(),ptr,sizeof(words));bank.admission->Unmap(0,&none);
    bank.admissionConsumed=true;
    const auto* w=words.data();
    bank.admissionOk=w[5]==0;
    bank.cold=!bank.admissionOk;
    if(bank.admissionOk){
        bank.fallbackOwner.reset();
        bank.routeCapacity=bank.rows;
        bank.publishedVariants=w[14];
        bank.activeCopyBytes={UINT64(std::bit_ceil(2ull*bank.rows)+1)*16,UINT64(bank.rows)*40,
            UINT64(w[2])*16,UINT64(w[2])*16,UINT64(bank.rows)*16,UINT64(w[3])*4,
            UINT64(bank.rows)*4,UINT64(bank.rows)*(forestPack.telemetry?16:8)};
    }else if(bank.fallbackOwner){
        bank.activeCopyBytes=bank.fallbackCopyBytes;
        bank.publishedVariants=bank.fallbackOwner->publishedVariants;
        bank.identities=bank.fallbackOwner->identities;
        bank.rows=bank.fallbackOwner->rows;
        bank.routeCapacity=bank.fallbackOwner->routeCapacity;
        bank.floraRevision=bank.fallbackOwner->floraRevision;
    }else{
        // First admission can fail before any MG2 generation exists. The
        // GPU publishes an empty route table until real backing is admitted.
        bank.activeCopyBytes={UINT64(std::bit_ceil(2ull*bank.rows)+1)*16,UINT64(bank.rows)*40,0,0,0,0,0,0};
        bank.publishedVariants=0;
        bank.identities.reset();
        bank.rows=bank.routeCapacity=0;
    }
    bank.clusters=uint32_t(bank.activeCopyBytes[2]/16);
    bank.triangles=uint32_t(bank.activeCopyBytes[5]/12);
    const ForestAdmissionCapacity demand{w[2],w[6],w[3]/3,w[14],w[15]};
    const auto& a=bank.admitted;
    const auto& limit=bank.physicalLimit;
    const bool grow=(demand.clusters>a.clusters&&a.clusters<limit.clusters)||
        (demand.vertices>a.vertices&&a.vertices<limit.vertices)||
        (demand.triangles>a.triangles&&a.triangles<limit.triangles)||
        (demand.variants>a.variants&&a.variants<limit.variants)||
        (demand.maxClusters>a.maxClusters&&a.maxClusters<limit.maxClusters);
    if(bank.fence>forestPack.admissionFence){
        forestPack.admissionFence=bank.fence;
        if(demand.clusters&&demand.vertices&&demand.triangles&&demand.variants&&demand.maxClusters)
            forestPack.observed=demand;
        if(!bank.admissionOk&&grow&&(w[5]&2u)==0)forestRefreshSelection=true;
    }
    if(!bank.admissionOk){
        char line[320];std::snprintf(line,sizeof(line),
            "mg2_admission generation=%llu failure=%u retry=%u demandClusters=%u backedClusters=%u demandVariants=%u backedVariants=%u prior=%u requiredCutReadback=0 admissionBytes=64\r\n",
            bank.fence,w[5],unsigned(grow&&(w[5]&2u)==0),demand.clusters,a.clusters,demand.variants,a.variants,
            unsigned(bool(bank.fallbackOwner)));
        DiagnosticLine(line);
    }
}
void Graphics::Impl::PrepareForestPages(Frame& f,const XRFrame& xr,const GpuSceneCache* tiles,bool nativeCampus){
    // The previous use of this frame slot has completed on every queue.
    f.forestPreviousTlas.reset();
    f.forestRaster.reset();
    const auto lodMask=ForestLodMask();
    if(!forestHierarchy&&forestBake.valid()){
        if(forestBake.wait_for(std::chrono::seconds(0))!=std::future_status::ready)
            return;
        try{
            forestHierarchy.emplace(forestBake.get());
            forestStatus.sourcePages=uint32_t(forestHierarchy->PageCount());
        }catch(const std::exception&){
            // A failed optional MG2 bake must not remove the native geometry.
            forestStatus.lastFailure="construction_pages_clod";
            forestParts.clear();
            return;
        }
    }
    if(!forestHierarchy)return;
    // Sample every render invocation, even while the producer is busy.
    // The prediction must not use the time since the last selection as a
    // velocity sample (that selection may have been idle for many seconds).
    const auto cameraSampleAt=QpcCounter();
    const double cameraDt=forestCameraSampleAt?
        QpcSeconds(cameraSampleAt-forestCameraSampleAt):0.;
    std::array<XMFLOAT3,MaxViews> cameraVelocity{};
    if(forestCameraSampleCount==xr.viewCount&&cameraDt>0.)
        for(uint32_t eye=0;eye<xr.viewCount;++eye)
            cameraVelocity[eye]=Scale(Sub(xr.eyes[eye],forestCameraSampleEyes[eye]),float(1./cameraDt));
    forestCameraSampleAt=cameraSampleAt;
    forestCameraSampleCount=xr.viewCount;
    for(uint32_t eye=0;eye<xr.viewCount;++eye)forestCameraSampleEyes[eye]=xr.eyes[eye];
    if(forestBuildBackend==Mg2RayBackend::Standard)return;
    const bool canPublish=nativeCampus&&tiles;
    const auto publishStart=QpcCounter();
    const auto done=forestBuildQueue.fence->GetCompletedValue();
    if(done==UINT64_MAX)Fail("MG2 producer fence removed");
    const auto before=forestPublished;
    std::shared_ptr<ForestGeneration> next;
    uint32_t queued=0;
    for(const auto& g:forestGenerations){
        if(g->fence>done){++queued;continue;}
        CollectForestAdmission(*g);
        // Completed producer-only allocations no longer need a bank lease.
        // Keep the published views and the fallback AS owner intact.
        g->staging.clear();
        for(uint32_t i:{8u,9u,10u,11u,12u,14u,15u})g->outputs[i].Reset();
        if(g->fence>forestPublished){next=g;forestPublished=g->fence;}
    }
    if(next){
        direct.Wait(forestBuildQueue,forestPublished);
        compute.Wait(forestBuildQueue,forestPublished);
        auto& g=*next;
        forestResident=next;
        forestStatus.lastPublished=g.backend;
        forestStatus.floraRevision=g.floraRevision;
        forestStatus.routedInstances=g.rows;
        forestStatus.generationAgeMs=float(1000.*QpcSeconds(cameraSampleAt-g.request));
        forestStatus.scheduleLeadMs=forestStatus.generationAgeMs;
        ++forestStatus.publications;
        forestStatus.clasBytes=g.clas->GetDesc().Width+(g.fallbackOwner?g.fallbackOwner->clas->GetDesc().Width:0);
        forestStatus.blasBytes=g.blas->GetDesc().Width+(g.fallbackOwner?g.fallbackOwner->blas->GetDesc().Width:0);
        forestStatus.variants=forestStatus.publishedBlas=g.publishedVariants;
        forestStatus.rasterMeshlets=forestStatus.publishedClusterRefs=g.clusters;
        if(g.readback){
            struct Stats {UINT64 t[6];uint32_t words[14];} sample{};
            D3D12_RANGE read{0,sizeof(sample)},none{};
            void* ptr{};
            if(SUCCEEDED(g.readback->Map(0,&read,&ptr))){
                std::memcpy(&sample,ptr,sizeof(sample));g.readback->Unmap(0,&none);
                const auto ms=[&](int i){return 1000.*double(sample.t[i+1]-sample.t[i])/forestTimestampHz;};
                auto* w=sample.words;
                forestStatus.gpuSelectUniqueCuts=g.publishedVariants;
                forestStatus.gpuSelectCompactBytes=uint64_t(w[8])*4;
                forestStatus.gpuSelectVisitedNodes=uint64_t(w[10])|(uint64_t(w[11])<<32);
                forestStatus.gpuSelectPrunedNodes=uint64_t(w[12])|(uint64_t(w[13])<<32);
                forestStatus.clasBuilt+=w[0];forestStatus.blasBuilt+=w[1];
                if(g.admissionOk&&w[7]>=w[1])forestStatus.blasReused+=w[7]-w[1];
                forestStatus.clasMs=float(ms(2));forestStatus.blasMs=float(ms(3));
                const auto queueMs=g.cpuOrigin?1000.*(QpcSeconds(int64_t(g.cpuOrigin)-int64_t(g.submitTick))+
                    (double(sample.t[0])-double(g.gpuOrigin))/forestTimestampHz):-1.;
                char line[640];
                std::snprintf(line,sizeof(line),"mg2_campus generation=%llu path=%s backend=%s generationAgeMs=%.3f scheduleIntervalMs=%.3f selectionMs=%.3f preparationMs=%.3f clasMs=%.3f blasMs=%.3f publishMs=%.3f newClas=%u newBlas=%u variants=%u clusters=%u failure=%u executed=%u submitToSelectionMs=%.3f requiredCutReadback=0 admissionBytes=64 diagnosticBytes=104 upload=%llu vram=%llu\r\n",
                    g.fence,g.graph?"graph":"compute",g.backend==Mg2RayBackend::Nvapi?"nvapi":"dxr",
                    forestStatus.generationAgeMs,g.interval,ms(0),ms(1),ms(2),ms(3),ms(4),w[0],w[1],g.publishedVariants,g.clusters,w[5],w[9],queueMs,g.upload,
                    static_cast<unsigned long long>(residency.Used()));
                DiagnosticLine(line);
            }
        }
    }
    if(canPublish&&forestResident&&forestResident->rows)f.forestRaster=forestResident;
    if(before!=forestPublished||forestShadowUsesMg2!=bool(f.forestRaster)){
        // No CPU route diff. Refresh cached atlas consumers with the same
        // immutable descriptor set as both views and the ray build.
        for(uint32_t slot=0;slot<ShadowSlots;++slot){
            shadowCache[slot].valid=false;
            if(f.hasShadowAtlasLights&&f.shadowIDs[slot]!=Invalid)f.shadowDirty|=1u<<slot;
        }
        forestShadowUsesMg2=bool(f.forestRaster);
    }
    forestStatus.traceForestPublishMs=float(1000.*QpcSeconds(QpcCounter()-publishStart));
    if(!canPublish||!diagnosticDxrEnabled||queued>=2||
        ((diagnosticFreezeMg2||(visibilityDiagnosticMask&32u)!=0u)&&forestResident))return;
    // Each frame slot can retain the current and preceding ray generation.
    // Never wait on a fence or enqueue a stale camera when all banks are busy.
    const auto reusable=[&](const auto& g){return g.use_count()==1&&g->fence<=done;};
    DXGI_QUERY_VIDEO_MEMORY_INFO local{};
    const bool pressure=adapter&&SUCCEEDED(adapter->QueryVideoMemoryInfo(
        0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&local))&&local.Budget&&local.CurrentUsage>=local.Budget;
    if(pressure){
        // Keep one reusable bank for the next exact cut, not a pool of
        // worst-case CLAS/BLAS allocations. Never retire a frame's bank.
        bool kept=false;uint32_t retired=0;UINT64 released=0;
        for(auto i=forestGenerations.begin();i!=forestGenerations.end();){
            if(!reusable(*i)){++i;continue;}
            if(!kept){kept=true;++i;continue;}
            auto& g=**i;
            if(g.clas)released+=g.clas->GetDesc().Width;
            if(g.blas)released+=g.blas->GetDesc().Width;
            for(auto& buffer:g.outputs)if(buffer)released+=buffer->GetDesc().Width;
            for(auto& view:g.views)if(view.Valid())ReleaseDescriptor(view);
            i=forestGenerations.erase(i);++retired;
        }
        if(retired){
            forestStatus.retiredGenerations+=retired;
            char line[256];std::snprintf(line,sizeof(line),
                "mg2_bank_trim retired=%u bytes=%llu local=%llu budget=%llu\r\n",retired,
                static_cast<unsigned long long>(released),static_cast<unsigned long long>(local.CurrentUsage),
                static_cast<unsigned long long>(local.Budget));DiagnosticLine(line);
        }
    }
    auto idle=std::find_if(forestGenerations.begin(),forestGenerations.end(),reusable);
    if(idle==forestGenerations.end()&&forestGenerations.size()>=2*frames.size()+2)return;
    auto& selection=forestSelection;
    const bool lodMaskChanged=selection.lodSelectionMask!=lodMask;
    const bool rebuild=lodMaskChanged||selection.tileSource!=tiles||
        (tiles&&tiles->ForestTileResetPending());
    const bool sceneChanged=rebuild||(tiles&&(!tiles->ForestDirtyTiles().empty()||tiles->FloraRevision()!=selection.floraRevision))||
        !selection.staticCaptured||selection.staticGeneration!=sceneCache.ContentGeneration();
    const float nearPlane=xr.input.SceneNearZ();
    std::array<float,MaxViews> focal{};
    for(uint32_t eye=0;eye<xr.viewCount;++eye){
        const auto& fov=xr.fov[eye];
        const float vertical=std::tan(fov.angleUp)-std::tan(fov.angleDown);
        const float horizontal=std::tan(fov.angleRight)-std::tan(fov.angleLeft);
        focal[eye]=std::max(horizontal>.01f?float(width)/horizontal:float(width)*.5f,
                            vertical>.01f?float(height)/vertical:float(height)*.5f);
    }
    const float lookAhead=float(std::max(cameraDt,double(forestStatus.scheduleLeadMs)*.001));
    std::array<XMFLOAT3,MaxViews> eyeMotion{};
    bool cameraChanged=selection.eyeCount!=xr.viewCount||selection.nearPlane!=nearPlane;
    for(uint32_t eye=0;eye<xr.viewCount;++eye){
        eyeMotion[eye]=Scale(cameraVelocity[eye],lookAhead);
        const auto& a=selection.eyes[eye];
        const auto& b=xr.eyes[eye];
        const auto& oldMotion=selection.eyeMotion[eye];
        const auto& motion=eyeMotion[eye];
        cameraChanged|=a.x!=b.x||a.y!=b.y||a.z!=b.z||selection.focal[eye]!=focal[eye]||
            oldMotion.x!=motion.x||oldMotion.y!=motion.y||oldMotion.z!=motion.z;
        for(uint32_t row=0;row<4;++row)
            for(uint32_t col=0;col<4;++col)
                cameraChanged|=selection.vp[eye].m[row][col]!=xr.vp[eye].m[row][col];
    }
    const float errorPixels=atmosphere.mg2PixelError>=1.55f?2.f:1.1f;
    const bool demandChanged=!selection.requestedAt||forestRefreshSelection||sceneChanged||
        cameraChanged||selection.backend!=forestBuildBackend||selection.errorPixels!=errorPixels;
    // DXGI availability is a retry/eviction hint, not an admission test.
    const UINT64 budget=residency.Budget(),usage=residency.Used();
    const UINT64 available=budget>usage?budget-usage:0;
    const bool resourceProgress=forestStatus.retiredGenerations!=forestRetryRetired||
        available>forestRetryAvailable;
    // One immediate recovery attempt permits the failed bank release to
    // take effect. Further identical failures wait for demand/resource progress.
    if(!demandChanged){
        if(!forestRequestFailed){++forestStatus.scheduleIdleSkips;return;}
        if(forestRetryUsed&&!resourceProgress){++forestStatus.scheduleFailureSkips;return;}
    }
    if(forestRequestFailed){
        ++forestStatus.scheduleRetries;
        forestRetryUsed=true;
    }else forestRetryUsed=false;
    forestRetryAvailable=available;
    forestRetryRetired=forestStatus.retiredGenerations;
    const auto requestStart=QpcCounter();
    // Only refresh changed territorial records. All camera choices stay on GPU.
    const auto consider=[&](std::vector<Mg2InstanceRoute>& inputs,
        uint32_t mesh,uint32_t flags,Mg2InstanceRoute key,XMFLOAT3 root,
        XMFLOAT4 rotation,XMFLOAT3 scale){
        if(!OASIS_PRISM_VISIBLE(lodMask,OASIS_PRISM_CATEGORY(flags)))return;
        if((flags&(DeformedObject|AlphaBlendObject))!=0u||
           !std::ranges::binary_search(forestParts,mesh,{},&Mg2ForestPart::mesh))return;
        const float lo=std::min({std::abs(scale.x),std::abs(scale.y),std::abs(scale.z)});
        const float hi=std::max({std::abs(scale.x),std::abs(scale.y),std::abs(scale.z)});
        if(lo<1.e-6f||mesh>=meshes.ranges.size())return;
        if(mesh>Mg2MeshKeyMask)Fail("MG2 ordinary mesh route range");
        Mg2GpuRegistryEntry entry{};
        if(!forestHierarchy->RegistryMesh(mesh,entry))return;
        const auto& bounds=meshes.ranges[mesh].bounds;
        entry.key=key;entry.rootRadius={root.x,root.y,root.z,(Length({bounds.x,bounds.y,bounds.z})+bounds.w)*hi};
        entry.rotation=rotation;entry.scale={scale.x,scale.y,scale.z,0.f};
        const size_t slot=selection.registry.size();
        if(!selection.registrySlots.emplace(key,slot).second)Fail("MG2 duplicate registry identity");
        selection.registry.push_back(entry);
        selection.registryScratchWords+=Mg2SelectionScratchWords(entry);
        selection.registryDirty.insert(slot);
        inputs.push_back(key);
    };
    const auto removeInputs=[&](const std::vector<Mg2InstanceRoute>& inputs){
        for(const auto& key:inputs){
            const auto found=selection.registrySlots.find(key);
            if(found==selection.registrySlots.end())Fail("MG2 missing registry identity");
            const size_t slot=found->second,last=selection.registry.size()-1u;
            const auto& removed=selection.registry[slot];
            selection.registryScratchWords-=Mg2SelectionScratchWords(removed);
            if(slot!=last){
                selection.registry[slot]=selection.registry[last];
                selection.registrySlots.at(selection.registry[slot].key)=slot;
                selection.registryDirty.insert(slot);
            }
            selection.registryDirty.erase(last);
            selection.registry.pop_back();
            selection.registrySlots.erase(found);
        }
    };
    uint64_t scanned=0,changedTiles=0;
    const auto removeTileInputs=[&](GpuTileKey key){
        const auto old=selection.tileInputs.find(key);
        if(old!=selection.tileInputs.end()){
            removeInputs(old->second);
            selection.tileInputs.erase(old);
        }
    };
    const auto captureTile=[&](GpuTileKey key,const GpuResidentTile* tile){
        ++changedTiles;
        if(!tile)return;
        scanned+=tile->objects.size();
        std::vector<Mg2InstanceRoute> inputs;
        for(const auto& object:tile->objects){
            if(!object.enabled||!object.identity)continue;
            consider(inputs,object.mesh,object.flags,
                {uint32_t(object.identity),uint32_t(object.identity>>32u),object.mesh|Mg2ResidentKeyBit,0u},
                {object.position.x,object.position.y,object.position.z},
                {object.rotation.x,object.rotation.y,object.rotation.z,object.rotation.w},
                {object.scale.x,object.scale.y,object.scale.z});
        }
        if(inputs.empty())selection.tileInputs.erase(key);
        else selection.tileInputs.insert_or_assign(key,std::move(inputs));
    };
    if(rebuild){
        for(const auto& [key,inputs]:selection.tileInputs)removeInputs(inputs);
        selection.tileInputs.clear();
    }
    if(tiles){
        const auto& resident=tiles->ResidentTiles();
        if(rebuild){
            for(const auto& [key,tile]:resident)captureTile(key,&tile);
        }else{
            // Remove all old tile memberships before inserting replacements.
            // An identity can cross a territorial boundary in either order.
            for(const auto& key:tiles->ForestDirtyTiles())removeTileInputs(key);
            for(const auto& key:tiles->ForestDirtyTiles()){
                const auto it=resident.find(key);
                captureTile(key,it==resident.end()?nullptr:&it->second);
            }
        }
        tiles->CommitForestTiles();
    }
    selection.tileSource=tiles;
    selection.floraRevision=tiles?tiles->FloraRevision():0u;
    uint64_t staticScanned=0;
    if(lodMaskChanged||!selection.staticCaptured||selection.staticGeneration!=sceneCache.ContentGeneration()){
        removeInputs(selection.staticInputs);
        selection.staticInputs.clear();
        const auto statics=sceneCache.StaticInstances();
        staticScanned=statics.size();
        for(uint32_t i=0;i<statics.size();++i){
            const auto& object=statics[i];
            consider(selection.staticInputs,object.mesh,object.flags,{i,object.id,object.mesh,0u},
                {object.positionRadius.x,object.positionRadius.y,object.positionRadius.z},
                {object.rotation.x,object.rotation.y,object.rotation.z,object.rotation.w},
                {object.scale.x,object.scale.y,object.scale.z});
        }
        selection.staticGeneration=sceneCache.ContentGeneration();
        selection.staticCaptured=true;
    }
    selection.lodSelectionMask=lodMask;
    if(lodMaskChanged){
        char line[160];std::snprintf(line,sizeof(line),"lod_mg2_mask=%u registry_instances=%zu\r\n",lodMask,selection.registry.size());DiagnosticLine(line);
    }
    forestStatus.inputTilesChanged=changedTiles;
    forestStatus.inputObjectsScanned=scanned;
    forestStatus.inputStaticsScanned=staticScanned;
    forestStatus.inputFullRebuild=rebuild;
    // Snapshot and GPU-published objects still use native geometry.
    if(selection.registry.empty()){
        forestResident.reset();forestPack.identities.reset();
        forestPublished=forestBuildQueue.serial; // drop outstanding snapshots from the old registry
        f.forestRaster.reset();
        forestStatus.floraRevision=selection.floraRevision;
        forestStatus.traceForestRequestMs=float(1000.*QpcSeconds(QpcCounter()-requestStart));
        return;
    }
    forestSelection.pages=&*forestHierarchy;
    const float requestInterval=forestSelection.requestedAt?
        float(1000.*QpcSeconds(requestStart-forestSelection.requestedAt)):0.f;
    forestSelection.eyeCount=xr.viewCount;
    forestSelection.nearPlane=nearPlane;
    forestSelection.errorPixels=errorPixels;
    forestSelection.focal=focal;
    for(uint32_t eye=0;eye<xr.viewCount;++eye){
        forestSelection.eyeMotion[eye]=eyeMotion[eye];
        forestSelection.vp[eye]=xr.vp[eye];
        forestSelection.eyes[eye]=xr.eyes[eye];
    }
    forestSelection.requestedAt=requestStart;
    forestSelection.backend=forestBuildBackend;
    forestRefreshSelection=false;
    auto bank=idle!=forestGenerations.end()?*idle:std::make_shared<ForestGeneration>();
    if(idle==forestGenerations.end())forestGenerations.push_back(bank);
    bank->request=requestStart;bank->interval=requestInterval;bank->backend=selection.backend;
    bank->floraRevision=selection.floraRevision;
    const bool graphInitialized=forestPack.graph.initialized;
    try{
        if(sceneChanged||!forestPack.identities){
            // Bound by the combinations of non-root refinement predicates per
            // source mesh, never by a territorial or visible-instance cutoff.
            auto keys=std::make_shared<std::vector<Mg2InstanceRoute>>();
            struct SourceUse {uint32_t count{},copies{},structural{};};
            std::map<uint32_t,SourceUse> meshesUsed;
            for(const auto& entry:selection.registry){
                keys->push_back(entry.key);
                auto& m=meshesUsed[entry.first];
                if(m.copies&&(m.count!=entry.count||m.structural!=entry.structuralCount))
                    Fail("MG2 inconsistent shared source range");
                m.count=entry.count;m.structural=entry.structuralCount;++m.copies;
            }
            uint64_t vertices=0,indices=0,clusters=0,variants=0;
            uint64_t rootVertices=0,rootIndices=0,rootClusters=0;
            uint32_t largest=0,primitive=0,rootLargest=0;
            const auto boundedAdd=[](uint64_t& total,uint64_t per,uint32_t n){
                if(n&&per>UINT32_MAX/n)total=UINT32_MAX;
                else total=std::min<uint64_t>(UINT32_MAX,total+per*n);
            };
            for(const auto& [first,info]:meshesUsed){
                auto [count,copies,structural]=info;
                uint64_t v=0,t=0,rv=0,ri=0;
                uint32_t changes=0,rc=0;
                for(uint32_t j=0;j<count;++j){
                    auto c=forestHierarchy->SourceAt(first+j);
                    const auto& item=forestHierarchy->GpuClusters()[first+j];
                    const bool root=forestHierarchy->GpuPages()[item.page].isRoot!=0;
                    if(!item.local&&!root)++changes;
                    if(root){++rc;rv+=c.info.vertexCount;ri+=c.info.indexCount;}
                    v+=c.info.vertexCount;t+=c.info.indexCount;
                }
                copies=Mg2VariantBound(copies,changes,structural);
                variants+=copies;
                boundedAdd(clusters,count,copies);boundedAdd(vertices,v,copies);boundedAdd(indices,t,copies);
                if(!rc){rc=count;rv=v;ri=t;}
                boundedAdd(rootClusters,rc,1);boundedAdd(rootVertices,rv,1);boundedAdd(rootIndices,ri,1);
                rootLargest=std::max(rootLargest,rc);
                largest=std::max(largest,count);primitive=std::max(primitive,uint32_t(std::min<uint64_t>(0xffffff,t/3)));
            }
            // A theoretical combinatorial count is not a physical ABI error.
            // Actual measured demand is checked at the real buffer/RTAS limit.
            if(variants>UINT32_MAX)Fail("MG2 instance route ABI");
            forestPack.coarse={uint32_t(rootClusters),uint32_t(rootVertices),uint32_t(rootIndices/3),
                uint32_t(meshesUsed.size()),rootLargest};
            forestPack.maxVariants=uint32_t(variants);
            forestPack.identities=std::move(keys);forestPack.pages=uint32_t(meshesUsed.size());
            forestPack.clusters=uint32_t(clusters);forestPack.vertices=uint32_t(vertices);
            forestPack.triangles=uint32_t(indices/3);forestPack.maxClusters=largest;forestPack.maxBase=primitive;
        }
        if(bank->identities!=forestPack.identities)bank->cold=true;
        bank->identities=forestPack.identities;
        const auto capacity=Mg2Pages::SelectionCapacity(selection.registry.size(),selection.registryScratchWords);
        DispatchForestSelection(selection,capacity,*bank,errorPixels);
        ++forestStatus.scheduleRequests;
        forestStatus.scheduleIntervalMs=requestInterval;
        forestStatus.schedulePredictionMs=lookAhead*1000.f;
        forestStatus.registryUploadBytes=selection.registryUploadBytes;
        forestStatus.registryGpuBytes=selection.registryGpuBytes;
        forestStatus.registryInstances=selection.registry.size();
        forestStatus.gpuSelectDispatches=selection.gpuDispatches;
        forestStatus.selectWorkerMs=forestStatus.packWorkerMs=forestStatus.buildWorkerMs=-1.f;
        forestStatus.lastFailure="aucune";forestRequestFailed=false;
    }catch(const std::exception& e){
        // No submitted bank can be reused. A failed allocation never displaces
        // the resident bank. Re-record with a fresh allocator after recovery.
        if(bank->fence>done)throw;
        char failure[512];std::snprintf(failure,sizeof(failure),"mg2_retry retained=%u reason=%.400s\r\n",unsigned(bool(forestResident)),e.what());
        DiagnosticLine(failure);
        forestPack.graph.initialized=graphInitialized;
        forestPack.identities.reset();
        bank->outputs={};bank->clas.Reset();bank->blas.Reset();
        bank->commands={};bank->cold=true;bank->staging.clear();
        bank->fallbackOwner.reset();bank->admissionConsumed=true;bank->activeCopyBytes={};
        forestRequestFailed=true;forestStatus.lastFailure="preparation_gpu";
        selection.registryUploadValid=false;
        if(!forestSelectPages){forestPack.source.Reset();forestPack.templates.Reset();forestPack.omm.Reset();}
    }
    forestStatus.traceForestRequestMs=float(1000.*QpcSeconds(QpcCounter()-requestStart));
}

void Graphics::Impl::UploadForestSelectionCamera(const ForestSelectionWork& work){
    struct CameraEye { XMFLOAT4 planes[6],positionFocal,motionNear; };
    std::array<CameraEye,MaxViews> camera{};
    static_assert(sizeof(CameraEye)==128);
    for(uint32_t eye=0;eye<work.eyeCount;++eye){
        const auto m=XMMatrixTranspose(XMLoadFloat4x4(&work.vp[eye]));
        const XMVECTOR planes[]{m.r[0]+m.r[3],m.r[3]-m.r[0],m.r[1]+m.r[3],m.r[3]-m.r[1],m.r[3]-m.r[2],m.r[2]};
        for(uint32_t j=0;j<6;++j)XMStoreFloat4(&camera[eye].planes[j],planes[j]);
        const auto& e=work.eyes[eye];const auto& motion=work.eyeMotion[eye];
        camera[eye].positionFocal={e.x,e.y,e.z,work.focal[eye]};
        camera[eye].motionNear={motion.x,motion.y,motion.z,work.nearPlane};
    }
    forestSelectCamera=Host(sizeof(camera),D3D12_HEAP_TYPE_UPLOAD);
    void* data{};
    const D3D12_RANGE noRead{};
    Hr(forestSelectCamera->Map(0,&noRead,&data),"MG2 selection camera map");
    std::memcpy(data,camera.data(),sizeof(camera));
    const D3D12_RANGE written{0,sizeof(camera)};
    forestSelectCamera->Unmap(0,&written);
}

// Ordinary architectural route preparation and DAG selection.
void Graphics::Impl::DispatchForestSelection(ForestSelectionWork& work,Mg2SelectionCapacity capacity,
        ForestGeneration& bank,float error){
    constexpr uint32_t SrvCount=9u,UavCount=6u,Constants=SrvCount+UavCount,SettingsWords=8u;
    constexpr UINT64 DispatchLimit=D3D12_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION;
    constexpr UINT64 ElementLimit=1ull<<D3D12_REQ_BUFFER_RESOURCE_TEXEL_COUNT_2_TO_EXP;
    work.gpuDispatches=0;
    const auto& pages=*work.pages;
    const auto& registry=work.registry;
    const UINT64 hashCapacity=std::bit_ceil(2u*UINT64(capacity.routes));
    const UINT64 scratchElements=UINT64(capacity.scratchWords)+1u;
    if(capacity.routes>DispatchLimit*DispatchLimit||capacity.outputWords>ElementLimit||
       hashCapacity>ElementLimit||scratchElements>ElementLimit)
        throw std::length_error("MG2 DX12 selection capacity");
    const auto makeBuffer=[&](UINT64 bytes,D3D12_RESOURCE_FLAGS flags,D3D12_RESOURCE_STATES state){
        const auto heap=Heap(D3D12_HEAP_TYPE_DEFAULT);const auto desc=Buffer(bytes,flags);
        ComPtr<ID3D12Resource> result;
        Hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,state,nullptr,
            IID_PPV_ARGS(&result)),"MG2 selection buffer");
        return result;
    };
    const auto writeHost=[](ID3D12Resource* resource,const void* data,size_t bytes){
        void* mapped{};const D3D12_RANGE noRead{};
        Hr(resource->Map(0,&noRead,&mapped),"MG2 selection upload map");
        std::memcpy(mapped,data,bytes);
        const D3D12_RANGE written{0,bytes};resource->Unmap(0,&written);
    };
    if(!forestSelectPSO){
        D3D12_ROOT_PARAMETER all[Constants+1u]{};
        for(uint32_t i=0;i<SrvCount;++i){
            all[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
            all[i].Descriptor.ShaderRegister=i;
        }
        for(uint32_t i=0;i<UavCount;++i){
            all[SrvCount+i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
            all[SrvCount+i].Descriptor.ShaderRegister=i;
        }
        all[Constants].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        all[Constants].Constants={0,0,SettingsWords};
        D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=UINT(std::size(all));desc.pParameters=all;
        ComPtr<ID3DBlob> blob;
        Hr(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,
            &blob,nullptr),"MG2 selection root serialization");
        ComPtr<ID3D12RootSignature> signature;
        Hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),
            IID_PPV_ARGS(&signature)),"MG2 selection root");
        const auto pipeline=[&](const wchar_t* name){
            const auto shader=Shader(name);
            D3D12_COMPUTE_PIPELINE_STATE_DESC pso{};pso.pRootSignature=signature.Get();
            pso.CS={shader.data(),shader.size()};
            ComPtr<ID3D12PipelineState> state;
            Hr(device->CreateComputePipelineState(&pso,IID_PPV_ARGS(&state)),"MG2 selection PSO");
            return state;
        };
        auto select=pipeline(L"Mg2SelectMain");
        forestSelectClearPSO=pipeline(L"Mg2SelectClear");
        forestSelectCompactPSO=pipeline(L"Mg2SelectCompact");
        forestPreparePSO=pipeline(L"Mg2PrepareMain");
        forestSelectDispatchPSO=pipeline(L"Mg2SelectDispatch");
        forestSelectRoot=std::move(signature);
        forestSelectPSO=std::move(select);
    }

    auto& commands=bank.commands;
    if(!commands.list)CommandsInit(commands,D3D12_COMMAND_LIST_TYPE_DIRECT);
    commands.Reset();
    auto* list=commands.list.Get();
    auto& uploads=bank.staging;
    uploads.clear();
    auto& pack=forestPack;
    const auto stamp=[&](uint32_t id){
        if(pack.telemetry)list->EndQuery(forestBuildQueries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,id);
    };
    const auto upload=[&](const auto& values){
        using Value=typename std::decay_t<decltype(values)>::value_type;
        const Value zero{};
        const auto* data=values.empty()?&zero:values.data();
        const UINT64 bytes=std::max<size_t>(1u,values.size())*sizeof(Value);
        if(values.size()>ElementLimit)throw std::length_error("MG2 DX12 catalogue capacity");
        auto staging=Host(bytes,D3D12_HEAP_TYPE_UPLOAD);
        writeHost(staging.Get(),data,size_t(bytes));
        auto buffer=makeBuffer(bytes,D3D12_RESOURCE_FLAG_NONE,D3D12_RESOURCE_STATE_COPY_DEST);
        list->CopyBufferRegion(buffer.Get(),0,staging.Get(),0,bytes);
        Transition(list,buffer.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        uploads.push_back(std::move(staging));
        return buffer;
    };
    const bool initialize=!forestSelectPages;
    auto pageBuffer=initialize?upload(pages.GpuPages()):forestSelectPages;
    auto clusterBuffer=initialize?upload(pages.GpuClusters()):forestSelectClusters;
    auto structuralBuffer=initialize?upload(pages.GpuStructural()):forestSelectStructural;
    auto nodeBuffer=initialize?upload(pages.GpuNodes()):forestSelectNodes;

    const auto ensure=[&](ComPtr<ID3D12Resource>& buffer,UINT64 bytes){
        if(!buffer||buffer->GetDesc().Width<bytes)
            buffer=makeBuffer(bytes,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COMMON);
    };
    ensure(forestSelectInput,UINT64(std::max(1u,capacity.routes))*sizeof(Mg2GpuInstance));
    ensure(forestSelectDispatch,2u*sizeof(D3D12_DISPATCH_ARGUMENTS));
    ensure(forestSelectScratch,scratchElements*sizeof(uint32_t));
    ensure(forestSelectHash,hashCapacity*sizeof(uint32_t));
    ensure(forestSelectOutput,UINT64(capacity.outputWords)*4);
    const UINT64 registryBytes=UINT64(registry.size())*sizeof(Mg2GpuRegistryEntry);
    if(!forestSelectRegistry||forestSelectRegistry->GetDesc().Width<registryBytes){
        UINT64 bytes=forestSelectRegistry?forestSelectRegistry->GetDesc().Width:sizeof(Mg2GpuRegistryEntry);
        while(bytes<registryBytes)bytes*=2u;
        forestSelectRegistry=makeBuffer(bytes,D3D12_RESOURCE_FLAG_NONE,D3D12_RESOURCE_STATE_COMMON);
        work.registryUploadValid=false;
    }
    work.registryGpuBytes=forestSelectRegistry->GetDesc().Width;
    UploadForestSelectionCamera(work);

    const auto prior=forestResident&&forestResident->rows?forestResident:nullptr;
    const uint32_t priorVariants=prior?prior->routeCapacity:0;
    uploads.push_back(forestSelectCamera);
    struct Run {size_t first,count;};
    std::vector<Run> runs;
    if(!work.registryUploadValid)runs.push_back({0,registry.size()});
    else for(const size_t slot:work.registryDirty){
        if(slot>=registry.size())continue;
        if(!runs.empty()&&runs.back().first+runs.back().count==slot)++runs.back().count;
        else runs.push_back({slot,1});
    }
    UINT64 registryUploadBytes=0;
    for(const auto& run:runs)registryUploadBytes+=run.count*sizeof(Mg2GpuRegistryEntry);
    work.registryUploadBytes=registryUploadBytes;
    if(registryUploadBytes){
        auto staging=Host(registryUploadBytes,D3D12_HEAP_TYPE_UPLOAD);
        void* mapped{};const D3D12_RANGE noRead{};
        Hr(staging->Map(0,&noRead,&mapped),"MG2 registry upload");
        UINT64 offset=0;
        Transition(list,forestSelectRegistry.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_DEST);
        for(const auto& run:runs){
            const UINT64 bytes=run.count*sizeof(Mg2GpuRegistryEntry);
            std::memcpy(static_cast<std::byte*>(mapped)+offset,registry.data()+run.first,size_t(bytes));
            list->CopyBufferRegion(forestSelectRegistry.Get(),run.first*sizeof(Mg2GpuRegistryEntry),staging.Get(),offset,bytes);
            offset+=bytes;
        }
        const D3D12_RANGE written{0,SIZE_T(offset)};staging->Unmap(0,&written);
        Transition(list,forestSelectRegistry.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        uploads.push_back(std::move(staging));
    }

    if(initialize){
        char setting[4]{};
        pack.telemetry=forestBuildQueries&&!(GetEnvironmentVariableA("OASIS_MG2_TELEMETRY",setting,4)==1&&setting[0]=='0');
    }
    stamp(0);
    list->SetComputeRootSignature(forestSelectRoot.Get());
    const auto registryAddress=forestSelectRegistry->GetGPUVirtualAddress();
    const auto address=[&](const ComPtr<ID3D12Resource>& buffer){
        return buffer?buffer->GetGPUVirtualAddress():registryAddress;
    };
    const D3D12_GPU_VIRTUAL_ADDRESS srvs[]{address(pageBuffer),address(clusterBuffer),address(forestSelectInput),
        address(structuralBuffer),address(nodeBuffer),registryAddress,
        priorVariants?address(prior->outputs[1]):registryAddress,
        priorVariants?address(prior->outputs[7]):registryAddress,address(forestSelectCamera)};
    const D3D12_GPU_VIRTUAL_ADDRESS uavs[]{address(forestSelectScratch),address(forestSelectHash),
        address(forestSelectOutput),address(forestSelectInput),address(forestSelectScratch),address(forestSelectDispatch)};
    static_assert(std::size(srvs)==SrvCount&&std::size(uavs)==UavCount);
    for(uint32_t i=0;i<SrvCount;++i)if(i!=2u)list->SetComputeRootShaderResourceView(i,srvs[i]);
    for(uint32_t i=0;i<UavCount;++i)list->SetComputeRootUnorderedAccessView(SrvCount+i,uavs[i]);

    const uint32_t settings[]{std::bit_cast<uint32_t>(error),uint32_t(registry.size()),0u,
        capacity.routes,capacity.outputWords,capacity.scratchWords,priorVariants,work.eyeCount};
    static_assert(std::size(settings)==SettingsWords);
    list->SetComputeRoot32BitConstants(Constants,SettingsWords,settings,0);
    const auto uav=[](ID3D12GraphicsCommandList* commandList){
        D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
        commandList->ResourceBarrier(1,&barrier);
    };
    const auto dispatch=[&](ID3D12PipelineState* pipeline,uint32_t groupsX,uint32_t groupsY){
        list->SetPipelineState(pipeline);
        list->Dispatch(groupsX,groupsY,1u);
        ++work.gpuDispatches;
    };
    const auto indirectDispatch=[&](ID3D12PipelineState* pipeline,UINT64 offset){
        list->SetPipelineState(pipeline);
        list->ExecuteIndirect(dispatchIndirect.Get(),1u,forestSelectDispatch.Get(),offset,nullptr,0u);
        ++work.gpuDispatches;
    };
    dispatch(forestSelectClearPSO.Get(),1u,1u);uav(list);
    dispatch(forestSelectDispatchPSO.Get(),1u,1u);uav(list);
    Transition(list,forestSelectDispatch.Get(),UavState,D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
    Transition(list,forestSelectInput.Get(),D3D12_RESOURCE_STATE_COMMON,UavState);
    indirectDispatch(forestPreparePSO.Get(),0u);uav(list);
    Transition(list,forestSelectInput.Get(),UavState,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    list->SetComputeRootShaderResourceView(2,srvs[2]);
    indirectDispatch(forestSelectPSO.Get(),sizeof(D3D12_DISPATCH_ARGUMENTS));uav(list);
    indirectDispatch(forestSelectCompactPSO.Get(),0u);
    uav(list);stamp(1);
    constexpr auto read=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    Transition(list,forestSelectOutput.Get(),UavState,read);
    if(!pack.root){
        D3D12_ROOT_PARAMETER params[25]{};
        for(UINT i=0;i<24;++i){
            params[i].ParameterType=i<8?D3D12_ROOT_PARAMETER_TYPE_SRV:D3D12_ROOT_PARAMETER_TYPE_UAV;
            params[i].Descriptor.ShaderRegister=i<8?i:i-8;
        }
        params[24].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[24].Constants={0,0,14};
        D3D12_ROOT_SIGNATURE_DESC desc{25,params};
        ComPtr<ID3DBlob> blob;
        Hr(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr),"MG2 pack signature");
        ComPtr<ID3D12RootSignature> rootPack;
        Hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&rootPack)),"MG2 pack root");
        const wchar_t* names[]{L"Mg2PackClear",L"Mg2PackMeasure",L"Mg2PackShape",L"Mg2PackEmit",
            L"Mg2PackClusters",L"Mg2PackGather",L"Mg2PackPublish",L"Mg2PackProof"};
        for(size_t i=0;i<pack.pso.size();++i){
            auto code=Shader(names[i]);D3D12_COMPUTE_PIPELINE_STATE_DESC d{};
            d.pRootSignature=rootPack.Get();d.CS={code.data(),code.size()};
            Hr(device->CreateComputePipelineState(&d,IID_PPV_ARGS(&pack.pso[i])),"MG2 pack PSO");
        }
        D3D12_ROOT_PARAMETER fallbackParams[19]{};
        for(UINT i=0;i<18;++i){
            fallbackParams[i].ParameterType=i<9?D3D12_ROOT_PARAMETER_TYPE_SRV:D3D12_ROOT_PARAMETER_TYPE_UAV;
            fallbackParams[i].Descriptor.ShaderRegister=i<9?i:i-9;
        }
        fallbackParams[18].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        fallbackParams[18].Constants={0,0,8};
        D3D12_ROOT_SIGNATURE_DESC fallbackDesc{19,fallbackParams};
        blob.Reset();
        Hr(D3D12SerializeRootSignature(&fallbackDesc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr),"MG2 fallback signature");
        Hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&pack.fallbackRoot)),"MG2 fallback root");
        const wchar_t* fallbackNames[]{L"Mg2FallbackShape",L"Mg2FallbackCopy"};
        for(size_t i=0;i<pack.fallbackPso.size();++i){
            auto code=Shader(fallbackNames[i]);D3D12_COMPUTE_PIPELINE_STATE_DESC d{};
            d.pRootSignature=pack.fallbackRoot.Get();d.CS={code.data(),code.size()};
            Hr(device->CreateComputePipelineState(&d,IID_PPV_ARGS(&pack.fallbackPso[i])),"MG2 fallback PSO");
        }
        pack.graph.Create(device.Get(),rootPack.Get(),Shader(L"Mg2PackGraph"),"campus");
        pack.root=std::move(rootPack);
    }
    const auto build=[&](auto& api){
        using Api=std::decay_t<decltype(api)>;
        using Triangle=typename Api::Triangle;
        static_assert(sizeof(typename Api::Blas)==16);
        static_assert(offsetof(NvapiClusterBatch::Triangle,baseGeometryIndexAndFlags)==12);
#if OASIS_MG2_PREVIEW
        static_assert(offsetof(DxrClusterBatch::Triangle,BaseGeometryIndexAndFlags)==12);
#endif
        struct Source {Meshlet meshlet;XMFLOAT4 sphere,box,center;std::array<uint32_t,4> identity;};
        static_assert(sizeof(Source)==80&&sizeof(MeshRange)==40);
        // CPU admission is strictly source-only. Bake each driver template
        // once with a zero base. The GPU inserts the local primitive base.
        if(initialize){
            const auto bytes=pages.SourceVirtualBytes();
            auto data=Host(bytes,D3D12_HEAP_TYPE_UPLOAD);
            void* mapped{};D3D12_RANGE none{};Hr(data->Map(0,&none,&mapped),"MG2 source upload");
            for(UINT64 offset=0;offset<bytes;offset+=Mg2Pages::SourceTileBytes)
                pages.PackSourceTile(offset,{static_cast<std::byte*>(mapped)+offset,Mg2Pages::SourceTileBytes});
            data->Unmap(0,nullptr);
            pack.source=makeBuffer(bytes,D3D12_RESOURCE_FLAG_NONE,D3D12_RESOURCE_STATE_COPY_DEST);
            list->CopyBufferRegion(pack.source.Get(),0,data.Get(),0,bytes);
            Transition(list,pack.source.Get(),D3D12_RESOURCE_STATE_COPY_DEST,ShaderRead);
            uploads.push_back(std::move(data));
            std::vector<Source> sources;
            std::vector<Triangle> templates;
            std::vector<uint32_t> opacity;
            std::vector<std::pair<uint32_t,size_t>> offsets;
            for(uint32_t i=0;i<pages.GpuClusters().size();++i){
                const auto src=pages.SourceAt(i);const auto& c=src.info;
                const auto center=meshes.ranges.at(c.mesh).bounds;
                auto lower=XMVectorReplicate(FLT_MAX),upper=XMVectorNegate(lower);
                XMFLOAT4 box{0,0,0,1};
                for(const auto& vertex:src.vertices){
                    const auto& v=vertex.position;
                    lower=XMVectorMin(lower,XMLoadFloat3(&v));upper=XMVectorMax(upper,XMLoadFloat3(&v));
                    box.x=std::max(box.x,std::abs(v.x-center.x));box.y=std::max(box.y,std::abs(v.y-center.y));
                    box.z=std::max(box.z,std::abs(v.z-center.z));
                }
                auto half=XMVectorScale(XMVectorSubtract(upper,lower),.5f);
                XMFLOAT4 sphere;XMStoreFloat4(&sphere,XMVectorSetW(XMVectorAdd(lower,half),XMVectorGetX(XMVector3Length(half))));
                sources.push_back({{c.sourceFirstVertex,c.sourceFirstIndex,c.vertexCount,c.indexCount/3},
                    sphere,box,center,{c.id,c.mesh,c.material,0}});
                templates.push_back(Api::TriangleArgs(c,0,address(pack.source)+UINT64(c.sourceFirstVertex)*sizeof(Vertex),
                    address(pack.source)+pages.SourceIndexOffset()+UINT64(c.sourceFirstIndex)*4));
                if(const auto* omm=FindFoliageOmm(c.mesh)){
                    if(c.opaque||omm->material!=c.material)Fail("MG2 OMM source identity");
                    offsets.emplace_back(i,opacity.size());
                    for(uint32_t j=0;j<c.indexCount;j+=3)
                        opacity.push_back(omm->Index(src.vertices[src.indices[j]],src.vertices[src.indices[j+1]],src.vertices[src.indices[j+2]]));
                }
            }
            if(!opacity.empty()){
                pack.omm=upload(opacity);
                for(auto [i,off]:offsets){
                    const auto& omm=*FindFoliageOmm(sources[i].identity[1]);
                    Api::AttachOmm(templates[i],address(omm.nativeArray),omm.nvapiArray?address(omm.nvapiArray):0,address(pack.omm)+off*4);
                }
            }
            pack.catalog=upload(sources);pack.templates=upload(templates);
            forestStatus.immutableGeometryBytes=bytes;
            forestStatus.geometryUploadBytes+=bytes;++forestStatus.immutableGeometryUploads;
        }
        const UINT64 nr=capacity.routes;
        if(7*nr>=ElementLimit)throw std::length_error("MG2 GPU route address space");
        const UINT64 clusterLimit=std::min<UINT64>({ElementLimit/2,ElementLimit*4/sizeof(Triangle),ElementLimit-7*nr});
        const auto& a=pack.coarse;const auto& d=pack.observed;
        const UINT64 nc=std::min<UINT64>(clusterLimit,Mg2Admitted(a.clusters,d.clusters,pack.clusters));
        const UINT64 ni=3*std::min<UINT64>(ElementLimit/3,Mg2Admitted(a.triangles,d.triangles,pack.triangles));
        const UINT64 nb=std::min<UINT64>(nr,Mg2Admitted(a.variants,d.variants,pack.maxVariants));
        const uint32_t nv=Mg2Admitted(a.vertices,d.vertices,pack.vertices);
        const uint32_t largest=uint32_t(std::min<UINT64>(nc,Mg2Admitted(a.maxClusters,d.maxClusters,pack.maxClusters)));
        if(!nc||!ni||!nb||!nv||!largest)Fail("MG2 empty physical admission");
        const UINT64 ncTable=std::bit_ceil(2*nc);
        bank.admitted={uint32_t(nc),nv,uint32_t(ni/3),uint32_t(nb),largest};
        bank.physicalLimit={uint32_t(std::min<UINT64>(clusterLimit,pack.clusters)),pack.vertices,
            uint32_t(std::min<UINT64>(ElementLimit/3,pack.triangles)),
            uint32_t(std::min<UINT64>(nr,pack.maxVariants)),
            uint32_t(std::min<UINT64>(clusterLimit,pack.maxClusters))};
        ClusterLimits limits{uint32_t(nc),uint32_t(nb),uint32_t(ni/3),nv,
            128,128,pack.maxBase,largest,uint32_t(nc),bool(pack.omm)};
        std::array<ClusterRequirements,2> sizes{};
        if(auto code=api.Prepare(device.Get(),list,limits,sizes)){
            forestStatus.buildCode=code;Fail("MG2 RTAS prebuild");
        }
        if(!sizes[0].result||!sizes[1].result)Fail("MG2 empty RTAS prebuild");
        bool cold=bank.cold||bank.rows!=nr;
        // Only this fence-retired bank is mutable. Release historical high
        // water when the scene's required capacity has materially decreased.
        const auto resizeBank=[&](const ComPtr<ID3D12Resource>& b,UINT64 bytes){
            return !b||b->GetDesc().Width<bytes||
                b->GetDesc().Width/2>bytes;
        };
        auto storage=[&](ComPtr<ID3D12Resource>& b,UINT64 bytes){
            if(resizeBank(b,bytes)){
                b=makeBuffer(bytes,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,AsState);cold=true;
            }
        };
        storage(bank.clas,sizes[0].result);storage(bank.blas,sizes[1].result);
        const auto workspace=[&](ComPtr<ID3D12Resource>& b,UINT64 bytes){
            if(resizeBank(b,bytes))b=makeBuffer(bytes,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COMMON);
        };
        workspace(pack.scratch,std::max<UINT64>({256,sizes[0].scratch,sizes[1].scratch}));
        workspace(pack.clasVA,nc*8);workspace(pack.blasVA,nb*8);
        auto& out=bank.outputs;
        const UINT64 lengths[]={64,(hashCapacity+1)*16,nr*40,nc*16,nc*16,nr*16,ni*4,nr*4,
            nc*16,ncTable*4,nc*sizeof(Triangle),nb*16,nc*8,nr*(pack.telemetry?16:8),(7*nr+nc)*4,12};
        // A candidate always has room to retain the last valid published
        // views. It only allocates NEW AS storage for current admitted demand.
        bank.fallbackOwner=prior?(prior->fallbackOwner?prior->fallbackOwner:prior):nullptr;
        bank.fallbackCopyBytes=prior?prior->activeCopyBytes:std::array<UINT64,8>{};
        bank.activeCopyBytes={};
        for(uint32_t i=0;i<16;++i){
            if(i<=7||i==13){
                UINT64 bytes=lengths[i];
                for(size_t j=0;j<std::size(Mg2CopySlots);++j)if(Mg2CopySlots[j]==i){
                    bytes=std::max(bytes,bank.fallbackCopyBytes[j]);bank.activeCopyBytes[j]=bytes;
                }
                if(resizeBank(out[i],bytes)){
                    out[i]=makeBuffer(bytes,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COMMON);
                    cold=true;
                }
            }else{workspace(pack.temporary[i],lengths[i]);out[i]=pack.temporary[i];}
        }
        bank.rows=capacity.routes;bank.pages=pack.pages;
        bank.routeCapacity=std::max(bank.rows,priorVariants);
        bank.bytes=uint32_t(std::min<UINT64>(UINT32_MAX,std::accumulate(std::begin(lengths),std::end(lengths),UINT64(0))));
        if(cold){
            auto view=[&](uint32_t slot,const auto& buffer,UINT64 count,uint32_t stride,UINT64 first=0){
                bank.views[slot]=Srv(buffer.Get(),uint32_t(count),stride,bank.views[slot],first);
            };
            using G=ForestGeneration;
            view(G::Routes,out[1],out[1]->GetDesc().Width/16,16);view(G::Ranges,out[2],out[2]->GetDesc().Width/40,40);
            view(G::Meshlets,out[3],out[3]->GetDesc().Width/16,16);view(G::Bounds,out[4],out[4]->GetDesc().Width/16,16);
            view(G::CameraBoxes,out[5],out[5]->GetDesc().Width/16,16);view(G::Indices,out[6],out[6]->GetDesc().Width/4,4);
            view(G::Addresses,out[13],out[13]->GetDesc().Width/8,8);
            view(G::Vertices,pack.source,pages.VertexCount(),sizeof(Vertex));
            for(auto i:{G::Triangles,G::Remap})view(i,pack.source,pages.IndexCount(),4,pages.SourceIndexOffset()/4);
        }
        for(auto& b:{pack.scratch,pack.clasVA,pack.blasVA,forestSelectRegistry,forestSelectInput,
            forestSelectDispatch,forestSelectHash,forestSelectOutput,forestSelectScratch})uploads.push_back(b);
        if(prior)for(auto slot:Mg2CopySlots)uploads.push_back(prior->outputs[slot]);
        list->SetComputeRootSignature(pack.root.Get());
        const UINT64 t[]{address(forestSelectOutput),registryAddress,address(pack.catalog),
            address(pack.source)+pages.SourceIndexOffset(),address(pack.templates),address(pageBuffer),
            address(pack.clasVA),address(pack.blasVA)};
        for(UINT i=0;i<8;++i)list->SetComputeRootShaderResourceView(i,t[i]);
        for(UINT i=0;i<16;++i)list->SetComputeRootUnorderedAccessView(i+8,address(out[i]));
        const UINT64 refs=address(out[12]);
        const UINT constants[]{capacity.routes,UINT(hashCapacity-1),UINT(ncTable-1),UINT(nc),UINT(ni),
            UINT(sizeof(Triangle)/4),work.backend==Mg2RayBackend::Nvapi?0u:8u,UINT(cold),
            UINT(refs),UINT(refs>>32),pack.maxBase,UINT(nb),nv,largest};
        list->SetComputeRoot32BitConstants(24,14,constants,0);
        const auto run=[&](int index,UINT64 n){
            auto groups=UINT((n+63)/64);
            dispatch(pack.pso[index].Get(),std::min(groups,65535u),(groups+65534)/65535);uav(list);
        };
        run(0,std::max(hashCapacity,ncTable));
        const auto groups=UINT((nr+63)/64);
        bank.graph=pack.graph.Run(list,std::min(groups,65535u),(groups+65534)/65535);
        if(!bank.graph)run(1,nr);else uav(list);
        run(2,hashCapacity);run(3,nr);
        Transition(list,out[15].Get(),UavState,D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
        const auto byCluster=[&](int i){
            list->SetPipelineState(pack.pso[i].Get());
            list->ExecuteIndirect(dispatchIndirect.Get(),1,out[15].Get(),0,nullptr,0);uav(list);
        };
        byCluster(4);
        Transition(list,out[10].Get(),UavState,read);
        Transition(list,out[11].Get(),UavState,read);
        Transition(list,out[0].Get(),UavState,read);
        stamp(2);
        ClusterBuffers clas{address(bank.clas),address(pack.scratch),{address(pack.clasVA),8},
            {address(out[10]),sizeof(Triangle)},address(out[0])};
        if(auto code=api.Record(list,0,clas)){forestStatus.buildCode=code;Fail("MG2 indirect CLAS");}
        uav(list);stamp(3);
        Transition(list,pack.clasVA.Get(),UavState,read);
        Transition(list,out[0].Get(),read,UavState);
        byCluster(5);
        Transition(list,out[0].Get(),UavState,read);
        Transition(list,out[12].Get(),UavState,read);
        ClusterBuffers blas{address(bank.blas),address(pack.scratch),{address(pack.blasVA),8},
            {address(out[11]),16},address(out[0])+4};
        if(auto code=api.Record(list,1,blas)){forestStatus.buildCode=code;Fail("MG2 indirect BLAS");}
        uav(list);stamp(4);
        Transition(list,pack.blasVA.Get(),UavState,read);
        Transition(list,out[0].Get(),read,UavState);
        run(6,nr);
        if(pack.telemetry)run(7,nr);
        if(prior){
            // GPU-only conditional copy: zero dispatch on success. If the
            // candidate exceeds admission, all published views remain the
            // prior exact cut and its acceleration lease remains live.
            Transition(list,out[0].Get(),UavState,read);
            Transition(list,out[15].Get(),D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT,UavState);
            list->SetComputeRootSignature(pack.fallbackRoot.Get());
            UINT copyWords[8]{};
            for(UINT i=0;i<8;++i){
                const auto slot=Mg2CopySlots[i];
                list->SetComputeRootShaderResourceView(i,address(prior->outputs[slot]));
                list->SetComputeRootUnorderedAccessView(9+i,address(out[slot]));
                copyWords[i]=UINT(bank.fallbackCopyBytes[i]/4);
            }
            list->SetComputeRootShaderResourceView(8,address(out[0]));
            list->SetComputeRootUnorderedAccessView(17,address(out[15]));
            list->SetComputeRoot32BitConstants(18,8,copyWords,0);
            dispatch(pack.fallbackPso[0].Get(),1,1);uav(list);
            Transition(list,out[15].Get(),UavState,D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
            list->SetPipelineState(pack.fallbackPso[1].Get());
            list->ExecuteIndirect(dispatchIndirect.Get(),1,out[15].Get(),0,nullptr,0);uav(list);
            Transition(list,out[0].Get(),read,UavState);
        }
        for(UINT i:{1u,2u,3u,4u,5u,6u,7u})Transition(list,out[i].Get(),UavState,ShaderRead);
        Transition(list,out[13].Get(),UavState,ShaderRead|D3D12_RESOURCE_STATE_COPY_SOURCE);
        stamp(5);
        // Fixed-size asynchronous allocator feedback, not a selection
        // payload. It grows backing and releases fallback leases only.
        if(!bank.admission)bank.admission=Host(64,D3D12_HEAP_TYPE_READBACK);
        Transition(list,out[0].Get(),UavState,D3D12_RESOURCE_STATE_COPY_SOURCE);
        list->CopyBufferRegion(bank.admission.Get(),0,out[0].Get(),0,64);
        if(pack.telemetry){
            if(!bank.readback)bank.readback=Host(104,D3D12_HEAP_TYPE_READBACK);
            list->ResolveQueryData(forestBuildQueries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,6,bank.readback.Get(),0);
            list->CopyBufferRegion(bank.readback.Get(),48,out[0].Get(),0,56);
        }
        bank.upload=work.registryUploadBytes+forestSelectCamera->GetDesc().Width;
    };
#if OASIS_MG2_PREVIEW
    if(work.backend==Mg2RayBackend::DxrClusters){DxrClusterBatch api;build(api);}
    else
#endif
    {NvapiClusterBatch api;build(api);}
    if(pack.telemetry&&FAILED(forestBuildQueue.queue->GetClockCalibration(&bank.gpuOrigin,&bank.cpuOrigin)))bank.cpuOrigin=0;
    bank.submitTick=QpcCounter();
    commands.Submit(forestBuildQueue);
    bank.fence=forestBuildQueue.Signal();bank.cold=true;
    bank.admissionConsumed=false;bank.admissionOk=false;
    work.registryUploadValid=true;work.registryDirty.clear();
    forestSelectPages=std::move(pageBuffer);forestSelectClusters=std::move(clusterBuffer);
    forestSelectStructural=std::move(structuralBuffer);forestSelectNodes=std::move(nodeBuffer);
}
}

#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <cstddef>
#include <cstdio>
#include <span>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;

// One program per producer queue. Its entry grid covers the immutable input
// domain (groups or registry rows). Variable output sizes never cross to CPU.
struct RefinementGraph {
    Microsoft::WRL::ComPtr<ID3D12StateObject> state;
    Microsoft::WRL::ComPtr<ID3D12Resource> backing;
    D3D12_PROGRAM_IDENTIFIER program{};
    UINT64 bytes{};
    bool initialized{};

    void Create(ID3D12Device5* device,ID3D12RootSignature* root,
                std::span<const std::byte> library,const char* label){
        D3D12_FEATURE_DATA_D3D12_OPTIONS21 opts{};
        if(FAILED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS21,&opts,sizeof(opts)))||
           opts.WorkGraphsTier<D3D12_WORK_GRAPHS_TIER_1_0)return;
        D3D12_DXIL_LIBRARY_DESC dxil{{library.data(),library.size()},0,nullptr};
        D3D12_WORK_GRAPH_DESC graph{L"Refinement",D3D12_WORK_GRAPH_FLAG_INCLUDE_ALL_AVAILABLE_NODES};
        D3D12_STATE_SUBOBJECT objects[]={{D3D12_STATE_SUBOBJECT_TYPE_GLOBAL_ROOT_SIGNATURE,&root},
            {D3D12_STATE_SUBOBJECT_TYPE_DXIL_LIBRARY,&dxil},{D3D12_STATE_SUBOBJECT_TYPE_WORK_GRAPH,&graph}};
        D3D12_STATE_OBJECT_DESC desc{D3D12_STATE_OBJECT_TYPE_EXECUTABLE,3,objects};
        Microsoft::WRL::ComPtr<ID3D12StateObject> candidate;
        Microsoft::WRL::ComPtr<ID3D12StateObjectProperties1> properties;
        Microsoft::WRL::ComPtr<ID3D12WorkGraphProperties> graphs;
        HRESULT hr=device->CreateStateObject(&desc,IID_PPV_ARGS(&candidate));
        if(SUCCEEDED(hr))hr=candidate.As(&properties);
        if(SUCCEEDED(hr))hr=candidate.As(&graphs);
        D3D12_WORK_GRAPH_MEMORY_REQUIREMENTS size{};
        if(SUCCEEDED(hr)){
            auto index=graphs->GetWorkGraphIndex(graph.ProgramName);
            if(index==UINT_MAX||graphs->GetNumEntrypoints(index)!=1||
               graphs->GetEntrypointRecordSizeInBytes(index,0)!=12)hr=E_INVALIDARG;
            else{
                program=properties->GetProgramIdentifier(graph.ProgramName);
                graphs->GetWorkGraphMemoryRequirements(index,&size);
                bytes=size.MaxSizeInBytes;
                if(bytes){
                    D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;
                    heap.CreationNodeMask=heap.VisibleNodeMask=1;
                    D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
                    d.Width=bytes;d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
                    d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
                    hr=device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,
                        D3D12_RESOURCE_STATE_UNORDERED_ACCESS,nullptr,IID_PPV_ARGS(&backing));
                }
            }
        }
        if(SUCCEEDED(hr))state=std::move(candidate);
        char line[240];
        std::snprintf(line,sizeof(line),"mg2_graph program=%s lib=6.8 create=0x%08lx backing_min=%llu backing_max=%llu granularity=%u\r\n",
            label,(unsigned long)hr,size.MinSizeInBytes,size.MaxSizeInBytes,size.SizeGranularityInBytes);
        DiagnosticLine(line);
    }
    bool Run(ID3D12GraphicsCommandList4* list,UINT x,UINT y=1){
        if(!state)return false;
        Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList10> commands;
        if(FAILED(list->QueryInterface(IID_PPV_ARGS(&commands))))return false;
        D3D12_SET_PROGRAM_DESC set{};set.Type=D3D12_PROGRAM_TYPE_WORK_GRAPH;
        set.WorkGraph.ProgramIdentifier=program;
        set.WorkGraph.Flags=initialized?D3D12_SET_WORK_GRAPH_FLAG_NONE:D3D12_SET_WORK_GRAPH_FLAG_INITIALIZE;
        set.WorkGraph.BackingMemory={backing?backing->GetGPUVirtualAddress():0,bytes};
        commands->SetProgram(&set);
        const UINT grid[]{x,y,1};
        D3D12_DISPATCH_GRAPH_DESC dispatch{};dispatch.Mode=D3D12_DISPATCH_MODE_NODE_CPU_INPUT;
        dispatch.NodeCPUInput={0,1,grid,sizeof(grid)};
        commands->DispatchGraph(&dispatch);
        initialized=true;
        return true;
    }
};
}

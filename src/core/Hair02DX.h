#pragma once
#include "GarmentData.h"
#include "LaraTelemetry.h"
#include <filesystem>
#include <functional>
#include <thread>
#include <objbase.h>
#include <shellapi.h>
#include <cstdio>
#include <numeric>
#include <bit>
namespace OASIS {
struct Hair02DX {
    using BufferPtr=Microsoft::WRL::ComPtr<ID3D12Resource>;
    using Pipe=Microsoft::WRL::ComPtr<ID3D12PipelineState>;
    struct FrameData {
        XMFLOAT4X4 vp[4],glove[2];
        XMFLOAT4 eye[4],translation,extent;
        XMUINT4 first,config,counts,landmarks;
        XMFLOAT4 physics,padBounds,ground;
        XMUINT4 fabric,bases,clothTree;
        XMFLOAT4 tensor,bottomTensor,control;
        float failure[2],hairLengthRatio,chestOmega;
        unsigned tissueCount,siteCount;
        float chestDecay,padding;
    };
    static_assert(sizeof(FrameData)==720);
    struct Stats {bool valid=false;unsigned level{},weather{},length{};unsigned look{};};
    static constexpr unsigned points=Hair02::Scalp::pointsPerGuide,eventCount=16,stampCount=12;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> signature;
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> timestamps;
    UINT64 freq=0;
    Pipe faces,parents,solve,draw,predict,dress,textile,contact,pairs,apply,normals,fibres,project;
    BufferPtr cloth,reactions,body,patches,counts,hitsByGuide,drawList;
    Microsoft::WRL::ComPtr<ID3D12CommandSignature> drawCommand;
    Pipe cull,surface,envelope,lift,resolvePairs,balance,tangent,assemble,equilibrium;
    BufferPtr work,headMap,tissue,textileHits,tension,elasticNodes,elasticBlocks,elasticEdges;
    Pipe foldState,separate,trialCloth,candidateCloth,strap,limits,gather,yarn;
    Pipe chestMotion,finishHair;
    BufferPtr fibreSteps;
    unsigned tissueCount=0,candidateWords=0;
    bool initializedHair=false;
    float appliedLength=1;
    struct Garment {BufferPtr pattern,rows,batches,adjacency,tri;unsigned tiles{},joins{},graph{},nodes{},islands{},elements{},draws{},limits{},straps{},stripCount{};};
    std::array<Garment,std::size(Hair02::looks)> kit;
    unsigned previousLook=0,previousPose=~0u;
    std::vector<BufferPtr> destinations;
    bool pending=true;
    BufferPtr vertexBuffer,source,tree,triangles,motion,rootBuffer,guideBuffer,contacts;
    std::array<BufferPtr,3> uniforms,times;
    std::array<Stats,3> samples{};
    using Recording=Hair02::LaraTelemetry;
    std::array<Recording::Bands,std::size(Hair02::looks)> bands;
    struct Observers {
        Pipe guide,fabric,reduce,finish,predict,contact,candidate,yarn;
    };
    std::function<std::shared_ptr<Observers>()> makeObservers;
    std::shared_ptr<Observers> observers;
    struct CaptureSlot {
        BufferPtr readback,scratch;
        std::shared_ptr<Observers> pipelines;
        std::shared_ptr<Recording> session;
        Recording::Frame frame;
    };
    std::array<CaptureSlot,3> capture;
    std::shared_ptr<Recording> recording=std::make_shared<Recording>();
    std::filesystem::path outputDir;
    Microsoft::WRL::ComPtr<ID3D12Device10> captureDevice;
    unsigned edges=0;
    bool timed(unsigned slot)const{return timestamps&&(log||capture[slot].session);}
    std::vector<BufferPtr> staging;
    unsigned uploadSlot=0,leafCount=0,numTriangles=0,previousParts=0;
    Hair02::FrameClock frameClock;
    FILE* log=nullptr;
    ~Hair02DX(){if(log)std::fclose(log);}
    std::shared_ptr<Hair02::Layout> layout;
    static void check(HRESULT hr,const char* label){
        if(FAILED(hr))Fail(label);
    }
    static BufferPtr buffer(ID3D12Device10* dev,UINT64 bytes,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state){
        D3D12_HEAP_PROPERTIES heap{};heap.Type=type;heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width=bytes;d.Height=d.DepthOrArraySize=d.MipLevels=1;d.SampleDesc.Count=1;
        d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if(state==D3D12_RESOURCE_STATE_UNORDERED_ACCESS)d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        BufferPtr b;
        check(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&b)),"Hair02 buffer");
        return b;
    }
    static void copy(ID3D12Resource* b,const void* src,size_t bytes){
        void* p=nullptr;D3D12_RANGE empty{0,0};
        check(b->Map(0,&empty,&p),"Hair02 upload");
        std::memcpy(p,src,bytes);b->Unmap(0,nullptr);
    }
    static void transition(ID3D12GraphicsCommandList7* l,ID3D12Resource* b,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to){
        D3D12_RESOURCE_BARRIER bar{};bar.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        bar.Transition={b,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,from,to};l->ResourceBarrier(1,&bar);
    }
    static void order(ID3D12GraphicsCommandList7* l,ID3D12Resource* b){
        D3D12_RESOURCE_BARRIER bar{};bar.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
        bar.UAV.pResource=b;l->ResourceBarrier(1,&bar);
    }
    template<class T> BufferPtr immutable(ID3D12Device10* d,const std::vector<T>& a){
        const auto n=sizeof(T)*a.size();
        auto u=buffer(d,n,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);
        copy(u.Get(),a.data(),n);staging.push_back(u);
        auto dst=buffer(d,n,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST);
        destinations.push_back(dst);
        return dst;
    }
    template<class Load>
    void init(ID3D12Device10* dev,ID3D12CommandQueue* q,
              Load load,UINT views,UINT msaa,unsigned slot){
        layout=Hair02::model;uploadSlot=slot;
        wchar_t path[32768];auto len=GetEnvironmentVariableW(L"OASIS_SOCIAL_GPU_LOG",path,32768);
        captureDevice=dev;
        if(len&&len<32768){
            _wfopen_s(&log,path,L"ab");
            outputDir=std::filesystem::path(path).parent_path();
        }else outputDir=std::filesystem::temp_directory_path();
        if(log){
            auto& h=layout->hair;
            std::fprintf(log,"Hair02 Lara17 regions_cm2=%.6f,%.6f,%.6f,%.6f guides=%zu points=%u gloves=%zu,%zu\r\n",
                h.area[0],h.area[1],h.area[2],h.area[3],h.guides.size(),points,
                Hair02::gloves[0].triangles.size(),Hair02::gloves[1].triangles.size());
            std::fflush(log);
        }
        D3D12_ROOT_PARAMETER params[32]{};
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;
        for(UINT i=1;i<=13;i++){
            params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
            params[i].Descriptor.ShaderRegister=i-1;
        }
        for(UINT i=14;i<=22;i++){
            params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
            params[i].Descriptor.ShaderRegister=i-14;
        }
        params[23].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[23].Constants={1,0,2};
        params[24].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
        params[24].Descriptor.ShaderRegister=9;
        params[25].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
        params[25].Descriptor.ShaderRegister=13;
        params[26].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
        params[26].Descriptor.ShaderRegister=10;
        params[27].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
        params[27].Descriptor.ShaderRegister=14;
        params[28].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
        params[28].Descriptor.ShaderRegister=15;
        for(UINT i=29;i<=31;i++){
            params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
            params[i].Descriptor.ShaderRegister=11+i-29;
        }
        D3D12_ROOT_SIGNATURE_DESC desc{UINT(std::size(params)),params,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> blob;
        check(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr),"Hair02 signature");
        check(dev->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&signature)),"Hair02 root");
        auto kernel=[&](const wchar_t* id,Pipe& pipeline){
            auto code=load(id);
            D3D12_COMPUTE_PIPELINE_STATE_DESC d{};d.pRootSignature=signature.Get();
            d.CS={code.data(),code.size()};
            check(dev->CreateComputePipelineState(&d,IID_PPV_ARGS(&pipeline)),"Hair02 compute");
        };
        // Load only for a live Y session. Slots retain the PSOs until their
        // fence retires, even when the user immediately starts another take.
        makeObservers=[this,load]{
            auto result=std::make_shared<Observers>();
            auto create=[&](const wchar_t* name,Pipe& pipeline){
                auto code=load(name);
                D3D12_COMPUTE_PIPELINE_STATE_DESC d{};d.pRootSignature=signature.Get();
                d.CS={code.data(),code.size()};
                check(captureDevice->CreateComputePipelineState(&d,IID_PPV_ARGS(&pipeline)),"Lara Y compute");
            };
            create(L"TraceGuide",result->guide);create(L"TraceCloth",result->fabric);
            create(L"TraceReduce",result->reduce);create(L"RecordHairFinish",result->finish);
            create(L"RecordTextile",result->predict);
            create(L"RecordTextileContact",result->contact);
            create(L"RecordTextileCandidate",result->candidate);create(L"RecordTextileYarn",result->yarn);
            return result;
        };
        D3D12_INDIRECT_ARGUMENT_DESC argument{};
        argument.Type=D3D12_INDIRECT_ARGUMENT_TYPE_DRAW;
        D3D12_COMMAND_SIGNATURE_DESC command{sizeof(D3D12_DRAW_ARGUMENTS),1,&argument,0};
        check(dev->CreateCommandSignature(&command,nullptr,IID_PPV_ARGS(&drawCommand)),"Hair02 indirect draw");
        kernel(L"HairFinish",finishHair);
        kernel(L"HairProject",project);kernel(L"HairCull",cull);kernel(L"TextileSurface",surface);
        kernel(L"HairFaces",faces);kernel(L"HairParents",parents);kernel(L"HairSolve",solve);kernel(L"FibreContacts",fibres);
        kernel(L"TextileEnvelope",envelope);kernel(L"TextileLift",lift);
        kernel(L"PredictSkin",predict);kernel(L"Dress",dress);kernel(L"Textile",textile);
        kernel(L"TextileContact",contact);kernel(L"TextilePairs",pairs);
        kernel(L"TextileResolve",resolvePairs);
        kernel(L"TextileFoldState",foldState);kernel(L"TextileSeparate",separate);
        kernel(L"TextileTrial",trialCloth);
        kernel(L"TextileBalance",balance);kernel(L"TextileTangent",tangent);
        kernel(L"TextileAssemble",assemble);kernel(L"TextileEquilibrium",equilibrium);
        kernel(L"TextileCandidate",candidateCloth);kernel(L"TextileStrap",strap);
        kernel(L"TextileLimits",limits);kernel(L"TextileGather",gather);kernel(L"TextileYarn",yarn);
        kernel(L"ApplyLoads",apply);kernel(L"TextileNormals",normals);
        auto vs=load(L"HairVS"),ps=load(L"HairPS");
        graphics_internal::PresentPipeline p{};
        p.root.data=signature.Get();p.vs.data={vs.data(),vs.size()};p.ps.data={ps.data(),ps.size()};
        p.mask.data=UINT_MAX;p.raster.data.FillMode=D3D12_FILL_MODE_SOLID;p.raster.data.CullMode=D3D12_CULL_MODE_NONE;
        p.raster.data.DepthClipEnable=TRUE;p.raster.data.MultisampleEnable=msaa>1;
        p.depth.data.DepthEnable=TRUE;p.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        p.depth.data.DepthFunc=D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        p.topology.data=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.formats.data.NumRenderTargets=1;p.formats.data.RTFormats[0]=DXGI_FORMAT_R16G16B16A16_FLOAT;
        p.depthFormat.data=DXGI_FORMAT_D32_FLOAT;p.samples.data={msaa,0};
        auto& b=p.blend.data.RenderTarget[0];b.BlendEnable=FALSE;
        b.SrcBlend=b.SrcBlendAlpha=D3D12_BLEND_ONE;
        b.DestBlend=b.DestBlendAlpha=D3D12_BLEND_ZERO;
        b.BlendOp=b.BlendOpAlpha=D3D12_BLEND_OP_ADD;b.LogicOp=D3D12_LOGIC_OP_NOOP;
        b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        D3D12_VIEW_INSTANCE_LOCATION eyes[4]{};
        for(UINT i=0;i<views;i++)eyes[i]={0,i};
        p.views.data={views,eyes,D3D12_VIEW_INSTANCING_FLAG_NONE};
        D3D12_PIPELINE_STATE_STREAM_DESC stream{sizeof p,&p};
        check(dev->CreatePipelineState(&stream,IID_PPV_ARGS(&draw)),"Hair02 stereo");
        auto items=layout->items;
        std::vector<XMFLOAT3> hands;
        for(auto& glove:Hair02::gloves){
            auto offset=unsigned(hands.size());
            for(auto v:glove.vertices)hands.push_back({float(v.x),float(v.y),float(v.z)});
            for(auto tri:glove.triangles){
                auto c=(glove.vertices[tri.a]+glove.vertices[tri.b]+glove.vertices[tri.c])*(1./3);
                tri.a+=offset;tri.b+=offset;tri.c+=offset;
                items.push_back({tri,c});
            }
        }
        if(hands.empty())hands.push_back({});
        auto ids=Hair02::sortedFaces(std::move(items));
        auto skin=Hair02::makePatches(*layout);
        auto sites=Hair02::makeChest(*layout,skin);
        if(!sites.empty()){
            tissueCount=unsigned(sites.size());
            tissue=immutable(dev,sites);
            kernel(L"ChestMotion",chestMotion);
        }
        patches=immutable(dev,skin);counts=immutable(dev,Hair02::populations(layout->hair));
        size_t particles=0,clothFaces=0;unsigned maxArcs=0;
        for(size_t i=0;i<kit.size();i++){
            auto& cut=layout->wardrobe.outfits[i];
            bands[i]=Recording::bands(cut); // before tile-local renumbering
            Hair02::FabricData data(cut);
            kit[i]={immutable(dev,cut.vertices),immutable(dev,data.rows),immutable(dev,data.batches),
                    immutable(dev,data.adjacent),immutable(dev,data.indices),data.tiles,data.joins,
                    data.graph,data.nodes,data.islands,data.elements,data.draws,
                    data.limits,data.straps,data.stripCount};
            maxArcs=std::max(maxArcs,data.arcs);
            particles=std::max(particles,cut.vertices.size());
            clothFaces=std::max(clothFaces,data.indices.size());
        }
        numTriangles=unsigned(ids.size());leafCount=std::bit_ceil(numTriangles);
        vertexBuffer=immutable(dev,hands);source=immutable(dev,ids);
        headMap=immutable(dev,layout->hair.headMap);
        rootBuffer=immutable(dev,layout->hair.roots);
        auto guides=layout->hair.guides;
        for(size_t i=0;i<guides.size();i++)guides[i].guide=std::bit_cast<unsigned>(layout->hair.reach[i]);
        guideBuffer=immutable(dev,guides);
        auto writable=[&](UINT64 bytes){return buffer(dev,bytes,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);};
        tree=writable(2ull*(leafCount+std::bit_ceil(clothFaces))*32);
        triangles=writable((numTriangles+clothFaces)*96ull);
        cloth=writable(particles*48);body=writable((skin.size()+2)*48); // two shared tissue states
        // Per textile vertex: impulse xyz, position repair xyz and contact count.
        reactions=writable((particles*7+skin.size()*3+clothFaces)*sizeof(UINT));
        // Cloth broad phase and fibre contacts have disjoint lifetimes.
        // The same scratch bytes serve both, with a UAV barrier before reuse.
        // DXC structured strides. Hit includes a one-based leaf and the
        // tangential error. Anchors persist only for a loaded material point.
        constexpr UINT64 hitStride=76,anchorStride=16,lambdaStride=20;
        constexpr UINT64 memoryStride=4*anchorStride;
        constexpr UINT64 fibreStride=memoryStride+2*12+16+4*lambdaStride;
        constexpr UINT64 supportStride=2*hitStride+7*12+2*4+memoryStride+3*lambdaStride;
        UINT64 hitBytes=(layout->hair.guides.size()*points*3+particles)*hitStride;
        fibreSteps=writable(layout->hair.guides.size()*points*fibreStride);
        hitsByGuide=writable(hitBytes);
        // ClothSupport includes the active directions and condensed node.
        // MembraneState contains the elastic multipliers and corner loads.
        textileHits=writable(particles*supportStride);
        tension=writable(clothFaces*40ull);
        // Shared by all outfits. ElasticNode, three ElasticBlocks per triangle
        // and one ElasticEdge per directed pair of connected nodes.
        elasticNodes=writable(particles*104ull);
        elasticBlocks=writable(clothFaces*3*16ull);
        elasticEdges=writable(std::max(1u,maxArcs)*8ull);
        candidateWords=unsigned(hitBytes/sizeof(UINT));
        drawList=writable(sizeof(D3D12_DRAW_ARGUMENTS)+layout->hair.roots.size()*sizeof(UINT));
        work=writable(12ull*std::max({particles,clothFaces,layout->hair.guides.size()*points}));
        motion=writable(layout->hair.guides.size()*points*48ull);
        contacts=writable(eventCount*sizeof(UINT));
        D3D12_QUERY_HEAP_DESC query{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,stampCount*3,0};
        if(SUCCEEDED(q->GetTimestampFrequency(&freq))&&freq)dev->CreateQueryHeap(&query,IID_PPV_ARGS(&timestamps));
        for(unsigned i=0;i<3;i++){
            uniforms[i]=buffer(dev,(sizeof(FrameData)+255)&~size_t(255),D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);
            if(timestamps)times[i]=buffer(dev,stampCount*sizeof(UINT64)+eventCount*sizeof(UINT),D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
        }
    }
    // Only the preparation thread owns session references. The last retired
    // slot hands a stopped recording to the writer, even if Y started another.
    void releaseCapture(std::shared_ptr<Recording>& owner){
        auto session=std::move(owner);
        if(!session||session.use_count()!=1)return;
        auto file=outputDir/(L"lara-telemetrie-"+std::to_wstring(GetCurrentProcessId())+
            L"-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(edges)+L".txt");
        std::thread([session=std::move(session),file]{
            std::ofstream out(file);
            if(out){session->write(out);out.close();}
            if(!out){
                OutputDebugStringW(L"Echec ecriture telemetrie Lara17\n");
                return;
            }
            HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
            ShellExecuteW(nullptr,L"open",file.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
            if(SUCCEEDED(init))CoUninitialize();
        }).detach();
    }
    void retireCapture(unsigned slot){
        auto& c=capture[slot];
        if(c.session){
            void* p=nullptr;
            D3D12_RANGE range{0,c.frame.bytes()},empty{0,0};
            check(c.readback->Map(0,&range,&p),"Lara telemetry");
            c.session->collect(c.frame,layout->sizes,p,c.frame.look?&bands[c.frame.look-1]:nullptr);
            c.readback->Unmap(0,&empty);
            releaseCapture(c.session);
            c.pipelines.reset();
        }
        // Even a Y edge on the very first frame must include the initial pose.
        if(!initializedHair)return;
        unsigned target=Hair02::telemetryEdges.load();
        while(edges!=target){
            ++edges;
            if(recording){releaseCapture(recording);observers.reset();}
            else recording=std::make_shared<Recording>();
        }
        if(!recording&&c.readback){c.readback.Reset();c.scratch.Reset();}
    }
    void startCapture(unsigned slot,const XRFrame& xr,const FrameData& data,unsigned look,unsigned pose){
        auto& c=capture[slot];
        auto& f=c.frame;
        f={};
        f.id=xr.input.frameId;f.time=xr.input.time;f.focused=xr.input.focused;
        f.headsetHz=xr.headsetTargetHz;
        f.stepMs=1000.*data.extent.z;
        f.dressing=data.clothTree.z!=0;
        f.hairReset=data.config.x!=0;
        f.pad={data.padBounds.x,data.padBounds.y,data.padBounds.z,data.padBounds.w};
        f.floor={data.ground.x,data.ground.y,data.ground.z,data.ground.w};
        auto xyz=[](const auto& p){return Recording::XYZ{p.x,p.y,p.z};};
        f.head=xyz(xr.input.head.p);f.origin=xyz(data.translation);
        for(unsigned i=0;i<2;i++)if(xr.glovePoses[i]){
            f.tracked[i]=true;f.hands[i]=xyz(xr.glovePoses[i]->p);
        }
        f.look=look;f.pose=pose;f.style=samples[slot].length;f.weather=samples[slot].weather;
        f.steps=unsigned(data.extent.z>0&&data.fabric.y!=0);
        f.skin=data.bases.w;f.hair=data.counts.z*points;
        f.cloth=data.fabric.y;f.split=data.fabric.z;
        if(!observers)observers=makeObservers();
        c.pipelines=observers;
        f.trace.groups=look?kit[look-1].tiles+kit[look-1].joins+2:0;
        f.trace.seams=look&&kit[look-1].joins;
        f.trace.resize=data.hairLengthRatio!=1;
        f.trace.jump=data.clothTree.w!=0;
        auto bytes=f.trace.scratchBytes(f.cloth,data.clothTree.y);
        if(!c.scratch||c.scratch->GetDesc().Width<bytes)
            c.scratch=buffer(captureDevice.Get(),bytes,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        if(!c.readback||c.readback->GetDesc().Width<f.bytes())
            c.readback=buffer(captureDevice.Get(),f.bytes(),D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
        c.session=recording;
    }
    void copyCapture(ID3D12GraphicsCommandList7* l,unsigned slot){
        auto& c=capture[slot];
        UINT64 offset=0;
        auto append=[&](ID3D12Resource* b,unsigned count){
            if(!count)return;
            UINT64 bytes=count*Recording::stride;
            transition(l,b,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
            l->CopyBufferRegion(c.readback.Get(),offset,b,0,bytes);
            transition(l,b,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            offset+=bytes;
        };
        append(body.Get(),c.frame.skin);
        append(motion.Get(),c.frame.hair);
        append(cloth.Get(),c.frame.cloth);
        auto& trace=c.frame.trace;
        auto b=c.scratch.Get();
        transition(l,b,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
        l->CopyBufferRegion(c.readback.Get(),offset,b,0,trace.guideSize);
        if(trace.groups){
            auto end=trace.scratchBytes(c.frame.cloth,current.clothTree.y);
            l->CopyBufferRegion(c.readback.Get(),offset+trace.guideSize,b,end-trace.summarySize(),trace.summarySize());
        }
        transition(l,b,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    }
    void report(unsigned slot){
        auto s=samples[slot];if(!s.valid||!timed(slot))return;
        UINT64 tick[stampCount];void* mapped=nullptr;
        UINT hits[eventCount];
        D3D12_RANGE range{0,sizeof tick+sizeof hits},empty{0,0};
        check(times[slot]->Map(0,&range,&mapped),"Hair02 timestamps");
        std::memcpy(tick,mapped,sizeof tick);
        std::memcpy(hits,static_cast<char*>(mapped)+sizeof tick,sizeof hits);
        times[slot]->Unmap(0,&empty);
        double k=1000./double(freq);
        double balanceMs=(tick[7]-tick[6])*k;
        double clothMs=((tick[2]-tick[1])+(tick[4]-tick[3]))*k+balanceMs;
        if(capture[slot].session){
            auto& f=capture[slot].frame;
            f.timed=true;
            f.surfaceMs=(tick[1]-tick[0])*k;
            f.clothMs=clothMs;
            f.hairMs=((tick[3]-tick[2])+(tick[6]-tick[4]))*k;
            f.balanceMs=balanceMs;
            f.finishMs=(tick[8]-tick[7])*k;
            f.drawMs=(tick[10]-tick[9])*k;
            f.copyMs=(tick[11]-tick[8])*k;
            f.hairCloth=hits[8];f.clothHand=hits[10];f.pairs=hits[11];f.repaired=hits[15];
        }
        if(log){
            auto& c=layout->hair.counts[s.level];
            std::fprintf(log,"xpbd level=%u roots=%u guides=%zu nodes=%u style=%u weather=%u outfit=%s triangles=%u broken=%u drawn=%u skin=%u glove=%u cloth=%u stick=%u slip=%u floor=%u textile_skin=%u textile_hand=%u textile_pair=%u max_err_before_mm=%.6f max_err_after_mm=%.6f max_tip_step_mm=%.6f surface_ms=%.4f cloth_gpu_ms=%.4f contacts_ms=%.4f solve_ms=%.4f projection_ms=%.4f finish_ms=%.4f repaired=%u draw_ms=%.4f total_ms=%.4f\r\n",
                s.level,c[0]+c[1]+c[2]+c[3],layout->hair.guides.size(),points,s.length,s.weather,s.look?Hair02::looks[s.look-1].id:"none",
                hits[12],hits[13],hits[14],
                hits[0],hits[1],hits[8],hits[2],hits[3],hits[4],hits[9],hits[10],hits[11],
                1000.*std::bit_cast<float>(hits[5]),1000.*std::bit_cast<float>(hits[6]),1000.*std::bit_cast<float>(hits[7]),
                (tick[1]-tick[0])*k,clothMs,(tick[3]-tick[2])*k,(tick[5]-tick[4])*k,
                (tick[6]-tick[5])*k,(tick[8]-tick[7])*k,hits[15],(tick[10]-tick[9])*k,
                ((tick[8]-tick[0])+(tick[10]-tick[9]))*k);
        }
    }
    // Prepared before parallel command recording. The two passes execute in
    // order on the direct queue, even when different frame slots are in flight.
    template<class Frame>
    bool prepare(Frame& f,const MeshData& meshes,const XRFrame& xr,unsigned slot){
        FrameData data{};
        unsigned parts=0,look=0,pose=0;
        auto& regions=layout->body;
        for(unsigned i=0;i<f.dynamicCount;i++){
            auto& o=f.objects[i];
            for(unsigned k=0;k<kit.size();k++){
                const auto& piece=layout->wardrobe.outfits[k];
                if(o.mesh==piece.mesh){
                    look=k+1;parts|=1u<<5;
                    // One textile step spans the active frame, including its contact sweep.
                    auto vertices=unsigned(piece.vertices.size());
                    data.fabric={meshes.ranges[o.mesh].firstVertex,vertices,piece.split,candidateWords/vertices};
                    auto faces=unsigned(piece.indices.size()/3);
                    data.clothTree={std::bit_ceil(faces),faces,0,0};
                }
            }
            for(unsigned k=0;k<3;k++)if(o.mesh>=regions[k].mesh&&o.mesh-regions[k].mesh<regions[k].variants){
                if(k==0){auto v=o.positionRadius;data.translation={v.x,v.y,v.z,0};data.first.x=meshes.ranges[o.mesh].firstVertex;}
                if(k==1){data.first.y=meshes.ranges[o.mesh].firstVertex;pose=o.mesh-regions[k].mesh;}
                if(k==2)data.first.z=meshes.ranges[o.mesh].firstVertex;
                parts|=1u<<k;
            }
        }
        // Only the scalp mesh owns roots. Missing face/pose geometry must
        // neither suppress the whole groom nor reuse a stale collider.
        report(slot);retireCapture(slot);samples[slot]={};
        if((parts&7u)!=7u){frameClock.previous.reset();previousLook=0;return false;}
        if(!pending&&slot==uploadSlot){staging.clear();destinations.clear();}
        auto& n=layout->sizes;
        data.bases={0,n[0],n[0]+n[1],n[0]+n[1]+n[2]};
        if(look){
            auto& cloths=layout->wardrobe.outfits[look-1].swatch;
            std::memcpy(&data.tensor,cloths[0].tensor,sizeof data.tensor);
            std::memcpy(&data.bottomTensor,cloths[1].tensor,sizeof data.bottomTensor);
            data.failure[0]=cloths[0].breakWork;data.failure[1]=cloths[1].breakWork;
        }
        auto& c=*f.constants;
        std::memcpy(data.vp,c.vp,xr.viewCount*sizeof(XMFLOAT4X4));
        std::memcpy(data.eye,c.eye,xr.viewCount*sizeof(XMFLOAT4));
        data.control={xr.glovePressure[0],xr.glovePressure[1],float(xr.viewCount),look?layout->wardrobe.outfits[look-1].tapeModulus:0.f};
        for(unsigned i=0;i<2;i++)if(xr.input.focused&&xr.glovePoses[i]&&xr.glovePressure[i]>0){
            parts|=1u<<(3+i);
            auto u=xr.input.sceneUnitsPerMeter;
            XMStoreFloat4x4(&data.glove[i],XMMatrixScaling(u,u,u)*Matrix(*xr.glovePoses[i]));
        }
        const unsigned level=Hair02::density.load(),style=Hair02::lengthMode.load();
        const unsigned weather=unsigned(Hair02::wind.load())+2u*unsigned(Hair02::rain.load());
        const bool firstSample=!frameClock.previous;
        const double dt=frameClock.advance(xr.input.frameId,xr.fixedStepSeconds());
        // A different leg sample, an outfit switch or a missing frame must
        // never comb the entire groom back to its initial shape.
        bool explicitReset=Hair02::reset.exchange(false);
        bool jump=explicitReset||firstSample||pose!=previousPose;
        bool restart=explicitReset||!initializedHair;
        initializedHair=true;
        data.clothTree.w=unsigned(jump);
        data.clothTree.z=unsigned(jump||look!=previousLook);
        previousPose=pose;previousLook=look;
        const auto& pad=Hair02::pad;
        const auto& street=Hair02::street;
        data.padBounds={pad.x,pad.z,pad.width*.5f,pad.depth*.5f};
        data.ground={pad.y+pad.height*.5f,street.y+street.height*.5f,street.width*.5f,street.depth*.5f};
        data.extent={float(c.dimensions.x),float(c.dimensions.y),float(dt),float(layout->hair.rim[0].y)};
        data.first.w=parts;
        data.config={unsigned(restart),previousParts,1u<<(29u+level),weather};
        data.counts={leafCount,numTriangles,unsigned(layout->hair.guides.size()),unsigned(layout->hair.roots.size())};
        auto& hair=layout->hair;
        data.landmarks={hair.left,hair.right,hair.front,hair.rear};
        const float span=float(layout->hair.rim[0].y-layout->hair.tip);
        const float crown=float(layout->hair.rim[Hair02::Scalp::ring/2].y-layout->hair.tip);
        data.translation.w=std::sqrt(2.f*9.81f*crown);
        data.physics={style==0?1.f-span/crown:style==2?1.f+span/crown:1.f,9.81f,1300.f,4.0e9f};
        // A length change only resamples hair.
        if(!restart&&dt==0)data.physics.x=appliedLength;
        data.hairLengthRatio=restart?1.f:data.physics.x/appliedLength;
        data.chestOmega=layout->chestOmega;
        data.chestDecay=std::exp(-data.chestOmega*data.extent.z);
        data.tissueCount=tissueCount;
        data.siteCount=tissueCount;
        appliedLength=data.physics.x;
        previousParts=parts;
        copy(uniforms[slot].Get(),&data,sizeof data);
        samples[slot]={true,level,weather,style,look};
        if(recording)startCapture(slot,xr,data,look,pose);
        current=data;
        return true;
    }
    FrameData current{};
    void stamp(ID3D12GraphicsCommandList7* l,unsigned slot,unsigned index)const{
        if(timed(slot))l->EndQuery(timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,stampCount*slot+index);
    }
    static UINT64 addr(const BufferPtr& u){return u->GetGPUVirtualAddress();}
    void simulate(ID3D12GraphicsCommandList7* l,ID3D12Resource* vertices,unsigned slot){
        if(capture[slot].session)simulateFrame<true>(l,vertices,slot);
        else simulateFrame<false>(l,vertices,slot);
    }
    // Compile the observer code out of normal command recording entirely.
    template<bool Y>
    void simulateFrame(ID3D12GraphicsCommandList7* l,ID3D12Resource* vertices,unsigned slot){
        using namespace Hair02::YTrace;
        if(pending){
            for(size_t i=0;i<staging.size();i++){
                auto b=destinations[i].Get();
                l->CopyBufferRegion(b,0,staging[i].Get(),0,b->GetDesc().Width);
                transition(l,b,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            }
        }
        auto& data=current;
        auto look=samples[slot].look;
        auto& garment=kit[look?look-1:0];
        l->SetComputeRootSignature(signature.Get());
        l->SetComputeRootConstantBufferView(0,addr(uniforms[slot]));
        // Borrow resources by reference. WRL's operator& prepares an output
        // parameter and can release the resource before we read its address.
        auto bindSrv=[&](UINT reg,const BufferPtr& resource){
            l->SetComputeRootShaderResourceView(1+reg,addr(resource));
        };
        // t0 and t5 are vertex shader inputs. Motion is a UAV here.
        l->SetComputeRootShaderResourceView(27,addr(headMap));
        bindSrv(1,vertexBuffer);
        bindSrv(2,source);
        bindSrv(3,guideBuffer);
        bindSrv(4,rootBuffer);
        bindSrv(6,garment.pattern);
        bindSrv(7,garment.rows);
        bindSrv(8,garment.batches);
        bindSrv(9,patches);
        bindSrv(10,garment.adjacency);
        bindSrv(11,counts);
        bindSrv(12,garment.tri);
        ID3D12Resource* uavs[]={tree.Get(),triangles.Get(),motion.Get(),contacts.Get(),vertices,cloth.Get(),reactions.Get(),body.Get(),hitsByGuide.Get()};
        for(UINT i=0;i<std::size(uavs);i++)l->SetComputeRootUnorderedAccessView(14+i,uavs[i]->GetGPUVirtualAddress());
        l->SetComputeRootUnorderedAccessView(24,addr(drawList));
        l->SetComputeRootUnorderedAccessView(26,addr(work));
        l->SetComputeRootUnorderedAccessView(29,addr(hitsByGuide));
        l->SetComputeRootUnorderedAccessView(30,addr(textileHits));
        l->SetComputeRootUnorderedAccessView(31,addr(tension));
        auto launch=[&](const Pipe& p,unsigned groups,unsigned layer=0,unsigned pass=0){
            UINT params[]={layer,pass};
            l->SetComputeRoot32BitConstants(23,2,params,0);
            l->SetPipelineState(p.Get());l->Dispatch(groups,1,1);
        };
        auto dispatch=[&](const char* name,const Pipe& p,unsigned count,unsigned layer=0,unsigned pass=0){
            if constexpr(Y){
                auto& c=capture[slot];
                c.frame.trace.passes.push_back({name,layer,pass});
                const auto& t=*c.pipelines;
                if(p.Get()==textile.Get())return launch(t.predict,count,layer,pass);
                if(p.Get()==contact.Get())return launch(t.contact,count,layer,pass);
                if(p.Get()==candidateCloth.Get())return launch(t.candidate,count,layer,pass);
                if(p.Get()==yarn.Get())return launch(t.yarn,count,layer,pass);
                if(p.Get()==finishHair.Get())return launch(t.finish,count,layer,pass);
            }
            launch(p,count,layer,pass);
        };
        auto observe=[&](bool hair,UINT stage){
            if constexpr(Y){
                auto& c=capture[slot];
                order(l,nullptr);
                if(hair){
                    launch(c.pipelines->guide,1,stage);
                    if(stage!=guideStart)c.frame.trace.passes.back().guide=stage;
                }else launch(c.pipelines->fabric,(data.fabric.y+63)/64,stage);
                order(l,nullptr);
            }
        };
        auto refit=[&](unsigned size,unsigned part){
            dispatch("HairFaces",faces,(size+63)/64,0,part);
            order(l,triangles.Get());order(l,tree.Get());
            // HairParents reduces two children per lane, then all 64 lanes.
            for(unsigned n=size/2;n;n/=2*64){
                dispatch("HairParents",parents,(n+63)/64,n,part);
                order(l,tree.Get());
            }
        };
        stamp(l,slot,0);
        if(tissueCount){
            l->SetComputeRootShaderResourceView(28,addr(tissue));
            // Consume last step's reactions before PredictSkin clears them.
            dispatch("ChestMotion",chestMotion,1);
            order(l,nullptr);
        }
        dispatch("PredictSkin",predict,(data.bases.w+63)/64);
        unsigned groups=(data.fabric.y+63)/64;
        if(look)dispatch("Dress",dress,groups);
        order(l,nullptr);
        if constexpr(Y){
            l->SetComputeRootUnorderedAccessView(24,addr(capture[slot].scratch));
            observe(true,guideStart);
            if(look)observe(false,initial);
        }
        refit(leafCount,0);
        stamp(l,slot,1);
        // Dress supplies the initial surface even when no time has elapsed.
        // Only an active solve consumes panel constraints.
        const bool selfContact=look&&data.extent.z>0&&!data.clothTree.z;
        if(look&&(data.extent.z>0||data.clothTree.z)){
            if(data.extent.z>0){
                dispatch("Textile",textile,garment.tiles);
                if(garment.joins){
                    order(l,nullptr); // Velocities and predicted positions feed seams.
                    dispatch("Textile",textile,garment.joins,garment.tiles);
                }
                order(l,nullptr);
                dispatch("TextileContact",contact,groups);
                order(l,nullptr);
                dispatch("TextileEnvelope",envelope,(data.clothTree.y+63)/64);
                order(l,work.Get());
                dispatch("TextileLift",lift,groups);
            }
            if constexpr(Y)observe(false,liftStep);
            order(l,nullptr);
            refit(data.clothTree.x,1);
            order(l,reactions.Get());
            if(selfContact)dispatch("TextilePairs",pairs,groups);
        }
        stamp(l,slot,2);
        // u11 switches from the finished skin-patch scratch to the
        // persistent fibre history. No change to the root signature.
        l->SetComputeRootUnorderedAccessView(29,addr(fibreSteps));
        const bool fibreContact=data.extent.z>0&&!data.config.x;
        if(fibreContact)dispatch("FibreContacts",fibres,(data.counts.z*points+63)/64);
        if constexpr(Y)if(fibreContact)observe(true,guidePredict);
        // Both searches contribute to the same vertex counts. The solves
        // below only read cached contacts and accumulate reactions atomically.
        if(selfContact||fibreContact)order(l,nullptr);
        stamp(l,slot,3);
        if(selfContact)dispatch("TextileResolve",resolvePairs,groups,0,UINT(Y));
        if constexpr(Y)if(selfContact)observe(false,foldImpulse);
        stamp(l,slot,4);
        dispatch("HairSolve",solve,data.counts.z);
        if constexpr(Y)observe(true,guideSolve);
        order(l,nullptr);
        stamp(l,slot,5);
        if(data.extent.z>0||data.config.x){
            dispatch("HairProject",project,(data.counts.z*points+63)/64);
            if constexpr(Y)observe(true,guideProject);
            order(l,nullptr);
            dispatch("HairFinish",finishHair,data.counts.z);
            if constexpr(Y){
                observe(true,guideFinish);
                if(look&&data.extent.z>0)observe(false,hairImpulse);
            }
            order(l,nullptr); // Final hair impulses feed the coupled cloth solve.
        }
        stamp(l,slot,6);
        if(look&&data.extent.z>0){
            // Local XPBD supplies the initial iterate at the retained contacts.
            // Temporarily reuse root slots, leaving the live hair buffers intact.
            l->SetComputeRootUnorderedAccessView(26,addr(elasticNodes));
            // u8 keeps the original fold pairs except while the elastic
            // blocks occupy it. Each scatter reads a complete two-sided state.
            auto separateFolds=[&]{
                order(l,nullptr);
                if(!selfContact)return;
                dispatch("TextileSeparate",separate,groups);
                order(l,nullptr);
            };
            auto foldTrial=[&](bool classify){
                dispatch("TextileFoldState",foldState,groups,0,UINT(classify));
                separateFolds();
            };
            // The reverse sweep reads the physical trial. Only Y needs the
            // intermediate fold diagnostics before the final classification.
            if constexpr(Y){
                if(selfContact)foldTrial(false);
                observe(false,trialStep);
            }
            if(garment.joins){
                dispatch("TextileBalance",balance,garment.joins,garment.tiles);
                order(l,nullptr);
                if constexpr(Y){
                    if(selfContact)foldTrial(false);
                    observe(false,reverseSeams);
                }
            }
            dispatch("TextileBalance",balance,garment.tiles);
            order(l,nullptr);
            foldTrial(true);
            if constexpr(Y)observe(false,reverseTiles);
            dispatch("TextileTrial",trialCloth,groups);
            order(l,nullptr);
            l->SetComputeRootUnorderedAccessView(22,addr(elasticBlocks));
            l->SetComputeRootUnorderedAccessView(29,addr(elasticEdges));
            dispatch("TextileTangent",tangent,(data.clothTree.y+63)/64,garment.elements);
            order(l,nullptr);
            unsigned table=garment.graph+garment.islands+1;
            dispatch("TextileAssemble",assemble,(garment.nodes+63)/64,table,garment.nodes);
            order(l,nullptr);
            dispatch("TextileEquilibrium",equilibrium,garment.islands,table,garment.graph);
            order(l,elasticNodes.Get());
            l->SetComputeRootUnorderedAccessView(22,addr(hitsByGuide));
            dispatch("TextileCandidate",candidateCloth,groups);
            separateFolds();
            // Reuse the sparse elastic graph and the very same contacts.
            // u8 can hold dual loads after the final fold scatter.
            l->SetComputeRootUnorderedAccessView(22,addr(elasticBlocks));
            if(garment.stripCount){
                dispatch("TextileStrap",strap,garment.stripCount,garment.straps);
                order(l,nullptr);
            }
            dispatch("TextileLimits",limits,(data.clothTree.y+63)/64,garment.elements,garment.limits);
            order(l,nullptr);
            dispatch("TextileGather",gather,(garment.nodes+63)/64,table,garment.nodes);
            order(l,elasticNodes.Get());
            l->SetComputeRootUnorderedAccessView(22,addr(hitsByGuide));
            dispatch("TextileYarn",yarn,2,garment.elements,garment.draws);
            l->SetComputeRootUnorderedAccessView(26,addr(work));
            l->SetComputeRootUnorderedAccessView(29,addr(hitsByGuide));
            order(l,nullptr); // Skin reactions and final cloth positions.
        }
        stamp(l,slot,7);
        dispatch("ApplyLoads",apply,(data.bases.w+63)/64);
        if(look){
            dispatch("TextileNormals",normals,groups);order(l,cloth.Get());
            dispatch("TextileSurface",surface,(data.clothTree.y+63)/64);
        }
        order(l,nullptr);
        if constexpr(Y)l->SetComputeRootUnorderedAccessView(24,addr(drawList));
        dispatch("HairCull",cull,data.counts.z);
        stamp(l,slot,8);
        if constexpr(Y){
            auto& c=capture[slot];
            if(look){
                order(l,nullptr);
                l->SetComputeRootUnorderedAccessView(24,addr(c.scratch));
                UINT params[]={garment.tiles,garment.joins};
                l->SetComputeRoot32BitConstants(23,2,params,0);
                l->SetPipelineState(c.pipelines->reduce.Get());
                l->Dispatch(c.frame.trace.groups,stageCount,1);
                l->SetComputeRootUnorderedAccessView(24,addr(drawList));
            }
            copyCapture(l,slot);
            stamp(l,slot,11);
            if(timestamps)l->ResolveQueryData(timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,
                stampCount*slot+11,1,times[slot].Get(),11*sizeof(UINT64));
        }
        if(timed(slot)){
            l->ResolveQueryData(timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,stampCount*slot,9,times[slot].Get(),0);
            transition(l,contacts.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
            l->CopyBufferRegion(times[slot].Get(),stampCount*sizeof(UINT64),contacts.Get(),0,eventCount*sizeof(UINT));
            transition(l,contacts.Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        }
        if(pending){
            pending=false;
            if(log){
                std::fprintf(log,"social_gpu_hair02=first_simulation_recorded\r\n");
                std::fflush(log);
            }
        }
    }
    void render(ID3D12GraphicsCommandList7* l,ID3D12Resource* vertices,unsigned slot,
                D3D12_CPU_DESCRIPTOR_HANDLE color,D3D12_CPU_DESCRIPTOR_HANDLE depth){
        transition(l,motion.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        auto readList=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;
        transition(l,drawList.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,readList);
        stamp(l,slot,9);
        auto cb=addr(uniforms[slot]);
        l->OMSetRenderTargets(1,&color,FALSE,&depth);
        l->SetGraphicsRootSignature(signature.Get());l->SetPipelineState(draw.Get());
        l->SetGraphicsRootConstantBufferView(0,cb);
        l->SetGraphicsRootShaderResourceView(1,vertices->GetGPUVirtualAddress());
        l->SetGraphicsRootShaderResourceView(25,addr(drawList));
        l->SetGraphicsRootShaderResourceView(5,addr(rootBuffer));
        l->SetGraphicsRootShaderResourceView(6,addr(motion));
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        l->ExecuteIndirect(drawCommand.Get(),1,drawList.Get(),0,nullptr,0);
        transition(l,drawList.Get(),readList,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        transition(l,motion.Get(),D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        stamp(l,slot,10);
        if(timed(slot))l->ResolveQueryData(timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,stampCount*slot+9,2,times[slot].Get(),9*sizeof(UINT64));
    }
};
}

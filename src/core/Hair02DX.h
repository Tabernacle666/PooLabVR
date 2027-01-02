#pragma once
#include "GarmentData.h"
#include "GarmentFit.h"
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
        unsigned tissueCount,clothSteps;
        float chestDecay;
        unsigned loopTable;
    };
    static_assert(sizeof(FrameData)==720);
    struct Stats {bool valid=false;unsigned weather{},look{};bool alternate=false;};
    static constexpr unsigned eventCount=16,stampCount=6;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> signature;
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> timestamps;
    UINT64 freq=0;
    Pipe faces,parents,history,dress,textile,contact,pairs,finishCloth;
    BufferPtr cloth,reactions,body,foldPairs;
    Pipe surface,normals,envelope,lift,resolvePairs,chestMotion;
    BufferPtr work,tissue;
    unsigned tissueCount=0,candidateWords=0;
    struct Garment {
        BufferPtr pattern,rows,batches,adjacency,tri;
        unsigned tiles{},joins{},loopTable{},loopCount{};
        BufferPtr drape,topology;
        unsigned drawPoints{},drawFaces{};
        double rate{};
        unsigned particles{},split{},faces{};
        Hair02::Swatch swatch[2];
        float tapeModulus{};
        BufferPtr rows18,pattern18,drape18;
    };
    std::array<Garment,std::size(Hair02::looks)> kit;
    unsigned previousLook=0,previousPose=~0u;
    std::vector<BufferPtr> destinations;
    bool pending=true;
    BufferPtr vertexBuffer,source,tree,triangles,contacts;
    std::array<BufferPtr,3> uniforms,times;
    std::array<Stats,3> samples{};
    using Recording=Hair02::LaraTelemetry;
    std::array<Recording::Bands,std::size(Hair02::looks)> bands,bands18;
    struct Observers {
        Pipe fabric,reduce,contact;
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
    std::shared_ptr<Recording> recording; // gamepad Y only
    std::filesystem::path outputDir;
    Microsoft::WRL::ComPtr<ID3D12Device10> captureDevice;
    unsigned edges=0;
    bool timed(unsigned slot)const{return timestamps&&capture[slot].session;}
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
              Load load,unsigned slot){
        layout=Hair02::model;uploadSlot=slot;
        wchar_t path[32768];auto len=GetEnvironmentVariableW(L"OASIS_SOCIAL_GPU_LOG",path,32768);
        captureDevice=dev;
        if(len&&len<32768){
            _wfopen_s(&log,path,L"ab");
            outputDir=std::filesystem::path(path).parent_path();
        }else outputDir=std::filesystem::temp_directory_path();
        if(log){
            std::fprintf(log,"Clothe01 Lara17 gloves=%zu,%zu\r\n",
                Hair02::gloves[0].triangles.size(),Hair02::gloves[1].triangles.size());
            std::fflush(log);
        }
        D3D12_ROOT_PARAMETER params[30]{};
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
        params[29].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
        params[29].Descriptor.ShaderRegister=11;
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
            create(L"TraceCloth",result->fabric);
            create(L"TraceReduce",result->reduce);
            create(L"RecordTextileContact",result->contact);
            return result;
        };
        kernel(L"TextileSurface",surface);kernel(L"TextileNormals",normals);
        kernel(L"HairFaces",faces);kernel(L"HairParents",parents); // shared body and garment BVHs
        kernel(L"TextileEnvelope",envelope);kernel(L"TextileLift",lift);
        kernel(L"SkinHistory",history);kernel(L"Dress",dress);kernel(L"Textile",textile);
        kernel(L"TextileContact",contact);kernel(L"TextilePairs",pairs);
        kernel(L"TextileResolve",resolvePairs);
        kernel(L"TextileFinish",finishCloth);
        auto items=layout->collisionItems();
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
        auto sites=Hair02::makeChest(*layout);
        const auto& sizes=layout->sizes;
        const size_t skinCount=sizes[0]+sizes[1]+sizes[2];
        if(!sites.empty()){
            tissueCount=unsigned(sites.size());
            tissue=immutable(dev,sites);
            kernel(L"ChestMotion",chestMotion);
        }
        size_t particles=0,clothFaces=0,workVectors=0;
        for(size_t i=0;i<kit.size();i++){
            auto pair=layout->wardrobe.assemble(unsigned(i));
            auto& cut=pair.cut;
            auto& visual=pair.visual;
            const auto rate=Hair02::materialRate(cut);
            Hair02::Fit::fitLower(pair,*layout,unsigned(i));
            Hair02::Fit::Knit knit;
            knit.flatten(cut,Hair02::tops[i%Hair02::topCount]);
            Hair02::DrapeData drape(visual,cut,pair.binding);
            pair.address(drape.topology);
            bands[i]=Recording::bands(cut); // before tile-local renumbering
            Hair02::FabricData data(cut);
            kit[i]={immutable(dev,cut.vertices),immutable(dev,data.rows),immutable(dev,data.batches),
                    immutable(dev,data.adjacent),immutable(dev,data.indices),data.tiles,data.joins,
                    data.loopTable,data.loopCount,immutable(dev,drape.vertices),immutable(dev,drape.topology),
                    unsigned(visual.vertices.size()),unsigned(visual.rim.size()),rate,
                    unsigned(cut.vertices.size()),cut.split,unsigned(cut.indices.size()/3),
                    {cut.swatch[0],cut.swatch[1]},cut.tapeModulus,{},{},{}};
            const auto& mould=layout->mould18[i%Hair02::topCount];
            if(!mould.surface.empty()){
                // Same faces, colours and tile IDs. Only the paper, mass,
                // donning offsets and HD seam offsets change with the bust.
                Hair02::Fit::recut(cut,0,pair.binding.empty()?mould.surface:mould.grid);
                std::copy(mould.surface.begin(),mould.surface.end(),visual.vertices.begin());
                bands18[i]=Recording::bands(cut);
                Hair02::FabricData fitted(cut);
                Hair02::DrapeData surface18(visual,cut,pair.binding);
                kit[i].pattern18=immutable(dev,cut.vertices);
                kit[i].rows18=immutable(dev,fitted.rows);
                kit[i].drape18=immutable(dev,surface18.vertices);
            }else if(knit.rings&&(layout->bustScale!=1||layout->strapScale!=1)){
                knit.adjust(data,*layout);
                kit[i].rows18=immutable(dev,data.rows);
            }
            particles=std::max(particles,cut.vertices.size());
            clothFaces=std::max(clothFaces,data.indices.size());
            // Prediction, previous panel and skin normal per particle.
            // Finish reuses the same storage for HD positions/normals.
            workVectors=std::max({workVectors,3*cut.vertices.size(),2*data.indices.size(),2*visual.vertices.size()});
        }
        numTriangles=unsigned(ids.size());leafCount=std::bit_ceil(numTriangles);
        vertexBuffer=immutable(dev,hands);source=immutable(dev,ids);
        auto writable=[&](UINT64 bytes){return buffer(dev,bytes,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);};
        tree=writable(2ull*(leafCount+std::bit_ceil(clothFaces))*32);
        triangles=writable((numTriangles+clothFaces)*96ull);
        cloth=writable(particles*48);body=writable((skinCount+2)*48);
        // Fold impulses, contact degrees, failed faces and positional gaps.
        reactions=writable((7*particles+clothFaces)*sizeof(UINT));
        // Panel candidate list, then one Hit per particle.
        constexpr UINT64 hitStride=76;
        UINT64 hitBytes=particles*hitStride;
        foldPairs=writable(hitBytes);
        candidateWords=unsigned(hitBytes/sizeof(UINT));
        work=writable(12ull*workVectors);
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
            const auto& gauges=c.frame.look&&samples[slot].alternate&&kit[c.frame.look-1].pattern18.Get()?bands18:bands;
            c.session->collect(c.frame,layout->sizes,p,c.frame.look?&gauges[c.frame.look-1]:nullptr);
            c.readback->Unmap(0,&empty);
            releaseCapture(c.session);
            c.pipelines.reset();
        }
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
        f.pad={data.padBounds.x,data.padBounds.y,data.padBounds.z,data.padBounds.w};
        f.floor={data.ground.x,data.ground.y,data.ground.z,data.ground.w};
        auto xyz=[](const auto& p){return Recording::XYZ{p.x,p.y,p.z};};
        f.head=xyz(xr.input.head.p);f.origin=xyz(data.translation);
        for(unsigned i=0;i<2;i++)if(xr.glovePoses[i]){
            f.tracked[i]=true;f.hands[i]=xyz(xr.glovePoses[i]->p);
        }
        f.look=look;f.pose=pose;f.weather=samples[slot].weather;
        f.steps=data.clothSteps;
        f.trace.samples=Hair02::YTrace::traceStages(f.steps);
        f.skin=data.bases.w;
        f.cloth=data.fabric.y;f.split=data.fabric.z;
        if(!observers)observers=makeObservers();
        c.pipelines=observers;
        f.trace.groups=look?kit[look-1].tiles+kit[look-1].joins+kit[look-1].loopCount+2:0;
        f.trace.seams=look&&kit[look-1].joins;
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
        append(cloth.Get(),c.frame.cloth);
        auto& trace=c.frame.trace;
        auto b=c.scratch.Get();
        transition(l,b,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
        if(trace.groups){
            auto end=trace.scratchBytes(c.frame.cloth,current.clothTree.y);
            l->CopyBufferRegion(c.readback.Get(),offset,b,end-trace.summarySize(),trace.summarySize());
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
        double contactMs=(tick[3]-tick[2])*k;
        double clothMs=(tick[3]-tick[1])*k;
        if(capture[slot].session){
            auto& f=capture[slot].frame;
            f.timed=true;
            f.surfaceMs=(tick[1]-tick[0])*k;
            f.clothMs=clothMs;
            f.contactMs=contactMs;
            f.finishMs=(tick[4]-tick[3])*k;
            f.copyMs=(tick[5]-tick[4])*k;
            f.clothHand=hits[10];f.pairs=hits[11];
        }
        if(log){
            std::fprintf(log,"xpbd outfit=%s triangles=%u broken=%u drawn=%u textile_skin=%u textile_hand=%u textile_pair=%u surface_ms=%.4f cloth_gpu_ms=%.4f finish_ms=%.4f total_ms=%.4f\r\n",
                s.look?Hair02::looks[s.look-1].id.c_str():"none",hits[12],hits[13],hits[14],hits[9],hits[10],hits[11],
                (tick[1]-tick[0])*k,clothMs,(tick[4]-tick[3])*k,(tick[4]-tick[0])*k);
        }
    }
    // Prepared before parallel command recording.
    template<class Frame>
    bool prepare(Frame& f,const MeshData& meshes,const XRFrame& xr,unsigned slot){
        FrameData data{};
        unsigned parts=0,look=0,pose=0;
        auto& regions=layout->body;
        const auto& wardrobe=layout->wardrobe;
        unsigned top=Hair02::topCount,bottom=Hair02::bottomCount;
        for(unsigned i=0;i<f.dynamicCount;i++){
            auto& o=f.objects[i];
            if(wardrobe.textile(o.mesh)){
                unsigned index=o.mesh-wardrobe.firstMesh;
                if(index<Hair02::topCount)top=index;
                else bottom=index-Hair02::topCount;
            }
            for(unsigned k=0;k<3;k++)if(o.mesh>=regions[k].mesh&&o.mesh-regions[k].mesh<regions[k].variants){
                if(k==0){auto v=o.positionRadius;data.translation={v.x,v.y,v.z,0};data.first.x=meshes.ranges[o.mesh].firstVertex;}
                if(k==1){data.first.y=meshes.ranges[o.mesh].firstVertex;pose=(o.mesh-regions[k].mesh)%regions[k].samples;}
                if(k==2)data.first.z=meshes.ranges[o.mesh].firstVertex;
                parts|=1u<<k;
            }
        }
        if(top<Hair02::topCount&&bottom<Hair02::bottomCount){
            look=1+Hair02::pairIndex(top,bottom);parts|=1u<<5;
            const auto& piece=kit[look-1];
            data.fabric={meshes.ranges[wardrobe.firstMesh+top].firstVertex,piece.particles,
                         piece.split,candidateWords/piece.particles};
            data.clothTree={std::bit_ceil(piece.faces),piece.faces,0,0};
        }
        // Retire telemetry even when the current body is incomplete.
        report(slot);retireCapture(slot);samples[slot]={};
        if((parts&7u)!=7u){frameClock.previous.reset();previousLook=0;return false;}
        if(!pending&&slot==uploadSlot){staging.clear();destinations.clear();}
        auto& n=layout->sizes;
        data.bases={0,n[0],n[0]+n[1],n[0]+n[1]+n[2]};
        if(look){
            data.loopTable=kit[look-1].loopTable;
            auto& cloths=kit[look-1].swatch;
            std::memcpy(&data.tensor,cloths[0].tensor,sizeof data.tensor);
            std::memcpy(&data.bottomTensor,cloths[1].tensor,sizeof data.bottomTensor);
            data.failure[0]=cloths[0].breakWork;data.failure[1]=cloths[1].breakWork;
        }
        data.control={xr.glovePressure[0],xr.glovePressure[1],float(xr.viewCount),look?kit[look-1].tapeModulus:0.f};
        for(unsigned i=0;i<2;i++)if(xr.input.focused&&xr.glovePoses[i]&&xr.glovePressure[i]>0){
            parts|=1u<<(3+i);
            auto u=xr.input.sceneUnitsPerMeter;
            XMStoreFloat4x4(&data.glove[i],XMMatrixScaling(u,u,u)*Matrix(*xr.glovePoses[i]));
        }
        const unsigned weather=unsigned(Hair02::wind.load())+2u*unsigned(Hair02::rain.load());
        const bool firstSample=!frameClock.previous;
        const double dt=frameClock.advance(xr.input.frameId,xr.fixedStepSeconds());
        bool explicitReset=Hair02::reset.exchange(false);
        bool jump=explicitReset||firstSample||pose!=previousPose;
        data.clothTree.w=unsigned(jump);
        data.clothTree.z=unsigned(jump||look!=previousLook);
        previousPose=pose;previousLook=look;
        const auto& pad=Hair02::pad;
        const auto& street=Hair02::street;
        data.padBounds={pad.x,pad.z,pad.width*.5f,pad.depth*.5f};
        data.ground={pad.y+pad.height*.5f,street.y+street.height*.5f,street.width*.5f,street.depth*.5f};
        data.extent.z=float(dt);
        if(look&&dt>0)data.clothSteps=unsigned(std::ceil(dt*kit[look-1].rate));
        data.first.w=parts;
        data.config.y=previousParts;
        data.counts={leafCount,numTriangles,0,0};
        data.physics.y=9.81f;
        data.chestOmega=layout->chestOmega;
        data.chestDecay=std::exp(-data.chestOmega*data.extent.z);
        data.tissueCount=tissueCount;
        previousParts=parts;
        copy(uniforms[slot].Get(),&data,sizeof data);
        bool alternate=data.first.x!=meshes.ranges[regions[0].mesh].firstVertex;
        samples[slot]={true,weather,look,alternate};
        if(recording&&look)startCapture(slot,xr,data,look,pose);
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
        // The shared shader register numbers stay fixed. No fibre resources are bound.
        bindSrv(1,vertexBuffer);
        bindSrv(2,source);
        const bool fitted=samples[slot].alternate&&garment.pattern18.Get();
        bindSrv(6,fitted?garment.pattern18:garment.pattern);
        bindSrv(7,samples[slot].alternate&&garment.rows18.Get()?garment.rows18:garment.rows);
        bindSrv(8,garment.batches);
        bindSrv(10,garment.adjacency);
        bindSrv(12,garment.tri);
        ID3D12Resource* uavs[]={tree.Get(),triangles.Get(),nullptr,contacts.Get(),vertices,cloth.Get(),reactions.Get(),body.Get(),foldPairs.Get()};
        for(UINT i=0;i<std::size(uavs);i++)if(uavs[i])
            l->SetComputeRootUnorderedAccessView(14+i,uavs[i]->GetGPUVirtualAddress());
        l->SetComputeRootUnorderedAccessView(26,addr(work));
        l->SetComputeRootUnorderedAccessView(29,addr(foldPairs));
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
                if(p.Get()==contact.Get())return launch(t.contact,count,layer,pass);
            }
            launch(p,count,layer,pass);
        };
        auto observe=[&](UINT stage){
            if constexpr(Y){
                auto& c=capture[slot];
                order(l,nullptr);
                launch(c.pipelines->fabric,(data.fabric.y+63)/64,stage);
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
            dispatch("ChestMotion",chestMotion,1);
            order(l,nullptr);
        }
        dispatch("SkinHistory",history,(data.bases.w+63)/64);
        unsigned groups=(data.fabric.y+63)/64;
        if(look)dispatch("Dress",dress,groups);
        order(l,nullptr);
        if constexpr(Y){
            l->SetComputeRootUnorderedAccessView(24,addr(capture[slot].scratch));
            if(look)observe(initial);
        }
        refit(leafCount,0);
        stamp(l,slot,1);
        // The scene, skin, gloves and BVH update once. Only XPBD and
        // local contact advance through the fractions of that interval.
        const bool active=data.clothSteps!=0;
        const bool moving=active&&!data.clothTree.z;
        for(unsigned step=0;step<data.clothSteps;step++){
            if constexpr(Y)observe(stepIndex(gravityStep,step));
            dispatch("Textile",textile,garment.tiles,0,step);
            order(l,work.Get());
            if constexpr(Y)observe(stepIndex(tilesStep,step));
            if(garment.joins){
                dispatch("Textile",textile,garment.joins,garment.tiles,step);
                order(l,work.Get());
                if constexpr(Y)observe(stepIndex(seamsStep,step));
            }
            dispatch("TextileContact",contact,groups,0,step);
            order(l,nullptr);
        }
        stamp(l,slot,2);
        if(active){
            if(moving){
                dispatch("TextileEnvelope",envelope,(data.clothTree.y+63)/64);
                order(l,nullptr);
                dispatch("TextileLift",lift,groups);
                order(l,nullptr);
                if constexpr(Y)observe(tailStage(liftStep,data.clothSteps));
            }
            refit(data.clothTree.x,1);
            order(l,reactions.Get());
            if(moving){
                dispatch("TextilePairs",pairs,groups);
                order(l,nullptr);
                dispatch("TextileResolve",resolvePairs,groups);
                order(l,nullptr);
            }
        }
        stamp(l,slot,3);
        if(look){
            bindSrv(6,fitted?garment.drape18:garment.drape);bindSrv(10,garment.topology);
            auto n=garment.drawPoints,m=garment.drawFaces;
            dispatch("TextileFinish",finishCloth,std::max(groups,(n+63)/64),n,m);
            order(l,nullptr);
            if constexpr(Y)if(active)observe(tailStage(acceptedStep,data.clothSteps));
            dispatch("TextileNormals",normals,(n+63)/64,n,m);
            order(l,work.Get());
            dispatch("TextileSurface",surface,(m+63)/64,n,m);
        }
        order(l,nullptr);
        stamp(l,slot,4);
        if constexpr(Y){
            auto& c=capture[slot];
            if(look){
                UINT params[]={garment.tiles,garment.joins};
                l->SetComputeRoot32BitConstants(23,2,params,0);
                l->SetPipelineState(c.pipelines->reduce.Get());
                l->Dispatch(c.frame.trace.groups,c.frame.trace.samples,1);
            }
            copyCapture(l,slot);
            stamp(l,slot,5);
        }
        if(timed(slot)){
            l->ResolveQueryData(timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,stampCount*slot,stampCount,times[slot].Get(),0);
            transition(l,contacts.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
            l->CopyBufferRegion(times[slot].Get(),stampCount*sizeof(UINT64),contacts.Get(),0,eventCount*sizeof(UINT));
            transition(l,contacts.Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        }
        if(pending){
            pending=false;
            if(log){
                std::fprintf(log,"social_gpu_clothe01=first_simulation_recorded\r\n");
                std::fflush(log);
            }
        }
    }
};
}

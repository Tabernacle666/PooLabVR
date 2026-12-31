#include "LaraVideo.h"
#include "Wardrobe.h"
#include <windows.h>
#include <wrl/client.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <codecapi.h>
#include <condition_variable>
#include <cstring>
#include <list>
#include <mutex>
#include <numeric>
#include <thread>

namespace OASIS {
namespace {
using Microsoft::WRL::ComPtr;
using Buffer=ComPtr<ID3D12Resource>;
constexpr UINT frames=300;
void require(HRESULT hr){if(FAILED(hr))throw hr;}
void note(const std::wstring& message) noexcept {
    OutputDebugStringW(message.c_str());
    wchar_t path[32768];
    auto n=GetEnvironmentVariableW(L"OASIS_SOCIAL_GPU_LOG",path,32768);
    if(!n||n>=32768)return;
    HANDLE file=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,
                            nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return;
    char line[2048];
    int count=WideCharToMultiByte(CP_UTF8,0,message.c_str(),-1,line,sizeof(line),nullptr,nullptr);
    DWORD written=0;
    if(count>1)WriteFile(file,line,count-1,&written,nullptr);
    CloseHandle(file);
}
std::wstring buildId(){
    // Both the local runner and Integration supply the binary's revision.
    wchar_t text[65]{};
    auto n=GetEnvironmentVariableW(L"OASIS_SOURCE_REVISION",text,UINT(std::size(text)));
    if(n&&n<std::size(text)&&wcsspn(text,L"0123456789abcdefABCDEF")==n)
        return std::wstring(text,n);
    return L"revision-inconnue";
}
Buffer allocate(ID3D12Device* device,UINT64 size,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state){
    D3D12_HEAP_PROPERTIES heap{};heap.Type=type;heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width=size;d.Height=d.DepthOrArraySize=d.MipLevels=1;d.SampleDesc.Count=1;
    d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if(state==D3D12_RESOURCE_STATE_UNORDERED_ACCESS)d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    Buffer b;
    require(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&b)));
    return b;
}
void change(ID3D12GraphicsCommandList* list,ID3D12Resource* buffer,
            D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after){
    D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition={buffer,0,before,after};list->ResourceBarrier(1,&b);
}
struct Page {
    Buffer data;
    std::array<INT64,frames> time{};
};
struct Take {
    std::shared_ptr<Page> first,last;
    UINT offset,hzMilli;
    UINT64 end,serial;
    std::filesystem::path path;
    const Page& page(UINT i)const{return i+offset<frames?*first:*last;}
    UINT index(UINT i)const{return (i+offset)%frames;}
    INT64 timestamp(UINT i)const{return page(i).time[index(i)];}
};
struct Media {
    Media(){
        require(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
        HRESULT hr=MFStartup(MF_VERSION);
        if(FAILED(hr)){CoUninitialize();throw hr;}
    }
    ~Media(){MFShutdown();CoUninitialize();}
};
void encode(const Take& take,const std::filesystem::path& temporary,UINT w,UINT h,UINT bytes){
    // Native Media Foundation sink writer. The MP4 is only created AFTER
    // all 300 submissions have retired. No image sequence or audio track.
    Media media;
    ComPtr<IMFAttributes> options;
    require(MFCreateAttributes(&options,3));
    require(options->SetGUID(MF_TRANSCODE_CONTAINERTYPE,MFTranscodeContainerType_MPEG4));
    require(options->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS,TRUE));
    require(options->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING,TRUE));
    ComPtr<IMFSinkWriter> writer;
    require(MFCreateSinkWriterFromURL(temporary.c_str(),nullptr,options.Get(),&writer));
    auto format=[&](REFGUID subtype){
        ComPtr<IMFMediaType> type;
        require(MFCreateMediaType(&type));
        require(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video));
        require(type->SetGUID(MF_MT_SUBTYPE,subtype));
        require(type->SetUINT32(MF_MT_INTERLACE_MODE,MFVideoInterlace_Progressive));
        require(MFSetAttributeSize(type.Get(),MF_MT_FRAME_SIZE,w,h));
        const UINT divisor=std::gcd(take.hzMilli,1000u);
        require(MFSetAttributeRatio(type.Get(),MF_MT_FRAME_RATE,take.hzMilli/divisor,1000/divisor));
        require(MFSetAttributeRatio(type.Get(),MF_MT_PIXEL_ASPECT_RATIO,1,1));
        require(type->SetUINT32(MF_MT_YUV_MATRIX,MFVideoTransferMatrix_BT709));
        require(type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE,MFNominalRange_16_235));
        return type;
    };
    auto video=format(MFVideoFormat_H264);
    // Scale Microsoft's Sink Writer example by pixels per second, preserving
    // its bit budget per picture element at the actual headset refresh.
    const double rate=800000.*w*h*(take.hzMilli/1000.)/(640.*480.*30.);
    require(video->SetUINT32(MF_MT_AVG_BITRATE,UINT(std::lround(rate))));
    require(video->SetUINT32(MF_MT_MPEG2_PROFILE,eAVEncH264VProfile_Main));
    DWORD stream=0;
    require(writer->AddStream(video.Get(),&stream));
    auto input=format(MFVideoFormat_NV12);
    require(input->SetUINT32(MF_MT_DEFAULT_STRIDE,w));
    require(writer->SetInputMediaType(stream,input.Get(),nullptr));
    require(writer->BeginWriting());
    // XrTime is nanoseconds. Media Foundation uses 100 ns units. Preserve
    // presentation gaps without duplicating frames or skipping samples.
    auto nominal=[&](UINT i){return INT64(i)*10000000*1000/take.hzMilli;};
    INT64 pts=0;
    for(UINT i=0;i<frames;i++){
        auto duration=nominal(i+1)-nominal(i);
        if(i+1<frames){
            const INT64 delta=(take.timestamp(i+1)-take.timestamp(i))/100;
            if(delta>0)duration=delta;
        }
        ComPtr<IMFMediaBuffer> buffer;
        require(MFCreateMemoryBuffer(bytes,&buffer));
        auto* page=take.page(i).data.Get();
        SIZE_T offset=SIZE_T(take.index(i))*bytes;
        D3D12_RANGE read{offset,offset+bytes},noWrites{};
        void* src=nullptr;
        require(page->Map(0,&read,&src));
        BYTE* dst=nullptr;
        HRESULT lock=buffer->Lock(&dst,nullptr,nullptr);
        if(SUCCEEDED(lock))std::memcpy(dst,static_cast<const BYTE*>(src)+offset,bytes);
        page->Unmap(0,&noWrites);
        require(lock);require(buffer->Unlock());require(buffer->SetCurrentLength(bytes));
        ComPtr<IMFSample> sample;
        require(MFCreateSample(&sample));require(sample->AddBuffer(buffer.Get()));
        require(sample->SetSampleTime(pts));require(sample->SetSampleDuration(duration));
        require(writer->WriteSample(stream,sample.Get()));
        pts+=duration;
    }
    require(writer->Finalize());
}
}

struct LaraVideo::State {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline;
    Buffer eye,nv12;
    std::filesystem::path directory;
    std::wstring revision=buildId();
    UINT width{},height{},pitch{},scale{},bytes{};
    unsigned previous=0;
    UINT64 count=0;
    std::shared_ptr<Page> current,spare;
    std::list<Take> active,ready;
    std::mutex mutex;
    std::condition_variable wake;
    bool closing=false,disabled=false,prefetch=false;
    std::thread worker;

    ~State(){
        if(!worker.joinable())return;
        {std::lock_guard lock(mutex);closing=true;}
        wake.notify_one();
        worker.join();
    }
    std::shared_ptr<Page> makePage(){
        auto p=std::make_shared<Page>();
        p->data=allocate(device.Get(),UINT64(bytes)*frames,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
        return p;
    }
    void beginPage(){
        // Reuse an already retired page whenever possible. Otherwise the
        // worker prepares the next buffer while this one fills. Never hold
        // the queue lock across allocation, encoding or a GPU fence.
        std::unique_lock lock(mutex);
        if(current.use_count()!=1){
            if(spare)current=std::move(spare);
            else{
                lock.unlock();
                current=makePage(); // encoder still busy with older takes
                lock.lock();
            }
        }
        if(!spare){prefetch=true;wake.notify_one();}
    }
    void write(){
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        for(;;){
            std::unique_lock lock(mutex);
            wake.wait(lock,[&]{return closing||prefetch||!ready.empty();});
            if(prefetch&&!closing){
                prefetch=false;
                lock.unlock();
                try{
                    auto buffer=makePage();
                    std::lock_guard guard(mutex);
                    spare=std::move(buffer);
                }catch(...){/* Current take still owns all required storage. */}
                continue;
            }
            if(ready.empty())return;
            auto take=std::move(ready.front());ready.pop_front();
            lock.unlock();
            auto temporary=take.path;
            temporary+=L".partial";
            try{
                // A null event waits here on the writer thread only.
                require(fence->SetEventOnCompletion(take.serial,nullptr));
                if(fence->GetCompletedValue()==UINT64_MAX)throw DXGI_ERROR_DEVICE_REMOVED;
                encode(take,temporary,width,height,bytes);
                if(!MoveFileExW(temporary.c_str(),take.path.c_str(),MOVEFILE_WRITE_THROUGH))
                    throw HRESULT_FROM_WIN32(GetLastError());
                note(L"social_gpu_video="+take.path.filename().wstring()+L"\r\n");
            }catch(HRESULT hr){
                DeleteFileW(temporary.c_str());
                note(L"social_gpu_video_error="+std::to_wstring(hr)+L" "+take.path.filename().wstring()+L"\r\n");
            }catch(...){
                DeleteFileW(temporary.c_str());
                note(L"social_gpu_video_error=encode\r\n");
            }
        }
    }
    void setup(std::span<const std::byte> shader,UINT w,UINT h){
        if(!w||!h)throw E_INVALIDARG;
        // Keep the full FOV. Use the smallest whole-pixel box filter that
        // fits the Full HD pixel budget. NV12 needs even rows, Store needs
        // four-byte lines. Replicate only the last incomplete pixel group.
        scale=1;
        while(UINT64(w)*h>UINT64(1920)*1080*scale*scale)++scale;
        width=((w+scale-1)/scale+3)&~3u;
        height=((h+scale-1)/scale+1)&~1u;
        bytes=width*height*3/2;
        constexpr UINT align=D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
        pitch=(4*w+align-1)&~(align-1);
        eye=allocate(device.Get(),UINT64(pitch)*h,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST);
        nv12=allocate(device.Get(),bytes,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        D3D12_ROOT_PARAMETER params[3]{};
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants={0,0,7};
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
        params[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
        D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=UINT(std::size(params));desc.pParameters=params;
        ComPtr<ID3DBlob> blob;
        require(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr));
        require(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)));
        D3D12_COMPUTE_PIPELINE_STATE_DESC cs{};cs.pRootSignature=root.Get();cs.CS={shader.data(),shader.size()};
        require(device->CreateComputePipelineState(&cs,IID_PPV_ARGS(&pipeline)));
        current=makePage();
        worker=std::thread([this]{write();});
    }
    void copy(ID3D12GraphicsCommandList7* list,ID3D12Resource* source,DXGI_FORMAT format,
              const D3D12_BOX& area,UINT slot){
        auto desc=source->GetDesc();
        const UINT w=area.right-area.left,h=area.bottom-area.top;
        const bool bgra=format==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB||format==DXGI_FORMAT_B8G8R8A8_UNORM;
        if((!bgra&&format!=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB&&format!=DXGI_FORMAT_R8G8B8A8_UNORM)||
           desc.SampleDesc.Count!=1||!w||!h||area.right>desc.Width||area.bottom>desc.Height||
           w>pitch/4||UINT64(h)*pitch>eye->GetDesc().Width)throw E_INVALIDARG;
        // OpenXR grants TRANSFER_SRC, not shader access to the swapchain.
        // Copy subresource zero only, then restore it for the compositor.
        const bool common=(desc.Flags&D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS)!=0;
        D3D12_TEXTURE_BARRIER b{};
        b.pResource=source;b.SyncBefore=D3D12_BARRIER_SYNC_RENDER_TARGET;b.SyncAfter=D3D12_BARRIER_SYNC_COPY;
        b.AccessBefore=D3D12_BARRIER_ACCESS_RENDER_TARGET;b.AccessAfter=D3D12_BARRIER_ACCESS_COPY_SOURCE;
        b.LayoutBefore=common?D3D12_BARRIER_LAYOUT_COMMON:D3D12_BARRIER_LAYOUT_RENDER_TARGET;
        b.LayoutAfter=common?D3D12_BARRIER_LAYOUT_COMMON:D3D12_BARRIER_LAYOUT_COPY_SOURCE;
        D3D12_BARRIER_GROUP group{};group.Type=D3D12_BARRIER_TYPE_TEXTURE;
        group.NumBarriers=1;group.pTextureBarriers=&b;
        list->Barrier(1,&group);
        D3D12_TEXTURE_COPY_LOCATION src{},dst{};
        src.pResource=source;src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.pResource=eye.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dst.PlacedFootprint.Footprint={format,w,h,1,pitch};
        list->CopyTextureRegion(&dst,0,0,0,&src,&area);
        std::swap(b.SyncBefore,b.SyncAfter);std::swap(b.AccessBefore,b.AccessAfter);
        std::swap(b.LayoutBefore,b.LayoutAfter);list->Barrier(1,&group);
        change(list,eye.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        list->SetComputeRootSignature(root.Get());list->SetPipelineState(pipeline.Get());
        const UINT values[]={pitch,w,h,width,height,scale,UINT(bgra)};
        list->SetComputeRoot32BitConstants(0,UINT(std::size(values)),values,0);
        list->SetComputeRootShaderResourceView(1,eye->GetGPUVirtualAddress());
        list->SetComputeRootUnorderedAccessView(2,nv12->GetGPUVirtualAddress());
        list->Dispatch((width/4+7)/8,(height/2+7)/8,1);
        change(list,eye.Get(),D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_DEST);
        change(list,nv12.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
        list->CopyBufferRegion(current->data.Get(),UINT64(slot)*bytes,nv12.Get(),0,bytes);
        change(list,nv12.Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    }
};

LaraVideo::LaraVideo()=default;
LaraVideo::~LaraVideo()=default;
void LaraVideo::init(ID3D12Device* device,ID3D12Fence* fence,const std::filesystem::path& folder,
                     std::span<const std::byte> shader,UINT width,UINT height) noexcept{
    try{
        auto s=std::make_unique<State>();
        s->device=device;s->fence=fence;s->directory=folder;
        s->setup(shader,width,height);
        state=std::move(s);
    }catch(...){note(L"social_gpu_video_error=initialization\r\n");}
}
void LaraVideo::record(ID3D12GraphicsCommandList7* list,ID3D12Resource* eye,DXGI_FORMAT format,
                       const D3D12_BOX& area,unsigned look,float hz,INT64 time) noexcept{
    if(!state||state->disabled)return;
    auto& s=*state;
    bool changed=look&&s.previous&&s.previous!=look;
    if(look)s.previous=look; // first outfit is the baseline, not a change
    if(!changed&&s.active.empty())return;
    try{
        const UINT slot=UINT(s.count%frames);
        // Overlapping takes share each GPU copy. A window of 300 images
        // spans at most two pages. Retain pages until the writer lets go.
        if(!slot)s.beginPage();
        if(changed){
            if(!(hz>0)||look>std::size(Hair02::looks))throw E_INVALIDARG;
            auto name=std::filesystem::path(Hair02::looks[look-1].id).wstring()+L"-"+s.revision+
                L"-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L".mp4";
            s.active.push_back({s.current,{},slot,UINT(std::lround(hz*1000.)),s.count+frames,0,s.directory/name});
        }
        s.copy(list,eye,format,area,slot);
        s.current->time[slot]=time;
        ++s.count;
    }catch(...){
        s.disabled=true;
        note(L"social_gpu_video_error=capture\r\n");
    }
}
void LaraVideo::submitted(UINT64 serial) noexcept{
    if(!serial||!state||state->active.empty()||state->active.front().end!=state->count)return;
    auto& s=*state;
    auto& take=s.active.front();
    take.last=s.current;
    take.serial=serial;
    {std::lock_guard lock(s.mutex);s.ready.splice(s.ready.end(),s.active,s.active.begin());}
    s.wake.notify_one();
}
}

#include "World50Gpu.h"
#include "World50Batch.h"
#include <memory>
#include <climits>
#include <atomic>
#include "World50PTX.h"
#include <nvidia/cuda_runtime/include/cuda.h>
#include <nvcomp.h>
#include <algorithm>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace OASIS {
namespace {
void Check(CUresult r){
    if(r==CUDA_SUCCESS)return;
    const char* reason=nullptr;cuGetErrorString(r,&reason);
    throw std::runtime_error(std::string("World50 CUDA: ")+(reason?reason:std::to_string(r)));
}
void Check(nvcompStatus_t r){
    if(r!=nvcompSuccess)throw std::runtime_error("World50 nvCOMP: "+std::to_string(r));
}
struct Scope {
    explicit Scope(CUcontext ctx){Check(cuCtxPushCurrent(ctx));}
    ~Scope(){CUcontext ctx;cuCtxPopCurrent(&ctx);}
};
constexpr size_t Channels=4;
constexpr size_t PlaneBytes=sizeof(WorldPixels::height)+1;
constexpr size_t Alignment=std::max(nvcompDeflateRequiredCompressionAlignment,
                                    nvcompDeflateRequiredDecompressionAlignment);
constexpr size_t aligned(size_t n){return (n+Alignment-1)&~(Alignment-1);}
constexpr size_t Stride=aligned(PlaneBytes);
static_assert(sizeof(CUdeviceptr)==8 && sizeof(size_t)==8 && Alignment>=8);
struct Buffer {
    CUdeviceptr ptr{};
    size_t size{};
    void grow(size_t n){
        if(n<=size)return;
        if(ptr)Check(cuMemFree(ptr));
        ptr=0;size=0;
        Check(cuMemAlloc(&ptr,n));size=n;
    }
    template<class T> T* as(size_t offset=0)const{return reinterpret_cast<T*>(ptr+offset);}
};
struct Kernel {
    CUfunction f{};
    unsigned threads{};
    void load(CUmodule mod,const char* name){
        Check(cuModuleGetFunction(&f,mod,name));
        int grid,block;
        Check(cuOccupancyMaxPotentialBlockSize(&grid,&block,f,nullptr,0,0));
        threads=unsigned(block);
        if(threads<32||threads%32)throw std::runtime_error("Invalid World50 CUDA warp geometry");
    }
    template<class... T> void launch(CUstream stream,unsigned grid,T... values){
        void* args[]={&values...};
        Check(cuLaunchKernel(f,grid,1,1,threads,1,1,0,stream,args,nullptr));
    }
};
using Chunk=WorldGpuBlock;
struct Shape {
    unsigned w,h,nx,blocks;
    Shape(unsigned width,unsigned height):w(width),h(height),nx((w+WorldBlock-1)/WorldBlock),
        blocks(nx*((h+WorldBlock-1)/WorldBlock)){}
    size_t pixels()const{return size_t(w)*h;}
    size_t cells(unsigned i)const{
        return std::min(WorldBlock,w-(i%nx)*WorldBlock)*std::min(WorldBlock,h-(i/nx)*WorldBlock);
    }
};
// Count streams submitted and awaiting host completion, not GPU occupancy.
struct Transfers {
    std::atomic<uint64_t> batches{},blocks{};
    std::atomic<unsigned> pending{},peakPending{},peakBatch{};
    static void Peak(std::atomic<unsigned>& counter,unsigned value){
        auto old=counter.load(std::memory_order_relaxed);
        while(old<value&&!counter.compare_exchange_weak(old,value,std::memory_order_relaxed)){}
    }
    void Wait(CUevent event,unsigned count){
        Peak(peakPending,pending.fetch_add(1,std::memory_order_relaxed)+1);
        const auto result=cuEventSynchronize(event);
        pending.fetch_sub(1,std::memory_order_relaxed);
        Check(result);
        Peak(peakBatch,count);
        blocks.fetch_add(count,std::memory_order_relaxed);
        batches.fetch_add(1,std::memory_order_relaxed);
    }
} transfers;
struct Codec {
    CUcontext context{};
    CUdevice device{};
    CUstream stream{};
    CUevent complete{};
    CUmodule module{};
    Kernel restore,prepare,gather;
    Buffer pixels,raw,encoded,work,meta,packed;
    uint8_t* host{};
    size_t hostSize{};
    std::mutex lock;
    nvcompBatchedDeflateDecompressOpts_t dec=nvcompBatchedDeflateDecompressDefaultOpts;
    nvcompBatchedDeflateCompressOpts_t enc=nvcompBatchedDeflateCompressDefaultOpts;
    explicit Codec(bool background=false){
        Check(cuInit(0));Check(cuDeviceGet(&device,0));
        Check(cuDevicePrimaryCtxRetain(&context,device));
        Scope scope(context);
        if(background){
            int least{},greatest{};
            Check(cuCtxGetStreamPriorityRange(&least,&greatest));
            Check(cuStreamCreateWithPriority(&stream,CU_STREAM_NON_BLOCKING,least));
            int actual{};
            Check(cuStreamGetPriority(stream,&actual));
            if(actual!=least)throw std::runtime_error("World50 background stream priority");
        }else Check(cuStreamCreate(&stream,CU_STREAM_NON_BLOCKING));
        Check(cuEventCreate(&complete,CU_EVENT_DISABLE_TIMING|CU_EVENT_BLOCKING_SYNC));
        Check(cuModuleLoadData(&module,WorldPTX));
        restore.load(module,"restore");prepare.load(module,"prepare");gather.load(module,"gather");
        dec.backend=NVCOMP_DECOMPRESS_BACKEND_CUDA;
        enc.algorithm=5; // nvCOMP Deflate highest-ratio preset
    }
    ~Codec(){
        if(cuCtxPushCurrent(context)!=CUDA_SUCCESS)return;
        cuStreamSynchronize(stream);cuEventDestroy(complete);cuStreamDestroy(stream);
        for(auto b:{pixels,raw,encoded,work,meta,packed})if(b.ptr)cuMemFree(b.ptr);
        if(host)cuMemFreeHost(host);
        cuModuleUnload(module);CUcontext old;cuCtxPopCurrent(&old);cuDevicePrimaryCtxRelease(device);
    }
    void reserve(size_t bytes){
        if(bytes<=hostSize)return;
        if(host)Check(cuMemFreeHost(host));
        host=nullptr;hostSize=0;
        Check(cuMemAllocHost(reinterpret_cast<void**>(&host),bytes));
        hostSize=bytes;
    }
    void sync(){Check(cuStreamSynchronize(stream));}
    // Source pointers, output pointers, input sizes, output capacity/size,
    // actual inflated sizes, statuses, tags. All arrays live on the device.
    static size_t info(size_t k){return aligned(5*8*k+sizeof(nvcompStatus_t)*k+k);}
    static size_t tagPos(size_t k){return (5*8+sizeof(nvcompStatus_t))*k;}
    // The bake migrates one rectangular tile in VRAM. Runtime requests
    // instead form a dense list of independently sized blocks.
    void decode(Shape s,const Chunk* chunks,unsigned independent=0){
        const unsigned blocks=independent?independent:s.blocks;
        const size_t k=2*size_t(blocks),sz=info(k);
        size_t n=s.pixels();
        if(independent)for(unsigned i=0;i<blocks;++i)n+=chunks[i].w*chunks[i].h;
        size_t input=0;
        for(unsigned i=0;i<blocks;++i)input+=aligned(chunks[i].z)+aligned(chunks[i].c);
        pixels.grow(3*n);raw.grow(k*Stride);encoded.grow(input);meta.grow(sz+k*8);
        reserve(sz+std::max(input+k*8,3*n));
        auto a=reinterpret_cast<size_t*>(host);
        size_t pos=0,num=0;
        for(unsigned i=0;i<blocks;++i){
            const auto& block=chunks[i];
            const size_t cells=independent?block.w*block.h:s.cells(i);
            const unsigned tag=block.tag;
            const bool old=tag==WorldLegacy,planes=!old&&(tag&3)<2;
            const size_t expected=planes?1+(cells*(tag>>3)+7)/8:2*cells;
            if(!block.z||!block.c||(!old&&(tag>>3)>16))throw std::runtime_error("Invalid World50 mode");
            host[tagPos(k)+i]=uint8_t(tag);
            for(int j=0;j<2;++j){
                size_t bytes=j?block.c:block.z;
                size_t len=j?cells:expected;
                auto src=encoded.ptr+pos;
                auto dst=raw.ptr+(2*i+j)*Stride;
                std::memcpy(host+sz+pos,block.bytes+(j?block.z:0),bytes);
                pos+=aligned(bytes);
                if(!old&&(j?(tag&4):((tag&3)==1))){
                    if(bytes!=(j?1:len))throw std::runtime_error("Invalid literal in World50");
                    dst=src;
                }else{
                    a[num]=src;a[k+num]=dst;a[2*k+num]=bytes;a[3*k+num]=len;++num;
                }
                // Independent table for the restoration kernel, including literals.
                reinterpret_cast<size_t*>(host+sz+input)[2*i+j]=dst;
            }
        }
        size_t scratch=0;
        if(num){
            Check(nvcompBatchedDeflateDecompressGetTempSize(num,PlaneBytes,dec,&scratch,num*PlaneBytes,stream));
            work.grow(scratch);
        }
        Check(cuMemcpyHtoDAsync(meta.ptr,host,sz,stream));
        Check(cuMemcpyHtoDAsync(encoded.ptr,host+sz,input,stream));
        Check(cuMemcpyHtoDAsync(meta.ptr+sz,host+sz+input,k*8,stream));
        if(num)Check(nvcompBatchedDeflateDecompressAsync(
            meta.as<const void* const>(),meta.as<size_t>(16*k),meta.as<size_t>(24*k),
            meta.as<size_t>(32*k),num,work.as<void>(),scratch,meta.as<void* const>(8*k),dec,
            meta.as<nvcompStatus_t>(40*k),stream));
        if(independent){
            // One column of full blocks followed by an optional ragged row
            // fits the existing PTX layout exactly. Mixed widths still share
            // one nvCOMP call and one contiguous readback.
            size_t offset=0;
            for(unsigned first=0;first<blocks;){
                unsigned end=first+1,width=chunks[first].w,rows=chunks[first].h;
                // restore uses signed 32-bit local indices. Start another
                // launch at that representational boundary, never drop work.
                while(end<blocks&&chunks[end].w==width&&chunks[end-1].h==WorldBlock&&
                      rows+chunks[end].h<=unsigned(INT_MAX)/width)
                    rows+=chunks[end++].h;
                restore.launch(stream,end-first,meta.ptr+sz+2*first*sizeof(CUdeviceptr),
                    meta.ptr+tagPos(k)+first,pixels.ptr+2*offset,pixels.ptr+2*n+offset,width,rows);
                offset+=size_t(width)*rows;first=end;
            }
        }else restore.launch(stream,blocks,meta.ptr+sz,meta.ptr+tagPos(k),pixels.ptr,pixels.ptr+2*n,s.w,s.h);
        Check(cuMemcpyDtoHAsync(host+32*k,meta.ptr+32*k,sz-32*k,stream));
        if(independent){
            Check(cuMemcpyDtoHAsync(host+sz,pixels.ptr,3*n,stream));
            Check(cuEventRecord(complete,stream));
            transfers.Wait(complete,independent);
        }else sync();
        for(size_t i=0;i<num;++i){
            Check(reinterpret_cast<nvcompStatus_t*>(host+40*k)[i]);
            if(a[4*k+i]!=a[3*k+i])throw std::runtime_error("Incomplete World50 decode");
        }
        size_t offset=0;
        for(unsigned i=0;i<independent;++i){
            const size_t count=chunks[i].w*chunks[i].h;
            std::memcpy(chunks[i].out->height,host+sz+2*offset,2*count);
            std::memcpy(chunks[i].out->cover,host+sz+2*n+offset,count);
            offset+=count;
        }
    }
    size_t encode(Shape s,const uint8_t* in,size_t bytes,bool legacy,uint8_t* out,size_t capacity,int force){
        const size_t n=s.pixels(),k=Channels*s.blocks,sz=info(k);
        if(legacy){
            std::vector<Chunk> chunks;
            const size_t header=12*s.blocks;
            if(bytes<header)throw std::runtime_error("Truncated Z2 tile");
            for(unsigned i=0;i<s.blocks;++i){
                uint32_t off;uint16_t z,c;
                std::memcpy(&off,in+12*i,4);std::memcpy(&z,in+12*i+4,2);std::memcpy(&c,in+12*i+6,2);
                if(header+off+z+c>bytes)throw std::runtime_error("Truncated Z2 block");
                chunks.push_back({in+header+off,z,c,WorldLegacy,0,0,nullptr});
            }
            decode(s,chunks.data());
        }else{
            if(bytes!=3*n)throw std::runtime_error("Invalid World50 source dimensions");
            pixels.grow(3*n);
        }
        size_t maximum,scratch;
        Check(nvcompBatchedDeflateCompressGetMaxOutputChunkSize(PlaneBytes,enc,&maximum));
        maximum=aligned(maximum);
        Check(nvcompBatchedDeflateCompressGetTempSize(k,PlaneBytes,enc,&scratch,k*PlaneBytes,stream));
        work.grow(scratch);meta.grow(sz);raw.grow(k*Stride);encoded.grow(k*maximum);
        packed.grow(capacity);reserve(sz+std::max(capacity,3*n));
        auto a=reinterpret_cast<size_t*>(host);
        for(size_t i=0;i<k;++i){a[i]=raw.ptr+i*Stride;a[k+i]=encoded.ptr+i*maximum;}
        if(!legacy){
            std::memcpy(host+sz,in+n,2*n);std::memcpy(host+sz+2*n,in,n);
            Check(cuMemcpyHtoDAsync(pixels.ptr,host+sz,3*n,stream));
        }
        Check(cuMemcpyHtoDAsync(meta.ptr,host,16*k,stream));
        prepare.launch(stream,s.blocks,pixels.ptr,pixels.ptr+2*n,s.w,s.h,meta.ptr,meta.ptr+16*k,meta.ptr+tagPos(k));
        Check(nvcompBatchedDeflateCompressAsync(meta.as<const void* const>(),meta.as<size_t>(16*k),
            PlaneBytes,k,work.as<void>(),scratch,meta.as<void* const>(8*k),meta.as<size_t>(24*k),
            enc,meta.as<nvcompStatus_t>(40*k),stream));
        Check(cuMemcpyDtoHAsync(host+16*k,meta.ptr+16*k,sz-16*k,stream));sync();
        const size_t header=5*s.blocks;
        size_t total=0;
        for(unsigned i=0;i<s.blocks;++i){
            size_t j=Channels*i;
            for(size_t t=j;t<j+Channels;++t){
                Check(reinterpret_cast<nvcompStatus_t*>(host+40*k)[t]);
                if(!a[3*k+t]||a[3*k+t]>maximum)throw std::runtime_error("Invalid nvCOMP size");
            }
            const size_t sizes[]={a[3*k+j],a[2*k+j],a[3*k+j+1],a[3*k+j+2]};
            int mode=force<0?int(std::min_element(sizes,sizes+4)-sizes):force;
            const auto tag=uint8_t(host[tagPos(k)+i]|mode);
            size_t z=sizes[mode],c=(tag&4)?1:a[3*k+j+3];
            if(header+total+z+c>capacity||z>=65535||c>65535)throw std::runtime_error("World50 output size");
            uint16_t lengths[]={uint16_t(z),uint16_t(c)};
            std::memcpy(out+5*i,lengths,4);out[5*i+4]=tag;
            a[2*i]=mode==1?raw.ptr+j*Stride:encoded.ptr+(j+(mode?mode-1:0))*maximum;
            a[2*i+1]=(tag&4)?raw.ptr+(j+3)*Stride:encoded.ptr+(j+3)*maximum;
            a[2*s.blocks+2*i]=total+=z;a[2*s.blocks+2*i+1]=total+=c;
        }
        Check(cuMemcpyHtoDAsync(meta.ptr,host,8*k,stream));
        gather.launch(stream,2*s.blocks,meta.ptr,meta.ptr+16*s.blocks,packed.ptr);
        Check(cuMemcpyDtoHAsync(host+sz,packed.ptr,total,stream));sync();
        std::memcpy(out+header,host+sz,total);
        return header+total;
    }
};
Codec& gpu(){static Codec instance;return instance;}
template<bool Background> struct DecodeLane {
    std::unique_ptr<Codec> codec;
    void operator()(std::span<const WorldGpuBlock> blocks){
        if(blocks.size()>UINT32_MAX/2u)throw std::overflow_error("World50 channel index");
        if(!codec)codec=std::make_unique<Codec>(Background);
        Scope scope(codec->context);
        try{codec->decode({0,0},blocks.data(),unsigned(blocks.size()));}
        catch(...){
            // An API error may arrive after a DMA was already enqueued.
            // Drain this lane before recycling its pinned and device buffers.
            cuStreamSynchronize(codec->stream);
            throw;
        }
    }
};
size_t StreamCount(){
    CUdevice device;int engines=0;
    Check(cuInit(0));Check(cuDeviceGet(&device,0));
    Check(cuDeviceGetAttribute(&engines,CU_DEVICE_ATTRIBUTE_ASYNC_ENGINE_COUNT,device));
    return 1+size_t(engines); // Compute plus the device's asynchronous copy engines.
}
}
WorldDecodeStats TakeWorldDecodeStats(){
    return {transfers.batches.exchange(0),transfers.blocks.exchange(0),
            transfers.peakBatch.exchange(0),transfers.peakPending.exchange(0)};
}
template<bool Background> void DecodeBatch(const WorldGpuBlock* blocks,size_t count){
    if(!count)return;
    if(!blocks)throw std::runtime_error("Invalid World50 batch");
    for(size_t i=0;i<count;++i){
        const auto& b=blocks[i];
        if(!b.bytes||!b.out||!b.w||!b.h||b.w>WorldBlock||b.h>WorldBlock)
            throw std::runtime_error("Invalid World50 block dimensions");
    }
    static WorldBatchQueue<WorldGpuBlock,DecodeLane<Background>> queue(StreamCount());
    queue.Run({blocks,count});
}
void DecodeWorldBatchGPU(const WorldGpuBlock* blocks,size_t count){DecodeBatch<false>(blocks,count);}
void DecodeWorldBackgroundGPU(const WorldGpuBlock* blocks,size_t count){DecodeBatch<true>(blocks,count);}
void DecodeWorldGPU(const uint8_t* data,unsigned z,unsigned c,unsigned w,unsigned h,WorldPixels& out,unsigned tag){
    const WorldGpuBlock request{data,z,c,tag,w,h,&out};
    DecodeWorldBatchGPU(&request,1);
}
size_t EncodeWorldGPU(const uint8_t* source,size_t bytes,bool legacy,unsigned w,unsigned h,
                      uint8_t* output,size_t capacity,int force){
    if(!w||!h||force>3)throw std::runtime_error("Invalid World50 encode parameters");
    auto& g=gpu();std::lock_guard guard(g.lock);Scope scope(g.context);
    return g.encode({w,h},source,bytes,legacy,output,capacity,force);
}
}
#ifdef OASIS_STRATES_CUDA
#include "World50Strates.inl"
#endif

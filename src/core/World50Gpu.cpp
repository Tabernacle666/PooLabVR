#include "World50Gpu.h"
#include <nvidia/cuda_runtime/include/cuda.h>
#include <nvcomp.h>
#include <algorithm>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <string>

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
// One warp per scanline. Each lane accumulates the inclusive prefix of
// signed metre deltas. Carry lane 31 across strips, including partial rows.
constexpr char scan[]=R"ptx(
.version 7.0
.target sm_75
.address_size 64
.visible .entry restore(.param .u64 base, .param .u32 width){
.reg .b64 %d<4>;
.reg .b32 %r<15>;
.reg .pred %p<3>;
ld.param.u64 %d0,[base];
ld.param.u32 %r0,[width];
mov.u32 %r1,%tid.x;
mov.u32 %r2,%ctaid.x;
mul.lo.u32 %r3,%r0,%r2;
mov.u32 %r4,0;
mov.u32 %r5,0;
strip:
add.u32 %r6,%r1,%r4;
add.u32 %r7,%r3,%r6;
mul.wide.u32 %d1,%r7,2;
add.u64 %d2,%d0,%d1;
setp.lt.u32 %p0,%r6,%r0;
mov.b32 %r8,0;
@%p0 ld.global.s16 %r8,[%d2];
mov.u32 %r9,1;
prefix:
shfl.sync.up.b32 %r10|%p1,%r8,%r9,0,0xffffffff;
@%p1 add.s32 %r8,%r8,%r10;
shl.b32 %r9,%r9,1;
setp.lt.u32 %p2,%r9,32;
@%p2 bra prefix;
add.s32 %r8,%r8,%r5;
@%p0 st.global.u16 [%d2],%r8;
shfl.sync.idx.b32 %r5,%r8,31,31,0xffffffff;
add.u32 %r4,%r4,32;
setp.lt.u32 %p2,%r4,%r0;
@%p2 bra strip;
ret;
}
)ptx";

struct Scope {
    explicit Scope(CUcontext ctx){Check(cuCtxPushCurrent(ctx));}
    ~Scope(){CUcontext ctx;cuCtxPopCurrent(&ctx);}
};
struct Channels {
    CUdeviceptr src[2],dst[2];
    size_t encoded[2],capacity[2],actual[2];
    nvcompStatus_t status[2];
};
struct Decoder {
    CUcontext context{};
    CUdevice device{};
    CUstream stream{};
    CUmodule module{};
    CUfunction restore{};
    CUdeviceptr arena{},scratch{};
    uint8_t* pinned{};
    size_t workspace{};
    nvcompBatchedDeflateDecompressOpts_t opts=nvcompBatchedDeflateDecompressDefaultOpts;
    std::mutex mutex;
    static constexpr size_t align(size_t n){return (n+nvcompDeflateRequiredDecompressionAlignment-1)&~(nvcompDeflateRequiredDecompressionAlignment-1);}
    // Both compressed byte counts are uint16 in the archive.
    static constexpr size_t stride=1u<<16;
    Decoder(){
        Check(cuInit(0));Check(cuDeviceGet(&device,0));
        Check(cuDevicePrimaryCtxRetain(&context,device));
        Scope scope(context);
        Check(cuStreamCreate(&stream,CU_STREAM_NON_BLOCKING));
        Check(cuModuleLoadData(&module,scan));
        Check(cuModuleGetFunction(&restore,module,"restore"));
        opts.backend=NVCOMP_DECOMPRESS_BACKEND_CUDA;
        Check(nvcompBatchedDeflateDecompressGetTempSize(2,sizeof(WorldPixels::height),opts,&workspace,sizeof(WorldPixels),stream));
        if(workspace)Check(cuMemAlloc(&scratch,workspace));
        Check(cuMemAlloc(&arena,2*stride+sizeof(WorldPixels)+sizeof(Channels)));
        Check(cuMemAllocHost(reinterpret_cast<void**>(&pinned),2*stride+sizeof(WorldPixels)+sizeof(Channels)));
    }
    ~Decoder(){
        if(cuCtxPushCurrent(context)!=CUDA_SUCCESS)return;
        cuStreamDestroy(stream);cuMemFreeHost(pinned);cuMemFree(arena);if(scratch)cuMemFree(scratch);
        cuModuleUnload(module);CUcontext old;cuCtxPopCurrent(&old);cuDevicePrimaryCtxRelease(device);
    }
    void Run(const uint8_t* data,unsigned z,unsigned c,unsigned w,unsigned h,WorldPixels& out){
        std::lock_guard lock(mutex);
        Scope scope(context);
        CUdeviceptr pixels=arena+2*stride;
        const CUdeviceptr meta=pixels+sizeof(WorldPixels);
        const size_t n=size_t(w)*h;
        Channels host{{arena,arena+align(z)},{pixels,pixels+sizeof(out.height)},{z,c},{2*n,n},{},{}};
        auto m=reinterpret_cast<Channels*>(meta);
        auto results=pinned+2*stride;
        auto params=results+sizeof(WorldPixels);
        std::memcpy(pinned,data,z);
        std::memcpy(pinned+align(z),data+z,c);
        std::memcpy(params,&host,sizeof(host));
        Check(cuMemcpyHtoDAsync(arena,pinned,align(z)+c,stream));
        Check(cuMemcpyHtoDAsync(meta,params,sizeof(host),stream));
        Check(nvcompBatchedDeflateDecompressAsync(
            reinterpret_cast<const void* const*>(m->src),m->encoded,m->capacity,m->actual,2,
            reinterpret_cast<void*>(scratch),workspace,reinterpret_cast<void* const*>(m->dst),opts,m->status,stream));
        void* args[]={&pixels,&w};
        Check(cuLaunchKernel(restore,h,1,1,32,1,1,0,stream,args,nullptr));
        Check(cuMemcpyDtoHAsync(results,pixels,sizeof(WorldPixels)+sizeof(host),stream));
        Check(cuStreamSynchronize(stream));
        std::memcpy(&host,params,sizeof(host));
        std::memcpy(out.height,results,2*n);
        std::memcpy(out.cover,results+sizeof(out.height),n);
        for(unsigned i=0;i<2;++i){
            Check(host.status[i]);
            if(host.actual[i]!=host.capacity[i])throw std::runtime_error("World50: incomplete GPU output");
        }
    }
};
}
void DecodeWorldGPU(const uint8_t* data,unsigned z,unsigned c,unsigned w,unsigned h,WorldPixels& out){
    static Decoder decoder;
    decoder.Run(data,z,c,w,h,out);
}
}

// Included only in the CUDA build of World50Gpu.cpp. Reuse its checked nvCOMP
// pipeline and pinned storage. Strates has its own lazy context resources.
#include "World50Strates.h"
#include "World50Dictionary.h"
namespace OASIS::Strates {
namespace {
#include "World50StratesPTX.h"
struct Device : Codec {
    static constexpr unsigned threads=256,bins=1<<14,families=8;
    CUmodule mod{};
    CUfunction knots{},means{},tables{},residuals{},project{},cutoff{},choose{},counts{},offsets{},emit{},reconstruct{};
    Buffer bank,values,coeff,hist,cut,modes,tally,bounds,bytes,bad,result,precise;
    Device(){
        Scope active(context);
        Check(cuModuleLoadData(&mod,WorldPTX));
        auto bind=[&](CUfunction& dst,const char* symbol){Check(cuModuleGetFunction(&dst,mod,symbol));};
        bind(knots,"knots");bind(means,"means");bind(tables,"tables");bind(residuals,"residuals");
        bind(project,"project");bind(cutoff,"cutoff");bind(choose,"choose");bind(counts,"counts");
        bind(offsets,"offsets");bind(emit,"emit");bind(reconstruct,"reconstruct");
        bank.grow(2*N*N*sizeof(float));bad.grow(4);
        run(tables,N*N/threads,threads,bank.ptr);
        sync();
    }
    ~Device(){
        if(cuCtxPushCurrent(context)!=CUDA_SUCCESS)return;
        cuStreamSynchronize(stream);
        for(auto b:{bank,values,coeff,hist,cut,modes,tally,bounds,bytes,bad,result,precise})
            if(b.ptr)cuMemFree(b.ptr);
        cuModuleUnload(mod);
        CUcontext old;cuCtxPopCurrent(&old);
    }
    template<class... T> void run(CUfunction fn,unsigned blocks,unsigned lanes,T... args){
        void* params[]={&args...};
        Check(cuLaunchKernel(fn,blocks,1,1,lanes,1,1,0,stream,params,nullptr));
    }
    void clear(Buffer& b){Check(cuMemsetD8Async(b.ptr,0,b.size,stream));}
    void verify(){
        unsigned value=0;
        sync();Check(cuMemcpyDtoH(&value,bad.ptr,4));
        if(value)throw std::runtime_error("Strates GPU verification "+std::to_string(value));
    }
    size_t bake(Grid g,const uint8_t* src,size_t length,uint8_t* dst,size_t capacity){
        const unsigned cells=g.Cells(),pages=g.Pages(),header=12*pages;
        if(header>length||capacity<size_t(g.Capacity())*4)throw std::runtime_error("Strates tile capacity");
        std::vector<Chunk> chunks;
        size_t at=header;
        for(unsigned i=0;i<pages;++i){
            uint32_t offset,crc;uint16_t a,b;
            const auto e=src+i*12;
            std::memcpy(&offset,e,4);std::memcpy(&a,e+4,2);std::memcpy(&b,e+6,2);std::memcpy(&crc,e+8,4);
            if(at!=header+size_t(offset)||a<2||!b||at+a+b>length||src[at]>=17*8||
               World50CRC(src+at,a+b)!=crc)throw std::runtime_error("Strates invalid Z3 input");
            chunks.push_back({src+at+1,unsigned(a-1),b,src[at],0,0,nullptr});
            at+=a+b;
        }
        if(at!=length)throw std::runtime_error("Strates trailing Z3 payload");
        decode({g.w,g.h},chunks.data()); // Z3 -> VRAM, no height readback
        result.grow(g.Capacity()*4);values.grow(cells*N*N*4);
        coeff.grow(cells*N*N*families*2);modes.grow(cells*4);
        hist.grow(bins*8);cut.grow(4);tally.grow(cells*4);bounds.grow(8);bytes.grow(4);
        Check(cuMemsetD32Async(bounds.ptr,32767u,1,stream));
        Check(cuMemsetD32Async(bounds.ptr+4,unsigned(-32768),1,stream));
        clear(bad);clear(hist);clear(result);
        run(knots,Grid::Ceil(g.Knots(),threads),threads,g,pixels.ptr,result.ptr);
        run(means,cells,threads,g,pixels.ptr,result.ptr,bounds.ptr);
        run(residuals,cells,threads,g,pixels.ptr,result.ptr,values.ptr);
        run(project,cells*families,threads,g,values.ptr,bank.ptr,coeff.ptr,hist.ptr);
        run(cutoff,1,1,g,hist.ptr,cut.ptr);
        clear(hist);
        run(choose,cells,threads,g,coeff.ptr,cut.ptr,modes.ptr,hist.ptr);
        run(cutoff,1,1,g,hist.ptr,cut.ptr);
        run(counts,cells,threads,g,coeff.ptr,modes.ptr,cut.ptr,result.ptr);
        run(offsets,1,1,g,result.ptr,cut.ptr,tally.ptr,bounds.ptr,bytes.ptr);
        run(emit,cells,threads,g,coeff.ptr,modes.ptr,cut.ptr,tally.ptr,result.ptr,bad.ptr);
        // Validate the actual packed words with the game's inverse on the same device.
        run(reconstruct,pages*(WorldBlock/N)*(WorldBlock/N),threads,g,result.ptr,bank.ptr,-1,
            4*g.Capacity(),CUdeviceptr(0),CUdeviceptr(0),bad.ptr);
        verify();
        unsigned size=0;
        Check(cuMemcpyDtoH(&size,bytes.ptr,4));
        if((size!=4&&size<4*g.Header())||size>4*g.Capacity())throw std::runtime_error("Strates packet size");
        Check(cuMemcpyDtoH(dst,result.ptr,size));
        return size;
    }
    void page(Grid g,unsigned id,const uint8_t* mesh,unsigned shared,const uint8_t* words,unsigned count,
              const uint8_t* cover,unsigned labels,unsigned tag,WorldPixels& out,float* heights){
        unsigned nx=Grid::Ceil(g.w,WorldBlock);
        unsigned w=std::min(WorldBlock,g.w-id%nx*WorldBlock),h=std::min(WorldBlock,g.h-id/nx*WorldBlock);
        Chunk chunk{cover,1,labels,tag,0,0,nullptr};
        decode({w,h},&chunk);
        const size_t n=w*h;
        const unsigned length=shared+count;
        result.grow(length);precise.grow(4*n);reserve(std::max<size_t>(length,7*n));
        std::memcpy(host,mesh,shared);
        if(count)std::memcpy(host+shared,words,count);
        Check(cuMemcpyHtoDAsync(result.ptr,host,length,stream));
        clear(bad);
        run(reconstruct,(WorldBlock/N)*(WorldBlock/N),threads,g,result.ptr,bank.ptr,id,
            length,precise.ptr,pixels.ptr,bad.ptr);
        Check(cuMemcpyDtoHAsync(host,pixels.ptr,3*n,stream));
        Check(cuMemcpyDtoHAsync(host+3*n,precise.ptr,4*n,stream));
        verify();
        std::memcpy(out.height,host,2*n);std::memcpy(out.cover,host+2*n,n);
        std::memcpy(heights,host+3*n,4*n);
    }
};
template<class Fn> auto use(Fn task){
    static Device d;
    std::lock_guard guard(d.lock);
    Scope scope(d.context);
    try{return task(d);}
    catch(...){cuStreamSynchronize(d.stream);throw;}
}
}
size_t Encode(Grid g,const uint8_t* src,size_t length,uint8_t* dst,size_t capacity,char* name,int size){
    return use([&](Device& d){
        Check(cuDeviceGetName(name,size,d.device));
        return d.bake(g,src,length,dst,capacity);
    });
}
void Restore(Grid g,unsigned page,const uint8_t* mesh,unsigned common,const uint8_t* words,unsigned count,
             const uint8_t* cover,unsigned labels,unsigned tag,WorldPixels& pixels,float* precise){
    use([&](Device& d){d.page(g,page,mesh,common,words,count,cover,labels,tag,pixels,precise);});
}
}

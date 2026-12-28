// The Python bake worker loads this DLL in-process. Terminating the worker
// on cancellation also tears down the CUDA context and all outstanding work.
#include "World50Gpu.h"
#include <exception>
#include <cstdio>
extern "C" __declspec(dllexport) size_t PackWorld50(
    const uint8_t* source,size_t bytes,int legacy,unsigned w,unsigned h,
    uint8_t* output,size_t capacity,char* error,size_t errorSize) noexcept {
    try{return OASIS::EncodeWorldGPU(source,bytes,legacy!=0,w,h,output,capacity);}
    catch(const std::exception& e){std::snprintf(error,errorSize,"%s",e.what());return 0;}
}

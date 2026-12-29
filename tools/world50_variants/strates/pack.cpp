#include "World50Strates.h"
#include <cstdio>
extern "C" __declspec(dllexport) size_t PackStratesT1(
    unsigned w,unsigned h,const uint8_t* data,size_t bytes,uint8_t* dest,size_t capacity,
    char* name,int nameSize,char* error,size_t errorSize) noexcept{
    try{
        if(!w||w>h||h>65535||!data||!dest)throw std::runtime_error("Invalid Strates dimensions");
        return OASIS::Strates::Encode({w,h},data,bytes,dest,capacity,name,nameSize);
    }catch(const std::exception& e){std::snprintf(error,errorSize,"%s",e.what());return 0;}
}

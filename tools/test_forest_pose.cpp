// Standalone ABI/packing test: C++20, no Windows SDK or GPU required.
#include "../src/forest/ForestData.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
using namespace OASIS::Forest;
int main(){
    static_assert(sizeof(Instance)==32&&PartitionMask==16383u);
    constexpr float tau=6.2831853071795864769f;
    for(uint32_t partition=0;partition<=PartitionMask;++partition){
        Instance i{17.f,-32.f,2.f,5.4f,9u,10004001u,{partition,0x00da1234u}};
        assert(InstancePartition(i)==partition);
        assert(PartitionAndTilt(partition,0.f,0.f)==partition);
        i.pad[0]=PartitionAndTilt(partition,-1.17f,1.32f);
        const auto a=InstanceOrientation(i);
        assert(InstancePartition(i)==partition&&a.yaw==5.4f);
        assert(std::abs(a.pitch+1.17f)<=TiltStep*.501f);
        assert(std::abs(a.roll-1.32f)<=TiltStep*.501f);
        assert(i.x==17.f&&i.z==-32.f&&i.scale==2.f&&i.species==9u&&i.id==10004001u&&i.pad[1]==0x00da1234u);
    }
    // Every representable angle in each field, including negative values.
    for(uint32_t p=0;p<=TiltMask;++p)for(uint32_t r=0;r<=TiltMask;++r){
        const uint32_t word=PartitionAndTilt(PartitionMask,DecodeTilt(p),DecodeTilt(r));
        assert(word==(PartitionMask|(p<<14u)|(r<<23u)));
    }
    float worst=0.f;
    for(int heading=0;heading<360;++heading){
        const float h=tau*float(heading)/360.f,dx=std::sin(h),dz=std::cos(h);
        const float angle=tau*78.f/360.f;
        const float pitch=std::asin(dz*std::sin(angle)),roll=std::atan2(-dx*std::sin(angle),std::cos(angle));
        Instance i{};i.pad[0]=PartitionAndTilt(100u,pitch,roll);
        const auto a=InstanceOrientation(i);
        // Reconstruct the up vector using the same rotation order as HLSL.
        const float x=-std::sin(a.roll)*std::cos(a.pitch),y=std::cos(a.roll)*std::cos(a.pitch),z=std::sin(a.pitch);
        const float dot=x*dx*std::sin(angle)+y*std::cos(angle)+z*dz*std::sin(angle);
        const float error=std::acos(std::clamp(dot,-1.f,1.f))*360.f/tau;
        worst=std::max(worst,error);
    }
    assert(worst<.51f);
    std::printf("Forest instance ABI/packing OK; max final tilt direction error %.3f deg\n",worst);
}

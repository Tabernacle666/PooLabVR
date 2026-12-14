// Standalone ABI test: C++20, no Windows SDK or GPU required.
#include "../src/forest/ForestData.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
using namespace OASIS::Forest;
int main(){
    for(float height:{.65f,1.68f})for(bool low:{false,true}){
        const auto attribute=GrassAttribute(height,low);
        assert(GrassHeight(attribute)==height&&bool(attribute&LowGrassBit)==low);
    }
    static_assert(sizeof(Instance)==44);
    constexpr float tau=6.2831853071795864769f;
    for(uint32_t partition:{0u,16383u,16384u,0xffffffu}){
        Instance i{17.f,-32.f,2.f,5.4f,9u,10004001u,partition,0xda1234u,-23.f,-1.17f,1.32f};
        const auto a=InstanceOrientation(i);
        assert(InstancePartition(i)==partition&&a.yaw==5.4f);
        assert(a.pitch==-1.17f&&a.roll==1.32f&&i.y==-23.f&&i.attribute==0xda1234u);
    }
    float worst=0.f;
    for(int heading=0;heading<360;++heading){
        const float h=tau*float(heading)/360.f,dx=std::sin(h),dz=std::cos(h);
        const float angle=tau*78.f/360.f;
        const float pitch=std::asin(dz*std::sin(angle)),roll=std::atan2(-dx*std::sin(angle),std::cos(angle));
        Instance i{};i.partition=100u;i.pitch=pitch;i.roll=roll;
        const auto a=InstanceOrientation(i);
        // Reconstruct the up vector using the same rotation order as HLSL.
        const float x=-std::sin(a.roll)*std::cos(a.pitch),y=std::cos(a.roll)*std::cos(a.pitch),z=std::sin(a.pitch);
        const float dot=x*dx*std::sin(angle)+y*std::cos(angle)+z*dz*std::sin(angle);
        const float error=std::acos(std::clamp(dot,-1.f,1.f))*360.f/tau;
        worst=std::max(worst,error);
    }
    assert(worst<.05f);
    std::printf("Forest instance ABI OK; max final tilt direction error %.3f deg\n",worst);
}

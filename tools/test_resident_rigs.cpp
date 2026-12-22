// g++ -std=c++20 -O2 -Isrc/core tools/test_resident_rigs.cpp
#include "ResidentRig.h"
#include <cassert>
#include <map>
#include <cstdio>
using namespace OASIS;
int main(){
    // Three mesh cuts per direct animal, with a non-rig vehicle in front.
    std::vector<ResidentRig> rigs;
    for(unsigned i=0;i<75;++i)rigs.push_back({7+3*i,10+3*i,9+4*i,10+4*i,11+4*i,4,true});
    rigs.push_back({232,237,309,310,311,8});
    rigs.push_back({240,246,325,326,327,8});
    struct Object{unsigned mesh;};
    struct Frame{std::vector<Object> objects;unsigned count;};
    Frame frame{{{2},{231},{7},{87},{87},{6},{240}},6};
    std::map<unsigned,unsigned> tiles{{233,1}};
    std::vector<unsigned> scratch;
    std::vector<ResidentRig> skip;
    auto asleep=[&](unsigned m){
        for(const auto& r:skip)if(r.firstMesh<=m&&m<r.endMesh)return true;
        return false;
    };
    SleepingRigs(rigs,&tiles,frame,scratch,skip);
    for(unsigned i=0;i<75;++i)for(unsigned k=0;k<3;++k)
        assert(asleep(7+3*i+k)==(i!=0&&i!=26&&i!=74));
    assert(!asleep(2)&&!asleep(232)&&!asleep(236)&&asleep(240));
    frame.count=0;tiles.clear();
    SleepingRigs(rigs,&tiles,frame,scratch,skip);
    assert(skip.size()==2&&skip[0].firstMesh==7&&skip[0].endMesh==237&&skip[0].count==308);
    assert(!asleep(6)&&!asleep(237)&&asleep(240));
    frame.objects={{10},{2}};frame.count=2;tiles[245]=1;
    SleepingRigs(rigs,&tiles,frame,scratch,skip);
    assert(asleep(7)&&!asleep(10)&&asleep(13)&&asleep(236)&&!asleep(240));
    SleepingRigs(rigs,static_cast<decltype(tiles)*>(nullptr),frame,scratch,skip);
    assert(!asleep(10)&&asleep(13)&&!asleep(236)&&!asleep(240));
    std::puts("75 direct rigs, 2 tile rigs, vehicle gap, empty frame and wake OK");
}

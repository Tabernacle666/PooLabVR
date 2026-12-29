#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <numbers>
#include <span>
#include <stdexcept>
#include <vector>
#include "World50Dictionary.h"
#include "WorldCoordinates.h"

namespace OASIS::Snake {
constexpr int Side=WorldBlock;
static_assert(Side==128);
constexpr int Group=16, Across=Side/Group;
static_assert(Across*Across==64); // one bit per occupied group
constexpr int16_t Missing=INT16_MIN;
struct Step {int x,y;};
constexpr Step D[]={{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1},{0,-1},{1,-1}};
struct Address {int lat,lon,x,y,w,h;};
inline int Width(int lat,int rows){
    if(lat==0||lat==-1)return rows;
    return int(std::ceil(Planet::Radius*std::numbers::pi/180./50.*
               std::cos(std::max(lat,-lat-1)*std::numbers::pi/180.)));
}
// Z3 samples are cell centres. The two degrees on opposite sides of a
// parallel can have different column counts. Select the actual next cell.
inline Address Move(Address a,int dx,int dy){
    a.x+=dx;a.y+=dy;
    if(a.x<0){a.x+=a.w;--a.lon;}
    if(a.x>=a.w){a.x-=a.w;++a.lon;}
    if(a.y<0||a.y>=a.h){
        if(a.y<0){
            if(a.lat==89){a.lon+=180;a.y=-1-a.y;}
            else {++a.lat;a.y+=a.h;}
        }else{
            if(a.lat==-90){a.lon+=180;a.y=2*a.h-1-a.y;}
            else {--a.lat;a.y-=a.h;}
        }
        const int w=Width(a.lat,a.h);
        a.x=(2*a.x+1)*w/(2*a.w);a.w=w;
    }
    if(a.lon>=180)a.lon-=360;
    if(a.lon< -180)a.lon+=360;
    return a;
}
struct Header {uint64_t source;uint32_t pages,crc;};
struct Page {
    uint64_t mask; // group summaries in bit order
    uint32_t middle,midCRC,offset,length,crc,count;
    int16_t low,high,peak;
    uint16_t xy; // 7+7 bits local coordinates and sign
    uint8_t dir,power;
    int16_t peakEnd;
    uint32_t padding;
};
static_assert(sizeof(Header)==16&&sizeof(Page)==48);
inline uint32_t DirectoryCRC(const Header& h,const void* pages){
    return World50CRC(static_cast<const uint8_t*>(pages),h.pages*sizeof(Page),
                      World50CRC(reinterpret_cast<const uint8_t*>(&h),12));
}
inline void Require(bool ok){if(!ok)throw std::runtime_error("Invalid World50Snake page");}
template<class T> inline T Read(const uint8_t* p){T v;std::memcpy(&v,p,sizeof(v));return v;}
struct Link {
    uint16_t xy{}; // row-major within native 128-square block
    uint8_t dir{},power{};
    bool ridge{},wet{};
    int8_t shape{};
    int16_t z[5]{},end{};
};
inline unsigned Zig(int v){return unsigned(v<0?-2*v-1:2*v);}
inline int Unzig(unsigned v){return (v&1)?-int((v+1)/2):int(v/2);}
inline int16_t Height(int v){Require(v>=INT16_MIN&&v<=INT16_MAX);return int16_t(v);}
inline constexpr int8_t Shapes[]{0,1,-1,2,-2,127};
// A byte for topology. Positions and heights use deltas. Two small
// transverse residuals share each byte. Code 15 escapes to a full varint.
struct Encoder {
    std::vector<uint8_t>& bytes;
    unsigned previous{};
    int z{};
    void Var(unsigned v){
        while(v>=128){bytes.push_back(uint8_t(v|128));v>>=7;}
        bytes.push_back(uint8_t(v));
    }
    void Write(const Link& a){
        Var(((a.xy-previous)<<4)|a.power);previous=a.xy;
        unsigned shape=0;while(Shapes[shape]!=a.shape)++shape;
        bytes.push_back(uint8_t(a.dir|(a.ridge<<3)|(shape<<4)|(a.wet<<7)));
        Var(Zig(a.z[2]-z));z=a.z[2];Var(unsigned(std::abs(a.end-z)));
        for(int i:{0,3}){
            const auto x=Zig(a.z[i]-z),y=Zig(a.z[i+1]-z);
            bytes.push_back(uint8_t(std::min(x,15u)|(std::min(y,15u)<<4)));
            if(x>=15)Var(x);
            if(y>=15)Var(y);
        }
    }
};
struct Decoder {
    const uint8_t *p,*end;
    unsigned previous{};
    int z{};
    unsigned Byte(){Require(p<end);return *p++;}
    unsigned Var(){
        unsigned result=0;
        for(unsigned shift=0;shift<=14;shift+=7){
            const unsigned x=Byte();result|=(x&127)<<shift;
            if(x<128)return result;
        }
        throw std::runtime_error("World50Snake varint");
    }
    Link Next(){
        Link a;
        const auto delta=Var();
        a.power=uint8_t(delta&15);
        previous+=delta>>4;Require(a.power&&previous<Side*Side);a.xy=uint16_t(previous);
        const unsigned tag=Byte(),shape=(tag>>4)&7;
        Require(shape<std::size(Shapes));
        a.dir=uint8_t(tag&7);a.ridge=(tag&8)!=0;a.wet=(tag&128)!=0;a.shape=Shapes[shape];
        z+=Unzig(Var());a.z[2]=Height(z);
        a.end=Height(z+(a.ridge?1:-1)*int(Var()));
        Require(a.z[2]!=Missing&&a.end!=Missing);
        for(int i:{0,3}){
            const auto codes=Byte();
            unsigned x=codes&15,y=codes>>4;
            if(x==15)x=Var();
            if(y==15)y=Var();
            a.z[i]=Height(z+Unzig(x));a.z[i+1]=Height(z+Unzig(y));
        }
        if(a.shape!=127)for(auto v:a.z)Require(v!=Missing);
        return a;
    }
};
}

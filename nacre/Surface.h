#pragma once
#include <array>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>

namespace OASIS::Nacre {
// Coordinates are absolute on the sheet. Only the Vulkan window moves.
struct Surface {
    static constexpr int side=64, span=512, bytes=span*span;
    static constexpr double pitch=.04;
    using Key=std::pair<int,int>;
    using Tile=std::array<int8_t,side*side>; // signed millimetres
    std::map<Key,Tile> tiles;
    // Derived 16 cm field for distant tracks. Only touched blocks are updated.
    using Coarse=std::array<int8_t,256>;
    std::map<Key,Coarse> coarse;
    static constexpr int farSpan=256, storage=bytes+farSpan*farSpan;
    void rebuild(Key k){
        const auto& src=tiles.at(k);
        auto& dst=coarse[k];
        for(int j=0;j<16;j++)for(int i=0;i<16;i++){
            int total=0;
            for(int y=0;y<4;y++)for(int x=0;x<4;x++)total+=src[offset(i*4+x,j*4+y)];
            dst[j*16+i]=int8_t(total/16);
        }
    }
    std::set<Key> dirty,refresh;
    uint64_t revision=1;

    static int cell(double m){return int(std::floor(m/pitch));}
    static int tile(int i){return i>=0?i/side:(i+1)/side-1;}
    static int offset(int x,int z){return (z&63)*side+(x&63);}
    int sample(int x,int z) const {
        auto it=tiles.find({tile(x),tile(z)});
        return it==tiles.end()?0:it->second[offset(x,z)];
    }
    float support(double x,double z) const {
        int i=cell(x),j=cell(z),sum=0;
        // The contact patch bridges individual lugs.
        for(int u=-1;u<=1;++u)for(int v=-1;v<=1;++v)sum+=sample(i+u,j+v);
        return sum*(.001f/9);
    }
    void stamp(double x,double z,double angle,double phase,bool rear){
        const double c=std::cos(angle),s=std::sin(angle);
        const double width=rear?.135:.112;
        int i=cell(x),j=cell(z);
        for(int y=j-5;y<=j+5;++y)for(int k=i-5;k<=i+5;++k){
            double dx=k*pitch-x,dz=y*pitch-z;
            double across=std::abs(c*dx+s*dz),along=s*dx-c*dz;
            if(std::abs(along)>.047||across>=width+.056)continue;
            double edge=across-width;
            double lug=std::abs(std::remainder(phase+along-across*.64,.172));
            int mm=edge<0 ? -int((rear?36:27)+33*std::clamp((.052-lug)*40.,0.,1.))
                          : int(24*(1.-std::abs(edge-.028)/.028));
            Key key{tile(k),tile(y)};
            auto& h=tiles[key][offset(k,y)];
            // Ridged material never fills a neighbouring rut and stationary
            // wheels cannot excavate the ground by repeating a frame.
            if((mm<0&&mm<h)||(mm>0&&h>=0&&mm>h)){
                h=int8_t(mm);dirty.insert(key);refresh.insert(key);++revision;
            }
        }
    }
    void window(void* dest,int left,int top) const {
        auto p=static_cast<int8_t*>(dest);
        auto farField=p+bytes;
        std::memset(farField,0,farSpan*farSpan);
        for(int j=0;j<16;j++)for(int i=0;i<16;i++){
            auto t=coarse.find({tile(left)+i-4,tile(top)+j-4});
            if(t==coarse.end())continue;
            for(int y=0;y<16;y++)std::memcpy(farField+(j*16+y)*farSpan+i*16,t->second.data()+y*16,16);
        }
        for(int j=0;j<span;j+=side)for(int i=0;i<span;i+=side){
            auto t=tiles.find({tile(left+i),tile(top+j)});
            for(int y=0;y<side;y++){
                auto row=p+(j+y)*span+i;
                if(t==tiles.end())std::memset(row,0,side);
                else std::memcpy(row,t->second.data()+y*side,side);
            }
        }
    }
};
}

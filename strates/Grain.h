#pragma once
#include "../maree/World.h"
#include <bit>
namespace OASIS::Strates {
using Point=std::array<int,3>;

// A 32 mm repeat unit with a solid rim. Pores never touch a second side,
// so each boundary can reuse a mesh independently of its five neighbours.
struct Grain {
    static constexpr int side=32,variants=16;
    static constexpr bool native(unsigned v){return v>=8&&v<14;}
    static int variant(Point p,int d){
        uint32_t h=uint32_t(p[0]>>5)*73856093u ^ uint32_t(p[1]>>5)*19349663u ^
                   uint32_t(p[2]>>5)*83492791u ^ uint32_t(d)*2654435761u;
        return Maree::hash(h)&(variants-1);
    }
    using Mask=std::array<uint32_t,side>;
    static const Mask& mask(int n){
        static const auto table=[]{
            std::array<Mask,variants> m{};
            for(int i=0;i<variants;i++){
                auto seed=Maree::hash(971+i);
                // Broken cleavage lines and pockets, all one grain deep.
                int x=3+int(seed%8),y=4+int((seed>>8)%6);
                auto slit=[&](int x,int y,int w,int h){
                    for(int v=y;v<y+h;v++)m[i][v]|=((1u<<w)-1)<<x;
                };
                slit(x,y,9+i%6,1);slit(x+5,y+1,7+i%5,2);
                slit(x+10,y+3,6,1);slit(15-i%9,17+i%4,4+i%8,3);
                slit(21+i%5,22+i%6,2,2);slit(2+i%4,25+i%4,1,1);
            }
            return m;
        }();
        return table[n];
    }
    static unsigned holeCount(int v){
        static const auto count=[]{
            std::array<unsigned,variants> c{};
            for(int i=0;i<variants;i++)for(auto row:mask(i))c[i]+=std::popcount(row);
            return c;
        }();
        return count[v];
    }
    static bool pore(Point p){
        for(int i=0;i<3;i++){
            int a=p[i]&31;
            if(a==0||a==31){
                int d=2*i+(a==31);
                return (mask(variant(p,d))[p[(i+2)%3]&31]>>(p[(i+1)%3]&31))&1;
            }
        }
        return false;
    }
    // Same integer law in crystal.frag. This is a volumetric mineral
    // assignment, including untouched, buried grains and newly opened cuts.
    static unsigned mineral(Point p,unsigned type){
        if(!native(type))return type;
        int x=p[0],y=p[1],z=p[2];
        auto ridge=[](int q){return std::abs((q&127)-64);};
        int band=(y*3+x+2*z+ridge(x-z)+ridge(y+z)/2+
                  std::abs(((x*3+y+z)&511)-256)/2+ridge(2*x+3*z)/3)&255;
        unsigned h=uint32_t(x)*1597334677u ^ uint32_t(y)*3812015801u ^ uint32_t(z)*2798796415u;
        h=(h^(h>>16))*2246822519u;
        if(band<4||h>>26==0)return 6;
        if(band<11||h>>26==1)return 5;
        if(band>238)return 4;
        if(type==8)return 1+unsigned((band+ridge(x+y-z))%256)/86;
        return type-7;
    }
    // Enumerate exactly the same missing cells when opening an edited brick.
    template<class Emit> static void holes(Point base,Emit emit){
        for(int d=0;d<6;d++){
            const auto& rows=mask(variant(base,d));
            for(int v=0;v<32;v++)for(auto bits=rows[v];bits;bits&=bits-1){
                auto p=base;
                int a=d/2;
                p[a]+=(d&1)*31;p[(a+1)%3]+=std::countr_zero(bits);p[(a+2)%3]+=v;
                emit(p);
            }
        }
    }
};
}

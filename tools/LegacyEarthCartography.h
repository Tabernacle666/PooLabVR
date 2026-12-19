#pragma once
// CPU regression baseline only. Never linked into the engine.
#include "../src/core/EarthAtlas.h"
#include <cstddef>

namespace OASIS {
// Linear, land-premultiplied RGB and land coverage. Filtering categorical
// biome IDs would manufacture unrelated climates and dark halos at sea.
struct EarthCartography {
    uint32_t width{},height{};
    std::vector<std::byte> bytes;
    std::vector<uint64_t> offsets;
    using Pixel=std::array<uint8_t,4>;
    static constexpr Pixel Color(uint8_t biome){
        const auto style=EarthBiomes[biome];
        if(style.bed==EarthBed::Eau)return {0,0,0,0};
        return {EarthLinearByte(style.rgb>>16),EarthLinearByte(style.rgb>>8),EarthLinearByte(style.rgb),255};
    }
    explicit EarthCartography(const EarthAtlas& atlas){
        const auto& grid=atlas.world_;
        width=grid.w/3;height=grid.h/3; // replay at the retired 3-minute resolution
        size_t size=0;
        for(auto w=width,h=height;;w=std::max(1u,w/2),h=std::max(1u,h/2)){
            offsets.push_back(size);size+=size_t(w)*h*4;
            if(w==1&&h==1)break;
        }
        bytes.resize(size);
        const auto write=[&](size_t i,Pixel color){
            for(unsigned c=0;c<4;++c)bytes[i*4+c]=std::byte(color[c]);
        };
        for(uint32_t y=0;y<height;++y){
            const bool polar=90.-(y+.5)*180./height>=EarthAtlas::PolarIceLatitude;
            for(uint32_t x=0;x<width;++x){
                const size_t i=size_t(y)*width+x;
                const auto b=grid.At({90.-(y+.5)*180./height,(x+.5)*360./width-180.}).biome;
                write(i,Color(polar&&b==0?15:b));
            }
        }
        // Resolve regional overrides with the same query used by contacts.
        for(const auto& region:atlas.detail_){
            const auto ix=[&](double lon){return uint32_t(std::clamp((180.+lon)*width/360.,0.,double(width)));};
            const auto iy=[&](double lat){return uint32_t(std::clamp((90.-lat)*height/180.,0.,double(height)));};
            for(auto y=iy(region.north);y<std::min(height,iy(region.south)+1);++y)
                for(auto x=ix(region.west);x<std::min(width,ix(region.east)+1);++x){
                    const EarthGeo::Coord p{90.-(y+.5)*180./height,(x+.5)*360./width-180.};
                    write(size_t(y)*width+x,Color(atlas.At(p).biome));
                }
        }
        // 7200 x 3600 has odd intermediate levels. Include the last row
        // and column even when a dimension is no longer divisible by two.
        uint32_t w=width,h=height;
        for(size_t m=1;m<offsets.size();++m){
            const auto nw=std::max(1u,w/2),nh=std::max(1u,h/2);
            const auto* src=bytes.data()+offsets[m-1];
            auto* dst=bytes.data()+offsets[m];
            for(uint32_t y=0;y<nh;++y)for(uint32_t x=0;x<nw;++x){
                const auto x0=x*w/nw,x1=(x+1)*w/nw,y0=y*h/nh,y1=(y+1)*h/nh;
                const auto n=(x1-x0)*(y1-y0);
                unsigned sum[4]{};
                for(auto v=y0;v<y1;++v)for(auto u=x0;u<x1;++u)
                    for(unsigned c=0;c<4;++c)sum[c]+=std::to_integer<unsigned>(src[(size_t(v)*w+u)*4+c]);
                for(auto value:sum)*dst++=std::byte(uint8_t((value+n/2)/n));
            }
            w=nw;h=nh;
        }
    }
};
}

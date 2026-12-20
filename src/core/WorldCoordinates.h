#pragma once
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace OASIS {
struct WorldPoint {
    double x{},y{},z{};
    constexpr WorldPoint operator-(WorldPoint b)const{return {x-b.x,y-b.y,z-b.z};}
    constexpr WorldPoint operator+(WorldPoint b)const{return {x+b.x,y+b.y,z+b.z};}
    constexpr WorldPoint operator*(double s)const{return {x*s,y*s,z*s};}
    double Length()const{return std::hypot(x,y,z);}
};
struct RelativePoint {float x,y,z;};
constexpr RelativePoint RelativeTo(WorldPoint p,WorldPoint origin){
    const auto d=p-origin;
    return {float(d.x),float(d.y),float(d.z)};
}
struct SplitWorldPoint {RelativePoint high,low;};
constexpr SplitWorldPoint SplitPosition(WorldPoint p){
    const RelativePoint high{float(p.x),float(p.y),float(p.z)};
    return {high,RelativeTo(p,{high.x,high.y,high.z})};
}
struct WorldFrame {
    WorldPoint player,acceleration;
    constexpr RelativePoint Render(WorldPoint p)const{return RelativeTo(p,player);}
    constexpr RelativePoint Trace(WorldPoint p)const{return RelativeTo(p,acceleration);}
    constexpr RelativePoint RayOrigin()const{return Trace(player);}
};
struct Planet {
    static constexpr double Radius=6371000.;
    WorldPoint center{0,-Radius,0};
    // Local vertical intersection on the campus side of the sphere.
    // Rationalize the sag to preserve small offsets around the tangent point.
    double TangentHeight(double x,double z)const noexcept{
        const double dx=x-center.x,dz=z-center.z,r2=dx*dx+dz*dz;
        return center.y+Radius-r2/(Radius+std::sqrt(Radius*Radius-r2));
    }
    double Altitude(WorldPoint p)const noexcept{return (p-center).Length()-Radius;}
    WorldPoint Up(WorldPoint p)const{
        const auto delta=p-center;
        const double length=delta.Length();
        if(!(length>0))throw std::domain_error("Undefined radial direction");
        return delta*(1./length);
    }
    WorldPoint Surface(WorldPoint p,double height=0)const{return center+Up(p)*(Radius+height);}
};
inline int64_t SectorIndex(double position,double step){
    if(!(step>0.)||!std::isfinite(step))throw std::invalid_argument("Invalid sector step");
    const double index=std::floor(position/step);
    if(!(index>=-0x1p63&&index<0x1p63))throw std::out_of_range("Invalid world sector");
    return static_cast<int64_t>(index);
}
struct GpuTileKey {
    // Preserve the aggregate prefix for surface producers. Layer is a producer tag.
    int64_t x{},z{};
    int32_t layer{};
    int64_t y{};
    static GpuTileKey At(WorldPoint p,double step,int32_t tag=0){
        return {SectorIndex(p.x,step),SectorIndex(p.z,step),tag,SectorIndex(p.y,step)};
    }
    GpuTileKey Cohort(int64_t width)const{
        if(width<=0)throw std::invalid_argument("Invalid spatial cohort");
        const auto axis=[width](int64_t cell){return cell/width-int64_t(cell%width<0);};
        return {axis(x),axis(z),layer,axis(y)};
    }
    WorldPoint Center(double step)const{return {(double(x)+.5)*step,(double(y)+.5)*step,(double(z)+.5)*step};}
    bool operator==(const GpuTileKey&)const=default;
    bool operator<(const GpuTileKey& b)const noexcept{
        if(x!=b.x)return x<b.x;
        if(z!=b.z)return z<b.z;
        if(y!=b.y)return y<b.y;
        return layer<b.layer;
    }
};
}

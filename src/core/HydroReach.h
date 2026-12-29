#pragma once
#include "EarthGeo.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <unordered_map>
#include <vector>

namespace OASIS {
// H1 has two surfaces over one constrained triangulation. Coordinates in
// the archive are local east/north offsets in the game's spherical chart.
struct HydroReach {
    struct Node {float x,y,d,prediction,control;};
    struct Face {uint32_t a,b,c;};
    struct Sample {double height,distance;bool water;};
    struct Vertex {RelativePoint p;float distance;};
    static_assert(sizeof(Node)==20&&sizeof(Face)==12&&sizeof(Vertex)==16);
    double lat{},lon{},cell{},width{},cosine{},diameter{};
    WorldPoint up,origin;
    uint32_t water{};
    std::vector<Node> nodes;
    std::vector<Face> faces;
    std::vector<Vertex> projected[2];
    std::unordered_map<uint64_t,std::vector<uint32_t>> bins;
    static uint64_t Key(int x,int y){return uint64_t(uint32_t(y))<<32|uint32_t(x);}
    explicit HydroReach(std::span<const uint8_t> bytes,std::stop_token stop={}){
        const auto require=[](bool ok){if(!ok)throw std::runtime_error("Invalid H1 hydrography");};
        require(bytes.size()>=44&&!std::memcmp(bytes.data(),"HYDRO001",8));
        auto read=[&](size_t i,auto& x){std::memcpy(&x,bytes.data()+i,sizeof(x));};
        float pitch{},span{};
        uint32_t n{},m{};
        read(8,lat);read(16,lon);read(24,pitch);read(28,span);read(32,n);read(36,m);read(40,water);
        require(std::abs(lat)<90&&std::abs(lon)<=180&&span>pitch&&pitch>0&&span<Planet::Radius&&
                n&&water&&water<m&&44ull+20ull*n+12ull*m==bytes.size()&&
                16ull*(n+uint64_t(m))<=UINT32_MAX);
        width=span;cell=std::sqrt(double(pitch)*span);
        cosine=std::cos(lat*EarthGeo::Rad);
        up=EarthGeo::Direction(lat,lon);origin=up*Planet::Radius;
        nodes.resize(n);faces.resize(m);
        std::memcpy(nodes.data(),bytes.data()+44,n*sizeof(Node));
        std::memcpy(faces.data(),bytes.data()+44+n*sizeof(Node),m*sizeof(Face));
        for(auto& out:projected)out.reserve(n);
        for(const auto& v:nodes){
            if(stop.stop_requested())throw std::runtime_error("H1 import cancelled");
            require(std::abs(v.x)<Planet::Radius&&std::abs(v.y)<Planet::Radius&&
                    std::abs(v.x/cell)<INT32_MAX&&std::abs(v.y/cell)<INT32_MAX&&
                    std::abs(v.d)<Planet::Radius&&std::abs(v.prediction)<Planet::Radius&&
                    std::abs(v.control)<Planet::Radius);
            diameter=std::max(diameter,2.*std::hypot(v.x,v.y));
            const auto dir=EarthGeo::Direction(lat+v.y/(Planet::Radius*EarthGeo::Rad),
                lon+v.x/(Planet::Radius*EarthGeo::Rad*cosine));
            for(unsigned k=0;k<2;++k){
                const double h=k?v.control:v.prediction;
                projected[k].push_back({RelativeTo(dir*(Planet::Radius+h),origin),v.d});
            }
        }
        for(uint32_t i=0;i<m;++i){
            const auto [a,b,c]=faces[i];
            require(a<n&&b<n&&c<n);
            const Node &u=nodes[a],&v=nodes[b],&w=nodes[c];
            auto bin=[&](float f){return int(std::floor(f/cell));};
            const int x0=bin(std::min({u.x,v.x,w.x})),x1=bin(std::max({u.x,v.x,w.x}));
            const int y0=bin(std::min({u.y,v.y,w.y})),y1=bin(std::max({u.y,v.y,w.y}));
            require(uint64_t(int64_t(x1)-x0+1)*uint64_t(int64_t(y1)-y0+1)<=n);
            for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x)bins[Key(x,y)].push_back(i);
        }
        require(At(up,false).has_value());
    }
    std::optional<Sample> At(WorldPoint relative,bool control)const{
        const auto geo=EarthGeo::Geographic(relative);
        const double x=std::remainder(geo.lon-lon,360.)*EarthGeo::Rad*Planet::Radius*cosine;
        const double y=(geo.lat-lat)*EarthGeo::Rad*Planet::Radius;
        if(!(std::abs(x/cell)<INT32_MAX&&std::abs(y/cell)<INT32_MAX))return {};
        const auto found=bins.find(Key(int(std::floor(x/cell)),int(std::floor(y/cell))));
        if(found==bins.end())return {};
        for(auto i:found->second){
            const auto [a,b,c]=faces[i];
            const Node &u=nodes[a],&v=nodes[b],&w=nodes[c];
            const double vx=double(v.x)-u.x,vy=double(v.y)-u.y,wx=double(w.x)-u.x,wy=double(w.y)-u.y;
            const double area=vx*wy-vy*wx;
            if(!area)continue;
            const double t=((x-u.x)*wy-(y-u.y)*wx)/area,s=((y-u.y)*vx-(x-u.x)*vy)/area;
            if(t<0||s<0||s+t>1)continue;
            auto interp=[&](float Node::*field){return (1-t-s)*(u.*field)+t*(v.*field)+s*(w.*field);};
            return Sample{interp(control?&Node::control:&Node::prediction),interp(&Node::d),i<water};
        }
        return {};
    }
};
}

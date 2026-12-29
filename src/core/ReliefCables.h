#pragma once
#include "EarthGeo.h"
#include "World50Gpu.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <vector>

namespace OASIS {
namespace Snake {class Archive;}
// C1 contains oriented relief alone. The mapping retains all five samples,
// the across-track pitch and the break interval for subsequent extrusion.
struct ReliefCables {
    struct Arc {
        uint32_t source,target,area;
        float pitch;
        int16_t z[5],end;
        int8_t polarity,shape;
        uint8_t order,wet;
        // Signed offset in metres, positive on the right looking downstream
        // (uphill for a ridge). Never invent heights beyond the measured span.
        std::optional<double> TransverseHeight(double metres)const{
            const double x=metres/pitch;
            if(shape==127||!std::isfinite(x)||std::abs(x)>2.)return {};
            if(shape==0){
                // The same orthogonal quadratic as Fit, anchored at z[2].
                const double slope=(-2.*z[0]-z[1]+z[3]+2.*z[4])/10.;
                const double curve=(2.*z[0]-z[1]-2.*z[2]-z[3]+2.*z[4])/14.;
                return z[2]+x*(slope+x*curve);
            }
            const int split=shape<0?shape+3:shape+2;
            double left=0.,right=0.;
            for(int i=0;i<5;++i)(i<split?left:right)+=z[i];
            const double jump=right/(5-split)-left/split;
            const double edge=split-2.5;
            return z[2]+jump*(int(x>=edge)-int(0.>=edge));
        }
    };
    struct Segment {RelativePoint start;float signedPower;RelativePoint end;float diameter;};
    static_assert(sizeof(Segment)==32&&sizeof(Arc)==32);
    struct Packet {
        WorldPoint center;
        double radius{},tangent{};
        uint32_t first{},count{};
    };
    std::vector<Segment> segments;
    std::vector<Packet> packets;
    std::vector<uint32_t> profileForSegment;
    std::span<const uint8_t> records;
    Snake::Archive* snake{};
    double floorRadius=Planet::Radius;
    Arc Profile(size_t i)const{
        if(i>=records.size()/sizeof(Arc))throw std::out_of_range("C1 profile");
        Arc a;
        std::memcpy(&a,records.data()+sizeof(a)*i,sizeof(a));
        return a;
    }
    ReliefCables()=default;
    explicit ReliefCables(std::span<const uint8_t> bytes,std::stop_token stop={}){
        auto require=[](bool valid){if(!valid)throw std::runtime_error("Invalid relief cable");};
        require(bytes.size()>=16&&!std::memcmp(bytes.data(),"CABLES01",8));
        uint32_t grid,stride;
        std::memcpy(&grid,bytes.data()+8,4);std::memcpy(&stride,bytes.data()+12,4);
        const auto rows=uint32_t(std::ceil(Planet::Radius*EarthGeo::Rad/50.));
        require(grid==(rows+WorldBlock-1)/WorldBlock&&stride==sizeof(Arc));
        records=bytes.subspan(16);
        const auto w=360*grid,h=180*grid;
        const size_t count=records.size()/stride;
        require(records.size()%stride==0&&count<=2ull*w*h);
        auto key=[&](uint32_t id){return (id/w/grid)*360+(id%w/grid);};
        std::vector<Packet> bins(180*360);
        uint32_t maximum[2]{};
        for(size_t i=0;i<count;++i){
            if(stop.stop_requested())throw std::runtime_error("C1 cancelled");
            auto a=Profile(i);
            require(a.source<w*h&&a.target<w*h&&a.source!=a.target&&a.area&&a.area<=w*h&&a.order);
            const auto y=a.source/w,t=a.target/w;
            const int dx=std::abs(int(a.source%w)-int(a.target%w));
            const bool pole=y==t&&(y==0||y==h-1)&&std::abs(dx-int(w/2))<=1;
            require(pole||(std::abs(int(y)-int(t))<=1&&std::min(dx,int(w)-dx)<=1));
            require((a.polarity==1||a.polarity==-1)&&a.z[2]!=INT16_MIN&&a.end!=INT16_MIN&&
                    a.polarity*(a.end-a.z[2])>=0&&std::isfinite(a.pitch)&&a.pitch>0&&
                    (a.shape==127||std::abs(int(a.shape))<=2));
            if(a.shape!=127)for(auto v:a.z)require(v!=INT16_MIN);
            auto& peak=maximum[a.polarity<0];
            peak=std::max(peak,a.area);
            floorRadius=std::min(floorRadius,Planet::Radius+std::min(a.z[2],a.end));
            ++bins[key(a.source)].count;
        }
        // One contiguous span per occupied degree. This groups both signs,
        // including links whose target is across the antimeridian.
        uint32_t first=0;
        for(unsigned k=0;k<bins.size();++k){
            auto& bin=bins[k];
            if(!bin.count)continue;
            bin.center=EarthGeo::Direction(89.5-k/360,k%360-179.5)*Planet::Radius;
            bin.first=first;first+=bin.count;bin.count=0;
        }
        segments.resize(count);
        profileForSegment.resize(count);
        // Sample a quadratic B-spline at internal knots of each chain.
        // A junction, pole crossing or endpoint stays fixed. Elevations and
        // original profiles are untouched, including at the date line.
        struct Knot {int8_t dx{},dy{};uint8_t in{};bool out{};};
        for(int sign:{1,-1}){
            if(!maximum[sign<0])continue;
            std::vector<Knot> knots(w*h);
            for(size_t i=0;i<count;++i){
                if(stop.stop_requested())throw std::runtime_error("C1 cancelled");
                auto a=Profile(i);
                if(a.polarity!=sign)continue;
                auto& from=knots[a.source];auto& to=knots[a.target];
                require(!from.out);
                from.out=true;++to.in;
                int dx=int(a.target%w)-int(a.source%w),dy=int(a.target/w)-int(a.source/w);
                if(dx>1)dx-=int(w);
                else if(dx< -1)dx+=int(w);
                if(std::abs(dx)>1){from.in=to.in=2;continue;}
                from.dx+=int8_t(dx);from.dy+=int8_t(dy);
                to.dx-=int8_t(dx);to.dy-=int8_t(dy);
            }
            const auto point=[&](uint32_t id,int z){
                const auto& knot=knots[id];
                const double scale=(knot.in==1&&knot.out) ? .25 : 0.;
                const double y=id/w+.5+scale*knot.dy,x=id%w+.5+scale*knot.dx;
                return EarthGeo::Direction(90.-y/grid,x/grid-180.)*(Planet::Radius+z);
            };
            for(size_t i=0;i<count;++i){
                if(stop.stop_requested())throw std::runtime_error("C1 cancelled");
                auto a=Profile(i);
                if(a.polarity!=sign)continue;
                auto& bin=bins[key(a.source)];
                const auto p=point(a.source,a.z[2]),q=point(a.target,a.end);
                bin.radius=std::max({bin.radius,(p-bin.center).Length(),(q-bin.center).Length()});
                const double high=Planet::Radius+std::max(a.z[2],a.end);
                bin.tangent=std::max(bin.tangent,high);
                const float weight=std::log2(1.f+float(a.area));
                const float power=weight/std::log2(1.f+float(maximum[a.polarity<0]));
                const uint32_t at=bin.first+bin.count++;
                segments[at]={RelativeTo(p,{}),a.polarity*power,RelativeTo(q,{}),std::sqrt(weight*power)};
                profileForSegment[at]=uint32_t(i);
            }
        }
        for(auto& bin:bins)if(bin.count){
            bin.tangent=std::sqrt(bin.tangent*bin.tangent-floorRadius*floorRadius);
            packets.push_back(bin);
        }
    }
};
}

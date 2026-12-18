#pragma once
#include "../core/WorldCoordinates.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace OASIS::VehicleLab {
// Keep the physical centreline only. Intermediate XR frames generate
// neither root queries nor render jobs. The order resolves tyre crossings.
template<class Wheel,std::size_t N> class GrassTravel {
    using Wheels=std::array<Wheel,N>;
    Wheels last_{};
public:
    struct Knot { WorldPoint point; uint64_t order; };
private:
    std::array<std::vector<Knot>,N> paths_;
    uint64_t order_{};
    bool moving_{};
    int64_t time_{},phase_{};
    static constexpr int64_t Second=1'000'000'000,Rate=24;

    static bool Valid(const Wheel& w){
        if(!w.touching||!(w.halfWidth>0.f)||!std::isfinite(w.halfWidth))return false;
        const auto p=w.Position();
        return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);
    }
    static bool Moved(WorldPoint d){return d.x!=0.||d.y!=0.||d.z!=0.;}
    void Extend(std::size_t i,WorldPoint a,WorldPoint b){
        auto& path=paths_[i];
        if(path.empty())path.push_back({a,0});
        path.push_back({b,++order_});
    }
    template<class Sweep> void Finish(Sweep& sweep){
        for(std::size_t i=0;i<N;++i)if(!paths_[i].empty()){
            sweep(std::span<const Knot>(paths_[i]),last_[i]);
            paths_[i].clear();
        }
    }
public:
    template<class Sweep> void Advance(Wheels next,int64_t now,Sweep&& sweep){
        bool boundary=false,motion=false;
        for(std::size_t i=0;i<N;++i){
            auto& b=next[i];const auto& a=last_[i];
            b.touching=Valid(b);
            if(!a.touching||!b.touching||a.relocation!=b.relocation||a.halfWidth!=b.halfWidth)
                boundary|=a.touching||b.touching;
            else motion|=Moved(b.Position()-a.Position());
        }
        if(!motion&&!boundary){
            if(moving_)Finish(sweep);
            moving_=false;
            return;
        }
        if(boundary)Finish(sweep);
        for(std::size_t i=0;i<N;++i){
            const auto& a=last_[i];const auto& b=next[i];
            if(!b.touching)continue;
            if(!a.touching||a.relocation!=b.relocation)Extend(i,b.Position(),b.Position());
            else if(Moved(b.Position()-a.Position())||a.halfWidth!=b.halfWidth)
                Extend(i,a.Position(),b.Position());
        }
        // Select the nearest available XR frame while moving. Contact,
        // first motion and slow frames consume the current stroke directly.
        // Fractional phase survives normal frame jitter, never a backlog.
        const auto dt=now>time_?uint64_t(now)-uint64_t(time_):0;
        const bool immediate=boundary||!moving_||!dt||dt>=uint64_t(Second/Rate);
        const auto step=immediate?0:int64_t(dt)*Rate;
        phase_=immediate?0:phase_+step;
        time_=now;moving_=motion;last_=next;
        if(immediate||phase_+step/2>=Second){
            if(!immediate)phase_-=Second;
            Finish(sweep);
        }
    }
};
}

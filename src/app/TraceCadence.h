#pragma once
#include <cstdint>

namespace OASIS {
// Sample a continuous trace on the nearest available display frame. Contact
// boundaries and slow frames consume the current state without a catch-up loop.
class TraceCadence {
public:
    static constexpr int64_t Rate=24;
private:
    static constexpr int64_t Second=1'000'000'000;
    int64_t time_{},phase_{};
public:
    bool Due(int64_t now,bool first){
        const auto dt=now>time_?uint64_t(now)-uint64_t(time_):0;
        time_=now;
        if(first||!dt||dt>=uint64_t(Second/Rate)){phase_=0;return true;}
        const auto step=int64_t(dt)*Rate;
        phase_+=step;
        if(phase_+step/2<Second)return false;
        phase_-=Second;
        return true;
    }
};
}

#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>

namespace OASIS::Maree {
class FrameCost {
    using Clock = std::chrono::steady_clock;
    using Time = Clock::time_point;
    Time previous{}, start{}, draw{}, end{};
    std::array<std::array<double, 4>, 72> costs{};
    std::FILE* log{};
    std::array<double,72> intervals{};
    unsigned samples{}, validGpu{};
    double elapsed{}, work{}, gpuTime{};
    Time lastSubmit{};
    int lastState=-1;
    unsigned count{}, frame{}, mode{};
    static double ms(Time a, Time b) { return std::chrono::duration<double, std::milli>(b - a).count(); }
    void publish() {
        if (!log || !count) return;
        std::fprintf(log, "%u,%u,%u", frame, mode, count);
        for (unsigned j = 0; j < 4; j++) {
            std::array<double, 72> samples{};
            for (unsigned i = 0; i < count; i++) samples[i] = costs[i][j];
            std::sort(samples.begin(), samples.begin() + count);
            std::fprintf(log, ",%.4f,%.4f,%.4f", samples[count / 2], samples[95 * count / 100], samples[count - 1]);
        }
        std::fputc('\n', log);
        count = 0;
    }

  public:
    ~FrameCost() {
        publish();
        if (log) std::fclose(log);
    }
    void open(const char* path = "maree-cpu.csv") {
        log = std::fopen(path, "w");
        if (log)
            std::fputs("frame,mode,count,play_p50,play_p95,play_max,acquire_p50,acquire_p95,acquire_max,draw_p50,draw_"
                       "p95,draw_max,interval_p50,interval_p95,interval_max\n",
                       log);
    }
    void skip(){ previous={}; lastSubmit={}; lastState=-1; }
    void begin() { start = Clock::now(); }
    void prepared() { draw = Clock::now(); }
    void acquired() { end = Clock::now(); }
    template<class GameType>
    void measure(GameType& g,int detail,double gpuMs,uint64_t triangles) {
        auto now=Clock::now();
        int state=detail + 4*int(g.mode) + 16*int(g.menu) + 256*g.preview + 512*g.baseline;
        double delta=ms(lastSubmit,now);
        lastSubmit=now;
        if (!detail || state!=lastState || delta>500 || delta<=0) {
            lastState=state;
            samples=validGpu=0;
            elapsed=work=gpuTime=0;
            if(!detail) g.meter={};
            return;
        }
        intervals[samples++]=delta;
        elapsed+=delta;
        work+=ms(start,draw);
        if(gpuMs>=0){gpuTime+=gpuMs; ++validGpu;}
        if(elapsed<500 && samples<intervals.size()) return;
        std::sort(intervals.begin(),intervals.begin()+samples);
        g.meter={int(1000*samples/elapsed+.5),int(10*work/samples+.5),
                 validGpu?int(10*gpuTime/validGpu+.5):-1,
                 int(10*intervals[(95*samples-1)/100]+.5),int((triangles+500)/1000)};
        samples=validGpu=0;
        elapsed=work=gpuTime=0;
    }
    void submitted(unsigned scene) {
        auto done = Clock::now();
        ++frame;
        if (mode != scene) {
            publish();
            mode = scene;
            previous = {};
        }
        if (log && previous != Time{}) {
            costs[count++] = {ms(start, draw), ms(draw, end), ms(end, done), ms(previous, done)};
            if (count == costs.size()) publish();
        }
        previous = done;
    }
};
}

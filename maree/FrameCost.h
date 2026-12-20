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
    void begin() { start = Clock::now(); }
    void prepared() { draw = Clock::now(); }
    void acquired() { end = Clock::now(); }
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

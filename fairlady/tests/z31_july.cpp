// Reproduce Z31-17-juillet-0.6.0-r2.flac through the live bank.
// Optional argument: path to an independently decoded stereo PCM16 reference.
#include "../src/Bank.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <stdexcept>

using namespace fairlady;
int main(int argc, char** argv) {
    constexpr auto id = VehiclePreset::Z31July;
    constexpr int frames = 1024;
    constexpr int blocks = (28*48000 + frames-1)/frames;
    // One value per second, including the 512-frame tail in the last window.
    constexpr double rms[28] = {
        0.02801961, 0.03119101, 0.06467703, 0.22342647, 0.23848584, 0.13544924, 0.09699808,
        0.09806695, 0.09979697, 0.09468363, 0.09462749, 0.08864464, 0.07985390, 0.06154626,
        0.03108778, 0.03302172, 0.03328443, 0.28925315, 0.38937633, 0.31687235, 0.22230020,
        0.20776423, 0.17385512, 0.16898812, 0.16848789, 0.12794003, 0.13046785, 0.14596956
    };
    std::ifstream reference;
    if (argc > 1) {
        reference.open(argv[1], std::ios::binary);
        if (!reference) throw std::runtime_error("Cannot open PCM reference");
    }
    PowertrainSimulation sim;
    AudioParameters p;
    BuildFactoryPreset(id, sim.Config(), p);
    sim.Reset();
    sim.SetInstalled(ModuleType::Engine, true);
    sim.SetInstalled(ModuleType::TransferCase, false);
    sim.StartEngine();
    BankVoice voice(id);
    std::array<float,frames*2> stereo{};
    std::array<float,frames> monitor{};
    std::array<std::int16_t,frames*2> pcm{}, expected{};
    AudioMeters meters{};
    int tick=0, count=0, second=0;
    double energy=0;
    bool locked=false, kickdown=false;
    for (int b=0; b<blocks; ++b) {
        while (tick <= b*frames/200) {
            const float time=tick/240.f;
            auto ramp=[time](float start, float length) {
                const float v=std::clamp((time-start)/length,0.f,1.f);
                return v*v*(3-2*v);
            };
            const float pedal=.62f*ramp(1.6f,1.f)-.40f*ramp(9.7f,.38f)+.12f*ramp(13.f,1.3f)
                             +.66f*ramp(17.f,.32f)-.77f*ramp(22.f,.48f)-.23f*ramp(26.f,.4f);
            sim.SetControls(pedal, time<1.5f ? 1.f : 0.f);
            sim.Update(1.f/240.f);
            ++tick;
        }
        const auto& s=sim.State();
        if (s.gear==4 && s.converterLocked) locked=true;
        if (locked && s.gear==2 && s.throttle>.95f) kickdown=true;
        voice.Render(stereo.data(),frames,Capture(sim),p,meters,monitor.data());
        for (std::size_t i=0; i<stereo.size(); ++i) {
            if (!std::isfinite(stereo[i])) throw std::runtime_error("Non-finite sample");
            pcm[i]=static_cast<std::int16_t>(std::lrint(std::clamp(stereo[i],-1.f,1.f)*32767.f));
        }
        if (argc>1 && (!reference.read(reinterpret_cast<char*>(expected.data()),sizeof(expected)) || pcm!=expected)) {
            std::fprintf(stderr,"PCM mismatch at block %d\n",b);
            return 1;
        }
        for (int i=0; i<frames; ++i) {
            const double y=pcm[i*2]/32768.;
            energy+=y*y;
            ++count;
            if ((second<27 && count==48000) || (b==blocks-1 && i==frames-1)) {
                const double actual=std::sqrt(energy/count);
                if (std::abs(actual-rms[second])>.001+.04*rms[second]) {
                    std::fprintf(stderr,"Z31 RMS at %d s: %.8f vs %.8f\n",second,actual,rms[second]);
                    return 1;
                }
                ++second;
                count=0;
                energy=0;
            }
        }
    }
    if (argc>1 && reference.peek()!=EOF) throw std::runtime_error("Extra PCM samples");
    if (second!=28 || !kickdown) throw std::runtime_error("Incomplete Z31 drive");
    std::printf("Z31 0.6.0-r2: %d frames, 4th lock-up, kickdown to 2nd\n",blocks*frames);
}

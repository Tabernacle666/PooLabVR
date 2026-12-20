#pragma once
#include "Game.h"
#include <windows.h>
#include <mmsystem.h>
#include <objbase.h>
#include <sapi.h>

namespace OASIS::Maree {
class Sound {
    static constexpr unsigned frames = 512, rate = 48000;
    struct Block {
        WAVEHDR head{};
        std::array<short, frames * 2> samples{};
    };
    std::array<Block, 6> queue{};
    HWAVEOUT out{};
    ISpVoice* speech{};
    bool apartment{};
    int lastCue{};
    float phase{}, wash{}, blast{}, chirp{}, pan{}, engine{};
    uint32_t noise = 91;
    double lastEvent = -1;
    unsigned index{};
    void mix(Block& block, const Game& g) {
        bool flying = g.mode == Flight, walk = g.mode == Walk;
        float goal = flying ? 42 + g.pilot.velocity.len() * 1.9f : walk ? 27 : 54;
        for (unsigned i = 0; i < frames; i++) {
            noise = noise * 1664525u + 1013904223u;
            float white = float(noise >> 8) / 8388608.f - 1;
            engine += .001f * (goal - engine);
            phase += engine * tau / rate;
            if (phase > tau * 64) phase -= tau * 64;
            wash += .023f * (white - wash);
            float tone = .58f * std::sin(phase) + .23f * std::sin(phase * 2) + .14f * std::sin(phase * 5);
            float wind = wash * (walk ? .41f : .18f) * (1 + .44f * std::sin(phase / 64));
            float fx = blast * (wash * 2 + .38f * std::sin(phase * 1.5f)) + chirp * .27f * std::sin(phase * 12);
            blast *= .99979f;
            chirp *= .99947f;
            for (int j = 0; j < 2; j++) {
                float v = wind + tone * (flying ? .15f : .037f) + fx * (1 + (j ? pan : -pan));
                block.samples[2 * i + j] = short(26000 * std::clamp(v, -1.f, 1.f));
            }
        }
    }

  public:
    void open() {
        HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        apartment = SUCCEEDED(result);
        if (apartment || result == RPC_E_CHANGED_MODE)
            CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_INPROC_SERVER, IID_ISpVoice,
                             reinterpret_cast<void**>(&speech));
        WAVEFORMATEX format{WAVE_FORMAT_PCM, 2, rate, rate * 4, 4, 16, 0};
        if (waveOutOpen(&out, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            out = nullptr;
            return;
        }
        for (auto& b : queue) {
            b.head.lpData = reinterpret_cast<char*>(b.samples.data());
            b.head.dwBufferLength = sizeof(b.samples);
            if (waveOutPrepareHeader(out, &b.head, sizeof(WAVEHDR))) throw std::runtime_error("Maree audio");
        }
    }
    void play(const Game& g) {
        if (g.seat.cue != lastCue) {
            lastCue = g.seat.cue;
            static const wchar_t* const words[] = {L"", L"1", L"2", L"3", L"Snap"};
            if (!speech ||
                FAILED(speech->Speak(words[lastCue], SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML, nullptr))) {
                if (lastCue) chirp = lastCue == 4 ? 1.f : .6f;
            }
        }
        if (!out) return;
        auto right = g.rig.turn({1, 0, 0});
        double latest = lastEvent;
        for (auto& e : g.w.effects)
            if (e.born > lastEvent) {
                auto delta = e.a - g.camera;
                float gain = .55f / (1 + .04f * delta.len());
                if (e.type == 1 || e.type == 5)
                    blast = std::max(blast, gain);
                else
                    chirp = std::max(chirp, gain);
                pan = .65f * dot(delta.unit(), right);
                latest = std::max(e.born, latest);
            }
        lastEvent = latest;
        for (unsigned j = 0; j < queue.size(); j++) {
            auto& b = queue[index];
            if (b.head.dwFlags & WHDR_INQUEUE) break;
            mix(b, g);
            if (waveOutWrite(out, &b.head, sizeof(WAVEHDR))) break;
            index = (index + 1) % queue.size();
        }
    }
    ~Sound() {
        if (speech) speech->Release();
        if (apartment) CoUninitialize();
        if (out) {
            waveOutReset(out);
            for (auto& b : queue) waveOutUnprepareHeader(out, &b.head, sizeof(WAVEHDR));
            waveOutClose(out);
        }
    }
};
}

#pragma once

#include <Windows.h>
#include <xaudio2.h>
#include <wrl/client.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

#include "Rack.h"
#include "Studio.h"
#include "Loom.h"

namespace fairlady {

class XAudioOutput final {
public:
    XAudioOutput();
    ~XAudioOutput();

    XAudioOutput(const XAudioOutput&) = delete;
    XAudioOutput& operator=(const XAudioOutput&) = delete;

    bool Initialize();
    void Shutdown();
    [[nodiscard]] bool IsAvailable() const { return available_.load(); }

    void PublishLoom(std::shared_ptr<const wiring::Program> program,const wiring::Clock& clock,bool reset=false);
    void PublishStudio(const studio::Frame& frame,bool reset=false);
    studio::Levels StudioLevels()const;
    void LeaveStudio();
    void Publish(const Patch& patch,const AudioControlFrame& control,bool reset=false);
    void Silence();
    [[nodiscard]] AudioParameters Parameters() const;
    float TestClock(bool run,bool shortTest,bool gallardo,float idle,float limit);
    void ToggleMute();

    [[nodiscard]] AudioMeters Meters() const;
    [[nodiscard]] std::vector<float> Waveform() const;

private:
    struct BufferSlot {
        std::array<std::int16_t, 1024 * 2> pcm{};
        std::atomic<bool> inUse{false};
    };

    class VoiceCallback final : public IXAudio2VoiceCallback {
    public:
        explicit VoiceCallback(XAudioOutput& owner) : owner_(owner) {}
        void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
        void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
        void STDMETHODCALLTYPE OnStreamEnd() override {}
        void STDMETHODCALLTYPE OnBufferStart(void*) override {}
        void STDMETHODCALLTYPE OnBufferEnd(void* context) override;
        void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
        void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override;
    private:
        XAudioOutput& owner_;
    };

    Native native_{};
    void WorkerMain();
    bool SubmitSlot(BufferSlot& slot);

    mutable std::mutex stateMutex_;
    AudioControlFrame control_{};
    AudioParameters parameters_{};
    std::shared_ptr<studio::Synth> studioVoice_;
    studio::Frame studioFrame_{};
    studio::Levels studioLevels_{};
    int testFrame_=-1;
    bool shortTest_=false,gallardo_=false;
    float testIdle_=850,testLimit_=6500;
    AudioMeters meters_{};
    std::vector<float> waveform_;

    Microsoft::WRL::ComPtr<IXAudio2> xaudio_;
    IXAudio2MasteringVoice* masteringVoice_ = nullptr;
    IXAudio2SourceVoice* sourceVoice_ = nullptr;
    VoiceCallback callback_;
    HANDLE wakeEvent_ = nullptr;
    std::array<BufferSlot, 4> slots_{};
    std::shared_ptr<BankVoice> voice_;
    std::shared_ptr<const wiring::Program> program_;
    std::shared_ptr<wiring::Player> player_;
    wiring::Clock clock_{};
    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> available_{false};
    std::atomic<bool> voiceError_{false};
};

} // namespace fairlady

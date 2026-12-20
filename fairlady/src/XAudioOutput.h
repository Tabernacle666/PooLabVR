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

#include "Bank.h"
#include "Studio.h"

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

    void PublishStudio(const studio::Frame& frame,bool reset=false);
    studio::Levels StudioLevels()const;
    void LeaveStudio();
    void UpdateControl(const AudioControlFrame& control);
    [[nodiscard]] AudioParameters Parameters() const;
    void Select(VehiclePreset id, const AudioParameters& parameters);
    float TestClock(bool run,bool shortTest,bool gallardo,float idle,float limit);
    void SetParameters(const AudioParameters& parameters);
    void SetBusTrimDb(AudioBus bus, float db);
    void SetMasterTrimDb(float db);
    void SetMonitorTrimDb(float db);
    void SetMixerEqGainDb(bool master, AudioBus bus, int band, float db);
    void SetMixerHighPassHz(bool master, AudioBus bus, float hz);
    void SetMixerLowPassHz(bool master, AudioBus bus, float hz);
    void SetMixerTailDamping(bool master, AudioBus bus, float amount);
    void ResetMixer();
    void SetPhysicalParameter(AudioBus bus, int slot, float normalized);
    void SetMonitorStage(WaveStage stage);
    void ToggleMonitorSolo();
    void SetCylinderWaveform(CylinderWaveform waveform);
    void SetHarmonicCount(int harmonicCount);
    void SetHarmonicAmplitude(int harmonicIndex, float amplitude);
    void SetHarmonicPhase(int harmonicIndex, float phaseDegrees);
    void SetCylinderPhaseTrim(int cylinderIndex, float phaseDegrees);
    void CycleFiringOrderSlot(int sequenceSlot, int cylinderCount);
    void ToggleBus(AudioBus bus);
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

    void ApplyParameters(const AudioParameters& parameters);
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
    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> available_{false};
    std::atomic<bool> voiceError_{false};
};

} // namespace fairlady

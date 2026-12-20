#include "XAudioOutput.h"
#include "Reprise.h"

#include <algorithm>
#include <cmath>

namespace fairlady {

XAudioOutput::XAudioOutput() : callback_(*this) {
    waveform_.assign(512, 0.0f);
}

XAudioOutput::~XAudioOutput() {
    Shutdown();
}

void STDMETHODCALLTYPE XAudioOutput::VoiceCallback::OnBufferEnd(void* context) {
    if (context) static_cast<BufferSlot*>(context)->inUse.store(false, std::memory_order_release);
    if (owner_.wakeEvent_) SetEvent(owner_.wakeEvent_);
}

void STDMETHODCALLTYPE XAudioOutput::VoiceCallback::OnVoiceError(void*, HRESULT) {
    owner_.voiceError_.store(true);
    owner_.available_.store(false);
    if (owner_.wakeEvent_) SetEvent(owner_.wakeEvent_);
}

bool XAudioOutput::Initialize() {
    if (available_.load()) return true;
    wakeEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!wakeEvent_) return false;

    HRESULT hr = XAudio2Create(xaudio_.GetAddressOf(), 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr)) {
        Shutdown();
        return false;
    }
    hr = xaudio_->CreateMasteringVoice(&masteringVoice_, XAUDIO2_DEFAULT_CHANNELS, 48000);
    if (FAILED(hr)) {
        Shutdown();
        return false;
    }

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = 48000;
    format.wBitsPerSample = 16;
    format.nBlockAlign = static_cast<WORD>(format.nChannels * format.wBitsPerSample / 8);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

    hr = xaudio_->CreateSourceVoice(&sourceVoice_, &format, 0, 2.0f, &callback_);
    if (FAILED(hr)) {
        Shutdown();
        return false;
    }

    hr = sourceVoice_->Start(0);
    if (FAILED(hr)) {
        Shutdown();
        return false;
    }
    running_.store(true);
    voiceError_.store(false);
    worker_ = std::thread(&XAudioOutput::WorkerMain, this);
    available_.store(true);
    return true;
}

void XAudioOutput::Shutdown() {
    available_.store(false);
    running_.store(false);
    if (wakeEvent_) SetEvent(wakeEvent_);
    if (worker_.joinable()) worker_.join();

    if (sourceVoice_) {
        sourceVoice_->Stop(0);
        sourceVoice_->FlushSourceBuffers();
        sourceVoice_->DestroyVoice();
        sourceVoice_ = nullptr;
    }
    if (masteringVoice_) {
        masteringVoice_->DestroyVoice();
        masteringVoice_ = nullptr;
    }
    xaudio_.Reset();
    if (wakeEvent_) {
        CloseHandle(wakeEvent_);
        wakeEvent_ = nullptr;
    }
    for (auto& slot : slots_) slot.inUse.store(false);
}

void XAudioOutput::PublishLoom(std::shared_ptr<const wiring::Program> p,const wiring::Clock& c,bool reset){
    auto fresh=reset&&p&&p->ready?std::make_shared<wiring::Player>(*p):nullptr;
    std::lock_guard lock(stateMutex_);
    if(reset){player_.swap(fresh);testFrame_=-1;meters_={};}
    program_.swap(p);clock_=c;
}
void XAudioOutput::PublishStudio(const studio::Frame& frame,bool reset){
    auto replacement=reset?std::make_shared<studio::Synth>():nullptr;
    std::lock_guard lock(stateMutex_);
    if(reset){player_.reset();program_.reset();}
    studioFrame_=frame;
    if(reset){
        studioVoice_.swap(replacement);
        studioLevels_={};
        testFrame_=-1;
    }
}
studio::Levels XAudioOutput::StudioLevels()const{
    std::lock_guard lock(stateMutex_);
    return studioLevels_;
}
void XAudioOutput::LeaveStudio(){
    std::lock_guard lock(stateMutex_);
    studioVoice_.reset();
    control_={};
}

void XAudioOutput::Silence(){
    std::lock_guard lock(stateMutex_);
    player_.reset();program_.reset();studioVoice_.reset();voice_.reset();control_={};meters_={};testFrame_=-1;
}
void XAudioOutput::Publish(const Patch& patch,const AudioControlFrame& control,bool reset){
    auto fresh=reset?std::make_shared<BankVoice>(patch.id):nullptr;
    std::lock_guard lock(stateMutex_);
    if(reset){
        player_.reset();program_.reset();voice_.swap(fresh);
        studioVoice_.reset();meters_={};testFrame_=-1;
    }
    control_=control;native_=patch.native;
    const bool muted=parameters_.muted;
    parameters_=patch.sound;parameters_.muted=muted;
}

AudioParameters XAudioOutput::Parameters() const {
    std::lock_guard lock(stateMutex_);
    return parameters_;
}

// Run the reference on the sound device clock, independently of GUI frame rate.
// Return -1 at the end or when the driver takes over.
float XAudioOutput::TestClock(bool run,bool shortTest,bool gallardo,float idle,float limit){
    std::lock_guard lock(stateMutex_);
    if(!run || testFrame_>=(shortTest?264000:1200000)){
        testFrame_=-1;
        return -1;
    }
    if(testFrame_<0)testFrame_=0;
    shortTest_=shortTest;gallardo_=gallardo;testIdle_=idle;testLimit_=limit;
    return float(testFrame_)/48000;
}

void XAudioOutput::ToggleMute() {
    std::lock_guard lock(stateMutex_);
    parameters_.muted = !parameters_.muted;
}

AudioMeters XAudioOutput::Meters() const {
    std::lock_guard lock(stateMutex_);
    return meters_;
}

std::vector<float> XAudioOutput::Waveform() const {
    std::lock_guard lock(stateMutex_);
    return waveform_;
}

bool XAudioOutput::SubmitSlot(BufferSlot& slot) {
    if (!sourceVoice_) return false;
    std::array<float, 1024 * 2> temp{};
    std::array<float, 1024> monitor{};
    std::shared_ptr<BankVoice> voice;
    std::shared_ptr<const wiring::Program> program;
    std::shared_ptr<wiring::Player> player;
    wiring::Clock shaft;
    std::shared_ptr<studio::Synth> instrument;
    studio::Frame frame;
    studio::Levels levels;
    AudioControlFrame control;
    Native native;
    AudioParameters parameters;
    {
        std::lock_guard lock(stateMutex_);
        player=player_;program=program_;shaft=clock_;
        instrument=studioVoice_;
        if(instrument)frame=studioFrame_;
        voice = voice_;native=native_;
        control = control_;
        parameters = parameters_;
        if(testFrame_>=0 && testFrame_<(shortTest_?264000:1200000)){
            const float t=float(testFrame_)/48000;
            control=shortTest_?FourthPass(t,parameters.engine.displacementL,parameters.cylinders):
                Reprise(gallardo_,t,parameters.engine.displacementL,parameters.cylinders,testIdle_,testLimit_);
            testFrame_+=int(monitor.size());
        }
    }

    AudioMeters meters{};
    if(player&&program){
        player->Render(*program,shaft,temp.data(),monitor.size(),meters);
        if(parameters.muted)temp.fill(0);
    }else if(instrument){
        instrument->Render(frame,temp.data(),monitor.size(),levels);
        if(parameters.muted)temp.fill(0);
    }else if (voice) voice->Render(temp.data(), monitor.size(), control, parameters, meters, monitor.data(),&native);
    for (std::size_t i = 0; i < temp.size(); ++i) {
        const float v = std::clamp(temp[i], -1.0f, 1.0f);
        slot.pcm[i] = static_cast<std::int16_t>(std::lrint(v * 32767.0f));
    }

    {
        std::lock_guard lock(stateMutex_);
        if(instrument&&instrument==studioVoice_)studioLevels_=levels;
        meters_ = meters;
        waveform_.resize(512);
        for (std::size_t i = 0; i < waveform_.size(); ++i) {
            const std::size_t source = i * 2;
            waveform_[i] = .5f*(temp[2*source]+temp[2*source+1]);
        }
    }

    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = static_cast<UINT32>(slot.pcm.size() * sizeof(std::int16_t));
    buffer.pAudioData = reinterpret_cast<const BYTE*>(slot.pcm.data());
    buffer.pContext = &slot;
    slot.inUse.store(true, std::memory_order_release);
    const HRESULT hr = sourceVoice_->SubmitSourceBuffer(&buffer);
    if (FAILED(hr)) {
        slot.inUse.store(false, std::memory_order_release);
        voiceError_.store(true);
        return false;
    }
    return true;
}

void XAudioOutput::WorkerMain() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    while (running_.load()) {
        if (voiceError_.load()) {
            WaitForSingleObject(wakeEvent_, 25);
            continue;
        }

        XAUDIO2_VOICE_STATE state{};
        if (sourceVoice_) sourceVoice_->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        while (running_.load() && state.BuffersQueued < 3) {
            BufferSlot* freeSlot = nullptr;
            for (auto& slot : slots_) {
                if (!slot.inUse.load(std::memory_order_acquire)) {
                    freeSlot = &slot;
                    break;
                }
            }
            if (!freeSlot || !SubmitSlot(*freeSlot)) break;
            ++state.BuffersQueued;
        }
        WaitForSingleObject(wakeEvent_, 8);
    }
}

} // namespace fairlady

#pragma once
#include <xinput.h>
#include <objbase.h>
#include <mmreg.h>
#include <sapi.h>
#include <wrl/client.h>
#include <condition_variable>
#include <mutex>
#include <thread>
#include "EarthTourCamera.h"
#pragma comment(lib,"sapi.lib")
#pragma comment(lib,"ole32.lib")

namespace OASIS::Tour {
// Cache a connected pad. Avoid polling empty XInput slots every VR frame.
inline double StickAxis(SHORT value,int dead){
    const int magnitude=std::abs(int(value));
    if(magnitude<=dead)return 0.;
    const double t=double(magnitude-dead)/double((value<0?32768:32767)-dead);
    return std::copysign(t*t,double(value));
}
inline double TriggerAxis(BYTE value){
    return double(std::max(0,int(value)-XINPUT_GAMEPAD_TRIGGER_THRESHOLD))/(255-XINPUT_GAMEPAD_TRIGGER_THRESHOLD);
}
inline WORD PadEdges(Controls& axes){
    axes={};
    static DWORD index=XUSER_MAX_COUNT;
    static WORD last{};
    static ULONGLONG retry{};
    XINPUT_STATE state{};
    if(index==XUSER_MAX_COUNT){
        const auto now=GetTickCount64();
        if(now<retry)return 0;
        for(DWORD i=0;i<XUSER_MAX_COUNT;++i){
            if(XInputGetState(i,&state)==ERROR_SUCCESS){index=i;break;}
        }
        if(index==XUSER_MAX_COUNT){retry=now+ULONGLONG(EarthFlight::ArrivalSeconds*1000);return 0;}
    }else if(XInputGetState(index,&state)!=ERROR_SUCCESS){
        index=XUSER_MAX_COUNT;last=0;return 0;
    }
    const auto& pad=state.Gamepad;
    axes={StickAxis(pad.sThumbLX,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE),
          StickAxis(pad.sThumbLY,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE),
          StickAxis(pad.sThumbRX,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE),
          StickAxis(pad.sThumbRY,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE),
          TriggerAxis(pad.bRightTrigger)-TriggerAxis(pad.bLeftTrigger)};
    const WORD pressed=WORD(state.Gamepad.wButtons&~last);
    last=state.Gamepad.wButtons;
    return pressed;
}

class Narration {
    std::mutex mutex_;
    std::condition_variable ready_;
    const wchar_t* next_{};
    bool stop_{};
    std::thread worker_;
    void Speak(){
        using Microsoft::WRL::ComPtr;
        ComPtr<ISpVoice> voice;
        if(FAILED(CoCreateInstance(CLSID_SpVoice,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(voice.GetAddressOf()))))return;
        // Canadian and European French SAPI tokens, in preference order.
        ComPtr<ISpObjectTokenCategory> category;
        if(FAILED(CoCreateInstance(CLSID_SpObjectTokenCategory,nullptr,CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(category.GetAddressOf())))||FAILED(category->SetId(SPCAT_VOICES,FALSE)))return;
        bool found=false;
        for(auto filter:{L"Language=C0C",L"Language=40C",L"Language=80C",L"Language=100C"}){
            ComPtr<IEnumSpObjectTokens> list;
            ComPtr<ISpObjectToken> token;
            ULONG fetched{};
            if(SUCCEEDED(category->EnumTokens(filter,nullptr,list.GetAddressOf()))&&
               list->Next(1,token.GetAddressOf(),&fetched)==S_OK&&SUCCEEDED(voice->SetVoice(token.Get()))){
                found=true;break;
            }
        }
        if(!found){OutputDebugStringW(L"OASIS tour: voix SAPI française absente\n");return;}
        for(;;){
            std::unique_lock lock(mutex_);
            ready_.wait(lock,[&]{return stop_||next_;});
            if(stop_)return;
            auto line=next_;next_=nullptr;
            lock.unlock();
            voice->Speak(*line?line:nullptr,SPF_ASYNC|SPF_PURGEBEFORESPEAK|SPF_IS_NOT_XML,nullptr);
        }
    }
public:
    Narration():worker_([this]{
        if(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))){
            Speak();
            CoUninitialize();
        }
    }){}
    ~Narration(){
        {std::lock_guard lock(mutex_);stop_=true;}
        ready_.notify_one();
        worker_.join();
    }
    static void Say(const wchar_t* literal){
        static Narration voice;
        {std::lock_guard lock(voice.mutex_);voice.next_=literal;}
        voice.ready_.notify_one();
    }
};
}

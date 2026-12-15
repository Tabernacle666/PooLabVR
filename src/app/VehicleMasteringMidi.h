#pragma once
#include "VehicleMasteringDsp.h"
#include <windows.h>
#include <mmsystem.h>
#include <atomic>
#include <array>
#include <chrono>
#include <cwctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#pragma comment(lib,"winmm.lib")

namespace OASIS::VehicleLab {
// One Windows MIDI input for the entire audio lab. The callback only pushes
// short messages; the simulation thread handles controls and the audio worker
// receives a coherent settings snapshot. No MIDI calls on the DSP thread.
class VehicleMasteringMidi {
    HMIDIIN input_{};
    static constexpr unsigned QueueSize=512;
    std::array<DWORD,QueueSize> queue_{};
    std::atomic<unsigned> write_{},read_{};
    std::array<int,8> cc_{1,2,3,4,5,6,7,8},notes_{36,37,38,39,40,41,42,43};
    std::array<int,8> previous_{};
    std::array<bool,8> picked_{};
    unsigned strip_{},bank_{},learn_{16};
    bool f8_{};
    std::chrono::steady_clock::time_point retry_{};
    MasteringSettings settings_{};
    static void CALLBACK Receive(HMIDIIN,UINT message,DWORD_PTR instance,DWORD_PTR data,DWORD_PTR) {
        if(message!=MIM_DATA)return;
        auto& self=*reinterpret_cast<VehicleMasteringMidi*>(instance);
        const unsigned w=self.write_.load(std::memory_order_relaxed),next=(w+1)%QueueSize;
        if(next==self.read_.load(std::memory_order_acquire))return;
        self.queue_[w]=DWORD(data);self.write_.store(next,std::memory_order_release);
    }
    static void Log(const char* s){OutputDebugStringA(s);}
    void Reconnect(){
        if(input_)return;
        const auto now=std::chrono::steady_clock::now();
        if(now<retry_)return;retry_=now+std::chrono::seconds(2);
        for(UINT i=0;i<midiInGetNumDevs();++i){
            MIDIINCAPSW caps{};if(midiInGetDevCapsW(i,&caps,sizeof(caps))!=MMSYSERR_NOERROR)continue;
            std::wstring name=caps.szPname;
            for(auto& c:name)c=wchar_t(std::towlower(c));
            if(name.find(L"mpk")==std::wstring::npos&&name.find(L"akai")==std::wstring::npos)continue;
            if(midiInOpen(&input_,i,reinterpret_cast<DWORD_PTR>(&Receive),reinterpret_cast<DWORD_PTR>(this),CALLBACK_FUNCTION)==MMSYSERR_NOERROR){
                if(midiInStart(input_)==MMSYSERR_NOERROR){Log("OASIS MIDI: AKAI connected\n");return;}
                midiInClose(input_);
            }
            input_=nullptr;
        }
    }
    void Pickup(){picked_.fill(false);previous_.fill(-1);}
    static std::filesystem::path Storage(){
        wchar_t base[32768]{};
        const DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",base,DWORD(std::size(base)));
        if(!n||n>=std::size(base))return L"audio-mastering.txt";
        return std::filesystem::path(base)/L"OASIS"/L"audio-mastering.txt";
    }
    void Save(){
        try{
            const auto path=Storage();if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path());
            std::ofstream out(path,std::ios::trunc);out<<"OASIS_AUDIO_1\n";
            for(auto x:cc_)out<<x<<' ';out<<'\n';
            for(auto x:notes_)out<<x<<' ';out<<'\n';
            for(const auto& s:settings_.strips){for(float x:s)out<<x<<' ';out<<'\n';}
            if(out)Log("OASIS MIDI: asset mastering saved\n");
        }catch(...){Log("OASIS MIDI: save failed\n");}
    }
    void Load(){
        try{
            std::ifstream in(Storage());std::string version;if(!(in>>version)||version!="OASIS_AUDIO_1")return;
            auto cc=cc_,notes=notes_;auto s=settings_;
            for(auto& x:cc)if(!(in>>x)||x<0||x>127)return;
            for(auto& x:notes)if(!(in>>x)||x<0||x>127)return;
            for(auto& strip:s.strips)for(auto& x:strip)if(!(in>>x)||!std::isfinite(x)||x<0.f||x>1.f)return;
            cc_=cc;notes_=notes;settings_=s;
        }catch(...){}
    }
    void Pad(unsigned i){
        if(i<4){strip_=i;Pickup();}
        else if(i==4){bank_^=1u;Pickup();}
        else if(i==5)settings_.bypass=!settings_.bypass;
        else if(i==6)Save();
        else if(i==7){settings_.strips[strip_]=MasteringSettings{}.strips[strip_];Pickup();}
        char line[128];std::snprintf(line,sizeof(line),"OASIS MIDI: strip=%u bank=%u bypass=%u\n",strip_+1,bank_+1,unsigned(settings_.bypass));Log(line);
    }
    void Message(DWORD data){
        const unsigned type=data&0xf0u,num=(data>>8)&127u,val=(data>>16)&127u;
        if(learn_<8){
            if(type!=0xb0u)return;
            if(std::find(cc_.begin(),cc_.begin()+learn_,int(num))!=cc_.begin()+learn_)return;
            cc_[learn_++]=int(num);
            if(learn_==8)Log("OASIS MIDI learn: now press pads 1 to 8 in NOTE mode\n");
            return;
        }
        if(learn_<16){
            if(type!=0x90u||!val)return;
            const unsigned i=learn_-8;
            if(std::find(notes_.begin(),notes_.begin()+i,int(num))!=notes_.begin()+i)return;
            notes_[i]=int(num);++learn_;
            if(learn_==16){Pickup();Save();Log("OASIS MIDI learn complete\n");}
            return;
        }
        if(type==0x90u&&val){
            const auto it=std::find(notes_.begin(),notes_.end(),int(num));
            if(it!=notes_.end())Pad(unsigned(it-notes_.begin()));
        }else if(type==0xb0u){
            const auto it=std::find(cc_.begin(),cc_.end(),int(num));
            unsigned i=8;
            if(it!=cc_.end())i=unsigned(it-cc_.begin());
            else if(cc_==std::array<int,8>{1,2,3,4,5,6,7,8}&&num>=70&&num<=77)i=num-70;
            if(i>=8)return;
            auto& p=settings_.strips[strip_][bank_*8+i];const int old=int(std::lround(p*127.f));
            // Absolute encoders: pick up on crossing or within two MIDI steps.
            if(!picked_[i])picked_[i]=std::abs(int(val)-old)<=2||
                (previous_[i]>=0&&(previous_[i]-old)*(int(val)-old)<=0);
            previous_[i]=int(val);
            if(picked_[i])p=float(val)/127.f;
        }
    }
public:
    VehicleMasteringMidi(){Load();Pickup();}
    ~VehicleMasteringMidi(){if(input_){midiInStop(input_);midiInReset(input_);midiInClose(input_);}}
    VehicleMasteringMidi(const VehicleMasteringMidi&)=delete;
    VehicleMasteringMidi& operator=(const VehicleMasteringMidi&)=delete;
    void Poll(){
        Reconnect();
        const bool f8=(GetAsyncKeyState(VK_F8)&0x8000)!=0;
        if(f8&&!f8_){learn_=0;Log("OASIS MIDI learn: turn K1 through K8 in order, then pads 1 through 8\n");}
        f8_=f8;
        for(unsigned n=0;n<QueueSize;++n){
            const auto r=read_.load(std::memory_order_relaxed);
            if(r==write_.load(std::memory_order_acquire))break;
            const DWORD data=queue_[r];read_.store((r+1)%QueueSize,std::memory_order_release);Message(data);
        }
    }
    const MasteringSettings& Settings()const noexcept{return settings_;}
};
}

#pragma once
#include "Graphics.h"
#include "BuildingCampus.h"
#include <array>
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <string>
#include <vector>
#include <cstring>
#include <cstdio>
#include <cmath>
#include <utility>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
// A single below-normal-priority worker; no emulator, pipe wait, resampling
// or disk operation is performed by the XR frame thread.
class OfficePcRuntime {
    struct Handle {
        HANDLE value{};
        Handle()=default;
        explicit Handle(HANDLE h):value(h){}
        ~Handle(){Reset();}
        Handle(const Handle&)=delete;
        Handle& operator=(const Handle&)=delete;
        void Reset(HANDLE h=nullptr){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);value=h;}
        explicit operator bool()const{return value&&value!=INVALID_HANDLE_VALUE;}
    };
    struct Mouse {float x{},y{};unsigned buttons{};};
    struct Desired {std::string key;bool awake{};std::deque<Mouse> events;};
    struct Raster {std::string key;std::vector<std::byte> pixels;};
    std::filesystem::path root_,storage_;
    std::mutex mutex_;
    std::condition_variable_any changed_;
    Desired desired_;
    Raster raster_;
    std::string displayed_;
    unsigned lastButtons_{};
    uint64_t building_{},host_{};
    bool seated_{},screenAwake_{};
    std::chrono::steady_clock::time_point lastActivity_{};
    std::jthread thread_;
    static constexpr unsigned W=1440,H=1080;
    static constexpr size_t Bytes=size_t(W)*H*4;
    static bool Pipe(Handle& read,Handle& write,bool childReads){
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        if(!CreatePipe(&read.value,&write.value,&sa,65536))return false;
        return SetHandleInformation(childReads?write.value:read.value,HANDLE_FLAG_INHERIT,0)!=FALSE;
    }
    static bool Write(HANDLE pipe,const std::string& s){
        size_t pos=0;
        while(pos<s.size()){
            DWORD done{};
            if(!WriteFile(pipe,s.data()+pos,DWORD(s.size()-pos),&done,nullptr)||!done)return false;
            pos+=done;
        }
        return true;
    }
    static bool Read(HANDLE pipe,void* destination,size_t bytes){
        auto* out=static_cast<std::byte*>(destination);
        const auto deadline=GetTickCount64()+15000;
        size_t pos=0;
        while(pos<bytes){
            DWORD available{};
            if(!PeekNamedPipe(pipe,nullptr,0,nullptr,&available,nullptr))return false;
            if(!available){
                if(GetTickCount64()>=deadline)return false;
                Sleep(2);continue;
            }
            DWORD done{};
            const DWORD amount=DWORD(std::min<size_t>(bytes-pos,available));
            if(!ReadFile(pipe,out+pos,amount,&done,nullptr)||!done)return false;
            pos+=done;
        }
        return true;
    }
    static std::vector<std::byte> ScaleVga(std::vector<std::byte> source,unsigned width,unsigned height){
        if(width==W&&height==H)return source;
        std::vector<std::byte> out(Bytes);
        std::array<unsigned,W> xMap{};
        for(unsigned x=0;x<W;++x)xMap[x]=x*width/W;
        unsigned previous=UINT32_MAX;
        for(unsigned y=0;y<H;++y){
            const unsigned sy=y*height/H;
            auto* row=out.data()+size_t(y)*W*4;
            if(sy==previous){std::memcpy(row,row-W*4,W*4);continue;}
            const auto* src=source.data()+size_t(sy)*width*4;
            for(unsigned x=0;x<W;++x)std::memcpy(row+x*4,src+xMap[x]*4,4);
            previous=sy;
        }
        return out;
    }
    void Run(std::stop_token stop){
        try{
            std::filesystem::create_directories(storage_);
            const auto exe=root_/L"node.exe",script=root_/L"worker.mjs";
            if(!std::filesystem::exists(exe)||!std::filesystem::exists(script)){
                DiagnosticLine("PC02 runtime absent; see build staging log\r\n");return;
            }
            Handle childInput,parentInput,parentOutput,childOutput;
            if(!Pipe(childInput,parentInput,true)||!Pipe(parentOutput,childOutput,false)){
                DiagnosticLine("PC02 pipe creation failed\r\n");return;
            }
            SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
            Handle log(CreateFileW((storage_/L"worker.log").c_str(),GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr));
            if(!log)return;
            STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;
            si.hStdInput=childInput.value;si.hStdOutput=childOutput.value;si.hStdError=log.value;
            // Kill-on-close prevents orphan Node/v86 even after a game crash.
            Handle job(CreateJobObjectW(nullptr,nullptr));
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
            limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            if(!job||!SetInformationJobObject(job.value,JobObjectExtendedLimitInformation,&limits,sizeof(limits))){
                DiagnosticLine("PC03 worker job setup failed\r\n");return;
            }
            PROCESS_INFORMATION pi{};
            std::wstring command=L"\""+exe.wstring()+L"\" \""+script.wstring()+L"\" \""+storage_.wstring()+L"\"";
            if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,TRUE,
                CREATE_NO_WINDOW|BELOW_NORMAL_PRIORITY_CLASS|CREATE_SUSPENDED,nullptr,root_.c_str(),&si,&pi)){
                DiagnosticLine("PC02 worker launch failed\r\n");return;
            }
            Handle process(pi.hProcess),mainThread(pi.hThread);
            if(!AssignProcessToJobObject(job.value,process.value)||ResumeThread(mainThread.value)==DWORD(-1)){
                TerminateProcess(process.value,1);WaitForSingleObject(process.value,1000);
                DiagnosticLine("PC03 worker job assignment failed\r\n");return;
            }
            childInput.Reset();childOutput.Reset();log.Reset();
            DiagnosticLine("PC02 worker launched\r\n");
            std::string lastKey;bool lastAwake=false,pipeOk=true;
            while(!stop.stop_requested()){
                Desired want;
                {
                    std::unique_lock lock(mutex_);
                    if(!desired_.awake&&desired_.key==lastKey&&!lastAwake){
                        changed_.wait(lock,stop,[&]{return desired_.awake||desired_.key!=lastKey;});
                        if(stop.stop_requested())break;
                    }
                    want.key=desired_.key;want.awake=desired_.awake;want.events.swap(desired_.events);
                }
                std::string msg="{\"key\":\""+want.key+"\",\"awake\":"+(want.awake?"true":"false")+",\"events\":[";
                bool first=true;
                for(const auto& e:want.events){
                    char part[96];std::snprintf(part,sizeof(part),"%s[%.3f,%.3f,%u]",first?"":",",e.x,e.y,e.buttons);
                    msg+=part;first=false;
                }
                msg+="]}\n";
                std::array<uint32_t,4> h{};
                if(!Write(parentInput.value,msg)||!Read(parentOutput.value,h.data(),sizeof(h))||h[0]!=0x3243504fu){pipeOk=false;break;}
                if(h[3]){
                    if(!h[1]||!h[2]||h[1]>W||h[2]>H||uint64_t(h[1])*h[2]*4!=h[3]){pipeOk=false;break;}
                    std::vector<std::byte> raw(h[3]);
                    if(!Read(parentOutput.value,raw.data(),raw.size())){pipeOk=false;break;}
                    if(want.awake){
                        auto pixels=ScaleVga(std::move(raw),h[1],h[2]);
                        std::lock_guard lock(mutex_);
                        if(desired_.awake&&desired_.key==want.key)raster_={want.key,std::move(pixels)};
                    }
                }
                lastKey=std::move(want.key);lastAwake=want.awake;
                if(lastAwake){
                    std::unique_lock lock(mutex_);
                    changed_.wait_for(lock,stop,std::chrono::milliseconds(33),[&]{
                        return desired_.key!=lastKey||!desired_.awake;
                    });
                }
            }
            if(pipeOk)Write(parentInput.value,"quit\n");
            parentInput.Reset();parentOutput.Reset();
            // Orderly exit saves the current PC before destroying v86.
            // Only a hung worker gets terminated; the prior atomic save survives.
            if(WaitForSingleObject(process.value,10000)!=WAIT_OBJECT_0){
                DiagnosticLine("PC03 worker shutdown timeout; terminating\r\n");
                TerminateProcess(process.value,1);WaitForSingleObject(process.value,1000);
            }
            DiagnosticLine(pipeOk?"PC02 worker stopped\r\n":"PC02 worker transport failed; see office-pc/worker.log\r\n");
        }catch(const std::exception& e){
            const auto message=std::string("PC02 worker: ")+e.what()+"\r\n";DiagnosticLine(message.c_str());
        }
    }
public:
    OfficePcRuntime(std::filesystem::path root,std::filesystem::path storage)
        :root_(std::move(root)),storage_(std::move(storage)),thread_([this](std::stop_token stop){Run(stop);}){}
    void RequestStop(){thread_.request_stop();changed_.notify_all();}
    ~OfficePcRuntime(){RequestStop();}
    OfficePcRuntime(const OfficePcRuntime&)=delete;
    OfficePcRuntime& operator=(const OfficePcRuntime&)=delete;
    void Tick(const FrameInput& input,Graphics& graphics,BuildingCampus& campus,std::vector<std::byte>* output=nullptr){
        const auto now=std::chrono::steady_clock::now();
        const auto& pc=input.officePc;
        const bool selected=input.controlContext==ControlContext::OfficePc&&!pc.returning&&pc.host;
        const bool usingMouse=selected&&input.focused&&pc.awake;
        const unsigned buttons=usingMouse?(unsigned(pc.leftButton)|unsigned(pc.rightButton)<<1):0u;
        const float dx=usingMouse&&std::isfinite(pc.dx)?std::clamp(pc.dx,-2048.f,2048.f):0.f;
        const float dy=usingMouse&&std::isfinite(pc.dy)?std::clamp(pc.dy,-2048.f,2048.f):0.f;
        // One VGA texture and one live VM. Keep the last desk running after
        // standing up, until the idle deadline or a different desk takes over.
        if(selected&&(building_!=pc.building||host_!=pc.host)){
            if(!output&&screenAwake_)campus.SetPcScreen(building_,host_,false);
            building_=pc.building;host_=pc.host;screenAwake_=false;seated_=false;
        }
        if(selected!=seated_||dx!=0.f||dy!=0.f||buttons!=lastButtons_)
            lastActivity_=now;
        seated_=selected;
        const bool awake=host_&&now-lastActivity_<std::chrono::minutes(5);
        if(awake!=screenAwake_){
            if(!output)campus.SetPcScreen(building_,host_,awake);
            screenAwake_=awake;
        }
        if(!output&&(selected||pc.returning))campus.MovePcMouse(building_,host_,selected?pc.mouseOffset:XMFLOAT3{});
        const auto key=host_?std::to_string(building_)+"."+std::to_string(host_):std::string{};
        std::vector<std::byte> pixels;
        {
            // Only small input queue writes and raster ownership moves.
            std::lock_guard lock(mutex_);
            if(desired_.key!=key){desired_.events.clear();raster_={};lastButtons_=0;}
            desired_.key=key;desired_.awake=awake;
            if(!awake)desired_.events.clear();
            else if(dx!=0.f||dy!=0.f||buttons!=lastButtons_){
                if(desired_.events.size()>=128)desired_.events.pop_front();
                desired_.events.push_back({dx,dy,buttons});
            }
            lastButtons_=buttons;
            if(awake&&raster_.key==key&&!raster_.pixels.empty())pixels=std::move(raster_.pixels);
        }
        changed_.notify_one();
        if(!awake)displayed_.clear();
        else if(displayed_!=key){
            displayed_=key;
            if(pixels.empty()){
                pixels.assign(Bytes,std::byte{0});
                for(size_t i=3;i<pixels.size();i+=4)pixels[i]=std::byte{255};
            }
        }
        if(output)*output=std::move(pixels);
        else if(!pixels.empty())graphics.QueueOfficePcFrame(std::move(pixels));
    }
};
}

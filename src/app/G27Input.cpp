#include "G27Controls.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>
#include <xinput.h>
#include <atomic>
#include <mutex>
#include <thread>

namespace OASIS::VehicleLab::G27 {
namespace {
// The VR thread never enumerates USB devices, waits for a driver, or acquires
// a window. A single reader serves the occupied seat, including after hotplug.
struct Reader {
    std::atomic<ULONGLONG> demand{};
    std::mutex mutex;
    Report latest{};
    ULONGLONG stamp{};
    std::jthread worker;

    static BOOL CALLBACK Find(const DIDEVICEINSTANCEW* device,void* result){
        if(device->guidProduct.Data1!=0xc29b046du)return DIENUM_CONTINUE;
        *static_cast<GUID*>(result)=device->guidInstance;
        return DIENUM_STOP;
    }
    static IDirectInputDevice8W* Open(IDirectInput8W* api,HWND window){
        const GUID empty{};GUID id{};
        IDirectInputDevice8W* wheel=nullptr;
        if(!api||!window||FAILED(api->EnumDevices(DI8DEVCLASS_GAMECTRL,Find,&id,DIEDFL_ATTACHEDONLY))||
           IsEqualGUID(id,empty)||FAILED(api->CreateDevice(id,&wheel,nullptr)))return nullptr;
        DIDEVCAPS caps{};caps.dwSize=sizeof caps;
        bool ready=SUCCEEDED(wheel->SetDataFormat(&c_dfDIJoystick2))&&
            SUCCEEDED(wheel->SetCooperativeLevel(window,DISCL_BACKGROUND|DISCL_NONEXCLUSIVE))&&
            SUCCEEDED(wheel->GetCapabilities(&caps))&&caps.dwButtons>=23&&caps.dwPOVs>=1;
        for(DWORD offset:{DWORD(DIJOFS_X),DWORD(DIJOFS_Y),DWORD(DIJOFS_RZ),DWORD(DIJOFS_SLIDER(0))}){
            DIPROPRANGE limits{{sizeof(DIPROPRANGE),sizeof(DIPROPHEADER),offset,DIPH_BYOFFSET},0,65535};
            ready=ready&&SUCCEEDED(wheel->SetProperty(DIPROP_RANGE,&limits.diph));
        }
        if(ready&&SUCCEEDED(wheel->Acquire()))return wheel;
        wheel->Release();return nullptr;
    }
    static void Close(IDirectInputDevice8W*& wheel){
        if(wheel){wheel->Unacquire();wheel->Release();wheel=nullptr;}
    }
    static Report Pad(DWORD& index,ULONGLONG& retry,ULONGLONG now){
        XINPUT_STATE state{};
        if(index<XUSER_MAX_COUNT&&XInputGetState(index,&state)!=ERROR_SUCCESS)index=XUSER_MAX_COUNT;
        if(index==XUSER_MAX_COUNT&&now>=retry){
            retry=now+1000;
            for(DWORD i=0;i<XUSER_MAX_COUNT;++i)
                if(XInputGetState(i,&state)==ERROR_SUCCESS){index=i;break;}
        }
        if(index==XUSER_MAX_COUNT)return {};
        const auto& p=state.Gamepad;
        Report r{};r.pad=true;r.device=index+1;
        r.lookX=Axis(p.sThumbRX/32768.,.20);r.lookY=Axis(p.sThumbRY/32768.,.20);
        r.steer=Axis(p.sThumbLX/32768.,.24);
        r.gas=Axis(p.bRightTrigger/255.,.12);r.brake=Axis(p.bLeftTrigger/255.,.12);
        const auto b=p.wButtons;
        r.x=int(bool(b&XINPUT_GAMEPAD_DPAD_RIGHT))-int(bool(b&XINPUT_GAMEPAD_DPAD_LEFT));
        r.y=int(bool(b&XINPUT_GAMEPAD_DPAD_UP))-int(bool(b&XINPUT_GAMEPAD_DPAD_DOWN));
        if(b&XINPUT_GAMEPAD_A)r.buttons|=Bit(OK);
        if(b&XINPUT_GAMEPAD_START)r.buttons|=Bit(Ignition);
        return r;
    }
    void Run(std::stop_token stop){
        auto module=GetModuleHandleW(nullptr);
        HWND window=CreateWindowExW(0,L"STATIC",L"OASIS G27",WS_POPUP,0,0,1,1,nullptr,nullptr,module,nullptr);
        IDirectInput8W* api=nullptr;
        DirectInput8Create(module,DIRECTINPUT_VERSION,IID_IDirectInput8W,reinterpret_cast<void**>(&api),nullptr);
        IDirectInputDevice8W* wheel=nullptr;
        DWORD pad=XUSER_MAX_COUNT;
        ULONGLONG retry=0,padRetry=0;
        unsigned generation=10;
        Report oldWheel{},oldPad{};
        bool padOwner=false;
        while(!stop.stop_requested()){
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
            const auto requested=demand.load();
            const auto now=GetTickCount64();
            if(now-requested>180){
                Close(wheel);Sleep(45);continue;
            }
            Report r{};
            const auto gamepad=Pad(pad,padRetry,now);
            if(!wheel&&now>=retry){
                retry=now+1500;
                wheel=Open(api,window);
                if(wheel){++generation;OutputDebugStringW(L"OASIS G27 connected\n");}
            }
            if(wheel){
                DIJOYSTATE2 state{};
                if(FAILED(wheel->Poll())||FAILED(wheel->GetDeviceState(sizeof state,&state))){
                    Close(wheel);retry=now+500;
                    OutputDebugStringW(L"OASIS G27 lost, controllers active\n");
                }else{
                    unsigned keys=0;
                    for(unsigned i=0;i<23;++i)if(state.rgbButtons[i]&128)keys|=Bit(i);
                    r=Decode(generation,keys,state.rgdwPOV[0],state.lX/32767.5-1.,
                        1.-state.lY/65535.,1.-state.lRz/65535.,1.-state.rglSlider[0]/65535.);
                }
            }
            // A parked wheel can be off centre. Prefer the last deliberate input.
            const auto moved=[](const Report& a,const Report& b){
                return a.device&&a.device==b.device&&
                    ((a.buttons&~b.buttons)||a.x!=b.x||a.y!=b.y||
                    (a.gas>.04&&b.gas<=.04)||(a.brake>.04&&b.brake<=.04)||
                    (std::abs(a.steer)>.12&&std::abs(b.steer)<=.12)||
                    std::abs(a.steer-b.steer)>.035);
            };
            if(!r.device||moved(gamepad,oldPad))padOwner=true;
            else if(!gamepad.device||moved(r,oldWheel))padOwner=false;
            oldWheel=r;oldPad=gamepad;
            if(padOwner)r=gamepad;
            {
                std::lock_guard lock(mutex);
                latest=r;stamp=GetTickCount64();
            }
            Sleep(r.device?4:40);
        }
        Close(wheel);
        if(api)api->Release();
        if(window)DestroyWindow(window);
    }
    Reader():worker([this](std::stop_token stop){Run(stop);}){}
};
}
Report Read() noexcept{
    try{
        static Reader reader;
        const auto now=GetTickCount64();
        reader.demand.store(now);
        std::lock_guard lock(reader.mutex);
        return GetTickCount64()-reader.stamp<100?reader.latest:Report{};
    }catch(...){return {};}
}
}

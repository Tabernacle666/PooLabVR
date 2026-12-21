#pragma once
#include <windows.h>
#include <array>
#include <cstring>
#include "RadioWorld.h"

namespace OASIS {
// One publisher per local game. No IPC locks, file writes or MIDI on the XR thread.
// Versioned layout paired with tools/radio/world.py. Interlocked writes fence the payload.
class RadioFeed {
    static constexpr unsigned Count=19;
    struct Packet {LONG sequence;float values[Count];};
    static_assert(sizeof(Packet)==4*(1+Count));
    HANDLE mapping{};
    Packet* view{};
public:
    RadioFeed()=default;
    RadioFeed(const RadioFeed&)=delete;
    RadioFeed& operator=(const RadioFeed&)=delete;
    void Open(){
        mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,4096,L"Local\\OASIS.GT94.Radio.v1");
        if(mapping)view=static_cast<Packet*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,4096));
        if(view)InterlockedExchange(&view->sequence,0);
    }
    void Publish(const std::array<float,Count>& values){
        if(!view)return;
        InterlockedIncrement(&view->sequence);
        std::memcpy(view->values,values.data(),sizeof view->values);
        InterlockedIncrement(&view->sequence);
    }
    ~RadioFeed(){
        Publish({});
        if(view)UnmapViewOfFile(view);
        if(mapping)CloseHandle(mapping);
    }
};
}

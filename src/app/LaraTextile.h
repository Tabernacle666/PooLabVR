#pragma once
#include <chrono>
#ifdef _WIN32
#include <windows.h>
#endif
namespace OASIS::Social::Review {
struct Textile {
    static constexpr unsigned capacity=30580+15362,first=2*channels;
    unsigned active=0,epoch=0,received=0,used=0,particles=0;
    using Clock=std::chrono::steady_clock;
    Clock::time_point last{};
#ifdef _WIN32
    HANDLE mapping=nullptr;
    LONG* mem=nullptr;
    ~Textile(){if(mem)UnmapViewOfFile(mem);if(mapping)CloseHandle(mapping);}
    void open(){
        char name[128]{};
        auto len=GetEnvironmentVariableA("OASIS_TEXTILE22",name,sizeof name);
        if(!len||len>=sizeof name)return;
        mapping=CreateFileMappingA(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,16384+16+capacity*12,name);
        if(mapping)mem=static_cast<LONG*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,0));
        if(!mem&&mapping){CloseHandle(mapping);mapping=nullptr;}
    }
#endif
    template<class Nodes> void tick(unsigned kit,int pose,const Tr* delta,Vec root,Nodes& nodes){
#ifdef _WIN32
        if(!mem&&kit>=10)open();
        if(!mem)return;
        auto clear=[&](){particles=0;while(used)nodes[first+used--].pose.p={0,0,0};};
        if(active!=kit||mem[2]!=pose){clear();active=kit;++epoch;}
        if(kit<10&&mem[1]<10)return;
        InterlockedIncrement(mem);
        mem[1]=kit;mem[2]=pose;mem[3]=epoch;
        for(int j=0;j<channels;j++){
            auto m=delta[j]*at(root);
            for(int r=0;r<3;r++){
                auto row=m.getBasis()[r];
                float a[4]={row.x(),row.y(),row.z(),m.getOrigin()[r]};
                std::memcpy(mem+4+j*12+r*4,a,sizeof a);
            }
        }
        InterlockedIncrement(mem);
        if(kit<10)return;
        auto out=mem+4096;
        unsigned seq=InterlockedCompareExchange(out,0,0);
        unsigned n=kit==10?6152u:kit==11?17737u:kit==13?capacity:11858u;
        if(seq&&seq!=received&&!(seq&1)&&unsigned(out[1])==kit&&unsigned(out[2])==epoch&&unsigned(out[3])==n){
            static std::array<float,capacity*3> xyz;
            unsigned solved=unsigned(out[-1]);
            std::memcpy(xyz.data(),out+4,n*12);
            if(seq==unsigned(InterlockedCompareExchange(out,0,0))){
                for(unsigned i=0;i<n;i++){
                    auto p=xyz.data()+3*i;
                    nodes[first+1+i].pose.p={p[0],p[1],-p[2]};
                }
                used=n;particles=solved;received=seq;last=Clock::now();
            }
        }
        if(used&&Clock::now()-last>std::chrono::milliseconds(500))clear();
#endif
    }
};
inline Textile textile;
}

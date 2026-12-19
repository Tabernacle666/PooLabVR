#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace OASIS::Coop {
enum class Tool : unsigned { Hands, Shovel, Snow, Mud, Water, Moss, Count };
struct Command {
    float x{},y{},lookX{},lookY{},gas{},brake{},aimX{},aimY{};
    bool engine{true},rear{},use{},next{},previous{},equip{},lift{},lamp{},reset{};
    int shift{};
};
struct Player {
    Tool tool{};
    bool riding{true};
    float yaw{},pitch{};
    double sprayAt{};
    void Cycle(int delta){
        constexpr auto n=int(Tool::Count);
        tool=Tool((int(tool)+n+delta)%n);
    }
};
// The physical port never follows the display side. Reserve disconnected
// ports until the same controller slot comes back.
struct Seats {
    std::array<int,2> port{-1,-1};
    bool flipped{},wasF{};
    void Poll(unsigned mask,bool f){
        if(f&&!wasF)flipped=!flipped;
        wasF=f;
        for(int i=0;i<4;++i)if((mask&(1u<<i))&&port[0]!=i&&port[1]!=i){
            if(port[0]<0)port[0]=i;
            else if(port[1]<0)port[1]=i;
        }
    }
    unsigned Side(unsigned id)const{return id^unsigned(flipped);}
};
inline std::array<float,2> Stick(int x,int y,int dead){
    const float r=std::hypot(float(x),float(y));
    if(r<=dead)return {};
    const float k=std::min(1.f,(r-dead)/(32767.f-dead))/r;
    return {x*k,y*k};
}
}

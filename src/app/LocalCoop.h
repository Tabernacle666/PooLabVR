#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <initializer_list>

namespace OASIS::Coop {
inline constexpr unsigned SpxSlot=2,MunicipalSlot=3,VehicleCount=4;
enum class Tool : unsigned { Hands, Shovel, MatterGun, Count };
struct Command {
    float x{},y{},lookX{},lookY{},gas{},brake{},aimX{},aimY{};
    bool hitch{},allBrake{},checkGround{},camera{},use{},next{},lift{},lamp{},reset{},capture{},menu{};
    int materialStep{},rateStep{};
    bool toggleLook{};
    unsigned differential{}; // 1 front, 2 centre, 3 rear

    static constexpr float Height(){return .22f;}
    float Fore()const{return y*.19f;}
};
struct Player {
    Tool tool{};
    // Empty on foot. Only an active player occupies a vehicle.
    std::optional<unsigned> vehicle;
    bool Board(std::initializer_list<double> distance,double reach,std::optional<unsigned> occupied){
        if(vehicle)return false;
        for(unsigned slot=0;slot<distance.size();++slot){
            if(occupied==slot||!(distance.begin()[slot]<reach))continue;
            vehicle=slot;
            reach=distance.begin()[slot];
        }
        if(vehicle)pitch=yaw=0.f;
        return vehicle.has_value();
    }
    void Rejoin(const Player& first){
        // Restore a seated player to the other vehicle if their old one
        // is now being driven in Solo. A pedestrian stays on foot.
        if(vehicle&&vehicle==first.vehicle)vehicle=*vehicle==0u?1u:0u;
    }
    bool thirdPerson{},municipalLook{};
    // Route the right stick to exactly one consumer, per player.
    Command ViewCommand(Command& vehicleInput){
        if(vehicle!=MunicipalSlot){municipalLook=false;return vehicleInput;}
        if(vehicleInput.toggleLook)municipalLook=!municipalLook;
        if(vehicleInput.lift||vehicleInput.camera){yaw=pitch=0;municipalLook=false;}
        auto view=vehicleInput;
        if(municipalLook)vehicleInput.lookX=vehicleInput.lookY=0;
        else view.lookX=view.lookY=0;
        return view;
    }
    float DrivingPitch()const{
        return std::clamp(pitch+(thirdPerson?.30f:.18f),thirdPerson?-.12f:-1.3f,1.48f);
    }
    float yaw{},pitch{};
    unsigned material{};
    std::array<unsigned,4> rates{1,1,1,1};
    unsigned Rate()const{return rates[material];}
    void AdjustGun(const Command& c){
        if(vehicle||tool!=Tool::MatterGun||c.use||c.next)return;
        if(c.materialStep)material=unsigned((int(material)+4+c.materialStep)%4);
        if(c.rateStep)rates[material]=unsigned(std::clamp(int(Rate())+c.rateStep,1,5));
    }
    double sprayAt{};
    bool armed{};
    bool Shoot(const Command& c,double now,bool ready){
        const bool held=c.gas>.12f;
        if(!held){armed=true;sprayAt=0.;}
        if(!ready||c.next||c.materialStep){armed=!held;return false;}
        if(!held||!armed||now<sprayAt)return false;
        sprayAt=now+.20;
        return true;
    }
    void Cycle(int delta){
        constexpr auto n=int(Tool::Count);
        tool=Tool((int(tool)+n+delta)%n);
    }
};
// Only a free hand follows the stick as an absolute position. Once the
// palm latches onto bark, ClimbPad uses that stick as shoulder velocity.
struct Reach {
    float x,y,z;
    static Reach Palm(unsigned hand,const Command& c){
        return {(hand?.155f:-.155f)+.38f*(hand?c.lookX:c.x),
                .055f+.45f*(hand?c.lookY:c.y),.50f};
    }
};
// A 16:9 monitor and a narrow half-screen need different vertical
// fields. Share one frustum across projection, terrain and tool tracking.
struct Lens {
    float x,y;
    explicit Lens(float aspect){
        y=std::clamp(std::tan(49.f*.01745329252f)/aspect,.62f,.82f);
        x=aspect*y;
    }
};
// Aim within the view until the lip enters the edge band. Excess angular
// travel carries the camera along, independently on both axes.
struct Swing {
    float yaw{},pitch{};
    void Update(Player& s,const Command& c,Lens lens,float dt){
        if(!s.vehicle&&s.tool==Tool::Shovel&&c.brake>.12f){
            const auto steer=[&](float& angle,float& view,float velocity,float limit){
                const float desired=angle+velocity*dt;
                angle=std::clamp(desired,-limit,limit);
                view+=desired-angle;
            };
            steer(yaw,s.yaw,c.lookX*4.6f,std::atan(lens.x*.70f));
            steer(pitch,s.pitch,-c.lookY*4.1f,std::atan(lens.y*.72f));
        }else{
            yaw*=std::exp(-10.f*dt);pitch*=std::exp(-10.f*dt);
            s.yaw+=c.lookX*dt*2.65f;s.pitch-=c.lookY*dt*1.85f;
        }
        s.yaw=std::remainder(s.yaw,6.2831853f);
        s.pitch=std::clamp(s.pitch,-1.3f,1.48f);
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

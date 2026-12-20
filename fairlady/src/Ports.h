#pragma once
#include <array>
namespace fairlady::wiring {
// Dry radiators, before any bus EQ, listener, master or limiter. Pressure
// at a turbine outlet is a different domain from any of these signals.
enum Pin { Block, Intake, Tail, Turbo, Converter, Gear, Tyre, Shell, Valve,
           Implement, Left, Right, Mount, Return, PinCount };
using Frame=std::array<float,PinCount>;
struct Ports {
    virtual ~Ports()=default;
    virtual float Gas(float pressure,int bank=0)=0;
    virtual void Route(Frame& sources)=0;
    virtual float Structure(float x){return x;}
    virtual void Outlet(float,int=0){}
    virtual void NextPressure(){}
    virtual void Stereo(Frame& input,float&,float&){Route(input);}
    virtual bool External()const{return false;}
    virtual float Side(float pressure,int) {return pressure;}
};
}

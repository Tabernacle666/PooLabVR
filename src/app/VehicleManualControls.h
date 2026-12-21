#pragma once
#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace OASIS::VehicleLab {
// Controller measurements and cab geometry are in local metres. A fitted
// glove is an output only. It never becomes the next input sample.
struct ManualVrGrip {
    struct Hand {double x,y,z,grip;bool tracked;};
    enum Target {Free,Wheel,Main,Transfer,Brake,Handset,Radio};
};

// Manual five-speed, reverse top left, two-speed transfer and handbrake.
// Cab supplies wheel plane and handles. D owns gear validation, clutch,
// range and brake. No headset, wheel driver or render dependencies.
template<class D,class Cab>
struct ManualVrControls : ManualVrGrip {
    Target held[2]{},hover{};
    double last[2]{},travel[2]{},turn{},sx{},sz{},tx{},tz{},lift{},dx{},dy{},dz{};
    Hand start{};
    bool latched{},neutral{};
    int gate{};
    static constexpr int topGear=[]{
        if constexpr(requires{Cab::topGear;})return Cab::topGear;
        return 5;
    }();
    static int Lane(int gear){return gear<0?-2:gear==0?0:(gear-1)/2-1;}
    static int Row(int gear){return gear==0?0:(gear&1)?1:-1;}
    static Hand Grip(Target t,const D& d){
        return Cab::Contact(t,Lane(d.gear),Row(d.gear),d.range,d.locked,d.park);
    }
    static double Distance(Hand h,Hand p){return std::hypot(h.x-p.x,h.y-p.y,h.z-p.z);}
    static double WheelAngle(Hand h){
        const auto p=Cab::wheel;
        return atan2(Cab::verticalY*(h.y-p.y)+Cab::verticalZ*(h.z-p.z),h.x-p.x);
    }
    void Gate(D& d){
        if(latched)return;
        // One gesture per detent. Pass through the neutral slot before
        // changing lanes. Reverse has its own deliberately wider threshold.
        if(held[1]==Main){
            const double z=.076*Row(gate)+dz;
            if(!neutral&&z*Row(gate)<.027){neutral=true;d.Select(0);}
            if(neutral){
                const double x=.044*Lane(gate)+dx;
                const int lane=x<-.075?-2:x<-.022?-1:x>.022?1:0;
                if(std::abs(z)>.052){
                    int next=lane*2+(z>0.?3:4);
                    if(next>=-1&&next<=topGear&&next!=0){d.Select(next);latched=d.gear==next;}
                }
            }
        }else if(held[1]==Transfer){
            if(std::abs(dx)>.043&&std::abs(dx)>std::abs(dz)){
                d.locked=dx<0.;latched=true;
            }else if(std::abs(d.speed)<1.4){
                const double z=-gate*.051+dz;
                if(std::abs(z)<.021)d.range=0;
                if(std::abs(dz)>.042&&std::abs(z)>.032){
                    d.range=z>0.?-1:1;latched=true;
                }
            }
        }else if(held[1]==Brake&&std::abs(dy-dz*.6)>.052){
            d.park=dy-dz*.6>0.;latched=true;
        }
    }
    void Update(D& d,Hand l,Hand r,double stick,double dt){
        hover=Free;
        if(r.tracked&&held[1]==Free){
            double best=.154;
            for(auto t:{Main,Transfer,Brake}){
                if constexpr(requires{Cab::noTransfer;})if(t==Transfer&&Cab::noTransfer)continue;
                const double dist=Distance(r,Grip(t,d));
                if(dist<best){best=dist;hover=t;}
            }
            if constexpr(requires{Cab::radio;}){
                if(Distance(r,Cab::radio)<std::min(best,.125))hover=Radio;
                else if(Cab::AtRim(r))hover=Wheel;
            }
            // Only extend into previously empty space, outboard of the lever.
            // Keep the same grab point, initial controller delta and detents.
            auto brake=Grip(Brake,d);
            if(hover==Free&&r.x>brake.x){
                brake.x=std::min(r.x,brake.x+Cab::brakeExtension);
                if(Distance(r,brake)<.154)hover=Brake;
            }
            if constexpr(requires{Cab::NearHandset(r);}){
                if(hover==Free&&Cab::NearHandset(r))hover=Handset;
            }
        }
        double delta=0.;int count=0;
        for(int i=0;i<2;++i){
            const Hand h=i?r:l;
            const double a=WheelAngle(h);
            if(!h.tracked||h.grip<.105){held[i]=Free;travel[i]=0.;continue;}
            if(held[i]==Free&&h.grip>.26){
                held[i]=i&&hover!=Free?hover:Wheel;
                last[i]=a;
                if(held[i]!=Wheel&&held[i]!=Handset&&held[i]!=Radio){
                    start=h;dx=dy=dz=0.;latched=false;
                    gate=held[i]==Main?d.gear:d.range;
                    neutral=gate==0;
                }
            }
            if(held[i]==Free)continue;
            travel[i]=std::min(1.,travel[i]+dt*7.);
            if(held[i]==Wheel){
                const double shift=std::remainder(last[i]-a,2.*D::pi);
                // A hand added or released does not redefine the wheel zero.
                if(std::abs(shift)<.58&&std::hypot(h.x-Cab::wheel.x,h.y-Cab::wheel.y)>.055){
                    delta+=shift;++count;
                }
                last[i]=a;
            }else if(held[i]!=Handset&&held[i]!=Radio){
                dx=D::Follow(dx,h.x-start.x,dt*18.);
                dy=D::Follow(dy,h.y-start.y,dt*18.);
                dz=D::Follow(dz,h.z-start.z,dt*18.);
                if(travel[i]>.45)Gate(d);
            }
        }
        if(count)turn=std::clamp(turn+delta/(count*.89),-1.,1.);
        else if(held[0]!=Wheel&&held[1]!=Wheel)turn=D::Follow(turn,std::abs(stick)>.2?stick:0.,dt*6.);
    }
};
}

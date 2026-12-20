#pragma once
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace OASIS {
// A reach that is too long to keep in the contact grid. Each longitudinal
// section stores cubic metres. An explicit upwind transfer delays a change
// in discharge without creating or removing water in the intervening reach.
class RiverLink {
    struct Channel {
        std::vector<double> volume;
        double rate;
        Channel(double length,double velocity,double q)
            :volume(std::max(1,int(std::ceil(length/8.0)))),rate(velocity*volume.size()/length){
            std::fill(volume.begin(),volume.end(),q/rate);
        }
        double Transfer(double incoming,double dt){
            const double fraction=std::min(1.,dt*rate);
            for(double& v:volume){
                const double outgoing=v*fraction;
                v+=incoming-outgoing;
                incoming=outgoing;
            }
            return incoming;
        }
        double Storage()const{return std::accumulate(volume.begin(),volume.end(),0.);}
    };
    Channel before_,after_;
    const double sourceArea_,sinkArea_,initialSource_,nominal_,initialStorage_;
    double source_,sink_{};
public:
    // One isolated event without precipitation or groundwater recharge.
    // Only water above the feeder lake sill is available for discharge.
    RiverLink(double sourceArea,double sinkArea,double head,double before,double after,double speed,double flow)
        :before_(before,speed,flow),after_(after,speed,flow),sourceArea_(sourceArea),sinkArea_(sinkArea),
         initialSource_(sourceArea*head),nominal_(flow),initialStorage_(before_.Storage()+after_.Storage()),source_(initialSource_){}
    double Supply(double dt){
        const double ratio=std::max(0.,source_/initialSource_);
        const double volume=std::min(source_,nominal_*ratio*std::sqrt(ratio)*dt);
        source_-=volume;
        return before_.Transfer(volume,dt);
    }
    void Receive(double volume,double dt){sink_+=after_.Transfer(volume,dt);}
    double SourceDelta()const{return (source_-initialSource_)/sourceArea_;}
    double SinkDelta()const{return sink_/sinkArea_;}
    double StorageChange()const{
        return source_-initialSource_+sink_+before_.Storage()+after_.Storage()-initialStorage_;
    }
};
}

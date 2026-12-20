#pragma once
#include "../core/Kenogami.h"
#include "RiverReach.h"
#include <map>
#include <numeric>

namespace OASIS {
// Conservative transport on the directed GRHQ graph. A slot holds the discharge
// for one time step. Virgin channels have an implicit, steady inventory.
// The contact grid resolves the local shape of the flow, not an additional
// tributary. Only its surveyed, edited cross sections enter this balance.
class RiverBasin {
    static constexpr double Dt=RiverReach::Dt;
    struct Control {
        // Rating curve sampled every centimetre of added head. All lateral
        // cells participate, including the benches on either side of a dam.
        std::vector<double> rating;
        double pond{},area{};
        double Pass(double q,double normal){
            const double at=100.*pond/area;
            const auto i=size_t(at);
            const double capacity=i+1<rating.size()?std::lerp(rating[i],rating[i+1],at-i)*normal:q+pond/Dt;
            const double out=std::min(capacity,q+pond/(1.+Dt));
            pond+=(q-out)*Dt;
            return out;
        }
    };
    struct Channel {
        double normal{},source{},reservoir{};
        int slots{},next{};
        std::vector<double> ring;
        std::map<int,Control> controls;
        int Bin(double m,double length)const{return std::clamp(int(slots*m/length),0,slots-1);}
        int Index(int bin)const{return (next+slots-1-bin)%slots;}
        double Outlet()const{return ring.empty()?normal:ring[next];}
        void Push(double q,const HydroArc& arc){
            if(ring.empty()){
                if(q==normal&&controls.empty())return;
                ring.assign(slots,normal);
            }
            if(arc.lake){
                const double tau=arc.metres/WaveSpeed;
                reservoir+=q*Dt;
                q=reservoir/(tau+Dt);
                reservoir-=q*Dt;
            }
            ring[next]=q;
            next=(next+1)%slots;
            for(auto& [bin,control]:controls){
                auto& flow=ring[Index(bin)];
                flow=control.Pass(flow,normal);
            }
        }
    };
    struct Junction {int exits{};double incoming{};};
    std::vector<Junction> nodes_;
    std::vector<Channel> channels_;
    double pending_{},initial_{},external_{};
    bool changed_{};
    void Step(){
        for(auto& node:nodes_)node.incoming=0.;
        for(size_t i=0;i<channels_.size();++i)
            nodes_[HydroArcs[i].to].incoming+=channels_[i].Outlet();
        for(const auto& node:nodes_)if(!node.exits)external_-=node.incoming*Dt;
        for(size_t i=0;i<channels_.size();++i){
            const auto& arc=HydroArcs[i];
            const auto& node=nodes_[arc.from];
            auto& c=channels_[i];
            external_+=c.source*Dt;
            c.Push(c.source+node.incoming/node.exits,arc);
        }
    }
public:
    // Gameplay signal speed (metres/second), independent of the drying,
    // weather and season clocks. Not the velocity applied to a wheel.
    static constexpr double WaveSpeed=96.;
    RiverBasin():channels_(std::size(HydroArcs)){
        int count=0;
        for(const auto& a:HydroArcs)count=std::max(count,a.to+1);
        nodes_.resize(count);
        std::vector<std::vector<int>> outgoing(count);
        for(int i=0;i<int(channels_.size());++i){
            outgoing[HydroArcs[i].from].push_back(i);
            ++nodes_[HydroArcs[i].from].exits;
        }
        // Node IDs are topological. Estimate base flow only at unfed
        // permanent channels. Tributaries with no water stay dry.
        for(int i=0;i<count;++i)for(int k:outgoing[i]){
            const auto& arc=HydroArcs[k];
            auto& c=channels_[k];
            c.source=arc.segments&&nodes_[i].incoming==0.?.14:0.;
            c.normal=c.source+nodes_[i].incoming/nodes_[i].exits;
            nodes_[arc.to].incoming+=c.normal;
            c.slots=std::max(1,int(std::round(arc.metres/(WaveSpeed*Dt))));
            if(arc.lake)c.reservoir=c.normal*arc.metres/WaveSpeed;
        }
        initial_=Storage();
    }
    // Follow the strongest branch at a split. No straight-line fallback
    // across a divide, and no invented landing in a lake or outside the pack.
    Kenogami::Axis Downstream(const Kenogami& map,Kenogami::Axis from,double metres)const{
        if(from.arc<0||!(metres>=0.))return {};
        double at=from.station+metres;
        int arc=from.arc;
        while(at>HydroArcs[arc].metres){
            at-=HydroArcs[arc].metres;
            const int node=HydroArcs[arc].to;
            arc=-1;
            for(int i=0;i<int(channels_.size());++i)
                if(HydroArcs[i].from==node&&(arc<0||channels_[i].normal>channels_[arc].normal))arc=i;
            if(arc<0)return {};
        }
        return map.AtStation(arc,at);
    }
    double Storage()const{
        double total=0.;
        for(const auto& c:channels_){
            total+=c.reservoir+Dt*(c.ring.empty()?c.normal*c.slots:std::accumulate(c.ring.begin(),c.ring.end(),0.));
            for(const auto& item:c.controls)total+=item.second.pond;
        }
        return total;
    }
    double Error()const{return initial_+external_-Storage();}
    void Advance(double dt){
        if(!changed_||!(dt>0.)||!std::isfinite(dt))return;
        pending_+=dt;
        while(pending_+1.e-12>=Dt){Step();pending_-=Dt;}
    }
    double Scale(const Kenogami::Axis& axis,bool inlet=false)const{
        if(axis.arc<0)return 1.;
        const auto& c=channels_[axis.arc];
        if(c.ring.empty()||!c.normal)return 1.;
        const int bin=c.Bin(axis.station,HydroArcs[axis.arc].metres);
        if(inlet&&bin==0){
            const auto& node=nodes_[HydroArcs[axis.arc].from];
            return (c.source+node.incoming/node.exits)/c.normal;
        }
        return c.ring[c.Index(bin-int(inlet))]/c.normal;
    }
    void ReadBed(const Kenogami::Axis& axis,const RiverReach& r){
        if(axis.arc<0)return;
        auto& c=channels_[axis.arc];
        const int bin=c.Bin(axis.station,HydroArcs[axis.arc].metres);
        std::vector<double> curve;
        const auto power=[](double h){return h>0.?h*std::sqrt(h):0.;};
        for(int x=0;x<r.Length;++x){
            double natural=0.,open=0.;
            std::array<double,RiverReach::Width> depths{};
            for(int z=0;z<r.Width;++z){
                const int i=x+z*r.Length;
                const auto p=r.MetricCenter(i);
                natural+=power(-r.grade*p.s-r.Bed(p));
                depths[z]=-r.grade*p.s-r.Cells()[i].floor;
                open+=power(depths[z]);
            }
            if(open>=natural-1.e-9)continue;
            for(size_t h=0;;++h){
                double conveyance=0.;
                for(double d:depths)conveyance+=power(d+.01*h);
                const double ratio=conveyance/natural;
                if(h==curve.size())curve.push_back(ratio);
                else curve[h]=std::min(curve[h],ratio);
                if(ratio>=2.)break;
            }
        }
        if(curve.empty()&&!c.controls.contains(bin))return;
        auto& control=c.controls[bin];
        control.area=2.*r.radius*r.extent;
        control.rating=std::move(curve);
        changed_=true;
    }
};
}

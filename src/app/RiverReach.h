#pragma once
#include "../core/EnvironmentClocks.h"
#include "RiverLink.h"
#include "TraceCadence.h"
#include <optional>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace OASIS {
// One local control volume on a surveyed reach. Coordinates in metres along
// and across the current. Elevations relative to the native centre contact.
// Neither the wet mask nor the path around an obstruction is authored.
class RiverReach {
public:
    static constexpr int Length=64, Width=40, Count=Length*Width;
    static constexpr double Dx=.25, Area=Dx*Dx, Half=Length*Dx/2, Bank=Width*Dx/2, Dt=1./TraceCadence::Rate;
    struct Column {
        double floor{},water{},moisture{};
        double Level()const{return floor+water;}
    };
    struct Point { double s,n; };
    struct Budget {
        double initial{},inlet{},outlet{},storage{},seconds{};
        double Error()const{return initial+inlet-outlet-storage;}
    };
    static constexpr Point Center(int i){
        return {Dx*(i%Length+.5)-Half,Dx*(i/Length+.5)-Bank};
    }
    static constexpr bool Inside(Point p){
        return -Half<p.s&&p.s<Half&&-Bank<p.n&&p.n<Bank;
    }
    static int Index(Point p){
        return std::clamp(int((p.s+Half)/Dx),0,Length-1)+Length*std::clamp(int((p.n+Bank)/Dx),0,Width-1);
    }
    const double radius,grade,extent,dx,dn,area,bank;
    using Path=std::array<double,Length+1>;
    const Path path;
    double Centre(double s)const{
        const double x=std::clamp((s+extent)/dx,0.,double(Length));
        const int i=std::min(int(x),Length-1);
        return std::lerp(path[i],path[i+1],x-i);
    }
    double RadiusAt(double s)const{
        if(!Works())return radius;
        // Estimated pool/riffle widths; keep both lake openings and work lane.
        const double envelope=std::sin(3.141592653589793*s/extent);
        return radius+envelope*(.62*std::sin(.32*s)+.33*std::sin(.83*s));
    }
    bool Works()const{return extent!=Half;}
    Point MetricCenter(int i)const{return {dx*(i%Length+.5)-extent,dn*(i/Length+.5)-bank};}
    bool Contains(Point p)const{return std::abs(p.s)<extent&&std::abs(p.n)<bank;}
    int MetricIndex(Point p)const{
        return std::clamp(int((p.s+extent)/dx),0,Length-1)+Length*std::clamp(int((p.n+bank)/dn),0,Width-1);
    }
    RiverReach(double halfWidth,double slope,double initialScale=1.,double halfLength=Half,Path course={})
        :radius(std::clamp(halfWidth,.7,halfLength==Half?3.25:4.)),grade(std::clamp(slope,.012,.13)),
         extent(halfLength),dx(2.*extent/Length),dn(halfLength==Half?Dx:.5),area(dx*dn),bank(Width*dn*.5),path(course){
        for(int i=0;i<Count;++i){
            auto& c=cells_[i];
            const auto p=MetricCenter(i);
            c.floor=Bed(p);
            c.water=std::max(0.,-p.s*grade-c.floor);
            c.moisture=c.water>0.?1.:0.;
            if(i%Length==0)feed_+=c.water;
            c.water*=std::sqrt(initialScale);

            storage_+=c.water*area;
        }
        initial_=storage_;
        inflowScale=initialScale;
    }
    // A V-shaped thalweg with a low alluvial bench. Width and grade come
    // from the map. Cross sections, discharge and drying time are estimates.
    double Bed(Point p)const{
        const double r=std::abs(p.n)/radius;
        if(Works()){
            const double slope=-grade*p.s;
            const double axis=Centre(p.s),offset=p.n-axis,width=RadiusAt(p.s);
            const double u=std::abs(offset)/width;
            if(u<1.)return slope-.44*(1.-u*u);
            // Feather the graded access to the level apron. Keep freeboard
            // even at the upstream corner, with no lip at the waterline.
            const double edge=bank-std::copysign(1.,offset)*axis;
            const double t=std::clamp((std::abs(offset)-width)/(edge-width),0.,1.);
            const double shoulder=p.n<0.?std::lerp(1.45,slope+.85,
                std::clamp((std::abs(p.s)-21.)/8.,0.,1.)):slope+.88+.19*std::sin(.58*p.s)+.11*std::sin(1.28*p.s+.6*p.n);
            return std::lerp(slope,shoulder,t);
        }
        const double shape=.016*std::sin(p.s*.82+.6*p.n)*std::min(1.,r);
        // The working bank descends continuously to the thalweg. A hard
        // step here would leave the blade suspended over the material.
        if(p.n<=-radius)return -grade*p.s+shape+.18*(-p.n-radius);
        const double shelf=.41;
        const double crest=shelf*std::min(1.,std::max(0.,(r-1.)*2.));
        return -grade*p.s+shape+(r<1.?-.17*(1.-r*r):crest+.18*std::max(0.,std::abs(p.n)-radius-.82));
    }
    const Column& At(Point p)const{return cells_[MetricIndex(p)];}
    const auto& Cells()const{return cells_;}
    Budget Balance()const{return {initial_,in_,out_,storage_,double(steps_)*Dt};}
    void Connect(double upstreamArea,double downstreamArea,double head,double length,double station){
        if(station>extent&&length-station>extent&&upstreamArea>0.&&downstreamArea>0.&&head>0.)
            link_.emplace(upstreamArea,downstreamArea,head,station-extent,length-station-extent,Velocity(),Discharge());
    }
    const auto& Link()const{return link_;}
    // A uniform inflow through the wetted section at the nominal grade.
    double Discharge()const{return feed_*dn*Velocity();}
    // Reduce every changed soil column by volume, including narrow deposits
    // between hydraulic cell centres. No dense sampling of virgin hectares.
    template<class Scan> bool ReadBed(uint64_t revision,Scan scan){
        if(revision==revision_)return false;
        revision_=revision;
        for(int i=0;i<Count;++i)cells_[i].floor=Bed(MetricCenter(i));
        scan([&](Point p,double volume){
            if(!Contains(p))return;
            // area overlap of a 10 cm soil square with the hydraulic grid
            // is orientation dependent. A linear splat preserves its volume
            // and first moment without biasing alternating rows of cells.
            const double x=(p.s+extent)/dx-.5,y=(p.n+bank)/dn-.5;
            const int ix=int(std::floor(x)),iy=int(std::floor(y));
            for(int j=0;j<2;++j)for(int k=0;k<2;++k){
                const int i=std::clamp(ix+k,0,Length-1)+Length*std::clamp(iy+j,0,Width-1);
                cells_[i].floor+=volume/area*(k?x-ix:1.-(x-ix))*(j?y-iy:1.-(y-iy));
            }
        });
        return true;
    }
    double inflowScale{1.},phase{};
    bool Due(double dt)const{return pending_+dt+1.e-12>=Dt;}
    static constexpr double DrySeconds=12.;
    // Physical-duration detents below the usual 5% step. The persisted value
    // is always a multiplier, including custom slow rates from orbit.ini.
    static float DryDial(float rate,int clicks){
        constexpr float slow[]={0.f,float(DrySeconds/172800.),float(DrySeconds/86400.),
                                float(DrySeconds/3600.),float(DrySeconds/600.)};
        int i=0;
        if(rate>=.05f)i=4+int(std::round(rate*20.f));
        else for(int j=1;j<=4;++j)if(std::abs(rate-slow[j])<std::abs(rate-slow[i]))i=j;
        i=std::clamp(i+clicks,0,84);
        return i<=4?slow[i]:float(i-4)/20.f;
    }
    void Advance(double dt,double dryingRate=1.){
        if(!(dt>0.)||!std::isfinite(dt))return;
        pending_+=dt;
        while(pending_+1.e-12>=Dt){Step(EnvironmentClocks::Rate(dryingRate));pending_-=Dt;}
    }
    // Millimetres from the local datum, water depth and soil saturation.
    // Transfer by value so neither eye ever reads a changing physical grid.
    uint32_t Pack(int i)const{
        const auto& c=cells_[i];
        const int h=int(std::round(std::clamp(c.Level(),-32.,32.)*1000.));
        const unsigned depth=unsigned(std::round(std::min(4.095,c.water)*1000.));
        return (unsigned(h)&65535u)|(depth<<16)|(unsigned(std::round(c.moisture*15.))<<28);
    }
private:
    std::array<Column,Count> cells_{};
    std::optional<RiverLink> link_;
    double pending_{},feed_{},storage_{},initial_{},in_{},out_{};
    uint64_t steps_{},revision_=std::numeric_limits<uint64_t>::max();
    double Velocity()const{return std::sqrt(2.*9.81*grade*dx);}
    void Step(double dryingRate){
        // Explicit diffusive wave. Each face is visited once. Transfer is
        // antisymmetric, limited by the higher bed and the donor's inventory.
        // Alternating the order avoids a preferred lateral spill direction.
        static constexpr double sub=Dt/4.;
        const auto exchange=[](Column& a,Column& b,double step){
            if(a.water==0.&&b.water==0.)return;
            const double dh=a.Level()-b.Level();
            auto& src=dh>0.?a:b;
            auto& dst=dh>0.?b:a;
            const double head=std::abs(dh);
            const double depth=std::min(src.water,src.Level()-std::max(src.floor,dst.floor));
            if(depth<=0.)return;
            const double move=std::min({depth,.47*head,depth*(sub/step)*std::sqrt(19.62*head)});
            src.water-=move;dst.water+=move;
        };
        phase=std::fmod(phase+Dt*std::sqrt(inflowScale),12.566370614359172);
        const double supply=(link_?link_->Supply(Dt):Discharge()*Dt)*inflowScale;
        for(int z=0;z<Width;++z){
            auto& inlet=cells_[z*Length];
            const auto p=MetricCenter(z*Length);
            const double dh=std::max(0.,-grade*p.s-Bed(p))*supply/(feed_*area);
            inlet.water+=dh;in_+=dh*area;
        }
        for(int pass=0;pass<4;++pass)for(int k=0;k<Count;++k){
            const int i=(pass&1)?Count-1-k:k;
            if(i%Length+1<Length)exchange(cells_[i],cells_[i+1],dx);
            if(i+Length<Count)exchange(cells_[i],cells_[i+Length],dn);
        }
        // Free outfall to the receiving water body. Never remove water to
        // enforce a target height in the interior, including after an edit.
        const double prior=out_;
        for(int i=Length-1;i<Count;i+=Length){
            auto& c=cells_[i];
            const double dh=std::min(c.water,c.water*Velocity()*(Dt/dx));
            c.water-=dh;out_+=dh*area;
        }
        if(link_)link_->Receive(out_-prior,Dt);
        storage_=0.;
        for(auto& c:cells_){
            storage_+=c.water*area;
            if(c.water>.004)c.moisture=1.;
            else c.moisture=std::max(0.,c.moisture-Dt*dryingRate/DrySeconds);
        }
        ++steps_;
    }
};
}

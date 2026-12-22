#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace OASIS::Matter {
// A horizontal free surface in a single metric soil chart. Geometry, tool
// hits, grain barriers and outlet fluxes share one angular partition.
class PoolBasin {
public:
    static constexpr int Panels=24;
    static constexpr double Radius=4.,Rim=1.,Pitch=2.*std::numbers::pi/Panels;
    static constexpr double Area=std::numbers::pi*Radius*Radius;
    const double x,z,base;
    struct Outlet {
        bool torn{};
        double flow{},wet{},splashTime{};
        // Shallow wetting front on the level apron, metres beyond the toe.
        double Reach()const{return std::min(4.5,std::sqrt(wet)*3.);}
    };
    std::array<Outlet,Panels> outlets{};
private:
    struct Sample {double h{},area{};};
    std::vector<Sample> bed_;
    std::array<int,80*80> index_{};
    double volume_{},level_{},infiltrated_{},overflow_{},leak_{};
    bool dirty_{true},active_{};
    int cuts_{};
    double Capacity(double h)const{
        double v=0.;
        for(auto s:bed_)v+=s.area*std::max(0.,h-s.h);
        return v;
    }
    void ResolveLevel(){
        // Capacity is convex and piecewise linear. Start above the
        // solution and discard newly exposed columns on each iteration.
        level_=Rim;
        for(int i=0;i<32;++i){
            double area=0.,offset=0.;
            for(const auto s:bed_)if(s.h<level_){
                area+=s.area;offset+=s.h*s.area;
            }
            if(!area)return;
            const double next=(volume_+offset)/area;
            if(level_-next<1.e-9){level_=next;return;}
            level_=next;
        }
    }
public:
    PoolBasin(double cx,double cz,double floor):x(cx),z(cz),base(floor){
        index_.fill(-1);
        int border=0;
        for(int j=0;j<80;++j)for(int i=0;i<80;++i){
            const double d=std::hypot(i-39.5,j-39.5);
            if(d>40.)continue;
            index_[j*80+i]=int(bed_.size());
            bed_.push_back({0.,d>39.?0.:.01});
            if(d>39.)++border;
        }
        // Match pi*r² while keeping each interior 10 cm column exactly 10 L/m.
        for(auto& s:bed_)if(!s.area)s.area=(Area-.01*(bed_.size()-border))/border;
        volume_=Area*.72;level_=.72;
    }
    bool Contains(double a,double b)const{
        const double u=a-x,v=b-z;
        return u*u+v*v<=Radius*Radius;
    }
    int Panel(double a,double b)const{
        return (int(std::floor(std::atan2(a-x,b-z)/Pitch+.5))+Panels)%Panels;
    }
    // The chart centre is snapped to the 10 cm lattice. Heights are
    // cached only when a real soil column is modified, never per frame.
    void BedChange(double a,double b,double relief){
        const int i=int(std::floor((a-x)*10.))+40,j=int(std::floor((b-z)*10.))+40;
        if(i<0||i>=80||j<0||j>=80)return;
        const int k=index_[j*80+i];
        if(k>=0&&bed_[k].h!=relief){bed_[k].h=relief;dirty_=true;}
    }
    double Depth(double a,double b,double relief)const{
        if(Contains(a,b))return volume_>0.?std::max(0.,level_-relief):0.;
        if(!active_)return 0.;
        const auto& o=outlets[Panel(a,b)];
        const double extent=o.Reach();
        if(extent<=0.||std::hypot(a-x,b-z)>Radius+extent)return 0.;
        return std::max(0.,Film(o)-relief);
    }
    static double Film(const Outlet& o){
        const double l=o.Reach();
        return l>0.?std::min(.045,o.wet/(Pitch*l*(Radius+l*.5))):0.;
    }
    double Crest(double ax,double az,double bx,double bz)const{
        if(Contains(ax,az)==Contains(bx,bz))return -1.e9;
        return outlets[Panel((ax+bx)*.5,(az+bz)*.5)].torn?0.:Rim;
    }
    void Tear(int panel,bool open=true){
        auto& o=outlets[panel];
        if(o.torn==open)return;
        cuts_+=open?1:-1;o.torn=open;dirty_=true;
    }
    // Parametric ray/segment intersection against the finite side wall.
    int Wall(double a,double b,double h,double dx,double dz,double dy,double limit,bool intactOnly=false)const{
        const double u=a-x,v=b-z,A=dx*dx+dz*dz,B=u*dx+v*dz;
        const double disc=B*B-A*(u*u+v*v-Radius*Radius);
        if(A<1.e-12||disc<0.)return -1;
        for(double r:{-std::sqrt(disc),std::sqrt(disc)}){
            const double t=(r-B)/A,y=h+t*dy;
            if(t<0.||t>limit||y<0.||y>Rim)continue;
            const int n=Panel(a+dx*t,b+dz*t);
            if(!intactOnly||!outlets[n].torn)return n;
        }
        return -1;
    }
    double Volume()const{return volume_;}
    double Level()const{return level_;}
    double Overflow()const{return overflow_;}
    double Leaked()const{return leak_;}
    double Discharged()const{
        double total=infiltrated_;
        for(const auto& o:outlets)total+=o.wet;
        return total;
    }
    void Fill(double v){if(v>0.){volume_+=v;dirty_=true;}}
    bool Moving()const{return dirty_||active_||(cuts_&&level_>0.&&volume_>0.);}
    void Step(double dt){
        if(!Moving()||dt<=0.)return;
        double spill=0.,escaped=0.;
        if(dirty_){
            dirty_=false;
            spill=std::max(0.,volume_-Capacity(Rim));
            volume_-=spill;overflow_+=spill;ResolveLevel();
        }
        if(cuts_&&level_>0.&&volume_>0.){
            // Integrate the head along the full open height. Excavations
            // below the sill retain their water once the side is open.
            const double available=std::max(0.,volume_-Capacity(0.));
            const double q=.62*(2./3.)*Radius*Pitch*std::sqrt(2.*9.81)*std::pow(level_,1.5);
            // Below 5 mm the remaining free sheet joins surface runoff.
            // The water below the foot of the wall is excluded from this.
            escaped=level_<=.005?available:std::min(available,q*dt*cuts_);
            volume_-=escaped;leak_+=escaped;
            if(escaped>=available)level_=0.;else ResolveLevel();
        }
        active_=false;
        for(auto& o:outlets){
            const double out=spill/Panels+(o.torn?escaped/cuts_:0.);
            o.flow=out/dt;o.wet+=out;
            // Finite local runoff reservoir, then absorption into the apron.
            const double absorbed=std::min(o.wet,dt*(.001+.12*o.wet));
            infiltrated_+=absorbed;o.wet-=absorbed;
            active_|=o.wet>0.||out>0.;
        }
    }
};
}

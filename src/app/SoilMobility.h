#pragma once
#include "SoilSurface.h"
#include "ContactSpray.h"
#include <optional>
#include "MudCollision.h"
#include <numbers>
#include <functional>
#include <cstdlib>

namespace OASIS::Matter {
inline bool GranularParcel(const SoilHistory& h){
    return h.sandFraction+h.gravelFraction>=.5;
}
struct MudParcel {
    std::uint64_t id{};
    Tangent2 p{}, velocity{};
    double height{}, vertical{}, volumeM3{};
    SoilHistory history{};
    std::uint64_t wheel{};
    int pocket{};
    bool leftGround{};
    double flightAge{};
    // External bulk supply splats at a wider footprint than a coherent clod.
    // Zero preserves the original wheel/tread transport path exactly.
    double supplyFootprintM{};
    bool fromBlower{},fromShovel{};
    bool fromGun{};
    // A rate change must not move the impact upstream along the shot.
    double Radius()const {return fromGun?.12:std::cbrt(3.*volumeM3/(4.*std::numbers::pi));}
};

// A rotating cavity model, not a second particle emitter. Pitch and cavity
// depth are tire parameters; adhesive strength is a provisional soil proxy.
struct TreadFrame {
    std::uint64_t wheel{};
    Tangent2 hub{}, velocity{};
    double height{}, vertical{}, heading{}, radius{}, width{}, depth{}, pitch{}, phase{}, omega{}, contactFore{};
    int Pockets()const{return std::max(1,int(std::lround(2.*std::numbers::pi*radius/pitch)));}
    double Arc()const{return 2.*std::numbers::pi/Pockets();}
    double BondArea()const{return radius*Arc()*width;}
};

// Exact area of a disk clipped to an axis-aligned rectangle. Used to
// distribute an impacting parcel by its physical footprint, not cell centre.
inline double CircleCellArea(double r,double x0,double x1,double y0,double y1){
    if(r<=0.)return 0.;
    const auto primitive=[&](double x){return .5*(x*std::sqrt(std::max(0.,r*r-x*x))+r*r*std::asin(std::clamp(x/r,-1.,1.)));};
    const auto quadrant=[&](double x,double y){
        const double a=std::min(std::abs(x),r),b=std::min(std::abs(y),r);
        const double flat=std::min(a,std::sqrt(std::max(0.,r*r-b*b)));
        return std::copysign(1.,x)*std::copysign(1.,y)*(b*flat+primitive(a)-primitive(flat));
    };
    return std::max(0.,quadrant(x1,y1)-quadrant(x0,y1)-quadrant(x1,y0)+quadrant(x0,y0));
}

// Reduced fracture-energy test for a cohesive clod. Creating the two
// new surfaces costs work; a non-cohesive aggregate needs a granular law,
// not an unlimited recursion into progressively smaller clods.
struct MudFracture {
    double workJ{},separationMps{};
    bool split{};
};
inline MudFracture FractureMud(double volume,double density,double fractureEnergyJm2,
                              double closingSpeed,double restitution){
    if(volume<=0.||density<=0.||fractureEnergyJm2<=0.||closingSpeed<=0.)return {};
    const double radius=std::cbrt(3.*volume/(4.*std::numbers::pi));
    const double newArea=4.*std::numbers::pi*radius*radius*(std::cbrt(2.)-1.);
    const double work=newArea*fractureEnergyJm2;
    const double mass=density*volume;
    const double e=std::clamp(restitution,0.,1.);
    const double loss=.5*mass*closingSpeed*closingSpeed*(1.-e*e);
    if(loss<=work)return {work,0.,false};
    // Only the restitution fraction of the remaining impact energy can
    // become separation velocity; the rest is dissipated in the material.
    return {work,e*std::sqrt(2.*(loss-work)/mass),true};
}

// Local reduced bulk-matter dynamics. No work for stable untouched soil.
class SoilMobility {
    SoilPatch& patch_;
    SoilSurface surface_;
    SoilMaterial material_;
    double density_,gravity_;
    std::uint64_t nextId_{1},nextWheel_{1};
    std::vector<MudParcel> parcels_;
public:
    struct Delivery {
        enum class Type { Impact, Crossing, Overlap };
        Type type;
        MudParcel parcel;
        Tangent2 fallback;
        std::optional<SoilHistory> receiver{};
    };
private:
    std::vector<Delivery> deliveries_;
    unsigned contactImpacts_{};
    std::set<SoilCellKey> active_;
    // Union of loaded footprints across substeps, in sparse 64-cell row spans.
    std::map<SoilCellKey,uint64_t> footprint_;
    const void* impactContext_{};
    MudImpactQuery impactQuery_{};
    std::uint64_t impactCount_{},fractureCount_{};
    size_t lastWork_{},lastSnowWork_{},lastSnowTransfers_{};
    bool InDomain(Tangent2 p)const{return patch_.InMatterDomain(patch_.Key(p));}
    void Activate(SoilCellKey k) {
        if(!patch_.InMatterDomain(k))return;
        for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
            const SoilCellKey n{k.x+x,k.y+y};
            if(patch_.InMatterDomain(n))active_.insert(n);
        }
    }
    void ConsumeWakes(){
        for(const auto key:patch_.TakeMobilityChanges())Activate(key);
    }
    void DepositParcel(const MudParcel& p){
        if(!InDomain(p.p))return;
        const double cell=patch_.CellSize(),area=cell*cell;
        double r=std::max(p.Radius(),p.supplyFootprintM);
        if(p.fromGun&&p.history.waterFraction<.99){
            // Spread a new lift over the shoulders of the previous one.
            // The active stencil below only has to resolve the steep edges.
            const auto c=patch_.Read(patch_.Key(p.p));
            const auto& h=p.history;
            const double slope=.85+.95*h.snowFraction+.10*h.sandFraction+.40*h.forgivingMudFraction;
            if(c.piled)r=std::clamp(.28+c.looseM/slope,r,2.*r);
        }
        if(p.fromBlower||(contactImpacts_&&p.flightAge>.025&&p.volumeM3>1.e-7)){
            if(!p.fromBlower)--contactImpacts_;
            const auto key=patch_.Key(p.p);
            const auto target=patch_.Read(key);
            const auto water=patch_.WaterDepth(key);
            Delivery impact{Delivery::Type::Impact,p,p.p};
            if(p.fromGun)impact.parcel.supplyFootprintM=r;
            if(target.thicknessM>0.||water>.001)impact.receiver=ExposedMatter(patch_,target,water);
            deliveries_.push_back(impact);
        }
        const auto first=patch_.Key({p.p.x-r,p.p.y-r}),last=patch_.Key({p.p.x+r,p.p.y+r});
        std::vector<std::pair<SoilCellKey,double>> cells;
        if(p.fromGun)cells.reserve(size_t((last.x-first.x+1)*(last.y-first.y+1)));
        double sum=0.;
        for(auto y=first.y;y<=last.y;++y)for(auto x=first.x;x<=last.x;++x){
            // One smooth radial footprint for a gun pulse. Normalize below
            // even at an ownership seam. Keep the exact clod and wheel path.
            double a;
            if(p.fromGun){
                const double dx=(x+.5)*cell-p.p.x,dy=(y+.5)*cell-p.p.y;
                const double w=std::max(0.,1.-(dx*dx+dy*dy)/(r*r));
                a=w*(1.75-.75*w);
            }else a=CircleCellArea(r,x*cell-p.p.x,(x+1)*cell-p.p.x,y*cell-p.p.y,(y+1)*cell-p.p.y);
            if(a>0.){cells.push_back({{x,y},a});sum+=a;}
        }
        if(sum<=0.){const auto k=patch_.Key(p.p);patch_.Deposit(k,{p.volumeM3/area,p.history});return;}
        for(const auto& [key,weight]:cells){
            const double volume=p.volumeM3*weight/sum;
            if(p.fromBlower&&!patch_.InMatterDomain(key)){
                auto part=p;
                part.volumeM3=volume;
                part.p={(key.x+.5)*cell,(key.y+.5)*cell};
                deliveries_.push_back({Delivery::Type::Overlap,part,p.p});
            }else patch_.Deposit(key,{volume/area,p.history},p.fromGun);
        }
    }
public:
    SoilMobility(SoilPatch& p,SoilMaterial m,double density=1600.,double gravity=9.81)
        :patch_(p),surface_(p,1),material_(m),density_(density),gravity_(gravity){}
    // Optional planetary observer. Limit secondary effects only, never deposits.
    void SampleContactImpacts(unsigned budget){contactImpacts_=budget;}
    const auto& Parcels()const{return parcels_;}
    template<class F> void DrainDeliveries(F&& receive){
        for(const auto& d:deliveries_)receive(d);
        deliveries_.clear();
    }
    bool ReceiveBlower(MudParcel p){
        if(!InDomain(p.p))return false;
        parcels_.push_back(p);
        return true;
    }
    void SetImpactQuery(const void* context,MudImpactQuery query){impactContext_=context;impactQuery_=query;}
    std::uint64_t ImpactCount()const{return impactCount_;}
    std::uint64_t FractureCount()const{return fractureCount_;}
    void SetBackground(const void* context,SoilBackgroundHeight background){surface_.SetBackground(context,background);}
    double AirVolume()const {
        double v=0.;for(const auto& p:parcels_)if(!p.wheel)v+=p.volumeM3;return v;
    }
    double MobileVolume()const {
        double v=0.;for(const auto& p:parcels_)v+=p.volumeM3;return v;
    }
    std::uint64_t RegisterWheel(){return nextWheel_++;}
    // Deliberate external material source. Unlike Move/CaptureTread this is
    // new reference volume, not extraction from an existing column.
    bool Supply(Tangent2 position,double height,Tangent2 velocity,double vertical,
                double volumeM3,SoilHistory history,double footprintM,bool blower=false,bool shovel=false){
        if(!std::isfinite(position.x)||!std::isfinite(position.y)||!std::isfinite(height)||
           !std::isfinite(velocity.x)||!std::isfinite(velocity.y)||!std::isfinite(vertical)||
           !std::isfinite(volumeM3)||!std::isfinite(footprintM)||
           volumeM3<=0.||footprintM<=0.||!InDomain(position))return false;
        MudParcel parcel{nextId_++,position,velocity,height,vertical,volumeM3,history};
        parcel.supplyFootprintM=footprintM;parcel.fromBlower=blower;parcel.fromShovel=shovel;
        parcels_.push_back(parcel);return true;
    }
    bool SprayGun(Tangent2 position,double height,Tangent2 velocity,double vertical,
                  SoilHistory history,unsigned rate=1){
        const auto scale=std::clamp(rate,1u,5u);
        const double radius=(.46+.12*history.waterFraction)*std::sqrt(std::sqrt(double(scale)));
        if(!Supply(position,height,velocity,vertical,.032*scale,history,radius,true))return false;
        parcels_.back().fromGun=true;
        return true;
    }
    // Capture only matter already mobilized by contact shear. Each pocket
    // has a geometric capacity; excess shear is transported along the soil.
    void CaptureTread(const std::vector<SoilTransfer>& moves,const TreadFrame& f){
        if(moves.empty())return;
        if(!f.wheel||f.depth<=0.||f.pitch<=0.||f.radius<=0.){Push(moves);return;}
        const double angle=std::asin(std::clamp(-f.contactFore/f.radius,-1.,1.));
        const int count=f.Pockets();
        const int raw=int(std::lround(std::remainder(angle-f.phase,2.*std::numbers::pi)/f.Arc()));
        const int slot=(raw%count+count)%count;
        auto it=std::find_if(parcels_.begin(),parcels_.end(),[&](const auto& p){return p.wheel==f.wheel&&p.pocket==slot;});
        const double capacity=f.BondArea()*f.depth;
        const double old=it==parcels_.end()?0.:it->volumeM3;
        const double area=patch_.CellSize()*patch_.CellSize();
        double wanted=0.;for(const auto& m:moves)wanted+=m.depthM*area;
        const double fraction=wanted>0.?std::clamp((capacity-old)/wanted,0.,1.):0.;
        double volume=0.;SoilHistory history{};
        std::vector<SoilTransfer> remaining;
        remaining.reserve(moves.size());
        for(const auto& m:moves){
            const auto lifted=patch_.Extract(m.from,m.depthM*fraction);
            const double v=lifted.thicknessM*area;
            history=MixSoilHistory(history,volume,lifted.history,v);volume+=v;
            remaining.push_back({m.from,m.to,std::max(0.,m.depthM-lifted.thicknessM)});
        }
        Push(remaining);
        if(volume<=0.)return;
        if(it==parcels_.end()){
            MudParcel p{nextId_++,f.hub,f.velocity,f.height,f.vertical,volume,history,f.wheel,slot,false};
            parcels_.push_back(p);
        }else{
            it->history=MixSoilHistory(it->history,old,history,volume);it->volumeM3+=volume;
        }
    }
    void AdvanceTread(const TreadFrame& f){
        const Tangent2 forward{std::cos(f.heading),std::sin(f.heading)};
        for(auto it=parcels_.begin();it!=parcels_.end();){
            auto& p=*it;if(p.wheel!=f.wheel){++it;continue;}
            const double a=f.phase+p.pocket*f.Arc(),sn=std::sin(a),cs=std::cos(a);
            const double r=f.radius+p.Radius();
            p.p={f.hub.x-forward.x*r*sn,f.hub.y-forward.y*r*sn};
            // A loaded tread pocket also leaves the experimental domain.
            if(!InDomain(p.p)){it=parcels_.erase(it);continue;}
            p.height=f.height-r*cs;
            p.velocity={f.velocity.x-forward.x*r*f.omega*cs,f.velocity.y-forward.y*r*f.omega*cs};
            p.vertical=f.vertical+r*f.omega*sn;
            const bool clear=p.height-p.Radius()>surface_.Height(p.p);
            if(!clear&&p.leftGround){DepositParcel(p);it=parcels_.erase(it);continue;}
            if(clear){
                p.leftGround=true;
                const auto material=patch_.ContactMaterial(material_,p.history);
                const double intact=std::exp(-p.history.plasticTravelM/material.remouldingLengthM);
                const double adhesion=std::lerp(material.residualCohesionPa,material.peakCohesionPa,intact);
                const double tensile=std::max(0.,r*f.omega*f.omega+gravity_*cs);
                const double stress=density_*p.volumeM3*std::hypot(tensile,gravity_*sn)/f.BondArea();
                if(stress>adhesion){p.wheel=0;p.flightAge=0.;}
            }
            ++it;
        }
    }
    void ReleaseTreads(const std::array<std::uint64_t,4>& ids){
        for(auto& p:parcels_)if(p.wheel&&std::find(ids.begin(),ids.end(),p.wheel)!=ids.end()){
            p.wheel=0;p.flightAge=0.;
        }
    }
    void ReleaseTreads(){
        for(auto& p:parcels_)if(p.wheel){p.wheel=0;p.flightAge=0.;}
    }
    void MarkContact(SoilCellKey k){
        if(!patch_.WheelSettlement()||(patch_.IslandTrace()&&patch_.FieldAt(k)!=FieldMaterial::PlanetMarsh))return;
        for(auto y=k.y-1;y<=k.y+1;++y){
            const auto bit=unsigned(k.x&63);
            auto& row=footprint_[{k.x>>6,y}];
            row|=uint64_t(1)<<bit;
            if(bit)row|=uint64_t(1)<<(bit-1);
            else footprint_[{(k.x>>6)-1,y}]|=uint64_t(1)<<63;
            if(bit<63)row|=uint64_t(1)<<(bit+1);
            else footprint_[{(k.x>>6)+1,y}]|=1;
        }
    }
    size_t ActiveCells()const{return active_.size();}
    size_t LastWork()const noexcept{return lastWork_;}
    size_t LastSnowWork()const noexcept{return lastSnowWork_;}
    size_t LastSnowTransfers()const noexcept{return lastSnowTransfers_;}
    const auto& ActiveKeys()const noexcept{return active_;}
    void SetCohesionScale(double scale){
        const double before=patch_.CohesionScale();
        patch_.SetCohesionScale(scale);
        // Lowering the yield threshold can destabilize previously worked
        // ground; wake that ground once, never the entire native landscape.
        if(patch_.CohesionScale()<before)
            for(const auto& [key,column]:patch_.Edits())Activate(key);
    }
    // One actual gravel grain, removed from the exposed surface inventory.
    // Velocity is supplied by the moving tread; dry grains do not adhere.
    bool EjectGravelGrain(SoilCellKey key,Tangent2 velocity,double vertical){
        constexpr double r=SoilPatch::GravelGrainRadiusM;
        constexpr double volume=4.*std::numbers::pi*r*r*r/3.;
        const double area=patch_.CellSize()*patch_.CellSize();
        if(patch_.GravelExposedDepth(key)<volume/area)return false;
        const auto lifted=patch_.Extract(key,volume/area);
        if(lifted.thicknessM<=0.)return false;
        const double cell=patch_.CellSize();
        const Tangent2 pos{(double(key.x)+.5)*cell,(double(key.y)+.5)*cell};
        MudParcel parcel{nextId_++,pos,velocity,surface_.Height(pos)+r,vertical,lifted.thicknessM*area,lifted.history};
        parcels_.push_back(parcel);return true;
    }
    // One parcel aggregates the ejected material of one footprint substep.
    // Split swept material by dynamic pressure versus local shear resistance.
    // Remaining material is pushed along the ground, not duplicated as spray.
    void Move(const std::vector<SoilTransfer>& moves,Tangent2 exit,Tangent2 velocity,
              double slipSpeed,double strengthPa) {
        const double cell=patch_.CellSize(),area=cell*cell;
        const double pressure=.5*density_*slipSpeed*slipSpeed;
        const double airborne=pressure/(pressure+std::max(1.,strengthPa));
        const bool launchInside=InDomain(exit);
        const double launchHeight=launchInside?surface_.Height(exit):0.;
        double volume=0.;SoilHistory history{};
        for(const auto& m:moves){
            const auto lifted=patch_.Extract(m.from,m.depthM*airborne);
            const double v=lifted.thicknessM*area;
            history=MixSoilHistory(history,volume,lifted.history,v);volume+=v;
        }
        std::vector<SoilTransfer> grounded;
        grounded.reserve(moves.size());
        for(const auto& m:moves)grounded.push_back({m.from,m.to,m.depthM*(1.-airborne)});
        patch_.Transfer(grounded);
        if(volume>0.&&launchInside) {
            MudParcel p{nextId_++,exit,velocity,launchHeight,.65*slipSpeed,volume,history};
            p.height+=p.Radius();parcels_.push_back(p);
        }
    }
    void Push(const std::vector<SoilTransfer>& moves) {
        patch_.Transfer(moves);
    }
    void Step(double dt){Step(dt,dt);}
    // Only the passive settling stencil can integrate a longer interval. The
    // material clock and every airborne parcel still use the actual step.
    using Intercept=std::function<bool(const MudParcel&,Tangent2,double)>;
    void Step(double dt,double settleDt,const Intercept& intercept={}) {
        lastWork_=lastSnowWork_=lastSnowTransfers_=0;
        if(dt<=0.)return;
        patch_.AdvanceTime(dt);
        patch_.SettleWater(dt);
        // Keep only the union of changed keys and wheel spans until the
        // next wet-surface sample. No stencil expansion on skipped frames.
        if(settleDt<=0.&&parcels_.empty())return;
        if(settleDt>0.)ConsumeWakes();
        if(parcels_.empty()&&active_.empty()){footprint_.clear();return;}
        const double cell=patch_.CellSize();
        // Integrate ballistic clods, then deposit the exact carried volume
        // into the receiving material column on contact with the surface.
        // Fragments are advanced over the remainder of this same physical
        // step. Neither fragment may gain an extra frame of flight time.
        std::vector<std::pair<MudParcel,double>> spawned;
        const auto advance=[&](MudParcel& p,double elapsed){
            p.flightAge+=dt-elapsed;
            // Reception transfer packets are bulk ballistic carriers. Their
            // visual droplets are independent, and neither droplets nor
            // packets need the articulated triangle BVH of the vehicle.
            const bool fine=patch_.LocalReception();
            if(p.supplyFootprintM>0.){
                // A supplied packet needs a terrain hit (including existing
                // banks), not collisions against every droplet or vehicle
                // triangle. Bound the horizontal chord to half a soil cell;
                // resolve the first crossing of the current height field.
                const double radius=p.Radius();
                const double speed=std::hypot(p.velocity.x,p.velocity.y);
                const double maxStep=std::min(1./30.,.5*cell/std::max(.01,speed));
                double remaining=dt-elapsed;
                while(remaining>0.){
                    const double h=std::min(remaining,maxStep);
                    const auto position=[&](double t){return Tangent2{p.p.x+p.velocity.x*t,p.p.y+p.velocity.y*t};};
                    const auto height=[&](double t){return p.height+p.vertical*t-.5*gravity_*t*t;};
                    const auto clearance=[&](double t){const auto q=position(t);
                        return height(t)-radius-surface_.Height(q)-patch_.WaterDepth(patch_.Key(q));};
                    if(!InDomain(p.p))return true;
                    if(clearance(0.)<=0.){DepositParcel(p);return true;}
                    if(!InDomain(position(h))){
                        // A transferred stock keeps its history, momentum and remaining flight.
                        if(p.fromBlower){
                            auto next=p;
                            next.p=position(remaining);next.height=height(remaining);
                            next.vertical-=gravity_*remaining;
                            deliveries_.push_back({Delivery::Type::Crossing,next,p.p});
                        }
                        return true;
                    }
                    const auto caught=[&](double t){
                        return p.fromShovel&&intercept&&intercept(p,position(t),height(t));
                    };
                    if(clearance(h)<=0.){
                        double lo=0.,hi=h;
                        for(int i=0;i<10;++i){const double mid=(lo+hi)*.5;if(clearance(mid)>0.)lo=mid;else hi=mid;}
                        if(caught(hi))return true;
                        p.height=height(hi);p.vertical-=gravity_*hi;
                        p.p=position(hi);DepositParcel(p);return true;
                    }
                    if(caught(h))return true;
                    const auto next=position(h);const double nextHeight=height(h);
                    p.p=next;p.height=nextHeight;p.vertical-=gravity_*h;remaining-=h;
                }
                return false;
            }
            if(fine){
                const double h=dt-elapsed,r=p.Radius();
                const double ground=surface_.Height(p.p);
                const double gap=std::max(0.,p.height-r-ground);
                const double landing=(p.vertical+std::sqrt(p.vertical*p.vertical+2.*gravity_*gap))/gravity_;
                const double flight=std::min(h,landing);
                p.p={p.p.x+p.velocity.x*flight,p.p.y+p.velocity.y*flight};
                p.height+=p.vertical*flight-.5*gravity_*flight*flight;
                p.vertical-=gravity_*flight;
                if(!InDomain(p.p))return true;
                if(landing<=h||p.height-r<=surface_.Height(p.p)){DepositParcel(p);return true;}
                return false;
            }
            bool landed=false;
            while(elapsed<dt){
                if(!InDomain(p.p))return true;
                const double radius=p.Radius();
                const MudVec start{p.p.x,p.height,p.p.y},velocity{p.velocity.x,p.vertical,p.velocity.y};
                const double remaining=dt-elapsed;
                // Bound the ballistic chord by local terrain resolution.
                // Sphere/triangle collision itself is continuous.
                const double distance=cell;
                const double speed=MudLength(velocity);
                const double step=std::min(remaining,2.*distance/(speed+std::sqrt(speed*speed+2.*gravity_*distance)));
                if(step<=0.||elapsed+step==elapsed)break;
                const MudVec end=start+velocity*step+MudVec{0.,-.5*gravity_*step*step,0.};
                if(!InDomain({end.x,end.z}))return true;
                const auto clearance=[&](double t){
                    const auto pos=start+(end-start)*t;
                    return pos.y-radius-surface_.Height({pos.x,pos.z});
                };
                double ground=2.;
                if(clearance(0.)<=0.&&p.vertical<=0.)ground=0.;
                else if(clearance(1.)<=0.){
                    double lo=0.,hi=1.;
                    for(int j=0;j<20;++j){const double mid=(lo+hi)*.5;if(clearance(mid)>0.)lo=mid;else hi=mid;}
                    ground=hi;
                }
                // Once a clod is in the soil it is part of the soil again.
                // Ground wins simultaneous ground/body contact: no bouncing
                // an embedded clod back and forth between two constraints.
                if(ground==0.){DepositParcel(p);landed=true;break;}
                MudImpact hit;hit.fraction=std::min(1.,ground);
                // Sand packets and individual stones are not cohesive
                // solids: use the ballistic surface solver, never the costly
                // animated triangle BVHs or recursive clod fracture.
                const bool collision=!GranularParcel(p.history)&&impactQuery_&&
                    impactQuery_(impactContext_,start,end,radius,dt,elapsed/dt,(elapsed+step)/dt,hit);
                if(collision){
                    const double t=step*hit.fraction;
                    const auto at=start+(end-start)*hit.fraction;
                    const MudVec before=velocity+MudVec{0.,-gravity_*t,0.};
                    const auto relative=before-hit.surfaceVelocity;
                    const double vn=MudDot(relative,hit.normal);
                    // Reduced wet-clod impact dissipation. Coefficients
                    // remain estimates; the parcel retains all its volume.
                    // Reduced, dissipative contact for small wet clods.
                    // Resolve one swept impact per spatial integration
                    // interval, then consume the whole interval. Repeated
                    // zero-time triangle queries in a pinched clod have no
                    // perceptible benefit. This is not a particle quota.
                    const bool overlap=hit.penetration>0.;
                    const double restitution=overlap?0.:.12;
                    constexpr double tangentRetention=.65;
                    const auto after=vn<0.?hit.surfaceVelocity+(relative-hit.normal*vn)*tangentRetention-hit.normal*(restitution*vn):before;
                    const auto pos=at+hit.normal*(hit.penetration+1.e-6);
                    ++impactCount_;
                    const double remainingTime=step-t;
                    const MudVec gravity{0.,-gravity_,0.};
                    // Normal acceleration into the contacted surface is
                    // supported for the remainder; tangential motion remains.
                    const auto acceleration=gravity-hit.normal*std::min(0.,MudDot(gravity,hit.normal));
                    const auto next=pos+after*remainingTime+acceleration*(.5*remainingTime*remainingTime);
                    const auto nextVelocity=after+acceleration*remainingTime;
                    p.p={next.x,next.z};p.height=next.y;p.velocity={nextVelocity.x,nextVelocity.z};p.vertical=nextVelocity.y;
                    elapsed+=step;
                    if(p.height-radius<=surface_.Height(p.p)){
                        DepositParcel(p);landed=true;break;
                    }
                    const auto material=patch_.ContactMaterial(material_,p.history);
                    const double intact=std::exp(-p.history.plasticTravelM/material.remouldingLengthM);
                    const double cohesion=std::lerp(material.residualCohesionPa,material.peakCohesionPa,intact);
                    const auto fracture=FractureMud(p.volumeM3,density_,cohesion*material.remouldingLengthM,-vn,restitution);
                    // An existing overlap is not a new energetic collision.
                    if(fracture.split&&!overlap){
                        p.volumeM3*=.5;
                        auto child=p;child.id=nextId_++;
                        auto side=MudUnit(MudCross(hit.normal,relative-hit.normal*vn));
                        if(MudDot(side,side)==0.)side=MudUnit(MudCross(hit.normal,
                            std::abs(hit.normal.y)<.9?MudVec{0.,1.,0.}:MudVec{1.,0.,0.}));
                        const auto offset=side*p.Radius(),separation=side*fracture.separationMps;
                        const auto place=[](MudParcel& clod,MudVec center,MudVec velocity){
                            clod.p={center.x,center.z};clod.height=center.y;
                            clod.velocity={velocity.x,velocity.z};clod.vertical=velocity.y;
                        };
                        // Symmetric fragment offsets and impulses preserve
                        // centre of mass and net post-impact momentum.
                        place(p,next+offset,nextVelocity+separation);place(child,next-offset,nextVelocity-separation);
                        spawned.emplace_back(child,elapsed);++fractureCount_;
                    }
                }else if(ground<=1.){
                    const auto at=start+(end-start)*ground;
                    p.p={at.x,at.z};p.height=at.y;DepositParcel(p);landed=true;break;
                }else{
                    p.p={end.x,end.z};p.height=end.y;p.vertical-=gravity_*step;elapsed+=step;
                }
            }
            return landed||!InDomain(p.p);
        };
        // Compact once; repeated erase moves the entire tail for every landing.
        std::erase_if(parcels_,[&](MudParcel& parcel){
            if(!InDomain(parcel.p))return true;
            return !parcel.wheel&&advance(parcel,0.);
        });
        for(size_t i=0;i<spawned.size();++i){
            auto [parcel,elapsed]=spawned[i];
            if(!advance(parcel,elapsed))parcels_.push_back(std::move(parcel));
        }
        if(settleDt<=0.)return;
        auto footprint=std::exchange(footprint_,{});
        // Nine-point isotropic diffusion stencil, with a cohesive yield
        // threshold and actual neighbour distances. Normalised conductance
        // distributes at most half of a local height imbalance per exchange.
        // Deposits from this step wake their actual receiving columns.
        ConsumeWakes();
        static const double sleepMetres=[] {
#ifdef _MSC_VER
            char value[3]{};
            size_t length=0;
            if(getenv_s(&length,value,sizeof value,"OASIS_SOIL_SLEEP_MM")!=0)return .010;
#else
            const char* value=std::getenv("OASIS_SOIL_SLEEP_MM");
#endif
            if(!value||!*value)return .010;
            if(value[0]=='1'&&value[1]=='0'&&!value[2])return .010;
            return value[0]>='1'&&value[0]<='9'&&!value[1]?(value[0]-'0')*.001:.010;
        }();
        const double passiveThreshold=patch_.LocalReception()?sleepMetres:0.;
        auto work=std::exchange(active_,{});

        std::vector<SoilTransfer> transfers;
        for(const auto k:work){
            double sleepRelief=passiveThreshold;
            const auto source=patch_.Read(k);
            const bool stock=source.piled||(patch_.HandlingYard()&&patch_.IsAsphalt(k));
            if(!stock&&patch_.IslandTrace()&&patch_.FieldAt(k)!=FieldMaterial::PlanetMarsh)continue;
            if(!stock&&patch_.WheelSettlement()){
                const auto row=footprint.find({k.x>>6,k.y});
                const bool loaded=row!=footprint.end()&&(row->second&(uint64_t(1)<<(k.x&63)));
                if(loaded)sleepRelief=patch_.IslandTrace()?.001:.0001;
                else if(!patch_.IslandTrace())continue; // sand stops with the wheel
            }
            ++lastWork_;
            if(!source.piled&&patch_.SnowAtRest(source))continue; // A neighbouring mud deposit can also wake this cell.
            // An attached root mat is not loose earth. Only the deposits
            // above it can slump until the contact law fractures the roots.
            const double movable=SoilPatch::Movable(source);
            if(movable<=0.||SoilPatch::PackedGravel(source))continue;
            const auto& history=SoilPatch::ActiveHistory(source);
            const auto material=patch_.ContactMaterial(material_,history);
            // The old reference density was 1600 kg/m3 even for powder snow
            // (180 kg/m3). Its weight cannot overcome the same cohesive
            // head as wet earth. Restrict this correction to snow mixtures
            // so the creator-validated other materials keep their behavior.
            const bool snow=history.snowFraction>=.5;
            if(snow)++lastSnowWork_;
            const double density=snow?material.bulkDensityKgM3:density_;
            const double a=std::exp(-history.plasticTravelM/material.remouldingLengthM);
            const double c=std::lerp(material.residualCohesionPa,material.peakCohesionPa,a);
            const double baseSource=surface_.BackgroundHeight({(double(k.x)+.5)*cell,(double(k.y)+.5)*cell});
            const double sourceHeight=patch_.SurfaceDelta(k)+baseSource;
            double friction=std::lerp(material.residualFrictionTan,material.peakFrictionTan,a)*
                (1.-history.excessPressureRatio);
            double ledge=c/(density*gravity_);
            if(stock){
                // Granular repose is a slope. Cohesive material can also
                // support a vertical cut, up to a finite height. Work and
                // standing water progressively remove the mud's strength.
                const double sand=history.sandFraction,ice=history.snowFraction;
                const double mud=std::max(0.,1.-sand-ice-history.gravelFraction-history.dryEarthFraction-
                                                  history.grassFraction-history.mossFraction);
                const double wet=std::clamp(patch_.WaterDepth(k)/.035+history.excessPressureRatio,0.,1.);
                const double hold=std::clamp(mud*(1.-wet)*(.25+.75*a),0.,1.);
                const double other=std::max(0.,1.-sand-ice-mud);
                friction=sand+ice*1.2+hold*.62+other*friction;
                const double firm=std::lerp(.085,.16,history.forgivingMudFraction)*patch_.CohesionScale();
                // Account for the sleep tolerance inside the sand's 1:1 slope.
                ledge=ice*.28+hold*firm+other*ledge-sand*sleepMetres;
                sleepRelief=sleepMetres;
            }
            for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                if(x==0&&y==0)continue;
                const SoilCellKey n{k.x+x,k.y+y};
                // The authored reception surface starts at rest, including
                // the snow lips and material boundaries. Waking a neighbour
                // is not permission to start an untouched native/native edge.
                // An edited column on either side restores the ordinary law.
                if(patch_.LocalReception()&&!patch_.HasEditedColumn(k)&&!patch_.HasEditedColumn(n))continue;
                const double distance=cell*std::hypot(double(x),double(y));
                if(stock&&!patch_.InMatterDomain(n))continue;
                const double yieldHead=friction*distance+ledge;
                const double baseNeighbour=surface_.BackgroundHeight({(double(n.x)+.5)*cell,(double(n.y)+.5)*cell});
                const double excess=sourceHeight-patch_.SurfaceDelta(n)-baseNeighbour-yieldHead;
                // Passive relaxation only. New wheel contacts wake the cells again.
                if(excess<=sleepRelief)continue;
                // Move a little past the threshold on fresh deposits to avoid
                // a long tail of submillimetre changes across the same slope.
                const double fraction=stock?1.:-std::expm1(-settleDt*std::sqrt(gravity_*excess)/distance);
                const double weight=(x==0||y==0)?4.:1.;
                const double travel=source.piled?(excess+.75*sleepRelief)/22.:excess/(stock?32.:40.);
                const double depth=std::min(movable,travel*weight*fraction);
                if(depth>0.&&source.thicknessM-depth<source.thicknessM){
                    transfers.push_back({k,n,depth,false,source.piled});if(snow)++lastSnowTransfers_;
                }
            }
        }
        // Transfers were emitted consecutively for each source in work.
        // Preserve the sum and scaling order, but read/drain each source
        // only once instead of once per outgoing neighbour.
        for(size_t first=0;first<transfers.size();){
            size_t end=first+1;
            double requested=transfers[first].depthM;
            while(end<transfers.size()&&transfers[end].from==transfers[first].from){
                requested+=transfers[end].depthM;
                ++end;
            }
            const auto source=patch_.Read(transfers[first].from);
            if(source.rooted||source.layered){
                const double scale=std::min(1.,SoilPatch::Movable(source)/requested);
                for(size_t i=first;i<end;++i)transfers[i].depthM*=scale;
            }
            first=end;
        }
        patch_.Transfer(transfers);
        // Only committed material changes keep a frontier alive. A rejected
        // transfer, an exhausted layer, or a rounded-away no-op cannot
        // requeue a whole neighbourhood or trigger another mesh generation.
        ConsumeWakes();
    }
};
} // namespace OASIS::Matter


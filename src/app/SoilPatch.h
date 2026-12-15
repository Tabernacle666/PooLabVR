#pragma once
#include "SoilContact.h"
#include <compare>
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace OASIS::Matter {

// Local tangent-frame columns. The owner supplies the world anchor and the
// recipe of the undisturbed layer. No render/player coordinate is stored here.
struct SoilCellKey {
    std::int64_t x{}, y{};
    auto operator<=>(const SoilCellKey&) const = default;
};
enum class SoilCover : unsigned char { Bare, Grass, Moss };
struct RootMatRecipe {
    double depthM, modulusPa, normalYieldPa, cohesionPa, frictionTan, shearStiffnessPaPerM, fractureJm2;
};
// Illustrative wet cover properties. Independent of vehicle/controls.
inline RootMatRecipe RootRecipe(SoilCover c){
    // First creator reception: the former grass response is the moss
    // reference. Grass has a denser, more resistant root network.
    if(c==SoilCover::Grass)return {.035,330000.,110000.,6500.,.60,240000.,720.};
    // Keep the thicker moss mat and its lower puncture pressure; its
    // pressure/indentation slope and shear law now match the old grass.
    if(c==SoilCover::Moss)return {.080,110000.*.080/.035,28000.,4000.,.50,240000.,180.};
    return {};
}
// Explicit root layers now carry the normal rupture law. Bare mud is
// cohesive earth, not a second root mat; retain more effective stress
// during rapid shear instead of treating the bed as nearly liquefied.
inline constexpr SoilMaterial ReceptionMud{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13,0.,1600.,.55,.30};
// The original, creator-validated swamp recipe stays unchanged.
inline constexpr SoilMaterial ForgivingMud{2400.,1500.,.58,.54,900000.,300000.,1.,120000.,.22,0.,1600.,.70,.55};
// The mineral recipe travels with the material, including clods and deposits.
// Both recipes use the same reference bulk density.
inline SoilMaterial MaterialForHistory(SoilMaterial base,const SoilHistory& h){
    const double f=std::clamp(h.forgivingMudFraction,0.,1.);
    if(f<=0.)return base;
    const auto mix=[&](double a,double b){return std::lerp(a,b,f);};
    base.peakCohesionPa=mix(base.peakCohesionPa,ForgivingMud.peakCohesionPa);
    base.residualCohesionPa=mix(base.residualCohesionPa,ForgivingMud.residualCohesionPa);
    base.peakFrictionTan=mix(base.peakFrictionTan,ForgivingMud.peakFrictionTan);
    base.residualFrictionTan=mix(base.residualFrictionTan,ForgivingMud.residualFrictionTan);
    base.intactBearingPa=mix(base.intactBearingPa,ForgivingMud.intactBearingPa);
    base.remouldedBearingPa=mix(base.remouldedBearingPa,ForgivingMud.remouldedBearingPa);
    base.remouldingLengthM=mix(base.remouldingLengthM,ForgivingMud.remouldingLengthM);
    base.drainageSlipMps=mix(base.drainageSlipMps,ForgivingMud.drainageSlipMps);
    base.undrainedPressureFraction=mix(base.undrainedPressureFraction,ForgivingMud.undrainedPressureFraction);
    return base;
}
inline constexpr std::array<SoilCover,10> ReceptionCover{
    SoilCover::Grass,SoilCover::Grass,SoilCover::Moss,SoilCover::Bare,SoilCover::Bare,
    SoilCover::Moss,SoilCover::Bare,SoilCover::Bare,SoilCover::Grass,SoilCover::Grass};
inline constexpr bool ReceptionForgiving(unsigned band){
    return ReceptionCover[band]!=SoilCover::Bare||band==3||band==4;
}
inline constexpr double ReceptionDepthM=2.;
struct SoilColumn {
    double thicknessM{};
    SoilHistory history{};
    // Normal-load settlement belongs to this column, not to transported soil.
    double bearingSetM{};
    // The original root mat is a separate top stratum. The reference
    // thickness includes its pore volume; compression expels pore space,
    // not material. Loose deposits may bury it without destroying roots.
    SoilCover cover{SoilCover::Bare};
    double coverM{},coverCompressionM{},coverWorkJm2{},overburdenM{};
    bool rooted{};
};
struct SoilTransfer {
    SoilCellKey from{}, to{};
    double depthM{};
    bool bearing{};
};

class SoilPatch {
    double cellM_;
    std::int64_t width_,height_;
    double initialDepthM_,timeS_{};
    bool reception_{},longX_{},reverse_{};
    // Optional reception-domain boundary. General material patches remain
    // unbounded; the current CAPACITES site is an open, absorbing boundary.
    std::int64_t transportHalo_{-1};
    std::map<SoilCellKey, SoilColumn> edited_;
    std::set<SoilCellKey> surfaceChanges_;
    double InitialDepth(SoilCellKey k) const {
        return k.x >= 0 && k.y >= 0 && k.x < width_ && k.y < height_
            ? initialDepthM_ : 0.;
    }
    SoilColumn Initial(SoilCellKey k)const{
        SoilColumn c{InitialDepth(k),{}};
        if(reception_&&c.thicknessM>0.){
            const auto count=longX_?width_:height_;
            auto axis=longX_?k.x:k.y;
            if(reverse_)axis=count-1-axis;
            const auto band=std::min<std::int64_t>(9,axis*10/count);
            c.cover=ReceptionCover[band];
            // Both rooted covers temporarily use forgiving mineral soil.
            // Only the explicitly bare swamp section retains fatal mud.
            c.history.forgivingMudFraction=ReceptionForgiving(unsigned(band))?1.:0.;
            c.coverM=std::min(c.thicknessM,RootRecipe(c.cover).depthM);
            c.rooted=c.coverM>0.;
        }
        return c;
    }
    static SoilHistory CoverHistory(SoilCover cover){
        SoilHistory h{};h.grassFraction=cover==SoilCover::Grass?1.:0.;h.mossFraction=cover==SoilCover::Moss?1.:0.;return h;
    }
    static SoilColumn RemoveFrom(SoilColumn& c,double depth){
        depth=std::clamp(depth,0.,c.thicknessM);
        const double top=std::min(depth,c.overburdenM);
        const double cap=std::min(c.coverM,depth-top);
        const double bulk=depth-cap;
        auto coverHistory=CoverHistory(c.cover);coverHistory.forgivingMudFraction=c.history.forgivingMudFraction;
        const auto history=MixSoilHistory(c.history,bulk,coverHistory,cap);
        c.overburdenM-=top;
        if(cap>0.){
            c.coverCompressionM*=std::max(0.,1.-cap/c.coverM);
            c.coverM-=cap;c.rooted=false;
            if(c.coverM==0.){c.cover=SoilCover::Bare;c.coverCompressionM=c.coverWorkJm2=0.;}
        }
        c.thicknessM-=depth;c.bearingSetM=std::max(0.,c.bearingSetM-depth);
        if(c.thicknessM==0.)c.history={};
        return {depth,history};
    }
    static void AddTo(SoilColumn& c,SoilColumn parcel){
        if(parcel.thicknessM<=0.)return;
        c.history=MixSoilHistory(c.history,c.thicknessM-c.coverM,parcel.history,parcel.thicknessM);
        if(c.coverM>0.)c.overburdenM+=parcel.thicknessM;
        c.bearingSetM=std::max(0.,c.bearingSetM-parcel.thicknessM);
        c.thicknessM+=parcel.thicknessM;
    }
    SoilColumn& Edit(SoilCellKey k) {
        auto& c=edited_.try_emplace(k, Initial(k)).first->second;
        DrainSoilHistory(c.history,timeS_);return c;
    }
public:
    // width is the test recipe's extent, not a bound on transport or storage.
    SoilPatch(double cellM, std::int64_t width, double depthM, std::int64_t height=0)
        : cellM_(cellM), width_(width), height_(height>0?height:width), initialDepthM_(depthM) {}
    // Configure before mutation. The 10 sections are implicit, no dense allocation.
    void ConfigureReceptionCover(bool longX,bool reverse=false){reception_=true;longX_=longX;reverse_=reverse;}
    void LimitTransportToHalo(std::int64_t cells){transportHalo_=std::max<std::int64_t>(0,cells);}
    bool InMatterDomain(SoilCellKey k)const noexcept{
        return transportHalo_<0||(k.x>=-transportHalo_&&k.y>=-transportHalo_&&
            k.x<width_+transportHalo_&&k.y<height_+transportHalo_);
    }
    SoilCover VisibleCover(SoilCellKey k)const{
        const auto c=Read(k);return RootSupports(c)?c.cover:SoilCover::Bare;
    }
    bool RootSupports(const SoilColumn& c)const{
        // A dusting of loose earth does not erase the continuous root mat.
        // Its remaining thickness is the current reduced burial scale.
        return c.rooted&&c.coverM>0.&&c.overburdenM<c.coverM-c.coverCompressionM;
    }
    SoilMaterial BearingMaterial(const SoilColumn& c,SoilMaterial m)const{
        m=MaterialForHistory(m,c.history);
        if(RootSupports(c)){
            const auto r=RootRecipe(c.cover);m.intactBearingPa=m.remouldedBearingPa=r.modulusPa/c.coverM;m.bearingExponent=1.;
        }
        return m;
    }
    double CellSize() const { return cellM_; }
    double TimeS()const{return timeS_;}
    void AdvanceTime(double dt){if(dt>0.)timeS_+=dt;}
    bool ContainsEditedOrInitial(SoilCellKey k)const{return InitialDepth(k)>0.||edited_.contains(k); }
    SoilCellKey Key(Tangent2 p) const {
        return {static_cast<std::int64_t>(std::floor(p.x / cellM_)),
                static_cast<std::int64_t>(std::floor(p.y / cellM_))};
    }
    SoilColumn Read(SoilCellKey k) const {
        const auto it = edited_.find(k);
        auto c=it==edited_.end()?Initial(k):it->second;
        DrainSoilHistory(c.history,timeS_);return c;
    }
    double SurfaceDelta(SoilCellKey k) const {
        const auto it=edited_.find(k);return it==edited_.end()?0.:it->second.thicknessM-it->second.coverCompressionM-InitialDepth(k);
    }
    const auto& Edits() const { return edited_; }
    // History-only changes do not invalidate the geometry. Consume changes
    // once, then retain pending publication in the existing world owner.
    std::set<SoilCellKey> TakeSurfaceChanges() {
        return std::exchange(surfaceChanges_, {});
    }
    double EditedVolumeDelta() const {
        double sum = 0.;
        for (const auto& [k,c] : edited_) sum += c.thicknessM - InitialDepth(k);
        return sum * cellM_ * cellM_;
    }
    std::array<double,2> EditedOrganicVolumeDelta()const{
        const auto components=[](const SoilColumn& c){const double bulk=c.thicknessM-c.coverM;
            return std::array{bulk*c.history.grassFraction+(c.cover==SoilCover::Grass?c.coverM:0.),
                bulk*c.history.mossFraction+(c.cover==SoilCover::Moss?c.coverM:0.)};};
        std::array<double,2> result{};for(const auto& [k,c]:edited_){const auto a=components(c),b=components(Initial(k));
            for(unsigned i=0;i<2;++i)result[i]+=(a[i]-b[i])*cellM_*cellM_;}return result;
    }
    // Per-cell contact response; outside the recipe, deposited mud is still
    // material. A bare bedrock/firm cell is left to the ordinary contact path.
    SoilContactResult Contact(const SoilMaterial& material, SoilCellKey key,
        SoilContactState& contact, double normalN, double areaM2,
        Tangent2 slipMps, double dt) {
        const auto c = Read(key);
        if (c.thicknessM <= 0. || normalN <= 0. || areaM2 <= 0.) {
            contact = {}; return {};
        }
        auto& column = Edit(key);
        if(RootSupports(column)){
            const auto r=RootRecipe(column.cover);
            const double pressure=normalN/areaM2;
            const double target=std::min(column.coverM,pressure*column.coverM/r.modulusPa);
            // Irreversible compression of the wet porous mat, with finite
            // settling speed. Mass is conserved in reference-volume units.
            const double compress=std::max(0.,target-column.coverCompressionM);
            const double increment=std::min(compress,dt*std::sqrt(9.81*compress));
            const Tangent2 trial{contact.elasticM.x+slipMps.x*dt,contact.elasticM.y+slipMps.y*dt};
            const double travel=std::hypot(trial.x,trial.y);
            const double strength=r.cohesionPa+r.frictionTan*pressure;
            const double plastic=std::max(0.,travel-strength/r.shearStiffnessPaPerM);
            const double normalExcess=std::max(0.,pressure-r.normalYieldPa);
            column.coverWorkJm2+=strength*plastic+normalExcess*std::min(column.coverM,dt*std::sqrt(normalExcess/material.bulkDensityKgM3));
            if(increment>0.){column.coverCompressionM+=increment;surfaceChanges_.insert(key);}
            if(column.coverWorkJm2<r.fractureJm2){
                const double f=travel>0.?(travel-plastic)/travel:0.;contact.elasticM={trial.x*f,trial.y*f};
                const double factor=-r.shearStiffnessPaPerM*areaM2;
                return {{contact.elasticM.x*factor,contact.elasticM.y*factor},pressure,
                    compress,plastic,strength,true};
            }
            // Rupture is irreversible; the detached upper material stays
            // in the column until the ordinary displacement law removes it.
            column.rooted=false;contact={};surfaceChanges_.insert(key);
        }
        auto result = StepSoilContact(MaterialForHistory(material,column.history), column.history, contact,
                                      normalN, areaM2, slipMps, dt);
        column.history.pressureTimeS+=std::max(0.,dt);
        result.sinkageM = std::min(result.sinkageM, column.thicknessM);
        return result;
    }
    // A crampon face can do additional fracture work on an attached mat.
    // Do not remove roots by fiat: use their existing areal fracture energy.
    bool WorkRootFace(SoilCellKey key,double workJm2){
        if(workJm2<=0.||!RootSupports(Read(key)))return false;
        auto& c=Edit(key);
        c.coverWorkJm2+=workJm2;
        if(c.coverWorkJm2<RootRecipe(c.cover).fractureJm2)return false;
        c.rooted=false;surfaceChanges_.insert(key);return true;
    }
    // Extract and deposit use the same bulk density as Transfer. Airborne
    // parcels carry their own volume and plastic history between these calls.
    SoilColumn Extract(SoilCellKey k,double depthM) {
        const auto before=Read(k);
        const double depth=std::clamp(depthM,0.,before.thicknessM);
        if(depth<=0.)return {};
        auto& c=Edit(k);auto parcel=RemoveFrom(c,depth);surfaceChanges_.insert(k);return parcel;
    }
    void Deposit(SoilCellKey k,SoilColumn parcel) {
        if(parcel.thicknessM<=0.||!InMatterDomain(k))return;
        auto& c=Edit(k);DrainSoilHistory(parcel.history,timeS_);AddTo(c,parcel);surfaceChanges_.insert(k);
    }
    // A transaction samples the pre-transfer columns. Competing contacts share
    // the available volume; received soil cannot be excavated again in the
    // same transaction. Uniform bulk density is assumed for this first model.
    void Transfer(const std::vector<SoilTransfer>& moves) {
        std::map<SoilCellKey, double> requested;
        for (const auto& m : moves)
            if (m.from != m.to && m.depthM > 0.&&InMatterDomain(m.from)) requested[m.from] += m.depthM;
        struct Change { double outgoing{}, bearingOutgoing{}, incoming{}; SoilHistory incomingHistory{}; };
        std::map<SoilCellKey, Change> changes;
        for (const auto& m : moves) {
            if (m.from == m.to || m.depthM <= 0.||!InMatterDomain(m.from)) continue;
            auto source = Read(m.from);
            const double movable=source.rooted?source.overburdenM:source.thicknessM;
            const double depth = m.depthM * std::min(1., movable / requested.at(m.from));
            if (depth <= 0.) continue;
            auto& from=changes[m.from];from.outgoing+=depth;
            if(m.bearing)from.bearingOutgoing+=depth;
            // Material leaving the reception site is deliberately not
            // admitted to the legacy terrain, even through lateral flow.
            if(!InMatterDomain(m.to))continue;
            auto& dest=changes[m.to];
            // All competing transfers receive the same composition from the
            // complete top-first outgoing slice of the original column.
            const auto slice=RemoveFrom(source,std::min(movable,requested.at(m.from)));
            dest.incomingHistory=MixSoilHistory(dest.incomingHistory,dest.incoming,slice.history,depth);
            dest.incoming+=depth;
        }
        for (const auto& [key,d] : changes) {
            auto& c = Edit(key);
            const double before=c.thicknessM,compression=c.coverCompressionM;
            const double bearing=c.bearingSetM;
            RemoveFrom(c,d.outgoing);AddTo(c,{d.incoming,d.incomingHistory});
            c.bearingSetM=c.thicknessM>0.?std::max(0.,bearing+d.bearingOutgoing-
                (d.outgoing-d.bearingOutgoing)-d.incoming):0.;
            if(before!=c.thicknessM||compression!=c.coverCompressionM||d.outgoing>0.||d.incoming>0.)surfaceChanges_.insert(key);
        }
    }
};

} // namespace OASIS::Matter

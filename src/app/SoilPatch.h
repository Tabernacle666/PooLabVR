#pragma once
#include "SoilContact.h"
#include "PoolBasin.h"
#include "../core/OceanDepth.h"
#include "YardTrench.h"
#include <compare>
#include <optional>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <functional>
#include <limits>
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
// Saturated, deep cohesive trail. Intact bearing, remoulded bearing and
// drainage are gameplay calibration in SI, not field measurements.
inline constexpr SoilMaterial TrailMarsh{1900.,840.,.36,.235,221000.,54000.,1.,122000.,.16,0.,1630.,.29,.26};
// The original, creator-validated swamp recipe stays unchanged.
inline constexpr SoilMaterial ForgivingMud{2400.,1500.,.58,.54,900000.,300000.,1.,120000.,.22,0.,1600.,.70,.55};
// The mineral recipe travels with the material, including clods and deposits.
// Both recipes use the same reference bulk density.
// Initial reception values in SI units; dry grains retain friction after
// remoulding and have no pore-pressure or fluid buoyancy term.
inline constexpr SoilMaterial DrySand{0.,0.,.72,.66,190000.,145000.,1.,140000.,.08,0.,1550.,0.,1.};
inline constexpr SoilMaterial Gravel{800.,300.,.88,.81,9500000.,6500000.,1.,400000.,.12,0.,1700.,0.,1.};
inline constexpr SoilMaterial DryEarth{4500.,2200.,.70,.59,1800000.,900000.,1.,260000.,.20,0.,1550.,0.,1.};
inline constexpr SoilMaterial WoodAsh{90.,25.,.60,.49,42000.,21000.,1.,32000.,.04,0.,320.,0.,1.};
inline constexpr SoilMaterial PowderSnow{350.,100.,.34,.29,85000.,45000.,1.,70000.,.06,0.,180.,0.,1.};
inline SoilMaterial MaterialForHistory(SoilMaterial base,const SoilHistory& h){
    const double s=std::clamp(h.sandFraction,0.,1.),g=std::clamp(h.gravelFraction,0.,1.),
        e=std::clamp(h.dryEarthFraction,0.,1.),n=std::clamp(h.snowFraction,0.,1.);
    const double ash=std::clamp(h.ashFraction,0.,1.),total=s+g+e+n+ash;
    if(total>0.){
        const double mud=std::max(0.,1.-total),norm=mud+total;
        const auto blend=[&](double SoilMaterial::*member){
            const double fun=std::clamp(h.forgivingMudFraction/std::max(mud,1.e-12),0.,1.);
            return (mud*std::lerp(base.*member,ForgivingMud.*member,fun)+s*(DrySand.*member)+
                g*(Gravel.*member)+e*(DryEarth.*member)+n*(PowderSnow.*member)+ash*(WoodAsh.*member))/norm;};
        return {blend(&SoilMaterial::peakCohesionPa),blend(&SoilMaterial::residualCohesionPa),
            blend(&SoilMaterial::peakFrictionTan),blend(&SoilMaterial::residualFrictionTan),
            blend(&SoilMaterial::intactBearingPa),blend(&SoilMaterial::remouldedBearingPa),
            blend(&SoilMaterial::bearingExponent),blend(&SoilMaterial::shearStiffnessPaPerM),
            blend(&SoilMaterial::remouldingLengthM),0.,blend(&SoilMaterial::bulkDensityKgM3),
            blend(&SoilMaterial::drainageSlipMps),blend(&SoilMaterial::undrainedPressureFraction)};
    }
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
enum class Bed : unsigned char { Fatal, Forgiving, Dry, Sand, Gravel, Asphalt, Pool };
enum class FieldMaterial : uint8_t { Grass, SnowGrass, Mud, Asphalt, Sand, Gravel, Dry, Marsh, Water, Moss, GrassMud, GrassFatal, GrassSand, PlanetSand, PlanetSnow, PlanetMud, PlanetMarsh, Strand, Scree, Outcrop, Concrete };
inline bool IslandMud(FieldMaterial m){return m==FieldMaterial::PlanetMud||m==FieldMaterial::PlanetMarsh;}
inline bool FieldWet(FieldMaterial m){return m==FieldMaterial::Marsh||m==FieldMaterial::Water;}
inline bool FieldGrass(FieldMaterial m){return m==FieldMaterial::Grass||m==FieldMaterial::SnowGrass||m==FieldMaterial::Marsh||m==FieldMaterial::GrassMud||m==FieldMaterial::GrassFatal||m==FieldMaterial::GrassSand;}
inline unsigned FieldKind(FieldMaterial m){
    constexpr unsigned kinds[]{1,8,4,9,5,6,7,1,4,2,1,1,1,5,8,4,0,5,6,3,9};return kinds[unsigned(m)];
}
inline double FieldNoise(double x,double z,double scale,uint64_t salt){
    x/=scale;z/=scale;
    const auto ix=int64_t(std::floor(x)),iz=int64_t(std::floor(z));
    const auto hash=[&](int64_t a,int64_t b){
        uint64_t h=uint64_t(a)*0x9e3779b97f4a7c15ull^uint64_t(b)*0xbf58476d1ce4e5b9ull^salt;
        h=(h^(h>>30))*0xbf58476d1ce4e5b9ull;h=(h^(h>>27))*0x94d049bb133111ebull;
        return double((h^(h>>31))>>11)*0x1p-53;
    };
    const auto fade=[](double t){return t*t*t*(t*(6.*t-15.)+10.);};
    const double u=fade(x-ix),v=fade(z-iz);
    return std::lerp(std::lerp(hash(ix,iz),hash(ix+1,iz),u),
                     std::lerp(hash(ix,iz+1),hash(ix+1,iz+1),u),v);
}
inline FieldMaterial FieldRecipe(double x,double z){
    const auto noise=[&](uint64_t salt){return .56*FieldNoise(x,z,140.,salt)+
        .29*FieldNoise(x,z,43.,salt+1)+.15*FieldNoise(x,z,11.,salt+2);};
    const double wet=noise(666),mineral=noise(1994),cold=noise(1982),urban=noise(1990);
    // A small clear mud reception around the existing parking position.
    const double d=std::hypot(x-500.,z-500.);
    if(d<92.+14.*(noise(7)-.5))return FieldMaterial::Mud;
    if(wet>.69)return FieldMaterial::Water;
    if(wet>.60)return FieldMaterial::Marsh;
    if(urban>.67)return FieldMaterial::Asphalt;
    if(mineral>.65)return FieldMaterial::Sand;
    if(mineral>.58)return FieldMaterial::Gravel;
    if(cold>.62)return FieldMaterial::SnowGrass;
    if(wet>.51)return FieldMaterial::Mud;
    if(wet>.47&&mineral<.43)return FieldMaterial::Moss;
    if(mineral>.53)return FieldMaterial::Dry;
    return FieldMaterial::Grass;
}
struct ReceptionSection { SoilCover cover; Bed bed; double snowM; const char* name; const char* detail; const char* depth; };
inline constexpr std::array<ReceptionSection,16> ExpandedReception{{
    {SoilCover::Grass,Bed::Forgiving,0.,"PELOUSE","BOUE AMUSANTE","3,5 CM / 2 M"},
    {SoilCover::Moss,Bed::Forgiving,0.,"MOUSSE","BOUE AMUSANTE","8 CM / 2 M"},
    {SoilCover::Bare,Bed::Forgiving,0.,"BOUE AMUSANTE","SOL MEUBLE","2 M"},
    {SoilCover::Bare,Bed::Fatal,0.,"BOUE FATALE","MARECAGE","2 M"},
    {SoilCover::Bare,Bed::Dry,0.,"TERRE SECHE","FOND FERME","15 CM"},
    {SoilCover::Bare,Bed::Sand,0.,"SABLE","SOL GRANULAIRE","2 M"},
    {SoilCover::Bare,Bed::Gravel,0.,"GRAVELLE","FOND FERME","20 CM"},
    {SoilCover::Bare,Bed::Asphalt,0.,"ASPHALTE","FOND FERME","NON EXCAVABLE"},
    {SoilCover::Bare,Bed::Asphalt,.25,"NEIGE","ASPHALTE","25 CM EN HAUTEUR"},
    {SoilCover::Bare,Bed::Pool,0.,"EAU","PISCINE / RAMPES","10 X 10 M / 25 CM"},
    {SoilCover::Grass,Bed::Sand,0.,"PELOUSE","SABLE","3,5 CM / 2 M"},
    {SoilCover::Grass,Bed::Gravel,0.,"PELOUSE","GRAVELLE","3,5 CM / 20 CM"},
    {SoilCover::Grass,Bed::Gravel,.25,"NEIGE","PELOUSE / GRAVELLE","25 / 3,5 / 20 CM"},
    {SoilCover::Moss,Bed::Sand,0.,"MOUSSE","SABLE","8 CM / 2 M"},
    {SoilCover::Bare,Bed::Forgiving,.25,"NEIGE","BOUE AMUSANTE","25 CM / 2 M"},
    {SoilCover::Grass,Bed::Dry,0.,"PELOUSE","TERRE SECHE","3,5 CM / 15 CM"}
}};
inline constexpr double BedDepth(Bed b){
    switch(b){case Bed::Fatal:case Bed::Forgiving:case Bed::Sand:return 2.;
    case Bed::Dry:return .15;case Bed::Gravel:return .20;default:return 0.;}
}
inline SoilHistory BedHistory(Bed b){
    SoilHistory h{};h.forgivingMudFraction=b==Bed::Forgiving;h.sandFraction=b==Bed::Sand;
    h.gravelFraction=b==Bed::Gravel;h.dryEarthFraction=b==Bed::Dry;return h;
}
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
    bool layered{};
    double looseM{};
    SoilHistory looseHistory{};
    // Immutable pavement is implicit. A scar is stored only on edited
    // columns. Once breached, the existing foundation enters the solver.
    double pavementCutM{},placedM{};
};
struct SoilTransfer {
    SoilCellKey from{}, to{};
    double depthM{};
    bool bearing{};
};

class SoilPatch {
public:
    // Explicit transfer address for finite tools spanning a chart seam.
    // Core wheel ownership and the local passive stencil remain unchanged.
    struct Address {SoilPatch* patch{};SoilCellKey key{};};
private:
    std::function<Address(SoilCellKey)> neighbour_;
    double cellM_;
    std::int64_t width_,height_;
    double initialDepthM_,timeS_{},cohesionScale_{1.};
    bool reception_{},expanded_{},forgivingField_{},longX_{},reverse_{};
    std::shared_ptr<const std::vector<FieldMaterial>> fieldMap_;
    std::function<FieldMaterial(int64_t,int64_t)> fieldProvider_;
    std::function<FieldMaterial(SoilCellKey)> cellProvider_;
    std::function<double(SoilCellKey,FieldMaterial,double)> depthProvider_;
    // Negative values leave the original field recipe untouched.
    std::function<double(SoilCellKey)> marshDepth_;
    // Cumulative root work, expressed as a fraction of the fracture energy.
    // The provider integrates traffic in space and time, not per rendered frame.
    std::function<double(SoilCellKey)> traffic_;
    std::function<double(SoilCellKey,bool)> river_;
    void ConditionBed(SoilCellKey k,SoilColumn& c)const{
        if(traffic_&&c.rooted&&c.cover==SoilCover::Grass){
            const double fracture=ContactRoot(c.cover).fractureJm2;
            c.coverWorkJm2=std::max(c.coverWorkJm2,traffic_(k)*fracture);
            if(c.coverWorkJm2>=fracture)c.rooted=false;
        }
        if(!river_||!c.layered||c.thicknessM<=c.looseM)return;
        const double wet=river_(k,true);
        if(wet<0.)return;
        // Exposure hardens the alluvium. Keep the separate deposited layer,
        // pore pressure, compaction, mass and tyre history intact.
        c.history.dryEarthFraction=1.-wet;
        c.history.forgivingMudFraction=wet;
    }
    std::function<FieldMaterial(SoilCellKey,FieldMaterial)> cellField_;
    bool HasField()const noexcept{return bool(fieldMap_)||bool(fieldProvider_);}
    int64_t fieldWidth_{},fieldHeight_{};
    static constexpr double FieldTileM=2.;
    // Optional reception-domain boundary. General material patches remain
    // unbounded; the current CAPACITES site is an open, absorbing boundary.
    std::int64_t transportHalo_{-1};
    std::function<bool(SoilCellKey)> transportDomain_;
    using BoundaryFlow=std::function<void(SoilCellKey,SoilCellKey,double,const SoilHistory&)>;
    BoundaryFlow boundaryFlow_;
    std::map<SoilCellKey, SoilColumn> edited_;
    std::set<SoilCellKey> surfaceChanges_;
    uint64_t surfaceRevision_{};
    std::shared_ptr<PoolBasin> basin_;
    bool nativeRelief_{},settledSnow_{},islandMud_{},wheelSettlement_{};
    bool handlingYard_{};
    YardTrench trench_;
    // A physical wake event is distinct from a rendered surface revision.
    std::set<SoilCellKey> mobilityChanges_;
    bool InCore(SoilCellKey k)const{return k.x>=0&&k.y>=0&&k.x<width_&&k.y<height_;}
    double AxisM(SoilCellKey k)const{
        const auto axis=longX_?k.x:k.y,count=longX_?width_:height_;
        return (double(reverse_?count-1-axis:axis)+.5)*cellM_;
    }
    const ReceptionSection* Section(SoilCellKey k)const{
        if(!expanded_||!InCore(k))return nullptr;
        const auto i=std::clamp(int(AxisM(k)/10.),0,int(ExpandedReception.size())-1);
        return &ExpandedReception[size_t(i)];
    }
    SoilColumn FieldInitial(SoilCellKey k)const{
        SoilColumn c{};if(!InCore(k))return c;
        // A wet mineral bed can be cut, rutted and buried. Keep the base
        // cohesive so a virgin bank never avalanches into the trench.
        if(InTrench(k)){
            c.thicknessM=1.20;
            c.history=BedHistory(Bed::Dry);
            c.layered=true;
            c.looseM=c.overburdenM=.18;
            c.looseHistory=BedHistory(Bed::Gravel);
            return c;
        }
        // Removable subgrade under the municipal digging lane (10 cm cells).
        if(handlingYard_&&k.x>=675&&k.x<725&&k.y>=310&&k.y<358){
            c.thicknessM=4.60;c.history=BedHistory(Bed::Dry);return c;
        }
        const auto m=FieldAt(k);
        c.layered=true;
        if(river_&&river_(k,true)>=0.){
            c.thicknessM=.12;c.history=BedHistory(Bed::Forgiving);return c;
        }
        switch(m){
        case FieldMaterial::Mud:c.thicknessM=.01;c.history=BedHistory(Bed::Forgiving);c.layered=false;break;
        case FieldMaterial::Outcrop:break; // rigid mineral support, no mobile mass
        case FieldMaterial::Strand:
            // Packed sand with fines. Both fractions travel with excavated soil.
            c.thicknessM=.12;c.history.sandFraction=.78;c.history.dryEarthFraction=.22;break;
        case FieldMaterial::Scree:
            c.thicknessM=.09;c.history.gravelFraction=.85;c.history.sandFraction=.15;break;
        case FieldMaterial::Concrete:case FieldMaterial::Asphalt:break;
        case FieldMaterial::Sand:c.thicknessM=InsideBasin(k)?.60:.30;c.history=BedHistory(Bed::Sand);break;
        // Three 10 cm cells over rigid support. Once exposed, the base
        // uses ordinary firm tyre friction without a second mobile layer.
        case FieldMaterial::PlanetMud:c.thicknessM=.12;c.history=BedHistory(Bed::Forgiving);c.layered=false;break;
        case FieldMaterial::PlanetMarsh:{
            const double h=marshDepth_?marshDepth_(k):.60;
            c.thicknessM=depthProvider_?depthProvider_(k,m,h):h;
            c.history=BedHistory(Bed::Fatal);c.layered=false;break;
        }
        case FieldMaterial::PlanetSand:c.thicknessM=depthProvider_?depthProvider_(k,m,.30):.30;c.history=BedHistory(Bed::Sand);break;
        case FieldMaterial::PlanetSnow:c.thicknessM=c.looseM=c.overburdenM=.60;c.looseHistory.snowFraction=1.;break;
        case FieldMaterial::Gravel:c.thicknessM=.20;c.history=BedHistory(Bed::Gravel);break;
        case FieldMaterial::Dry:c.thicknessM=.15;c.history=BedHistory(Bed::Dry);break;
        case FieldMaterial::Water:
            // On Earth the water is a film over a rigid, non-excavable bed.
            if(!nativeRelief_){c.thicknessM=.18;c.history=BedHistory(Bed::Forgiving);}
            break;
        default:
            const auto bed=m==FieldMaterial::GrassFatal?Bed::Fatal:m==FieldMaterial::GrassSand?Bed::Sand:
                (m==FieldMaterial::Marsh||m==FieldMaterial::Moss||m==FieldMaterial::GrassMud?Bed::Forgiving:Bed::Dry);
            c.history=BedHistory(bed);
            c.cover=m==FieldMaterial::Moss?SoilCover::Moss:SoilCover::Grass;
            c.coverM=RootRecipe(c.cover).depthM;c.rooted=true;
            c.thicknessM=(m==FieldMaterial::GrassFatal||m==FieldMaterial::GrassSand||m==FieldMaterial::GrassMud?BedDepth(bed):.15)+c.coverM;
            if(m==FieldMaterial::SnowGrass){c.looseM=c.overburdenM=.25;c.looseHistory.snowFraction=1.;c.thicknessM+=.25;}
            break;
        }
        return c;
    }
    double InitialDepth(SoilCellKey k) const {
        if(HasField())return FieldInitial(k).thicknessM;
        if(const auto* s=Section(k))return BedDepth(s->bed)+RootRecipe(s->cover).depthM+s->snowM;
        return InCore(k)?initialDepthM_:0.;
    }
    double InitialElevation(SoilCellKey k)const{
        if(HasField())return FieldHeight((double(k.x)+.5)*cellM_,(double(k.y)+.5)*cellM_);
        const auto* s=Section(k);if(!s)return 0.;
        if(s->bed!=Bed::Pool)return s->snowM;
        const double u=AxisM(k)-90.;
        const double v=(double(longX_?k.y:k.x)+.5)*cellM_;
        return -.25*std::clamp(std::min({u,10.-u,2.*v,2.*(10.-v)}),0.,1.);
    }
    SoilColumn Initial(SoilCellKey k)const{
        if(HasField())return FieldInitial(k);
        SoilColumn c{InitialDepth(k),{}};
        if(const auto* s=Section(k)){
            c.layered=true;c.history=BedHistory(s->bed);c.cover=s->cover;
            c.coverM=RootRecipe(s->cover).depthM;c.rooted=c.coverM>0.;
            c.looseM=s->snowM;c.overburdenM=s->snowM;c.looseHistory.snowFraction=s->snowM>0.?1.:0.;
            return c;
        }
        if(forgivingField_&&c.thicknessM>0.)c.history.forgivingMudFraction=1.;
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
        const double loose=c.layered?std::min(depth,c.looseM):0.;
        const double top=std::min(depth,c.overburdenM);
        const double cap=std::min(c.coverM,depth-top);
        const double bulk=depth-cap-loose;
        auto coverHistory=CoverHistory(c.cover);coverHistory.forgivingMudFraction=c.history.forgivingMudFraction;
        const auto history=MixSoilHistory(MixSoilHistory(c.history,bulk,coverHistory,cap),bulk+cap,c.looseHistory,loose);
        c.placedM=std::max(0.,c.placedM-loose);
        c.looseM-=loose;
        if(c.layered&&loose>0.&&c.looseM<=0.)c.looseHistory={};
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
        if(c.layered){
            c.placedM+=parcel.placedM;
            c.looseHistory=MixSoilHistory(c.looseHistory,c.looseM,parcel.history,parcel.thicknessM);
            c.looseM+=parcel.thicknessM;
        }else c.history=MixSoilHistory(c.history,c.thicknessM-c.coverM,parcel.history,parcel.thicknessM);
        if(c.coverM>0.||c.layered)c.overburdenM+=parcel.thicknessM;
        c.bearingSetM=std::max(0.,c.bearingSetM-parcel.thicknessM);
        c.thicknessM+=parcel.thicknessM;
    }
    SoilColumn& Edit(SoilCellKey k) {
        // try_emplace(k, Initial(k)) eagerly constructs the initial recipe
        // even for an existing column. Construct it only on first mutation.
        auto it=edited_.lower_bound(k);
        if(it==edited_.end()||it->first!=k)it=edited_.emplace_hint(it,k,Initial(k));
        auto& c=it->second;
        ConditionBed(k,c);
        DrainSoilHistory(c.history,timeS_);DrainSoilHistory(c.looseHistory,timeS_);return c;
    }
    unsigned SurfaceKindOf(SoilCellKey key,const SoilColumn& c)const{
        if(c.thicknessM<=0.&&c.pavementCutM>0.)
            return c.pavementCutM>=PavementDepth(key)?10u:9u;
        if(c.thicknessM<=0.)return (HasField()?IsAsphalt(key):(IsPool(key)||IsAsphalt(key)))?9u:3u;
        const auto& h=ActiveHistory(c);
        if(h.ashFraction>=.5)return 11u;
        if(h.snowFraction>=.5)return 8u;
        if(RootSupports(c)&&c.cover!=SoilCover::Bare)return unsigned(c.cover);
        if(h.sandFraction>=.5)return 5u;
        if(h.gravelFraction>=.5)return 6u;
        if(h.dryEarthFraction>=.5)return 7u;
        return h.forgivingMudFraction>=.5?4u:0u;
    }
    void NotifyChange(SoilCellKey key,const SoilColumn& before,const SoilColumn& after){
        const bool relief=before.pavementCutM!=after.pavementCutM||before.thicknessM-before.coverCompressionM!=after.thicknessM-after.coverCompressionM;
        if(relief&&InTrench(key)){
            trench_.bed[YardTrench::Index(key.x,key.y)]=SurfaceDelta(key);
            trench_.dirty=true;
        }
        if(relief&&basin_&&InsideBasin(key))
            basin_->BedChange((key.x+.5)*cellM_,(key.y+.5)*cellM_,SurfaceRelief(key));
        if(relief||SurfaceKindOf(key,before)!=SurfaceKindOf(key,after)){
            surfaceChanges_.insert(key);
            ++surfaceRevision_;
        }
        const auto& a=ActiveHistory(before);const auto& b=ActiveHistory(after);
        // Final at contact or landing. A displaced column still changes the
        // height field immediately, but need not wake a passive 3x3 stencil.
        if(islandMud_&&FieldAt(key)==FieldMaterial::PlanetMud&&before.looseM==0.&&after.looseM==0.)return;
        if(SnowAtRest(after)&&!HasDeposit(after)&&!HasDeposit(before))return;
        // Drainage is analytic and can only strengthen an otherwise
        // unchanged bank. Timestamps and passive drainage are not wakes.
        const bool strengthChanged=a.plasticTravelM!=b.plasticTravelM||
            a.excessPressureRatio<b.excessPressureRatio||
            a.forgivingMudFraction!=b.forgivingMudFraction||a.sandFraction!=b.sandFraction||
            a.gravelFraction!=b.gravelFraction||a.dryEarthFraction!=b.dryEarthFraction||
            a.snowFraction!=b.snowFraction||a.ashFraction!=b.ashFraction;
        if(relief||before.rooted!=after.rooted||Movable(before)!=Movable(after)||
            before.looseM!=after.looseM||before.coverM!=after.coverM||strengthChanged)
            mobilityChanges_.insert(key);
    }
public:
    // width is the test recipe's extent, not a bound on transport or storage.
    SoilPatch(double cellM, std::int64_t width, double depthM, std::int64_t height=0)
        : cellM_(cellM), width_(width), height_(height>0?height:width), initialDepthM_(depthM) {}
    // Configure before mutation. The 10 sections are implicit, no dense allocation.
    void ConfigureReceptionCover(bool longX,bool reverse=false){reception_=true;longX_=longX;reverse_=reverse;}
    void ConfigureExpandedReception(bool longX,bool reverse=false){expanded_=true;longX_=longX;reverse_=reverse;}
    void ConfigureForgivingField(){forgivingField_=true;}
    void ConfigureMosaicField(bool plowReception=false,bool longX=false,bool reverse=false){
        forgivingField_=true;fieldProvider_={};cellProvider_={};
        fieldWidth_=int64_t(std::ceil(width_*cellM_/FieldTileM));
        fieldHeight_=int64_t(std::ceil(height_*cellM_/FieldTileM));
        auto map=std::make_shared<std::vector<FieldMaterial>>();
        map->reserve(size_t(fieldWidth_*fieldHeight_));
        const double cx=width_*cellM_*.5,cz=height_*cellM_*.5,dir=reverse?-1.:1.;
        const auto local=[&](double x,double z){
            return longX?Tangent2{dir*(x-cx),-dir*(z-cz)}:Tangent2{dir*(z-cz),dir*(x-cx)};
        };
        for(int64_t z=0;z<fieldHeight_;++z)for(int64_t x=0;x<fieldWidth_;++x){
            const double px=(x+.5)*FieldTileM,pz=(z+.5)*FieldTileM;
            const auto q=local(px,pz);
            const bool pad=plowReception&&q.x>=-80.&&q.x<-40.&&std::abs(q.y)<12.;
            map->push_back(pad?FieldMaterial::Asphalt:FieldRecipe(px,pz));
        }
        fieldMap_=std::move(map);
        if(!plowReception)return;
        // Real, positive-volume loose material above a rigid asphalt pad.
        // Only this compact reception has authored columns, not the km².
        SoilHistory snow{};snow.snowFraction=1.;
        const auto pile=[&](double t,double side,double radius,double height,SoilHistory history){
            const double x=cx+dir*(longX?t:side),z=cz+dir*(longX?-side:t);
            const auto lo=Key({x-radius,z-radius}),hi=Key({x+radius,z+radius});
            for(auto j=lo.y;j<=hi.y;++j)for(auto i=lo.x;i<=hi.x;++i){
                const SoilCellKey k{i,j};
                const double r=std::hypot((i+.5)*cellM_-x,(j+.5)*cellM_-z);
                if(FieldAt(k)==FieldMaterial::Asphalt&&r<radius)Deposit(k,{height*(1.-r/radius),history});
            }
        };
        // Fresh snow: a 6 x 8 m lane, with short tapered ends/edges.
        const double x=cx+dir*(longX?-60.:0.),z=cz+dir*(longX?0.:-60.);
        const auto lo=Key({x-5.,z-5.}),hi=Key({x+5.,z+5.});
        for(auto j=lo.y;j<=hi.y;++j)for(auto i=lo.x;i<=hi.x;++i){
            const SoilCellKey k{i,j};const auto q=local((i+.5)*cellM_,(j+.5)*cellM_);
            const double depth=.20*std::clamp(std::min(4.-std::abs(q.x+60.),3.-std::abs(q.y))/.7,0.,1.);
            if(depth>0.&&FieldAt(k)==FieldMaterial::Asphalt)Deposit(k,{depth,snow});
        }
        pile(-49.,-7.,2.4,.95,BedHistory(Bed::Sand));
        pile(-49.,0.,2.8,.70,snow);
        pile(-49.,7.,2.4,1.10,BedHistory(Bed::Dry));
        // Authored repose shapes start at rest; subsequent contacts wake
        // the ordinary local mobility frontier. Surface changes remain.
        TakeMobilityChanges();
    }
    // An implicit geographical field uses exactly the same physical columns
    // as the km² workshop, without allocating a 2 m raster for the entire face.
    // Configure before mutation. Its provider must be immutable and noexcept.
    void SetFieldDepth(std::function<double(SoilCellKey,FieldMaterial,double)> f){depthProvider_=std::move(f);}
    void ConfigureProceduralField(std::function<FieldMaterial(int64_t,int64_t)> provider,
                                  bool nativeRelief=false,
                                  std::function<FieldMaterial(SoilCellKey)> detail={}){
        // An external terrain already supplies the elevation of virgin land.
        // The workshop's 18 cm pool depression would open a step at every cut.
        nativeRelief_=nativeRelief;
        fieldMap_.reset();fieldProvider_=std::move(provider);cellProvider_=std::move(detail);forgivingField_=true;
        fieldWidth_=int64_t(std::ceil(width_*cellM_/FieldTileM));
        fieldHeight_=int64_t(std::ceil(height_*cellM_/FieldTileM));
    }
    bool InTrench(SoilCellKey k)const{return handlingYard_&&YardTrench::Contains(k.x,k.y);}
    const YardTrench& Trench()const{return trench_;}
    bool HandlingYard()const{return handlingYard_;}
    // Shallow drive-through wash bay. Resting water starts 25 mm below the rim.
    // The solid ramp, tire drag and fill by deposited matter use the same bed.
    static constexpr double WashLevel=-.025;
    static bool WashBay(SoilCellKey k){return k.x>=590&&k.x<690&&k.y>=590&&k.y<690;}
    static double Basin(double x,double z){
        return -.32*std::clamp((5.-std::max(std::abs(x-64.),std::abs(z-64.)))/2.,0.,1.);
    }
    void EnableHandlingYard(){
        handlingYard_=true;
        trench_.Install();
        for(int y=YardTrench::Start-15;y<YardTrench::End+15;++y)
            for(int x=YardTrench::Left-15;x<YardTrench::Right+15;++x)surfaceChanges_.insert({x,y});
        for(int y=590;y<690;++y)for(int x=590;x<690;++x)surfaceChanges_.insert({x,y});
        ++surfaceRevision_;
    }
    void PlaceStock(SoilCellKey k,const SoilColumn& c){
        if(!handlingYard_||!IsAsphalt(k)||!InMatterDomain(k))return;
        if(edited_.try_emplace(k,c).second){surfaceChanges_.insert(k);++surfaceRevision_;}
    }
    // Stable, compactable beds share native support. A mud deposit can
    // still flow on ice when the exposed material is predominantly mud.
    void SetPlanetTrace(FieldMaterial kind){
        islandMud_=IslandMud(kind);
        wheelSettlement_=kind==FieldMaterial::PlanetSand||kind==FieldMaterial::PlanetMarsh;
        nativeRelief_=islandMud_||kind==FieldMaterial::PlanetSand||kind==FieldMaterial::PlanetSnow;
        settledSnow_=kind==FieldMaterial::PlanetSnow;
    }
    bool WheelSettlement()const noexcept{return wheelSettlement_;}
    bool IslandTrace()const noexcept{return islandMud_;}
    bool SnowAtRest(const SoilColumn& c)const{return settledSnow_&&ActiveHistory(c).snowFraction>=.5;}
    bool MosaicField()const noexcept{return HasField();}
    FieldMaterial FieldTile(int64_t x,int64_t z)const noexcept{
        if(!HasField()||x<0||z<0||x>=fieldWidth_||z>=fieldHeight_)return FieldMaterial::Dry;
        if(fieldProvider_)return fieldProvider_(x,z);
        return (*fieldMap_)[size_t(z*fieldWidth_+x)];
    }
    // Resolve narrow hard surfaces at the column centre, leaving the 2 m
    // biome recipe intact on both sides of an edge.
    void SetCellField(std::function<FieldMaterial(SoilCellKey,FieldMaterial)> resolve){
        cellField_=std::move(resolve);
    }
    void SetBasin(double x,double z,double height){basin_=std::make_shared<PoolBasin>(x,z,height);}
    PoolBasin* Basin()const{return basin_.get();}
    bool InsideBasin(SoilCellKey k)const{
        return basin_&&basin_->Contains((k.x+.5)*cellM_,(k.y+.5)*cellM_);
    }
    double FlowCrest(SoilCellKey a,SoilCellKey b)const{
        return basin_?basin_->Crest((a.x+.5)*cellM_,(a.y+.5)*cellM_,(b.x+.5)*cellM_,(b.y+.5)*cellM_):-1.e9;
    }
private:
    std::function<float(SoilCellKey)> depth_;
    std::function<bool(SoilCellKey)> nativeBed_;
public:
    void BindNativeBed(std::function<bool(SoilCellKey)> f){nativeBed_=std::move(f);}
    void BindDepth(std::function<float(SoilCellKey)> f){depth_=std::move(f);}
    bool WaterSurface(SoilCellKey k)const{
        if(river_&&river_(k,false)>=0.)return false;
        return depth_?depth_(k)>0.f:FieldAt(k)==FieldMaterial::Water;
    }
    void SetTraffic(std::function<double(SoilCellKey)> f){traffic_=std::move(f);}
    void SetMarshDepth(std::function<double(SoilCellKey)> f){marshDepth_=std::move(f);}
    void BindRiver(std::function<double(SoilCellKey,bool)> sample){river_=std::move(sample);}
    FieldMaterial FieldAt(SoilCellKey k)const noexcept{
        if(InsideBasin(k))return FieldMaterial::Sand;
        if(river_&&river_(k,true)>=0.)return FieldMaterial::PlanetMud;
        const auto m=cellProvider_&&InCore(k)?cellProvider_(k):
            FieldTile(int64_t(std::floor((k.x+.5)*cellM_/FieldTileM)),int64_t(std::floor((k.y+.5)*cellM_/FieldTileM)));
        if(m==FieldMaterial::Water&&river_&&river_(k,false)>=0.)return FieldMaterial::Dry;
        return cellField_&&InCore(k)?cellField_(k,m):m;
    }
    double FieldCorner(int64_t x,int64_t z)const noexcept{
        // The shore is shared by dry and wet neighbours; no vertical crack.
        return FieldWet(FieldTile(x-1,z-1))&&FieldWet(FieldTile(x,z-1))&&
               FieldWet(FieldTile(x-1,z))&&FieldWet(FieldTile(x,z))?-.18:0.;
    }
    unsigned FieldMask(int64_t x,int64_t z)const noexcept{
        return unsigned(FieldCorner(x,z)<0.)|unsigned(FieldCorner(x,z+1)<0.)*2u|
            unsigned(FieldCorner(x+1,z+1)<0.)*4u|unsigned(FieldCorner(x+1,z)<0.)*8u;
    }
    double FieldHeight(double x,double z)const noexcept{
        if(handlingYard_)return Basin(x,z)+YardTrench::Bed(x,z);
        if(!HasField())return 0.;
        // A river chart already supplies the physical bed and both banks.
        // Do not lower them again by the atlas water film.
        if(river_&&river_(Key({x,z}),false)>=0.)return 0.;
        if(nativeBed_&&nativeBed_(Key({x,z})))return 0.;
        if(nativeRelief_&&depth_)return -depth_(Key({x,z}));
        if(nativeRelief_)return FieldAt(Key({x,z}))==FieldMaterial::Water?-EarthFilmDepth():0.;
        x/=FieldTileM;z/=FieldTileM;
        const auto ix=int64_t(std::floor(x)),iz=int64_t(std::floor(z));
        const double u=x-ix,v=z-iz,a=FieldCorner(ix,iz),d=FieldCorner(ix+1,iz+1);
        if(u<=v)return (1.-v)*a+(v-u)*FieldCorner(ix,iz+1)+u*d;
        return (1.-u)*a+(u-v)*FieldCorner(ix+1,iz)+v*d;
    }
    // Metres and cutting pressure are gameplay calibration, not a road standard.
    static constexpr double Foundation=.20;
    double PavementDepth(SoilCellKey k)const{
        if(!nativeRelief_||!cellField_)return 0.;
        const auto m=FieldAt(k);
        return m==FieldMaterial::Asphalt?.06:m==FieldMaterial::Concrete?.16:0.;
    }
    double RemainingPavement(SoilCellKey k,const SoilColumn& c)const{
        return std::max(0.,PavementDepth(k)-c.pavementCutM);
    }
    double ReferenceCut(SoilCellKey k,const SoilColumn& c)const{
        if(!c.pavementCutM)return 0.;
        return c.pavementCutM+(c.pavementCutM>=PavementDepth(k)?Foundation:0.);
    }
    double SurfaceRelief(SoilCellKey k)const{
        const auto it=edited_.find(k);
        return it==edited_.end()?0.:it->second.thicknessM-it->second.coverCompressionM-InitialDepth(k)-ReferenceCut(k,it->second);
    }
    // The vertex stencil can straddle two owners. Read the other side
    // without duplicating its edits or counting them twice in the water grid.
    double SampleRelief(SoilCellKey k)const{
        if(neighbour_&&!InMatterDomain(k)){
            const auto other=neighbour_(k);
            return other.patch?other.patch->SurfaceRelief(other.key):0.;
        }
        return SurfaceRelief(k);
    }
    double BaseVertexHeight(SoilCellKey k)const noexcept{return FieldHeight(k.x*cellM_,k.y*cellM_);}
    // This reception has a rigid, slippery basal layer. It is not a change
    // to ordinary asphalt, gravel, or the existing deep-mud recipe.
    static constexpr double IceBaseFriction=.10;
    bool SlipperyBase(SoilCellKey k)const noexcept{return forgivingField_&&InCore(k)&&(!HasField()||FieldAt(k)==FieldMaterial::Mud);}
    double BasalGripLimit(SoilCellKey k,double depthM,double treadDepthM)const noexcept{
        if(!SlipperyBase(k)||treadDepthM<=0.||depthM>=treadDepthM)
            return std::numeric_limits<double>::infinity();
        // Thin films slide on the substrate; deeper deposits progressively
        // recover their ordinary bulk shear law. No change to normal support.
        const double cover=std::clamp(depthM/treadDepthM,0.,1.);
        return IceBaseFriction+.48*cover*cover;
    }
private:
    std::map<SoilCellKey,double> film_;
    std::set<SoilCellKey> flowingCells_;
    double waterClock_{};
    uint64_t waterRevision_{},waterBed_{};
    void WakeWater(SoilCellKey k){
        flowingCells_.insert(k);
        for(auto d:directions_)if(film_.contains({k.x+d.x,k.y+d.y}))flowingCells_.insert({k.x+d.x,k.y+d.y});
    }
    static constexpr SoilCellKey directions_[]={{-1,0},{1,0},{0,-1},{0,1}};
public:
    const auto& Film()const{return film_;}
    bool FlowingFilm()const{return !flowingCells_.empty()||trench_.dirty||trench_.spill>1.e-9;}
    double WaterDeltaM3()const{
        double v=handlingYard_?trench_.volume-YardTrench::InitialVolume+trench_.spill:0.;
        for(const auto& [key,h]:film_)v+=h*cellM_*cellM_;
        return v;
    }
    uint64_t WaterRevision()const{return waterRevision_;}
    double FilmDepth(SoilCellKey k)const{
        const auto i=film_.find(k);return i==film_.end()?0.:i->second;
    }
    // The local reservoir has exclusive ownership. Outside it the mobile
    // film from Objets can receive spills without mining the static atlas.
    using Exchange=std::function<std::optional<double>(SoilCellKey,double)>;
    void BindWater(Exchange f){exchange_=std::move(f);}
private:
    Exchange exchange_;
public:
    double ExchangeWater(SoilCellKey k,double volume){
        if(!InMatterDomain(k)||!std::isfinite(volume)||volume==0.)return 0.;
        if(InTrench(k)){
            const double actual=std::max(-trench_.volume,volume);
            trench_.volume+=actual;trench_.dirty=true;++waterRevision_;
            return actual;
        }
        if(exchange_)if(auto actual=exchange_(k,volume))return *actual;
        const double old=FilmDepth(k),area=cellM_*cellM_;
        const double depth=std::max(0.,old+volume/area);
        if(depth==old)return 0.;
        if(depth>0.)film_[k]=depth;else film_.erase(k);
        WakeWater(k);++waterRevision_;
        return (depth-old)*area;
    }
    double TakeWater(SoilCellKey k,double depth){
        if(!(depth>0.))return 0.;
        return -ExchangeWater(k,-std::min(depth,WaterDepth(k))*cellM_*cellM_)/(cellM_*cellM_);
    }
    template<class Ground> void SettleWater(double dt,Ground ground){
        if(handlingYard_&&dt>0.){
            trench_.Balance();
            if(trench_.spill>1.e-9){
                // Meter excess into the existing shallow-water solver outside
                // both lips. Do not turn one bucket into a metre-high spike.
                const double out=std::min(trench_.spill,dt*2.);
                constexpr int outlets=24;
                for(int i=0;i<outlets;++i){
                    const SoilCellKey k{i%2?YardTrench::Left-2:YardTrench::Right+1,
                        YardTrench::Start+12+25*(i/2)};
                    ExchangeWater(k,out/outlets);
                }
                trench_.spill-=out;
            }
        }
        if(film_.empty()){flowingCells_.clear();return;}
        if(waterBed_!=SurfaceRevision()){
            waterBed_=SurfaceRevision();
            for(auto& [k,h]:film_)flowingCells_.insert(k);
            ++waterRevision_;
        }
        if(!FlowingFilm())return;
        waterClock_+=dt;
        if(waterClock_<1./24.)return;
        waterClock_=std::fmod(waterClock_,1./24.);
        std::map<SoilCellKey,double> change;
        for(const auto k:flowingCells_){
            const double h=FilmDepth(k);
            if(h<=.00045)continue;
            const double head=ground(k)+h;
            for(auto d:directions_){
                const SoilCellKey q{k.x+d.x,k.y+d.y};
                if(!InMatterDomain(q))continue;
                const double drop=head-ground(q)-(InTrench(q)?WaterDepth(q):FilmDepth(q));
                if(drop<.00035)continue;
                const double flow=std::min(.125*drop,.25*(h-.0004));
                change[k]-=flow;change[q]+=flow;
            }
        }
        flowingCells_.clear();
        for(const auto& [k,v]:change)if(v!=0.){
            if(v>0.&&InTrench(k)){ExchangeWater(k,v*cellM_*cellM_);continue;}
            if(v>0.&&exchange_&&exchange_(k,v*cellM_*cellM_))continue;
            film_[k]+=v;WakeWater(k);
        }
        if(!change.empty())++waterRevision_;
    }
    double WaterDepth(SoilCellKey k)const{
        if(InTrench(k))return trench_.volume>0.?std::max(0.,trench_.level-trench_.bed[YardTrench::Index(k.x,k.y)]):0.;
        if(basin_){
            const double a=(k.x+.5)*cellM_,b=(k.y+.5)*cellM_;
            if(std::abs(a-basin_->x)<9.&&std::abs(b-basin_->z)<9.)
                return basin_->Depth(a,b,SurfaceRelief(k));
        }
        return NativeDepth(k)+(film_.empty()?0.:FilmDepth(k));
    }
    double NativeDepth(SoilCellKey k)const{
        if(handlingYard_&&WashBay(k))
            return std::max(0.,WashLevel-SurfaceDelta(k));
        if(river_)if(const double depth=river_(k,false);depth>=0.)return depth;
        if(depth_){const auto h=depth_(k);return h>0.?std::max(0.,h-SurfaceRelief(k)):0.;}
        if(HasField())return FieldWet(FieldAt(k))?std::max(0.,-SurfaceDelta(k)):0.;
        const auto* s=Section(k);return s&&s->bed==Bed::Pool?std::max(0.,-SurfaceDelta(k)):0.;
    }
    bool IsPool(SoilCellKey k)const{if(handlingYard_||depth_)return WaterDepth(k)>0.;if(HasField())return FieldWet(FieldAt(k));const auto* s=Section(k);return s&&s->bed==Bed::Pool;}
    bool IsAsphalt(SoilCellKey k)const{if(HasField()){const auto m=FieldAt(k);return m==FieldMaterial::Asphalt||m==FieldMaterial::Concrete;}const auto* s=Section(k);return s&&s->bed==Bed::Asphalt;}
    bool FlatReceptionBase(SoilCellKey k)const{return (expanded_||forgivingField_)&&InMatterDomain(k);}
    bool LocalReception()const noexcept{return expanded_||forgivingField_;}
    bool MatterBoundary(SoilCellKey k)const noexcept{return !InMatterDomain(k);}
    static const SoilHistory& ActiveHistory(const SoilColumn& c){return c.layered&&c.looseM>0.?c.looseHistory:c.history;}
    static SoilHistory& ActiveHistory(SoilColumn& c){return c.layered&&c.looseM>0.?c.looseHistory:c.history;}
    static double ActiveDepth(const SoilColumn& c){
        if(c.layered){
            if(c.looseM>0.)return c.looseM;
            if(c.coverM>0.)return c.coverM;
        }
        return c.thicknessM;
    }
    static bool HasDeposit(const SoilColumn& c){
        return c.layered&&c.looseM>1.e-9&&c.placedM>1.e-9;
    }
    static bool PackedGravel(const SoilColumn& c){
        return c.layered&&c.coverM<=0.&&c.looseM<=0.&&c.thicknessM>0.&&c.history.gravelFraction>=.5;
    }
    static double Movable(const SoilColumn& c){
        if(c.layered){
            if(c.looseM>0.)return c.looseM;
            if(c.coverM>0.)return c.rooted?0.:c.coverM;
        }
        return c.rooted?c.overburdenM:c.thicknessM;
    }
    // A compacted gravel bed supports the tire on its load-bearing skeleton.
    // Only protruding surface stones can overturn under this contact model.
    // 12 mm nominal gravel, exposed fraction of one surface grain layer.
    static constexpr double GravelGrainRadiusM=.006;
    double GravelExposedDepth(SoilCellKey key)const{
        const auto column=Read(key);
        if(!PackedGravel(column))return 0.;
        const auto* recipe=Section(key);
        if(!column.pavementCutM&&(HasField()?FieldAt(key)!=FieldMaterial::Gravel:(!recipe||recipe->bed!=Bed::Gravel)))return 0.;
        const double lost=std::max(0.,BedDepth(Bed::Gravel)-column.thicknessM);
        return std::max(0.,.15*(2.*GravelGrainRadiusM)-lost);
    }
    void LimitTransportToHalo(std::int64_t cells){transportHalo_=std::max<std::int64_t>(0,cells);}
    // Optional immutable geographical ownership/firm-ground boundary.
    // The CAPACITES laboratory continues to use its rectangular halo.
    void SetBoundaryFlow(BoundaryFlow send){boundaryFlow_=std::move(send);}
    void SetMatterDomain(std::function<bool(SoilCellKey)> domain){transportDomain_=std::move(domain);}
    void BindNeighbour(std::function<Address(SoilCellKey)> resolve){neighbour_=std::move(resolve);}
    bool HasNeighbour()const{return bool(neighbour_);}
    Address ResolveTool(SoilCellKey k){
        if(InMatterDomain(k))return {this,k};
        return neighbour_?neighbour_(k):Address{};
    }
    bool InMatterDomain(SoilCellKey k)const noexcept{
        const bool in=transportHalo_<0||(k.x>=-transportHalo_&&k.y>=-transportHalo_&&
            k.x<width_+transportHalo_&&k.y<height_+transportHalo_);
        return in&&(!transportDomain_||transportDomain_(k));
    }
    SoilCover VisibleCover(SoilCellKey k)const{
        const auto c=Read(k);return RootSupports(c)?c.cover:SoilCover::Bare;
    }
    bool RootSupports(const SoilColumn& c)const{
        // A dusting of loose earth does not erase the continuous root mat.
        // Its remaining thickness is the current reduced burial scale.
        return c.rooted&&c.coverM>0.&&(!c.layered||c.looseM<=0.)&&c.overburdenM<c.coverM-c.coverCompressionM;
    }
    double CohesionScale()const noexcept{return cohesionScale_;}
    void SetCohesionScale(double scale){cohesionScale_=std::clamp(scale,.5,2.);}
    SoilMaterial ContactMaterial(SoilMaterial base,const SoilHistory& h)const{
        auto mat=MaterialForHistory(base,h);
        mat.peakCohesionPa*=cohesionScale_;
        mat.residualCohesionPa*=cohesionScale_;
        return mat;
    }
    RootMatRecipe ContactRoot(SoilCover cover)const{
        auto r=RootRecipe(cover);
        r.cohesionPa*=cohesionScale_;
        r.fractureJm2*=cohesionScale_;
        return r;
    }
    SoilMaterial BearingMaterial(const SoilColumn& c,SoilMaterial m)const{
        m=ContactMaterial(m,ActiveHistory(c));
        if(PackedGravel(c)){
            m.intactBearingPa=m.remouldedBearingPa=Gravel.intactBearingPa;
        }
        if(RootSupports(c)){
            const auto r=RootRecipe(c.cover);m.intactBearingPa=m.remouldedBearingPa=r.modulusPa/c.coverM;m.bearingExponent=1.;
        }
        return m;
    }
    double CellSize() const { return cellM_; }
    double TimeS()const{return timeS_;}
    void AdvanceTime(double dt){if(dt>0.)timeS_+=dt;}
    bool ContainsEditedOrInitial(SoilCellKey k)const{return ((expanded_||forgivingField_)&&InCore(k))||InitialDepth(k)>0.||edited_.contains(k); }
    SoilCellKey Key(Tangent2 p) const {
        return {static_cast<std::int64_t>(std::floor(p.x / cellM_)),
                static_cast<std::int64_t>(std::floor(p.y / cellM_))};
    }
    SoilColumn Read(SoilCellKey k) const {
        const auto it = edited_.find(k);
        auto c=it==edited_.end()?Initial(k):it->second;
        ConditionBed(k,c);
        DrainSoilHistory(c.history,timeS_);DrainSoilHistory(c.looseHistory,timeS_);return c;
    }
    double SurfaceDelta(SoilCellKey k) const {
        return InitialElevation(k)+SurfaceRelief(k);
    }
    const auto& Edits() const { return edited_; }
    unsigned InitialKind(SoilCellKey key)const{return SurfaceKindOf(key,Initial(key));}
    uint64_t SurfaceRevision()const{return surfaceRevision_;}
    bool PendingSurface()const{return !surfaceChanges_.empty();}
    bool PendingMobility()const{return !mobilityChanges_.empty();}
    unsigned SurfaceKind(SoilCellKey key)const{return SurfaceKindOf(key,Read(key));}
    bool HasEditedColumn(SoilCellKey key)const{return edited_.contains(key);}
    std::set<SoilCellKey> TakeMobilityChanges(){return std::exchange(mobilityChanges_,{});}
    // History-only changes do not invalidate the geometry. Consume changes
    // once, then retain pending publication in the existing world owner.
    std::set<SoilCellKey> TakeSurfaceChanges() {
        return std::exchange(surfaceChanges_, {});
    }
    double EditedVolumeDelta() const {
        double sum = 0.;
        for (const auto& [k,c] : edited_) sum += c.thicknessM - InitialDepth(k) - ReferenceCut(k,c);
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
            const auto r=ContactRoot(column.cover);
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
            if(increment>0.)column.coverCompressionM+=increment;
            if(column.coverWorkJm2<r.fractureJm2){
                const double f=travel>0.?(travel-plastic)/travel:0.;contact.elasticM={trial.x*f,trial.y*f};
                const double factor=-r.shearStiffnessPaPerM*areaM2;
                NotifyChange(key,c,column);
                return {{contact.elasticM.x*factor,contact.elasticM.y*factor},pressure,
                    compress,plastic,strength,true};
            }
            // Rupture is irreversible; the detached upper material stays
            // in the column until the ordinary displacement law removes it.
            column.rooted=false;contact={};
        }
        auto& active=ActiveHistory(column);
        auto result = StepSoilContact(ContactMaterial(material,active), active, contact,
                                      normalN, areaM2, slipMps, dt);
        active.pressureTimeS+=std::max(0.,dt);
        result.sinkageM = std::min(result.sinkageM, ActiveDepth(column));
        NotifyChange(key,c,column);
        return result;
    }
    // A crampon face can do additional fracture work on an attached mat.
    // Do not remove roots by fiat: use their existing areal fracture energy.
    bool WorkRootFace(SoilCellKey key,double workJm2){
        const auto before=Read(key);
        if(workJm2<=0.||!RootSupports(before))return false;
        auto& c=Edit(key);
        c.coverWorkJm2+=workJm2;
        if(c.coverWorkJm2<ContactRoot(c.cover).fractureJm2)return false;
        c.rooted=false;NotifyChange(key,before,c);return true;
    }
    // Extract and deposit use the same bulk density as Transfer. Airborne
    // parcels carry their own volume and plastic history between these calls.
    SoilColumn Extract(SoilCellKey k,double depthM) {
        if(!InMatterDomain(k))return {};
        const auto before=Read(k);
        const double depth=std::clamp(depthM,0.,before.layered?ActiveDepth(before):before.thicknessM);
        if(depth<=0.)return {};
        auto& c=Edit(k);auto parcel=RemoveFrom(c,depth);NotifyChange(k,before,c);return parcel;
    }
    // Initial fill already below repose. The first cut or contact wakes the
    // affected neighbourhood. Never clear pending work from previous edits.
    void SeedStock(SoilCellKey k,SoilColumn parcel){
        if(parcel.thicknessM<=0.||!InMatterDomain(k))return;
        if(HasEditedColumn(k)){Deposit(k,parcel);return;}
        AddTo(Edit(k),parcel);
        surfaceChanges_.insert(k);
        ++surfaceRevision_;
    }
    // Only powered cutting edges can open bonded pavement. Wheels,
    // stabilisers, levelling blades and gravity still use Extract/Transfer.
    // Never cut the second layer in the same bite.
    SoilColumn Excavate(SoilCellKey k,double depthM,double edgePressurePa){
        if(!InMatterDomain(k)||!(depthM>0.))return {};
        const auto before=Read(k);
        if(before.thicknessM>0.)return Extract(k,depthM);
        const double remaining=RemainingPavement(k,before);
        if(remaining<=0.||!(edgePressurePa>=CutPressure(k)))return {};
        const double taken=std::min(remaining,depthM);
        auto& c=Edit(k);
        if(taken>=remaining){
            c.pavementCutM=PavementDepth(k);
            c.thicknessM=Foundation;
            c.history=BedHistory(Bed::Gravel);c.layered=true;
        }else c.pavementCutM+=taken;
        NotifyChange(k,before,c);
        // Fragmented pavement travels as mineral aggregate.
        return {taken,BedHistory(Bed::Gravel)};
    }
    double CutPressure(SoilCellKey k)const{
        return FieldAt(k)==FieldMaterial::Concrete?1.6e6:8.e5;
    }
    void Deposit(SoilCellKey k,SoilColumn parcel) {
        if(parcel.thicknessM<=0.||!InMatterDomain(k))return;
        if(parcel.history.waterFraction>0.){
            const double liquid=parcel.thicknessM*std::min(1.,parcel.history.waterFraction);
            ExchangeWater(k,liquid*cellM_*cellM_);
            parcel.thicknessM-=liquid;
            if(parcel.thicknessM<=0.)return;
            parcel.history=parcel.history.Solids();
        }
        auto& c=Edit(k);const auto before=c;
        // A loose pile on a bonded slab remains separate. Natural soil keeps
        // its own mixing and settling law, including on a wet bank.
        if(nativeRelief_&&(IsAsphalt(k)||InsideBasin(k))){
            c.layered=true;parcel.placedM=parcel.thicknessM;
        }
        DrainSoilHistory(parcel.history,timeS_);AddTo(c,parcel);NotifyChange(k,before,c);
    }
    // A transaction samples the pre-transfer columns. Competing contacts share
    // the available volume; received soil cannot be excavated again in the
    // same transaction. Uniform bulk density is assumed for this first model.
    void Transfer(const std::vector<SoilTransfer>& moves,bool excavate=false) {
        struct Source { double requested{},movable{},placed{}; SoilHistory sliceHistory{}; };
        std::map<SoilCellKey, Source> sources;
        for (const auto& m : moves)
            if (m.from != m.to && m.depthM > 0.&&InMatterDomain(m.from)) sources[m.from].requested += m.depthM;
        // All edges from a source sample the same pre-transaction column.
        // Compute its drained history and extracted composition only once,
        // keeping the original order of destination mixing below.
        for(auto& [key,s]:sources){
            auto source=Read(key);
            s.movable=excavate?ActiveDepth(source):Movable(source);s.placed=source.placedM;
            if(s.movable>0.)
                s.sliceHistory=RemoveFrom(source,std::min(s.movable,s.requested)).history;
        }
        struct Change { double outgoing{}, bearingOutgoing{}, incoming{}, placed{}; SoilHistory incomingHistory{}; };
        std::map<SoilCellKey, Change> changes;
        for (const auto& m : moves) {
            if (m.from == m.to || m.depthM <= 0.||!InMatterDomain(m.from)) continue;
            const auto& s=sources.at(m.from);
            const double depth = m.depthM * std::min(1., s.movable / s.requested);
            if (depth <= 0.) continue;
            if(basin_&&SurfaceDelta(m.from)<=FlowCrest(m.from,m.to))continue;
            auto& from=changes[m.from];from.outgoing+=depth;
            if(m.bearing)from.bearingOutgoing+=depth;
            if(!InMatterDomain(m.to)){
                // Planet charts share transferred material. A bounded lab
                // without a receiver retains its open boundary condition.
                if(boundaryFlow_)boundaryFlow_(m.from,m.to,depth,s.sliceHistory);
                continue;
            }
            auto& dest=changes[m.to];
            // All competing transfers receive the same composition from the
            // complete top-first outgoing slice of the original column.
            dest.incomingHistory=MixSoilHistory(dest.incomingHistory,dest.incoming,s.sliceHistory,depth);
            dest.placed+=depth*std::min(1.,s.placed/std::min(s.movable,s.requested));
            dest.incoming+=depth;
        }
        for (const auto& [key,d] : changes) {
            auto& c = Edit(key);
            const auto before=c;
            const double bearing=c.bearingSetM;
            RemoveFrom(c,d.outgoing);
            SoilColumn parcel{d.incoming,d.incomingHistory};
            if(d.placed>0.){c.layered=true;parcel.placedM=d.placed;}
            AddTo(c,parcel);
            c.bearingSetM=c.thicknessM>0.?std::min(ActiveDepth(c),std::max(0.,bearing+d.bearingOutgoing-
                (d.outgoing-d.bearingOutgoing)-d.incoming)):0.;
            NotifyChange(key,before,c);
        }
    }
};

} // namespace OASIS::Matter

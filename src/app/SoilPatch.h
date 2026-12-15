#pragma once
#include "SoilContact.h"
#include <compare>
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
struct SoilColumn {
    double thicknessM{};
    SoilHistory history{};
    // Normal-load settlement belongs to this column, not to transported soil.
    double bearingSetM{};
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
    std::map<SoilCellKey, SoilColumn> edited_;
    std::set<SoilCellKey> surfaceChanges_;
    double InitialDepth(SoilCellKey k) const {
        return k.x >= 0 && k.y >= 0 && k.x < width_ && k.y < height_
            ? initialDepthM_ : 0.;
    }
    SoilColumn& Edit(SoilCellKey k) {
        auto& c=edited_.try_emplace(k, SoilColumn{InitialDepth(k), {}}).first->second;
        DrainSoilHistory(c.history,timeS_);return c;
    }
public:
    // width is the test recipe's extent, not a bound on transport or storage.
    SoilPatch(double cellM, std::int64_t width, double depthM, std::int64_t height=0)
        : cellM_(cellM), width_(width), height_(height>0?height:width), initialDepthM_(depthM) {}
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
        auto c=it==edited_.end()?SoilColumn{InitialDepth(k),{}}:it->second;
        DrainSoilHistory(c.history,timeS_);return c;
    }
    double SurfaceDelta(SoilCellKey k) const {
        const auto it=edited_.find(k);return it==edited_.end()?0.:it->second.thicknessM-InitialDepth(k);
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
        auto result = StepSoilContact(material, column.history, contact,
                                      normalN, areaM2, slipMps, dt);
        column.history.pressureTimeS+=std::max(0.,dt);
        result.sinkageM = std::min(result.sinkageM, column.thicknessM);
        return result;
    }
    // Extract and deposit use the same bulk density as Transfer. Airborne
    // parcels carry their own volume and plastic history between these calls.
    SoilColumn Extract(SoilCellKey k,double depthM) {
        const auto before=Read(k);
        const double depth=std::clamp(depthM,0.,before.thicknessM);
        if(depth>0.) {
            auto& c=Edit(k);c.thicknessM-=depth;
            c.bearingSetM=std::max(0.,c.bearingSetM-depth);
            if(c.thicknessM==0.)c.history={};
            surfaceChanges_.insert(k);
        }
        return {depth,before.history};
    }
    void Deposit(SoilCellKey k,SoilColumn parcel) {
        if(parcel.thicknessM<=0.)return;
        auto& c=Edit(k);
        const double total=c.thicknessM+parcel.thicknessM;
        DrainSoilHistory(parcel.history,timeS_);
        c.history=MixSoilHistory(c.history,c.thicknessM,parcel.history,parcel.thicknessM);
        c.bearingSetM=std::max(0.,c.bearingSetM-parcel.thicknessM);
        c.thicknessM=total;surfaceChanges_.insert(k);
    }
    // A transaction samples the pre-transfer columns. Competing contacts share
    // the available volume; received soil cannot be excavated again in the
    // same transaction. Uniform bulk density is assumed for this first model.
    void Transfer(const std::vector<SoilTransfer>& moves) {
        std::map<SoilCellKey, double> requested;
        for (const auto& m : moves)
            if (m.from != m.to && m.depthM > 0.) requested[m.from] += m.depthM;
        struct Change { double outgoing{}, bearingOutgoing{}, incoming{}; SoilHistory incomingHistory{}; };
        std::map<SoilCellKey, Change> changes;
        for (const auto& m : moves) {
            if (m.from == m.to || m.depthM <= 0.) continue;
            const auto source = Read(m.from);
            const double depth = m.depthM * std::min(1., source.thicknessM / requested.at(m.from));
            if (depth <= 0.) continue;
            auto& from=changes[m.from];from.outgoing+=depth;
            if(m.bearing)from.bearingOutgoing+=depth;
            auto& dest=changes[m.to];
            dest.incomingHistory=MixSoilHistory(dest.incomingHistory,dest.incoming,source.history,depth);
            dest.incoming+=depth;
        }
        for (const auto& [key,d] : changes) {
            auto& c = Edit(key);
            const double remaining = std::max(0., c.thicknessM - d.outgoing);
            const double total = remaining + d.incoming;
            c.history=MixSoilHistory(c.history,remaining,d.incomingHistory,d.incoming);
            // Excavation or incoming loose soil removes the load-set memory.
            // Merely being low in an eroded rut gives no bearing credit.
            c.bearingSetM=total>0.?std::max(0.,c.bearingSetM+d.bearingOutgoing-
                (d.outgoing-d.bearingOutgoing)-d.incoming):0.;
            if (total != c.thicknessM) surfaceChanges_.insert(key);
            c.thicknessM = total;
        }
    }
};

} // namespace OASIS::Matter

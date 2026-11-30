#include "BuildingPlan.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <unordered_map>

namespace OASIS::Buildings {
namespace {
void Subtract(std::vector<Rect>& areas,Rect hole){
    std::vector<Rect> remaining;
    for(const Rect r:areas){
        const float l=std::max(r.left,hole.left),z=std::max(r.front,hole.front);
        const float u=std::min(r.right,hole.right),w=std::min(r.back,hole.back);
        if(l>=u||z>=w){remaining.push_back(r);continue;}
        if(r.left<l)remaining.push_back({r.left,r.front,l,r.back});
        if(u<r.right)remaining.push_back({u,r.front,r.right,r.back});
        if(r.front<z)remaining.push_back({l,r.front,u,z});
        if(w<r.back)remaining.push_back({l,w,u,r.back});
    }
    areas=std::move(remaining);
}

struct Emit {
    Sector& target;
    uint64_t next;
    float offset{};
    bool facade{};
    uint64_t room{};
    void BoxAt(float x,float y,float z,float u,float v,float w,Material material,bool solid=true){
        if(x<u&&y<v&&z<w)target.parts.push_back({next++,{{x+offset,y,z},{u+offset,v,w}},material,solid,0,{},facade,room});
    }
    void SolidBox(Box box,Material material){
        BoxAt(box.lo.x,box.lo.y,box.lo.z,box.hi.x,box.hi.y,box.hi.z,material);
    }
    void Layer(Rect r,float lower,float upper,Material material,bool solid=true){
        BoxAt(r.left,lower,r.front,r.right,upper,r.back,material,solid);
    }
    // Interior ceramic floor finish has a camera-context reflection policy.
    // Do not infer it from dimensions: clipping and damage retain the source role.
    void FloorFinish(Rect r,float lower,float upper,Material material,bool solid=true){
        const auto begin=target.parts.size();
        Layer(r,lower,upper,material,solid);
        if(material==Material::Ceramic)
            for(size_t i=begin;i<target.parts.size();++i)target.parts[i].interiorCeramicFloor=true;
    }
    void Opening(Rect r,float y,float top,float middle,float width,Material material){
        Layer({r.left,r.front,middle-width*.5f,r.back},y,top,material);
        Layer({middle+width*.5f,r.front,r.right,r.back},y,top,material);
        Layer({middle-width*.5f,r.front,middle+width*.5f,r.back},y+2.12f,top,material);
    }
};

void Stair(Emit& out,float low,float high){
    constexpr int count=10;
    constexpr float tread=.30f;
    const float half=(high-low)*.5f;
    for(int i=0;i<count;++i){
        const float z=StairOpening.front+tread*i;
        const float y=low+half*float(i+1)/count;
        out.BoxAt(.85f,y-.20f,z,3.13f,y,z+tread,Material::Concrete);
        const float reverse=StairOpening.front+tread*(count-i-1);
        const float top=low+half+half*float(i+1)/count;
        out.BoxAt(3.33f,top-.20f,reverse,5.68f,top,reverse+tread,Material::Concrete);
    }
    out.BoxAt(.72f,low+half-.20f,9.998f,5.82f,low+half,11.47f,Material::Concrete);
    out.BoxAt(3.16f,low+half,6.98f,3.30f,high+.62f,10.f,Material::Metal);
}

void Furnish(Emit& out,const Room& room,float y){
    const auto r=room.bounds;
    const float x=(r.left+r.right)*.5f+float(int(room.variant%7)-3)*.15f;
    const float z=(r.front+r.back)*.5f;
    auto table=[&](float w,float d,MountSurface surface=MountSurface::None){
        const auto host=out.next;
        out.BoxAt(x-w,y+.65f,z-d,x+w,y+.78f,z+d,Material::Wood);
        out.target.mounts.push_back({host,room.id,{x-w,z-d,x+w,z+d},y+.78f,0,surface});
        for(float lx:{x-w+.09f,x+w-.18f})
            out.BoxAt(lx,y,z-d+.07f,lx+.09f,y+.65f,z+d-.07f,Material::Metal);
    };
    switch(room.use){
    case Use::Machine:
        out.BoxAt(r.left+.45f,y,r.front+.26f,r.right-.45f,y+1.48f,r.front+1.15f,Material::Metal);
        out.target.parts.back().technicalPlaceholder=true;
        for(int i=0;i<3;++i){
            const float a=r.left+.55f+float(i)*.8f;
            out.BoxAt(a,y+1.43f,r.front+.45f,a+.13f,y+2.52f,r.front+.58f,Material::Cable,false);
        }
        break;
    case Use::Meeting:
        table(std::min(1.65f,(r.right-r.left)*.29f),.48f,MountSurface::MeetingTable);
        for(float side:{-.81f,.81f})for(int i=-1;i<=1;++i){
            const float lx=x+.66f*i;
            out.BoxAt(lx-.21f,y,z+side-.21f,lx+.21f,y+.47f,z+side+.21f,Material::Metal);
        }
        break;
    case Use::Service:
        out.BoxAt(r.left+.25f,y,r.front+.24f,r.left+.85f,y+1.93f,r.back-.35f,Material::Metal);
        out.target.parts.back().technicalPlaceholder=true;
        break;
    case Use::Penthouse:
        table(.95f,.42f);
        out.BoxAt(r.left+.50f,y,r.front+.26f,r.right-.55f,y+.57f,r.front+.74f,Material::Wood);
        break;
    case Use::Suite:
    case Use::Lobby:
    case Use::Shop:
    case Use::Concierge:
    case Use::Gym:
    case Use::Spa:
    case Use::Sauna:
    case Use::Kitchen:
    case Use::Lounge:
    case Use::Maintenance:
        // Resident MG2 models furnish these functions; no surrogate desk.
        break;
    default:
        table(.86f,.38f,MountSurface::OfficeDesktop);
        // Every procedural display proxy, INCLUDING Research's emissive one,
        // is replaced by the resident real MG2 workstation. Keep its solid
        // host identity but suppress only its legacy render representation.
        out.target.mounts.back().detailPlaceholder=out.next;
        out.BoxAt(x-.26f,y+.79f,z-.29f,x+.26f,y+1.15f,z-.21f,
                  room.use==Use::Research?Material::Lamp:Material::Metal,false);
        break;
    }
}

// LEAN III-C: one existing structural host, no imported luminaire geometry.
// The 3 mm diffuser sits against the underside of the suspended ceiling.
// xScale compensates the letter's horizontal scale to keep real dimensions.
void CeilingDiffuser(Emit& out,float x,float z,float ceiling,float xScale,Material lens,bool solid=true){
    const float halfX=.6096f/xScale,halfZ=.3048f;
    out.BoxAt(x-halfX,ceiling-.003f,z-halfZ,x+halfX,ceiling,z+halfZ,lens,solid);
    out.target.parts.back().ceilingFixture=true;
}
void RoomLighting(Emit& out,Rect room,float y,float ceiling,uint64_t seed,bool penthouse,float xScale){
    const float x=(room.left+room.right)*.5f,z=(room.front+room.back)*.5f;
    // Color and occupancy are stable across regeneration of unrelated rooms.
    const auto colored=penthouse?Material::LampRed:((seed/5u)&1u)?Material::Lamp:Material::LampAmber;
    const auto lens=seed%5u==0u?Material::LampOff:colored;
    const auto host=out.next;
    CeilingDiffuser(out,x,z,ceiling,xScale,lens);
    if(lens!=Material::LampOff)
        out.target.lights.push_back({host,{{room.left,y,room.front},{room.right,ceiling,room.back}},
            {x,ceiling-.11f,z},lens});
}

void Bathroom(Sector& sector,const Definition& d,int level,unsigned wing,uint64_t id,float y,float top,float ceiling){
    const auto room=BathroomBounds(d,wing);
    const float shaft=wing?d.width-2.75f:9.44f;
    const float door=room.right-.55f/d.xScale;
    Emit bath{sector,id+0x20u},pipes{sector,id+0x80u};
    bath.FloorFinish(room,y+.004f,y+.029f,Material::Ceramic);
    // Whole partition boxes expose both faces: never use glossy porcelain as
    // a wall substrate. Keep any future tile finish separate from this wall.
    bath.Layer({room.left-.09f,room.front,room.left,room.back},y,ceiling,Material::Wall);
    bath.Layer({room.right,room.front,room.right+.09f,room.back},y,ceiling,Material::Wall);
    bath.Layer({room.left-.09f,room.back,room.right+.09f,room.back+.09f},y,ceiling,Material::Wall);
    bath.Opening({room.left,room.front-.09f,room.right,room.front},y,ceiling,door,1.02f/d.xScale,Material::Wall);
    // A wood leaf is the stable hinge/portal host. The hero mesh replaces
    // its render silhouette while leaving original collision unchanged.
    bath.BoxAt(door-.51f/d.xScale,y,room.front-.075f,
               door+.51f/d.xScale,y+2.10f,room.front-.04f,Material::Wood,false);
    sector.parts.back().officeDoor=true;
    bath.Layer(room,ceiling,ceiling+.045f,Material::Ceiling);
    bath.Layer({shaft-.24f,9.70f,shaft+.24f,room.front},ceiling,ceiling+.045f,Material::Ceiling);
    RoomLighting(bath,room,y,ceiling,d.seed+unsigned(level+1)+wing,false,d.xScale);
    const float basin=room.right-.37f/d.xScale,drain=room.left+.38f/d.xScale;
    const float fixtureZ=room.back-.34f;
    bath.BoxAt(drain-.20f/d.xScale,y,fixtureZ-.22f,drain+.20f/d.xScale,y+.42f,fixtureZ+.20f,Material::Ceramic);
    sector.parts.back().bathroomFixture=true;
    bath.BoxAt(drain-.20f/d.xScale,y+.42f,fixtureZ+.05f,drain+.20f/d.xScale,y+.81f,fixtureZ+.28f,Material::Ceramic);
    sector.parts.back().bathroomFixture=true;
    const auto pedestal=bath.next;
    bath.BoxAt(basin-.13f/d.xScale,y,fixtureZ-.12f,basin+.13f/d.xScale,y+.76f,fixtureZ+.09f,Material::Ceramic);
    sector.parts.back().bathroomFixture=true;
    bath.BoxAt(basin-.22f/d.xScale,y+.76f,fixtureZ-.20f,basin+.22f/d.xScale,y+.85f,fixtureZ+.18f,Material::Ceramic);
    sector.parts.back().bathroomFixture=true;
    bath.BoxAt(basin-.027f,y+.85f,fixtureZ+.09f,basin+.027f,y+1.02f,fixtureZ+.15f,Material::Metal);
    sector.parts.back().bathroomFixture=true;
    sector.mounts.push_back({pedestal,0,{basin-.22f/d.xScale,fixtureZ-.20f,basin+.22f/d.xScale,fixtureZ+.18f},y+.85f});

    constexpr std::array media{ServiceKind::Drain,ServiceKind::ColdWater,ServiceKind::HotWater};
    for(unsigned i=0;i<media.size();++i){
        const auto material=i==0?Material::DrainPipe:Material::WaterPipe;
        const float x=shaft-.13f+.12f*float(i),z=9.55f+.045f*float(i);
        const float radius=i==0?.047f:.023f;
        const float underSlab=y-d.slab-.14f-.067f*float(i);
        const uint64_t main=id+1u+i*8u;
        auto pipe=[&](uint64_t node,uint64_t previous,Box box){
            sector.services.push_back({node,pipes.next,previous,media[i],box});
            pipes.SolidBox(box,material);
        };
        const float below=level==-1?underSlab:y-d.slab-.49f;
        pipe(main,level>-1?main-0x10000u:0,{{x-radius,below,z-radius},{x+radius,top-d.slab-.10f,z+radius}});
        pipe(main+1,main,{{x-radius,underSlab,z},{x+radius,underSlab+radius*2.f,fixtureZ+radius}});
        for(unsigned endpoint=0;endpoint<2;++endpoint){
            if(i==2&&endpoint==0)continue;
            const float fixture=(endpoint==0?drain:basin)+.075f*float(i);
            const auto branch=main+2+endpoint*2;
            pipe(branch,main+1,{{std::min(x,fixture)-radius,underSlab,fixtureZ-radius},
                               {std::max(x,fixture)+radius,underSlab+radius*2.f,fixtureZ+radius}});
            const float height=endpoint==0?.42f:.76f;
            pipe(branch+1,branch,{{fixture-radius,underSlab,fixtureZ-radius},
                                  {fixture+radius,y+height,fixtureZ+radius}});
        }
    }
}
}

Rect BathroomBounds(const Definition& d,unsigned wing){
    return wing?Rect{d.width-4.64f,10.05f,d.width-.32f,11.92f}:
                Rect{8.65f,10.05f,d.atrium.left-.04f,11.92f};
}

std::array<Rect,2> GlyphBands(const Definition& d,int level){
    auto band=[&](float left,float right){return Rect{left,0.f,right,d.depth};};
    const float w=d.width;
    const int row=level*30/d.floors;
    if(level>=0&&d.letter=='S'){
        if(row>=4&&row<=12)return {band(w*.60f,w),{}};
        if(row>=18&&row<=25)return {band(0.f,w*.40f),{}};
    }
    if(level>=0&&d.letter=='A'){
        const float inset=row>=19?std::min(4.1f,float(row-18)*.38f):0.f;
        if(row<=8)return {band(0.f,w*.35f),band(w*.65f,w)};
        if(row>=14&&row<=24)return {band(inset,w*.425f),band(w*.575f,w-inset)};
        return {band(inset,w-inset),{}};
    }
    return {band(0.f,w),{}};
}

// A/S sculpted floors can remove an entire restroom wing. A fixture must
// have its COMPLETE floor and side walls inside an inhabited structural band.
// This rule is shared by the source geometry and MG2 streamer.
bool BathroomFitsGlyph(const Definition& d,int level,unsigned wing){
    const Rect room=BathroomBounds(d,wing);
    constexpr float wallThickness=.09f;
    const auto bands=GlyphBands(d,level);
    return std::any_of(bands.begin(),bands.end(),[&](Rect band){
        return band.left<=room.left-wallThickness&&
            band.right>=room.right+wallThickness&&
            band.front<=room.front-wallThickness&&
            band.back>=room.back+wallThickness;
    });
}

namespace {
// Same canonical hinge, dimensions and orientation as the historical generator.
Box OfficeLeafBounds(const Definition& d,const Room& room,float y,bool opened){
    const auto b=room.bounds;
    const bool rear=b.front>6.f;
    const float wallZ=rear?b.front:b.back-.11f;
    const float door=b.left+std::max(.93f,.65f/d.xScale);
    const float side=door-.51f/d.xScale;
    if(opened)return {{side,y,rear?wallZ-.94f:wallZ},
                      {side+.05f,y+2.07f,rear?wallZ:wallZ+.94f}};
    return {{side,y,wallZ},{side+1.02f/d.xScale,y+2.07f,wallZ+.05f}};
}
bool DoorStructuralOpaque(const Part& p){
    if(!p.solid||p.room||p.officeDoor)return false;
    switch(p.material){
    case Material::Concrete:case Material::Wall:case Material::Metal:
    case Material::Sage:case Material::Sand:case Material::Mist:
    case Material::Lilac:case Material::Cherry:return true;
    default:return false;
    }
}
bool HasDoorAperture(const std::vector<Rect>& areas,float xScale){
    return std::any_of(areas.begin(),areas.end(),[&](Rect a){
        return (a.right-a.left)*xScale>.002f&&a.back-a.front>.002f;
    });
}
}

DoorDecision DecideOfficeDoor(const Definition& d,const Plan& plan,const Sector& sector,const Part& leaf){
    DoorDecision result{DoorSightline::Excluded,!leaf.solid,!leaf.solid,leaf.bounds};
    if(!leaf.officeDoor||!leaf.room)return result;
    const auto r=std::find_if(sector.rooms.begin(),sector.rooms.end(),
        [&](const Room& room){return room.id==leaf.room;});
    if(r==sector.rooms.end())return result;
    result.historicalOpen=(((r->variant^r->id^d.seed)>>3u)&1u)!=0;
    if(sector.level<0||leaf.source||
       (r->use!=Use::Office&&r->use!=Use::Meeting&&r->use!=Use::Research))return result;
    result.sightline=DoorSightline::Uncertain;
    const float y=d.Elevation(sector.level);
    const Box opened=OfficeLeafBounds(d,*r,y,true),closed=OfficeLeafBounds(d,*r,y,false);
    const auto bands=GlyphBands(d,sector.level);
    const float hinge=closed.lo.x,right=closed.hi.x;
    if(!(leaf.bounds==opened||leaf.bounds==closed)||right>r->bounds.right||
       !std::any_of(bands.begin(),bands.end(),[&](Rect band){
           return hinge>=band.left&&std::max(right,opened.hi.x)<=band.right;
       }))return result;

    // Existing cuts use exact world-space source bounds. Keep whichever
    // canonical state was cut (including a new strategic state after reload).
    bool hasDamage=false;
    for(auto cut=plan.damage.rbegin();cut!=plan.damage.rend();++cut){
        if(cut->part!=leaf.id)continue;
        hasDamage=true;
        if(cut->original==opened||cut->original==closed){
            result.sightline=DoorSightline::SavedDamage;
            result.opened=cut->original==opened;
            result.bounds=cut->original;
            return result;
        }
    }
    if(hasDamage){result.sightline=DoorSightline::SavedDamage;return result;}

    const bool rear=r->bounds.front>6.f;
    const float portalZ=closed.lo.z;
    // Project the useful glazed-height band of the doorway in X/Y along
    // its corridor normal. Rect::front/back are height in this projection.
    const Rect aperture{hinge,y+.82f,right,y+2.07f};
    constexpr float epsilon=.002f;
    const auto depth=[&](const Box& b){return rear?portalZ-b.hi.z:b.lo.z-portalZ;};
    const auto projection=[](const Box& b){return Rect{b.lo.x,b.lo.y,b.hi.x,b.hi.y};};
    const auto intersection=[](Rect a,Rect b){
        return Rect{std::max(a.left,b.left),std::max(a.front,b.front),
                    std::min(a.right,b.right),std::min(a.back,b.back)};
    };
    const auto valid=[](Rect a){return a.left<a.right&&a.front<a.back;};
    struct Occluder {float distance;Rect area;};
    std::vector<Occluder> blockers;
    std::vector<Occluder> targets;
    for(const auto& part:sector.parts){
        const float dist=depth(part.bounds);
        if(dist<=.11f+epsilon)continue; // the portal's own wall thickness
        const auto area=intersection(aperture,projection(part.bounds));
        if(!valid(area))continue;
        if(DoorStructuralOpaque(part))blockers.push_back({dist,area});
        if(part.facade&&part.material==Material::Glass){
            const float z=(part.bounds.lo.z+part.bounds.hi.z)*.5f;
            if(rear?z<=.45f:z>=d.depth-.45f)targets.push_back({dist,area});
        }
    }
    // Only actual retained opposing portals are targets, never rooms that
    // were omitted by the current frontage/glyph generation policy.
    for(const auto& other:sector.parts){
        if(!other.officeDoor||other.room==leaf.room||!other.room)continue;
        const auto q=std::find_if(sector.rooms.begin(),sector.rooms.end(),
            [&](const Room& room){return room.id==other.room;});
        if(q==sector.rooms.end()||(q->bounds.front>6.f)==rear)continue;
        const Box opposing=OfficeLeafBounds(d,*q,y,false);
        if(other.bounds!=opposing&&other.bounds!=OfficeLeafBounds(d,*q,y,true))continue;
        const float dist=depth(opposing);
        const auto area=intersection(aperture,projection(opposing));
        if(dist>.11f+epsilon&&valid(area))targets.push_back({dist,area});
    }
    // Union of opaque silhouettes, not a center ray or a door-count quota.
    // A partially open chain is long if any nondegenerate patch survives
    // all intervening structural silhouettes.
    for(const auto& target:targets){
        std::vector<Rect> visible{target.area};
        for(const auto& blocker:blockers)
            if(blocker.distance<target.distance-epsilon)Subtract(visible,blocker.area);
        if(HasDoorAperture(visible,d.xScale)){
            return {DoorSightline::Long,result.historicalOpen,false,closed};
        }
    }
    std::vector<Rect> remaining{aperture};
    for(const auto& blocker:blockers)Subtract(remaining,blocker.area);
    if(!HasDoorAperture(remaining,d.xScale))
        return {DoorSightline::Short,result.historicalOpen,true,opened};
    return result;
}

Sector BuildSector(const Definition& d,const Plan& plan,int l){
    Sector sector{};
    sector.level=l;
    const auto& floor=*plan.At(l);
    const float y=d.Elevation(l),top=d.Elevation(l+1),ceiling=top-d.slab-d.plenum;
    const uint64_t id=(d.id<<32)|(uint64_t(l+2)<<16);
    Emit e{sector,id+1};
    const Rect footprint{0,0,d.width,d.depth};
    const bool atrium=d.letter=='O'&&d.HasVoid(l);
    std::vector<Rect> slabs{footprint};
    if(l>-1){Subtract(slabs,StairOpening);Subtract(slabs,StairAt(EastStairOffset));}
    if(l>-1)Subtract(slabs,Shafts[0]);
    if(l>0)Subtract(slabs,Shafts[1]);
    if(l>=0)for(float x:{9.44f,d.width-2.75f})
        Subtract(slabs,{x-.23f,9.26f,x+.23f,9.72f});
    if(atrium){
        Subtract(slabs,d.atrium);
        if(l==15)slabs.push_back({d.atrium.left,4.02f,d.atrium.right,6.02f});
    }
    e.facade=true;
    for(const auto r:slabs){
        e.Layer(r,y-d.slab,y,Material::Concrete);
    }
    e.facade=false;
    // Independent ranges preserve existing slab and landing damage IDs.
    if(l>=0){
        Emit joints{sector,id+0xd400u};
        // Firestop the service penetration around the protected risers.
        for(float x:{9.44f,d.width-2.75f})
            joints.Layer({x-.23f,9.26f,x+.23f,9.72f},y-.038f,y,Material::Wall);
        // Bridge the slab edge to the last tread, including the narrow stair wells.
        for(float x:{0.f,EastStairOffset}){
            joints.offset=x;
            joints.Layer({3.33f,6.94f,5.68f,7.012f},y-.20f,y-.002f,Material::Concrete);
        }
    }
    e.facade=true;
    const std::array<Rect,4> bands{{
        {0,0,d.width,.20f},{0,d.depth-.20f,d.width,d.depth},
        {0,.20f,.20f,d.depth-.20f},{d.width-.20f,.20f,d.width,d.depth-.20f}}};
    auto glaze=[&](Rect bay,float from,float to,bool inset){
        const float shift=inset?(bay.front<d.depth*.5f?.25f:-.25f):0.f;
        if(inset){
            const float front=std::min(bay.front,bay.front+shift),back=std::max(bay.back,bay.back+shift);
            e.Layer({bay.left,front,bay.left+.035f,back},from,to,Material::Metal);
            e.Layer({bay.right-.035f,front,bay.right,back},from,to,Material::Metal);
            e.Layer({bay.left,front,bay.right,back},from-.035f,from,Material::Metal);
            e.Layer({bay.left,front,bay.right,back},to,to+.035f,Material::Metal);
        }
        bay.front+=shift;bay.back+=shift;
        e.Layer(bay,from,to,Material::Glass);
    };
    const float bayWidth=d.letter=='I'?3.25f:d.letter=='A'?2.70f:2.25f;
    auto insetS=[&](float x){return d.letter=='S'&&l>=2&&l<d.floors-2&&
        (l<d.floors/2)==(x<d.width*.5f);};
    for(size_t i=0;i<bands.size();++i){
        if(atrium&&i<2){
            const auto b=bands[i];
            for(const Rect face:{Rect{b.left,b.front,d.atrium.left,b.back},
                                 Rect{d.atrium.right,b.front,b.right,b.back}}){
                e.Layer(face,y,y+.82f,Material::Metal);
                e.Layer(face,y+2.38f,top-d.slab,Material::Metal);
                for(float x=face.left;x<face.right-.01f;x+=bayWidth){
                    e.Layer({x,face.front,std::min(x+.10f,face.right),face.back},
                            y+.82f,y+2.38f,Material::Metal);
                    glaze({x+.10f,face.front+.04f,std::min(x+bayWidth,face.right),face.back-.04f},
                          y+.82f,y+2.38f,insetS(x));
                }
            }
        }else if(i==0&&l==0){
            // Glazed commercial storefront; parked sliding leaves preserve a
            // physical pedestrian gap (the motorization is a later lot).
            constexpr float entry=7.75f;
            const float half=1.65f/d.xScale;
            const float left=entry-half,right=entry+half;
            const auto b=bands[i];
            e.Layer(b,y,y+.22f,Material::Metal);
            e.Layer(b,y+2.72f,top-d.slab,Material::Metal);
            for(const std::array<float,2> segment:
                {std::array<float,2>{.23f,left},std::array<float,2>{right,d.width-.23f}}){
                for(float x=segment[0];x<segment[1]-.16f;x+=3.65f){
                    const float u=std::min(segment[1],x+3.65f);
                    e.Layer({x,b.front,x+.075f,b.back},y+.22f,y+2.72f,Material::Metal);
                    glaze({x+.075f,b.front+.034f,u,b.back-.034f},y+.22f,y+2.72f,false);
                }
            }
            for(float x:{left,right-.1f/d.xScale})
                e.BoxAt(x,y,b.front,x+.10f/d.xScale,y+2.72f,b.back,Material::Metal);
            e.BoxAt(left,y+2.60f,b.front-.10f,right,y+2.72f,b.back+.1f,Material::Metal);
            e.BoxAt(left,y+.012f,b.front-.10f,right,y+.035f,b.back+.10f,Material::Metal,false);
            for(float x:{left+.10f/d.xScale,right-.87f/d.xScale}){
                e.BoxAt(x,y+.08f,b.front+.03f,x+.77f/d.xScale,y+2.5f,b.back+.065f,Material::Glass,false);
                e.BoxAt(x,y+.09f,b.front-.015f,x+.027f/d.xScale,y+2.48f,b.back+.09f,Material::Metal,false);
            }
        }else if(i==2&&l>=0&&(d.letter=='O'||d.letter=='I')){
            // Through-portal to the exterior fire escape from the shared
            // corridor. Only continuous western facades receive this route.
            e.Opening(bands[i],y,top-d.slab,4.45f,1.30f,Material::Metal);
        }
        else if(i<2&&l>=0){
            e.Layer(bands[i],y,y+.82f,Material::Metal);
            e.Layer(bands[i],y+2.38f,top-d.slab,Material::Metal);
            const auto b=bands[i];
            for(float x=.37f;x<d.width-.8f;x+=bayWidth){
                e.Layer({x,b.front,x+.085f,b.back},y+.82f,y+2.38f,Material::Metal);
                glaze({x+.085f,b.front+.035f,std::min(x+bayWidth,d.width-.2f),b.back-.035f},
                      y+.82f,y+2.38f,insetS(x));
            }
            e.Layer({0,b.front,.37f,b.back},y+.82f,y+2.38f,Material::Metal);
            const float tail=.37f+bayWidth*std::ceil((d.width-.8f-.37f)/bayWidth);
            e.Layer({std::min(tail,d.width-.2f),b.front,d.width,b.back},y+.82f,y+2.38f,Material::Metal);
        }else e.Layer(bands[i],y,top-d.slab,Material::Metal);
    }
    // Structural firestop returns close the exposed *plenum edge* between
    // facade and upper slab. The O atrium stays a physical void; ground-floor
    // storefront glazing retains its deliberately higher clear opening.
    // Use a disjoint stable ID range, never renumber cuttable slab parts.
    {
        Emit returns{sector,id+0xc800u,0.f,true};
        const float capTop=top-d.slab;
        const auto seal=[&](float z0,float z1,float low){
            if(!(capTop>low+.001f))return;
            if(atrium){
                returns.Layer({0.f,z0,d.atrium.left,z1},low,capTop,Material::Metal);
                returns.Layer({d.atrium.right,z0,d.width,z1},low,capTop,Material::Metal);
            }else returns.Layer({0.f,z0,d.width,z1},low,capTop,Material::Metal);
        };
        const float generalLow=std::max(ceiling+.045f,y+2.38f);
        seal(.175f,.245f,std::max(generalLow,l==0?y+2.72f:generalLow));
        seal(d.depth-.245f,d.depth-.175f,generalLow);
    }
    if(atrium){
        const auto a=d.atrium;
        const auto lining=d.letter=='O'?Material::Concrete:Material::Glass;
        const float thickness=d.letter=='O'?.20f:.13f;
        for(float x:{a.left-thickness,a.right}){
            if(l==15){
                e.Layer({x,0,x+thickness,4.02f},y,top-d.slab,lining);
                e.Layer({x,6.02f,x+thickness,d.depth},y,top-d.slab,lining);
            }else e.Layer({x,0,x+thickness,d.depth},y,top-d.slab,lining);
        }
        if(l==15){
            for(float z:{4.02f,5.96f})
                e.Layer({a.left,z,a.right,z+.06f},y,y+1.05f,Material::Glass);
        }
    }
    e.facade=false;
    for(float x:{0.f,EastStairOffset}){
        e.offset=x;
        e.Opening({.72f,6.75f,5.82f,6.91f},y,top-d.slab,2.85f,3.7f,Material::Concrete);
        e.BoxAt(.92f,y+.96f,6.60f,1.09f,y+1.53f,6.76f,Material::Safety,false);
        sector.parts.back().fireExtinguisher=true;
        e.BoxAt(1.12f,y,6.76f,1.21f,y+2.10f,7.76f,Material::Metal,false);
        const auto repaired=plan.jointRepairs[size_t(JointKind::StairReturn)];
        for(unsigned side=0;side<2;++side){
            const float left=side?5.82f:.62f,right=side?5.96f:.72f;
            const Box wall{{left+x,y,6.75f},{right+x,top-d.slab,11.62f}};
            const Box rear{{.62f+x,y,11.47f},{5.96f+x,top-d.slab,11.62f}};
            const Box overlap{{left+x,y,11.47f},{right+x,top-d.slab,11.62f}};
            sector.joints.push_back({e.next,0,JointKind::StairReturn,{wall,rear},overlap,repaired!=0});
            // The rear wall owns the full corner. Keep the previous box
            // as the damage identity for already saved cuts.
            e.Layer({left,6.75f,right,11.47f},y,top-d.slab,Material::Concrete);
            if(!repaired){
                auto& sideWall=sector.parts.back();
                sideWall.source=sideWall.id;
                sideWall.original=wall;
            }
        }
        e.Layer({.62f,11.47f,5.96f,11.62f},y,top-d.slab,Material::Concrete);
        Emit trim{sector,id+0xc000u+(x!=0.f?32u:0u),x};
        if(repaired>=uint8_t(PatchQuality::Balanced)){
            trim.BoxAt(.72f,y,11.435f,.752f,y+.09f,11.47f,Material::Wall);
            trim.BoxAt(5.785f,y,11.435f,5.82f,y+.09f,11.47f,Material::Wall);
        }
        if(repaired==uint8_t(PatchQuality::Detailed)){
            trim.BoxAt(.72f,y+.09f,11.452f,.736f,y+.115f,11.47f,Material::Wall);
            trim.BoxAt(5.802f,y+.09f,11.452f,5.82f,y+.115f,11.47f,Material::Wall);
        }
        if(l+1<d.floors)Stair(e,y,top);
        else e.Layer(StairOpening,y-.15f,y,Material::Concrete);
    }
    e.offset=0;
    for(unsigned bank=0;bank<Shafts.size();++bank){
        if(bank&&l<0)continue;
        const auto r=Shafts[bank];
        e.Layer({r.left,r.front,r.left+.12f,r.back},y,top,Material::Concrete);
        e.Layer({r.right-.12f,r.front,r.right,r.back},y,top,Material::Concrete);
        e.Layer({r.left,r.back-.12f,r.right,r.back},y,top,Material::Concrete);
        if(Serves(bank,l,d.floors))
            e.Opening({r.left,r.front,r.right,r.front+.12f},y,top,(r.left+r.right)*.5f,1.43f,Material::Metal);
        else e.Layer({r.left,r.front,r.right,r.front+.12f},y,top,Material::Metal);
    }
    // Keep the inspection strip, lighting and floor finish within each wing.
    for(const Rect hall:atrium?std::array<Rect,2>{{
             {.22f,3.17f,d.atrium.left,5.66f},{d.atrium.right,3.17f,d.width-.22f,5.66f}}}:
             std::array<Rect,2>{{{.22f,3.17f,d.width-.22f,5.66f},{}}}){
        if(hall.left>=hall.right)continue;
        e.Layer({hall.left,4.12f,hall.right,5.65f},ceiling,ceiling+.045f,Material::Ceiling);
        e.next+=2; // concealed cable/duct above the retained ceiling removed
        // Public office corridors use a physically rough, scanned textile
        // runner. Mechanical basement stays non-fabric for maintenance.
        e.Layer(hall,y+.012f,y+.031f,l<0?Material::Floor:Material::GreyCarpet,false);
        for(float x=hall.left+1.25f;x+1.16f<hall.right;x+=9.f){
            const auto lightHost=e.next;
            const float halfX=.6096f/d.xScale;
            const float panelX=std::clamp(x+.58f,hall.left+halfX,hall.right-halfX);
            CeilingDiffuser(e,panelX,5.03f,ceiling,d.xScale,Material::Lamp,false);
            sector.lights.push_back({lightHost,
                {{x-1.f,y,3.18f},{x+2.15f,ceiling,5.66f}},
                {x+.58f,ceiling-.10f,5.03f},Material::Lamp});
        }
    }
    // Hidden sanitary and technical contents removed at source. Existing
    // circulation, structural slabs, shafts and exterior remain intact.
    e.facade=true;
    if(l==d.floors-1){
        e.Layer(footprint,top-d.slab,top,Material::Metal);
        // Helipad geometry and amber perimeter markers on the actual roof.
        // Flash timing and helicopter traffic are separate runtime features.
        Emit roof{sector,id+0xf000u,0.f,true};
        const float cx=d.width*.5f,cz=d.depth*.53f,h=top+.105f;
        const float metersX=1.f/d.xScale;
        roof.Layer({cx-5.4f*metersX,cz-4.5f,cx+5.4f*metersX,cz+4.5f},top+.01f,h,Material::Concrete);
        for(float x:{cx-2.0f*metersX,cx+1.76f*metersX})
            roof.BoxAt(x,h,cz-2.f,x+.24f*metersX,h+.025f,cz+2.f,Material::Safety,false);
        roof.BoxAt(cx-1.90f*metersX,h,cz-.14f,cx+1.90f*metersX,h+.025f,cz+.14f,Material::Safety,false);
        for(int i=0;i<12;++i){
            const float phase=6.28318530718f*float(i)/12.f;
            const float bx=cx+5.05f*metersX*std::cos(phase),bz=cz+4.12f*std::sin(phase);
            const uint64_t host=roof.next;
            roof.BoxAt(bx-.095f*metersX,h,bz-.095f,bx+.095f*metersX,h+.12f,bz+.095f,
                i%3==0?Material::LampAmber:Material::Safety,false);
            if(i%3==0)
                sector.lights.push_back({host,{{bx-.8f,h,bz-.8f},{bx+.8f,h+1.6f,bz+.8f}},
                    {bx,h+.13f,bz},Material::LampAmber});
        }
        // Rooftop HVAC housings connected to existing vertical service risers.
        for(unsigned wing=0;wing<2u;++wing){
            const float ductX=wing?d.width-2.75f:9.44f,z=12.f;
            const uint64_t service=id+0xf200u+wing*16u;
            const uint64_t host=roof.next;
            roof.BoxAt(ductX-.65f*metersX,h,z-.72f,ductX+.65f*metersX,h+.16f,z+.72f,Material::Metal);
            sector.services.push_back({service,host,0,
                ServiceKind::Air,{{ductX-.34f*metersX,h,z-.34f},
                                  {ductX+.34f*metersX,h+1.25f,z+.34f}}});
            // Closed roof channel physically connects the ventilation stack.
            roof.BoxAt(ductX-.20f*metersX,h+.38f,9.43f,
                       ductX+.20f*metersX,h+.66f,z-.34f,Material::Metal);
            sector.services.push_back({service+1,roof.next-1,service,ServiceKind::Air,
                {{ductX-.20f*metersX,h+.38f,9.43f},
                 {ductX+.20f*metersX,h+.66f,z-.34f}}});
            // Thirteen real fins and the top fan are resident MG2 geometry;
            // don't duplicate the old seven-box placeholder over the source.
        }
    }
    if(l==-1)e.Layer(footprint,y-d.slab-.35f,y-d.slab,Material::Concrete);
    if(l>=0&&(d.letter=='O'||d.letter=='I')){
        // Two-flight external switchback anchored to a real hallway portal.
        // Each level owns its landing and flights; adjoining levels share
        // coordinates exactly without duplicate stair or room IDs.
        Emit escape{sector,id+0xf500u,0.f,true};
        const float invScale=1.f/d.xScale;
        const auto stairBox=[&](float x0,float y0,float z0,
                                float x1,float y1,float z1,Material material,bool solid=true){
            escape.BoxAt(x0*invScale,y0,z0,x1*invScale,y1,z1,material,solid);
        };
        const float half=(top-y)*.5f;
        stairBox(-3.36f,y-.15f,3.79f,-.18f,y,5.14f,Material::Concrete);
        stairBox(-3.36f,y+half-.15f,7.43f,-.18f,y+half,8.24f,Material::Concrete);
        for(int i=0;i<10;++i){
            const float step=float(i+1)/10.f;
            const float rise=half*step;
            const float forward=4.82f+.275f*float(i);
            const float backward=4.82f+.275f*float(9-i);
            stairBox(-3.09f,y+rise-.14f,forward,-2.03f,y+rise,forward+.275f,
                Material::Concrete);
            stairBox(-1.53f,y+half+rise-.14f,backward,-.47f,y+half+rise,
                backward+.275f,Material::Concrete);
            for(float x:{-3.17f,-2.02f}){
                stairBox(x,y+rise,forward,x+.05f,y+rise+1.00f,forward+.05f,
                    Material::Safety,false);
            }
            for(float x:{-1.62f,-.44f}){
                stairBox(x,y+half+rise,backward,x+.05f,y+half+rise+1.00f,
                    backward+.05f,Material::Safety,false);
            }
        }
        // Handrails/landing guards: the access face at x=0 stays unobstructed.
        for(float z:{3.79f,8.19f})
            stairBox(-3.36f,y+.96f,z,-.18f,y+1.01f,z+.055f,
                Material::Safety,false);
        if(l==d.floors-1){
            // Uppermost handoff is level with the actual roof plane.
            stairBox(-.24f,top-.15f,3.79f,1.12f,top,5.14f,Material::Concrete);
        }
    }
    for(Room room:floor.rooms){
        // Fixed street-facing content scope; no view-dependent substitute.
        if(l<0||room.bounds.front>.65f)continue;
        if(d.letter=='A'||d.letter=='S'){
            auto retained=room.bounds;
            float width=0.f;
            for(const Rect band:GlyphBands(d,l)){
                const float left=std::max(room.bounds.left,band.left),right=std::min(room.bounds.right,band.right);
                if(right-left>width){width=right-left;retained.left=left;retained.right=right;}
            }
            if(width*d.xScale<1.65f)continue;
            room.bounds=retained;
        }
        const auto b=room.bounds;
        const bool glazed=std::any_of(sector.parts.begin(),sector.parts.end(),[&](const Part& pane){
            if(!pane.facade||pane.material!=Material::Glass)return false;
            const auto& q=pane.bounds;
            return (q.lo.z+q.hi.z)*.5f<=.45f&&std::min(b.right,q.hi.x)>std::max(b.left,q.lo.x);
        });
        if(!glazed)continue;
        const bool back=b.front>6.f;
        const float door=b.left+std::max(.93f,.65f/d.xScale);
        const float wallZ=back?b.front:b.back-.11f;
        const auto roomBase=id+uint64_t(room.id&0xffffu)*1024;
        Emit a{sector,roomBase},fittings{sector,roomBase+512};
        const bool penthouse=room.use==Use::Penthouse||l>=d.floors-2;
        const auto tenant=d.seed+unsigned(std::max(0,l)/3)*3u+unsigned(b.left>d.width*.5f);
        constexpr std::array palette{Material::Sage,Material::Sand,Material::Mist,Material::Lilac};
        const auto wall=penthouse?Material::Cherry:palette[tenant%palette.size()];
        // The perpendicular partition owns the last strip of the jamb.
        const auto first=sector.parts.size();
        if(room.use!=Use::Lobby)
            a.Opening({b.left,wallZ,b.right+.035f,wallZ+.11f},y,ceiling,door,1.02f/d.xScale,wall);
        for(size_t i=first;i<sector.parts.size();++i){
            auto& jamb=sector.parts[i];
            if(jamb.bounds.hi.x<=b.right)continue;
            jamb.source=jamb.id;
            jamb.original=jamb.bounds;
            jamb.bounds.hi.x=b.right;
        }
        if(room.use!=Use::Lobby)
            a.BoxAt(b.right,y,b.front,b.right+.035f,ceiling,b.back,wall);
        const float edge=back?d.depth-.20f:.20f;
        const float end=back?b.back:b.front;
        const float low=std::min(end,edge),high=std::max(end,edge);
        const Box seam{{b.right,y,low},{b.right+.035f,ceiling,high}};
        const auto repaired=plan.jointRepairs[size_t(JointKind::PartitionFacade)];
        const Box partition{{b.right,y,b.front},{b.right+.035f,ceiling,b.back}};
        const Box facade{{b.right-.18f,y,back?edge:0.f},
                         {b.right+.215f,y+.82f,back?d.depth:edge}};
        if(room.use!=Use::Lobby&&l>=0&&!(l==0&&!back&&b.right>=6.58f&&b.right<=8.92f)){
            sector.joints.push_back({a.next-1,room.id,JointKind::PartitionFacade,
                {partition,facade},seam,repaired!=0});
            // Separate range keeps furniture and wall IDs across a repair.
            Emit trim{sector,id+uint64_t(room.id&0xffffu)*1024+768};
            if(repaired)trim.SolidBox(seam,wall);
            if(repaired>=uint8_t(PatchQuality::Balanced))
                trim.BoxAt(b.right-.018f,y,low,b.right, y+.09f,high,Material::Wood);
            if(repaired==uint8_t(PatchQuality::Detailed))
                trim.BoxAt(b.right-.009f,y+.09f,low,b.right,y+.112f,high,Material::Wood);
        }
        a.room=room.id;
        if(room.use!=Use::Lobby){
            const float side=door-.51f/d.xScale;
            const bool opened=(((room.variant^room.id^d.seed)>>3u)&1u)!=0;
            if(opened)a.BoxAt(side,y,back?wallZ-.94f:wallZ,side+.05f,y+2.07f,
                    back?wallZ:wallZ+.94f,Material::Wood,false);
            else a.BoxAt(side,y,wallZ,side+1.02f/d.xScale,y+2.07f,wallZ+.05f,Material::Wood);
            sector.parts.back().officeDoor=true;
        }
        sector.rooms.push_back(room);
        a.room=fittings.room=room.id;
        const auto floorHost=a.next;
        const auto carpet=penthouse?Material::VioletCarpet:
            (tenant&1u)?Material::BlueCarpet:Material::GreyCarpet;
        Material floorFinish=l<0?Material::Floor:carpet;
        // Floor materials are attached to the room's usage, never a seed.
        // The PBR architectural palette supplies real CC0 surfaces locally.
        switch(room.use){
        case Use::Lobby:
        case Use::Concierge:
        case Use::Kitchen:
        case Use::Spa: floorFinish=Material::Ceramic;break;
        case Use::Shop:
        case Use::Maintenance:floorFinish=Material::Concrete;break;
        case Use::Gym:
        case Use::Sauna:
        case Use::Suite:
        case Use::Lounge:floorFinish=Material::Floor;break;
        default:break;
        }
        const size_t finishBegin=sector.parts.size();
        a.FloorFinish(b,y+.006f,y+.018f,floorFinish,false);
        if(l==0&&(room.use==Use::Lobby||room.use==Use::Concierge))
            for(size_t i=finishBegin;i<sector.parts.size();++i)sector.parts[i].hallFloor=true;
        sector.mounts.push_back({floorHost,room.id,b,y+.018f});
        a.Layer(b,ceiling,ceiling+.05f,penthouse?Material::BlackCeiling:Material::Ceiling);
        RoomLighting(a,b,y,ceiling,d.seed^room.variant^room.id,penthouse,d.xScale);
        if(room.use==Use::Lobby){
            for(float lx=b.left+3.f;lx<b.right-1.f;lx+=5.2f){
                const uint64_t host=a.next;
                const float halfX=.6096f/d.xScale;
                const float panelX=std::clamp(lx,b.left+halfX,b.right-halfX);
                CeilingDiffuser(a,panelX,4.53f,ceiling,d.xScale,Material::Lamp,false);
                sector.lights.push_back({host,{{lx-1.8f,y,3.f},{lx+1.8f,ceiling,5.65f}},
                    {lx,ceiling-.09f,4.53f},Material::Lamp});
            }
        }
        if(l>=0&&!penthouse&&(tenant+room.variant)%4u==0){
            fittings.BoxAt(b.right-.026f,y+.972f,b.front,b.right,y+1.028f,b.back,Material::Moulding);
            const float face=back?wallZ+.11f:wallZ;
            fittings.BoxAt(door+.51f/d.xScale,y+.972f,back?face:face-.026f,
                b.right,y+1.028f,back?face+.026f:face,Material::Moulding);
        }
        const size_t oldFurniture=sector.parts.size();
        Furnish(a,room,y);
        if(l==-1){
            // Basement workstations are supplied by detailed resident sysadmin
            // desks and rack clusters, not the old bulky procedural cuboids.
            for(size_t i=oldFurniture;i<sector.parts.size();++i)
                sector.parts[i].technicalPlaceholder=true;
        }
    }
    if(d.letter=='A'||d.letter=='S'){
        const auto bands=GlyphBands(d,sector.level);
        const float y=d.Elevation(sector.level),top=d.Elevation(sector.level+1);
        const uint64_t root=(d.id<<32)|(uint64_t(sector.level+2)<<16);
        std::vector<Part> clipped;
        clipped.reserve(sector.parts.size());
        uint64_t split=root+0xa000u;
        std::unordered_map<uint64_t,Box> hosts;
        for(const auto& source:sector.parts){
            bool first=true;
            for(const Rect band:bands){
                const auto original=source.source?source.original:source.bounds;
                const float originalLeft=std::max(band.left,original.lo.x);
                const float originalRight=std::min(band.right,original.hi.x);
                if(originalRight-originalLeft<.001f)continue;
                auto part=source;
                if(!first)part.id=split++;
                first=false;
                part.bounds.lo.x=std::max(band.left,source.bounds.lo.x);
                part.bounds.hi.x=std::min(band.right,source.bounds.hi.x);
                if(part.bounds.hi.x-part.bounds.lo.x<.001f)continue;
                if(part.source){
                    part.source=part.id;
                    part.original.lo.x=originalLeft;
                    part.original.hi.x=originalRight;
                    if(part.original==part.bounds){
                        part.source=0;
                        part.original={};
                    }
                }
                clipped.push_back(part);
                hosts.emplace(part.id,part.bounds);
            }
        }
        sector.parts=std::move(clipped);
        std::erase_if(sector.lights,[&](RoomLight& light){
            const auto host=hosts.find(light.host);
            if(host==hosts.end())return true;
            const float x=(host->second.lo.x+host->second.hi.x)*.5f;
            for(const Rect band:bands)if(x>=band.left&&x<band.right){
                light.room.lo.x=std::max(light.room.lo.x,band.left);
                light.room.hi.x=std::min(light.room.hi.x,band.right);
                light.position.x=x;
                return x<light.room.lo.x||x>light.room.hi.x;
            }
            return true;
        });
        std::erase_if(sector.services,[&](const ServiceNode& node){return node.host&&!hosts.contains(node.host);});
        std::erase_if(sector.mounts,[&](const Mount& mount){return !hosts.contains(mount.host);});
        std::erase_if(sector.joints,[&](const Joint& joint){
            return std::none_of(bands.begin(),bands.end(),[&](Rect band){
                return band.left<band.right&&joint.seam.lo.x>=band.left&&joint.seam.hi.x<=band.right;
            });
        });
        Emit skin{sector,root+0xb000u,0.f,true};
        for(const Rect band:bands){
            if(band.left>=band.right)continue;
            if(band.left>0.f)skin.Layer({band.left,.20f,band.left+.16f,d.depth-.20f},y,top-d.slab,Material::Metal);
            if(band.right<d.width)skin.Layer({band.right-.16f,.20f,band.right,d.depth-.20f},y,top-d.slab,Material::Metal);
            if(sector.level>=d.floors-1)continue;
            std::vector<Rect> terrace{band};
            for(const Rect above:GlyphBands(d,sector.level+1))if(above.left<above.right)Subtract(terrace,above);
            for(const Rect roof:terrace)skin.Layer(roof,top-d.slab,top,Material::Concrete);
        }
    }
    // LEAN III-E: all structural walls and the final glyph clipping are now
    // present. Change only intact canonical leaves, never frames or IDs.
    // The decisions are independent of the orientation of other leaves.
    for(auto& part:sector.parts){
        if(!part.officeDoor)continue;
        const auto decision=DecideOfficeDoor(d,plan,sector,part);
        part.bounds=decision.bounds;
        part.solid=!decision.opened;
    }
    // Match the frontage, independently of residency. A span can straddle
    // a partition, so use the room with the largest frontage on that pane.
    for(auto& pane:sector.parts){
        if(!pane.facade||pane.material!=Material::Glass)continue;
        const auto& b=pane.bounds;
        const float x=(b.lo.x+b.hi.x)*.5f;
        const float z=(b.lo.z+b.hi.z)*.5f;
        // Side glazing is real too. Bind it to the adjoining room instead
        // of silently leaving its interior outside the streaming contract.
        const bool front=z<=.45f;
        const bool rear=z>=d.depth-.45f;
        const bool west=x<=.45f;
        const bool east=x>=d.width-.45f;
        if(!front&&!rear&&!west&&!east)continue;
        float best=0.f;
        for(const auto& room:sector.rooms){
            const auto r=room.bounds;
            const bool adjacent=front?r.front<=.65f:
                rear?r.back>=d.depth-.65f:
                west?r.left<=.65f:r.right>=d.width-.65f;
            if(!adjacent)continue;
            const float overlap=front||rear?
                std::min(b.hi.x,r.right)-std::max(b.lo.x,r.left):
                std::min(b.hi.z,r.back)-std::max(b.lo.z,r.front);
            if(overlap<=best)continue;
            best=overlap;
            pane.paneRoom=room.id;
            pane.paneFixture=0;
            pane.paneLens=Material::LampOff;
            for(const auto& lamp:sector.lights){
                if(lamp.position.x<r.left||lamp.position.x>r.right||
                   lamp.position.z<r.front||lamp.position.z>r.back)continue;
                pane.paneFixture=lamp.host;
                pane.paneLens=lamp.lens;
                break;
            }
        }
    }
    return sector;
}

namespace {
uint64_t FragmentId(uint64_t solid,const Box& bounds){
    uint64_t hash=14695981039346656037ull;
    const auto mix=[&](uint64_t value){hash=(hash^value)*1099511628211ull;};
    mix(solid);
    for(float coordinate:{bounds.lo.x,bounds.lo.y,bounds.lo.z,bounds.hi.x,bounds.hi.y,bounds.hi.z})
        mix(std::bit_cast<uint32_t>(coordinate==0.f?0.f:coordinate));
    // Generated source and moving parts never use the lower word's high nibble 8.
    return (hash&0xffffffff0fffffffull)|0x80000000u;
}
}

void ApplyDamage(const Definition& d,Sector& sector,std::span<const Damage> damage,
                 const Sector* previous,std::span<const uint64_t> changed){
    if(damage.empty())return;
    std::unordered_map<uint64_t,std::vector<const Damage*>> bySolid;
    std::vector<const Damage*> slabCuts;
    for(const auto& cut:damage){
        bySolid[cut.part].push_back(&cut);
        if(cut.original.hi.y!=d.Elevation(sector.level))continue;
        if(std::any_of(sector.parts.begin(),sector.parts.end(),[&](const Part& part){
            return part.id==cut.part&&part.bounds==cut.original&&part.material==Material::Concrete;
        }))slabCuts.push_back(&cut);
    }
    std::unordered_map<uint64_t,std::vector<const Part*>> previousBySource;
    if(previous)for(const auto& part:previous->parts)
        previousBySource[part.source?part.source:part.id].push_back(&part);
    const bool changedSlab=std::any_of(slabCuts.begin(),slabCuts.end(),[&](const Damage* cut){
        return std::find(changed.begin(),changed.end(),cut->part)!=changed.end();
    });
    std::vector<Part> fragments;
    fragments.reserve(previous?previous->parts.size():sector.parts.size());
    for(const auto& source:sector.parts){
        const bool finish=!source.solid&&source.bounds.lo.y>=d.Elevation(sector.level)&&
            source.bounds.hi.y<=d.Elevation(sector.level)+.032f;
        const auto original=source.source?source.original:source.bounds;
        if(previous&&!(finish&&changedSlab)&&
           std::find(changed.begin(),changed.end(),source.id)==changed.end()){
            if(auto old=previousBySource.find(source.id);old!=previousBySource.end())
                for(const auto* part:old->second)fragments.push_back(*part);
            continue;
        }
        std::vector<Box> openings;
        if(const auto cuts=bySolid.find(source.id);cuts!=bySolid.end())
            for(const auto* cut:cuts->second)if(cut->original==original)openings.push_back(cut->opening);
        if(finish)for(const auto* cut:slabCuts){
            const auto& h=cut->opening;
            const auto& b=cut->original;
            const Box hole{{std::max(h.lo.x,b.lo.x),source.bounds.lo.y,std::max(h.lo.z,b.lo.z)},
                           {std::min(h.hi.x,b.hi.x),source.bounds.hi.y,std::min(h.hi.z,b.hi.z)}};
            if(hole.lo.x<source.bounds.hi.x&&hole.hi.x>source.bounds.lo.x&&
               hole.lo.z<source.bounds.hi.z&&hole.hi.z>source.bounds.lo.z)
                openings.push_back(hole);
        }
        if(openings.empty()){fragments.push_back(source);continue;}
        std::vector<Box> pieces{source.bounds};
        for(const auto& h:openings){
            std::vector<Box> remnant;
            for(const auto b:pieces){
                const Point l{std::max(b.lo.x,h.lo.x),std::max(b.lo.y,h.lo.y),std::max(b.lo.z,h.lo.z)};
                const Point u{std::min(b.hi.x,h.hi.x),std::min(b.hi.y,h.hi.y),std::min(b.hi.z,h.hi.z)};
                if(l.x>=u.x||l.y>=u.y||l.z>=u.z){remnant.push_back(b);continue;}
                auto keep=[&](Point lo,Point hi){
                    if(hi.x-lo.x>.0005f&&hi.y-lo.y>.0005f&&hi.z-lo.z>.0005f)
                        remnant.push_back({lo,hi});
                };
                keep(b.lo,{l.x,b.hi.y,b.hi.z});
                keep({u.x,b.lo.y,b.lo.z},b.hi);
                keep({l.x,b.lo.y,b.lo.z},{u.x,l.y,b.hi.z});
                keep({l.x,u.y,b.lo.z},{u.x,b.hi.y,b.hi.z});
                keep({l.x,l.y,b.lo.z},{u.x,u.y,l.z});
                keep({l.x,l.y,u.z},{u.x,u.y,b.hi.z});
            }
            pieces=std::move(remnant);
        }
        for(const auto b:pieces){
            auto fragment=source;
            fragment.id=FragmentId(source.id,b);
            fragment.bounds=b;
            fragment.source=source.id;
            fragment.original=original;
            fragments.push_back(fragment);
        }
    }
    std::erase_if(sector.lights,[&](RoomLight& lamp){
        if(!bySolid.contains(lamp.host))return false;
        const auto host=std::find_if(fragments.begin(),fragments.end(),[&](const Part& part){
            return part.id==lamp.host||part.source==lamp.host;
        });
        if(host==fragments.end())return true;
        lamp.liveHost=host->id;
        return false;
    });
    for(auto& pane:fragments)if(pane.paneFixture){
        const auto lamp=std::find_if(sector.lights.begin(),sector.lights.end(),[&](const RoomLight& light){
            return light.host==pane.paneFixture;
        });
        pane.paneLens=lamp==sector.lights.end()?Material::LampOff:lamp->lens;
    }
    sector.parts=std::move(fragments);
}

void BuildContactIndex(Sector& sector){
    sector.contactNodes.clear();
    auto& parts=sector.contactParts;
    parts.resize(sector.parts.size());
    std::iota(parts.begin(),parts.end(),uint32_t{0});
    if(parts.empty())return;
    const auto partBounds=[&](uint32_t index)->const Box&{return sector.parts[index].bounds;};
    const auto build=[&](auto&& self,uint32_t first,uint32_t end)->uint32_t{
        Box bounds=partBounds(parts[first]);
        for(uint32_t i=first+1;i<end;++i){
            const auto& p=partBounds(parts[i]);
            bounds.lo={std::min(bounds.lo.x,p.lo.x),std::min(bounds.lo.y,p.lo.y),std::min(bounds.lo.z,p.lo.z)};
            bounds.hi={std::max(bounds.hi.x,p.hi.x),std::max(bounds.hi.y,p.hi.y),std::max(bounds.hi.z,p.hi.z)};
        }
        const auto node=uint32_t(sector.contactNodes.size());
        sector.contactNodes.push_back({bounds,first,end-first,0});
        if(end-first<=8u)return node;
        const float x=bounds.hi.x-bounds.lo.x,y=bounds.hi.y-bounds.lo.y,z=bounds.hi.z-bounds.lo.z;
        const auto axis=x>=std::max(y,z)?&Point::x:y>=z?&Point::y:&Point::z;
        const auto middle=first+(end-first)/2u;
        std::nth_element(parts.begin()+first,parts.begin()+middle,parts.begin()+end,[&](uint32_t a,uint32_t b){
            const auto& left=partBounds(a);
            const auto& right=partBounds(b);
            const auto p=left.lo.*axis+left.hi.*axis,q=right.lo.*axis+right.hi.*axis;
            return p!=q?p<q:a<b;
        });
        self(self,first,middle);
        const auto right=self(self,middle,end);
        sector.contactNodes[node].right=right;
        sector.contactNodes[node].count=0;
        return node;
    };
    build(build,0,uint32_t(parts.size()));
}

int DamageLevel(const Damage& damage){
    return int((damage.part>>16)&0xffu)-2;
}

std::vector<Sector> Build(const Definition& d,const Plan& plan){
    std::vector<std::vector<Damage>> damageByLevel(size_t(d.floors+1));
    for(const auto& damage:plan.damage){
        const int level=DamageLevel(damage);
        if(level>=-1&&level<d.floors)damageByLevel[size_t(level+1)].push_back(damage);
    }
    std::vector<Sector> result;
    result.reserve(size_t(d.floors+1));
    for(int level=-1;level<d.floors;++level){
        auto& sector=result.emplace_back(BuildSector(d,plan,level));
        ApplyDamage(d,sector,damageByLevel[size_t(level+1)]);
        BuildContactIndex(sector);
    }
    return result;
}
}

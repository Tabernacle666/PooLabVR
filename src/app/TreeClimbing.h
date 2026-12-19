#pragma once
#include "BuildingCampus.h"
#include "ClimbPad.h"
#include "SolarPassage.h"
#include "OrganicForest.h"
#include "ForestPopulation.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <memory>

namespace OASIS {
// BETA kinematic climbing. Canopy recipes and resident identities remain
// authoritative; no collider population, physics dependency or GPU route.
class TreeClimbing {
    static constexpr float Gain=2.5f, Arm=.75f, AssistedArm=1.15f, Shoulder=.25f, Reach=.25f;
    static constexpr float GripBegin=.05f,GripLock=.72f,GripRelease=.12f;
    static constexpr float ProneEye=.45f, MaxPitch=3.f*XM_PI/180.f, MaxRoll=2.f*XM_PI/180.f;
    static constexpr float NeckYaw=60.f*XM_PI/180.f, NeckPitch=42.f*XM_PI/180.f;
    struct Grip {
        uint64_t id{};
        uint32_t assembly{},renderId{},placement{};
        XMFLOAT3 local{},localNormal{},point{},normal{};
        XMFLOAT3 axis{},axisPoint{},rawStart{},lastGesture{},shoulderOffset{};
        float pullFloor{},driveYaw{},reach{Arm};
        bool horizontal{},trunk{},branch{},sampled{};
    };
    struct Tree {
        const CanopyAssembly* model{};
        uint32_t assembly{},renderId{};
        Pose pose{};
        float scale{},bound{};
    };
    const SceneData* scene_{};
    const WorldRegistry* world_{};
    std::array<std::optional<Grip>,2> grips_{};
    std::array<std::optional<Grip>,2> previews_{};
    std::array<float,2> gripTravel_{};
    std::array<double,2> nextSearch_{};
    std::array<std::optional<XMFLOAT3>,2> previousHands_{};
    struct Recipe {
        std::vector<ClimbWoodSection> grips;
        std::vector<uint32_t> solid;
        float bound{};
    };
    // Geometry is immutable and shared by both local players. No shared holds.
    std::shared_ptr<std::vector<Recipe>> recipes_;
    std::optional<XMFLOAT3> desktopSample_;
    uint64_t sampledTree_{};
    double refreshWood_{};
    uint64_t lastTree_{};
    // Transient CPU camera contacts, not resident colliders. A capsule
    // encloses the canonical wood segment including both transported rings.
    struct CameraWood {XMFLOAT3 a{},b{};float radius{};};
    std::vector<CameraWood> cameraWood_;
    std::optional<XMFLOAT3> safeCamera_;
    bool cameraProtected_{};
    static constexpr float CameraRadius=.16f,CameraSkin=.003f;
    XMFLOAT4X4 neutral_{};
    XMFLOAT3 body_{},lastHead_{};
    Pose lastRaw_{};
    float goalY_{},pitch_{},roll_{},fallSpeed_{},ground_{};
    float torsoHeading_{},physicalHeading_{},neckYaw_{},lookPitch_{};
    int leadGrip_{-1};
    Coop::ClimbPad pad_;
    std::array<bool,2> restingHand_{};
    bool faceTrunk_{};
    XMFLOAT3 goalXZ_{},traverseDirection_{};
    bool active_{},falling_{},rebase_{};
    double lastTime_{};
    float hangPullGrace_{};
    static XMFLOAT3 Cross3(XMFLOAT3 a,XMFLOAT3 b){
        XMFLOAT3 r;XMStoreFloat3(&r,XMVector3Cross(XMLoadFloat3(&a),XMLoadFloat3(&b)));return r;
    }
    uint64_t TreeId(TerritorialCatalog::Cell c,unsigned ordinal)const{
        if(scene_&&scene_->forestPopulation)
            return scene_->forestPopulation->handles.GripToken(Forest::ContinentalTreeId(*scene_->forestPopulation,c,ordinal));
        return TerritorialCatalog::Identity(TerritorialProducer::Tree,c,2u*ordinal);
    }
    std::optional<Tree> Lookup(uint64_t id)const{
        if(!scene_||!id)return {};
        if(const auto& population=scene_->forestPopulation){
            if(population->handles.GripToken(uint32_t(id))!=id)return {};
            const auto* it=population->Find(uint32_t(id));
            if(!it||it->species>=scene_->canopy.assemblies.size()||it->scale<=0.f)return {};
            const auto a=it->species;
            return Tree{&scene_->canopy.assemblies[a],a,it->id,
                Forest::ContinentalPose(*population,*it),it->scale,recipes_->at(a).bound*it->scale};
        }
        const auto* plant=world_->FindCanopyPlant(id);
        if(!plant||plant->assembly>=scene_->canopy.assemblies.size())return {};
        uint32_t index{};
        const auto* tile=world_->Resident().FindResidentOwner(plant->routes[0],index);
        if(!tile||index>=tile->objects.size())return {};
        const auto& r=tile->objects[index];
        if((!r.enabled&&!r.woodLodHidden)||r.identity!=plant->routes[0]||r.scale.x<=0.f||
           std::abs(r.scale.x-r.scale.y)>.001f||std::abs(r.scale.x-r.scale.z)>.001f)return {};
        return Tree{&scene_->canopy.assemblies[plant->assembly],plant->assembly,r.renderId,
            {{r.position.x,r.position.y,r.position.z},{r.rotation.x,r.rotation.y,r.rotation.z,r.rotation.w}},r.scale.x,r.cellRadius};
    }
    void Place(Grip& g,const Tree& t)const{
        g.point=Transform(Scale(g.local,t.scale),t.pose);
        g.normal=Unit(TransformDirection(g.localNormal,Matrix(t.pose)));
        const auto& p=t.model->placements[g.placement];
        const auto root=Transform(Scale(p.root,t.scale),t.pose);
        const auto tip=Transform(Scale(p.tip,t.scale),t.pose);
        g.axis=Unit(Sub(tip,root));
        g.axisPoint=ClosestAxis(g.point,{root,tip,0.f});
        g.horizontal=std::abs(g.axis.y)<.50f;
        const auto kind=scene_->canopy.parts[p.part].kind;
        g.trunk=kind==CanopyPartKind::Trunk&&!g.horizontal;
        g.branch=kind==CanopyPartKind::Branch||kind==CanopyPartKind::Twig;
    }
    bool Refresh(Grip& g)const{
        const auto t=Lookup(g.id);
        if(!t||t->renderId!=g.renderId)return false;
        if(t->assembly!=g.assembly){
            // Blade-only palette changes do not break a grip if its exact
            // supporting wood segment still exists in the new recipe.
            const auto& old=scene_->canopy.assemblies[g.assembly].placements[g.placement];
            const auto same=[&](const CanopyPartPlacement& p){
                return scene_->canopy.parts[p.part].kind==scene_->canopy.parts[old.part].kind&&
                    Length(Sub(p.root,old.root))<1.e-5f&&Length(Sub(p.tip,old.tip))<1.e-5f&&
                    std::abs(p.radius0-old.radius0)<1.e-5f&&std::abs(p.radius1-old.radius1)<1.e-5f;
            };
            const auto it=std::find_if(t->model->placements.begin(),t->model->placements.end(),same);
            if(it==t->model->placements.end())return false;
            g.placement=uint32_t(it-t->model->placements.begin());g.assembly=t->assembly;
        }
        Place(g,*t);return true;
    }
    // Intersect the radial ray with the same two-triangle ring strips
    // used by OrganicForest::Triangles::Tube (including transported frames).
    static bool Surface(const CanopyPartPlacement& p,const ClimbWoodSection& s,
                        XMFLOAT3 origin,XMFLOAT3 dir,XMFLOAT3& point,XMFLOAT3& normal){
        const auto ring=[&](unsigned i,bool end){
            const float angle=XM_2PI*float(i)/float(s.sides);
            const auto axis=end?s.axis1:s.axis0,side=end?s.side1:s.side0;
            const auto n=Add(Scale(side,std::cos(angle)),Scale(Cross3(axis,side),std::sin(angle)));
            return Add(end?p.tip:p.root,Scale(Unit(n),end?p.radius1:p.radius0));
        };
        float best=1.e8f;
        auto tri=[&](XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c){
            const auto e1=Sub(b,a),e2=Sub(c,a),q=Cross3(dir,e2);
            const float det=Dot(e1,q);if(std::abs(det)<1.e-9f)return;
            const auto v=Sub(origin,a);const float u=Dot(v,q)/det;
            if(u<-.0001f||u>1.0001f)return;
            const auto k=Cross3(v,e1);const float w=Dot(dir,k)/det;
            if(w<-.0001f||u+w>1.0001f)return;
            const float t=Dot(e2,k)/det;
            if(t<0.f||t>=best)return;
            best=t;point=Add(origin,Scale(dir,t));normal=Unit(Cross3(e1,e2));
            if(Dot(normal,dir)<0.f)normal=Scale(normal,-1.f);
        };
        if(!s.sides)return false;
        for(unsigned i=0;i<s.sides;++i){
            const auto aa=ring(i,false),ab=ring(i+1u,false),ba=ring(i,true),bb=ring(i+1u,true);
            tri(aa,ab,bb);tri(aa,bb,ba);
        }
        return best<1.e8f;
    }
    std::optional<Grip> Acquire(const BuildingCampus& building,XMFLOAT3 target,XMFLOAT3 shoulder,
                                uint64_t preferred,const Grip* support,bool assist)const{
        const auto cell=building.Territory().LocatePlant(target,scene_&&scene_->forestPopulation);
        float best=1.e8f;
        std::optional<Grip> found;
        auto inspect=[&](uint64_t id){
            const auto t=Lookup(id);if(!t||Length(Sub(target,t->pose.p))>t->bound+Reach+AssistedArm)return;
            const auto inverse=XMMatrixInverse(nullptr,Matrix(t->pose));
            const auto local=Scale(TransformPoint(target,inverse),1.f/t->scale);
            const auto localShoulder=Scale(TransformPoint(shoulder,inverse),1.f/t->scale);
            for(const auto& section:recipes_->at(t->assembly).grips){
                const auto& p=t->model->placements[section.placement];
                const auto axis=Sub(p.tip,p.root);const float len2=Dot(axis,axis);
                if(len2<1.e-8f)continue;
                const float u=std::clamp(Dot(Sub(local,p.root),axis)/len2,.002f,.998f);
                const auto center=Add(p.root,Scale(axis,u));
                const auto radial=Sub(local,center);const auto tangent=Unit(axis);
                const auto radialPlane=Sub(radial,Scale(tangent,Dot(radial,tangent)));
                const float radius=std::lerp(p.radius0,p.radius1,u);
                if(radius*t->scale<.015f)continue;
                const float shell=std::max(0.f,Length(radialPlane)-radius)*t->scale;
                const float axial=std::abs(Dot(radial,tangent))*t->scale;
                const float tolerance=assist?.70f:Reach;
                if(std::hypot(shell,axial)>tolerance+.03f)continue;
                auto direction=radialPlane;
                // If the hand penetrates wood, prefer the player's side,
                // not an arbitrary point on the far side of the trunk.
                if(Length(radialPlane)<radius*.90f){
                    const auto fromBody=Sub(localShoulder,center);
                    const auto outward=Sub(fromBody,Scale(tangent,Dot(fromBody,tangent)));
                    if(Length(outward)>1.e-5f)direction=outward;
                }
                if(Length(direction)<1.e-5f)direction=section.side0;
                Grip g{};g.id=id;g.assembly=t->assembly;g.renderId=t->renderId;g.placement=section.placement;
                if(!Surface(p,section,center,Unit(direction),g.local,g.localNormal))continue;
                Place(g,*t);
                const float reach=Length(Sub(g.point,shoulder));
                if(reach>AssistedArm)continue;
                const bool inside=Length(radialPlane)<radius&&axial<.02f;
                const float dist=inside?0.f:Length(Sub(g.point,target));
                if(!assist&&dist>Reach)continue;
                if(assist&&support&&Length(Sub(g.point,support->point))<.12f)continue;
                const float score=dist+.025f*reach+(id==preferred?0.f:.035f);
                if(score>=best)continue;
                g.reach=std::max(Arm,reach+.02f);
                best=score;found=g;
            }
        };
        if(preferred)inspect(preferred);
        if(found||assist||!cell)return found;
        // A fixed neighbourhood, and only while attempting a new grip.
        for(int dz=-2;dz<=2;++dz)for(int dx=-2;dx<=2;++dx){
            const TerritorialCatalog::Cell c{cell->x+dx,cell->z+dz,cell->face};
            if(!scene_->forestPopulation&&!TerritorialCatalog::Valid(c))continue;
            for(unsigned ordinal=0;ordinal<(scene_->forestPopulation?Forest::TreeSlotsPerCell:2u);++ordinal){
                const auto id=TreeId(c,ordinal);
                if(id!=preferred)inspect(id);
            }
        }
        return found;
    }
    XMFLOAT3 ShoulderPoint()const{return Add(body_,{0.f,-Shoulder,0.f});}
    XMFLOAT3 VirtualHand(const Pose& raw,const Pose& hand,bool amplify)const{
        const auto rig=ViewRig(raw);
        const auto p=TransformPoint(hand.p,rig);
        if(!amplify)return p;
        const auto h=TransformPoint(raw.p,rig);
        // Amplify the available upward reach relative to the shoulder, not
        // the absolute room-space controller height. Bound the virtual arm.
        const auto shoulder=Add(h,{0.f,-Shoulder,0.f});
        auto delta=Sub(p,shoulder);
        delta.y*=Gain;
        const float length=Length(delta);
        if(length>AssistedArm)delta=Scale(delta,AssistedArm/length);
        return Add(shoulder,delta);
    }
    void MoveBody(XMFLOAT3 next){
        const auto d=Sub(next,body_);body_=next;
        XMStoreFloat4x4(&neutral_,XMLoadFloat4x4(&neutral_)*XMMatrixTranslation(d.x,d.y,d.z));
    }
    void Bounds(XMFLOAT3 body,float& lo,float& hi)const{
        lo=ground_+ProneEye;hi=1.e8f;
        for(const auto& g:grips_)if(g){
            const float dx=g->point.x-body.x-g->shoulderOffset.x,dz=g->point.z-body.z-g->shoulderOffset.z;
            const float remaining=g->reach*g->reach-dx*dx-dz*dz;
            if(remaining<0.f){lo=1.f;hi=0.f;return;}
            const float vertical=std::sqrt(remaining);
            lo=std::max(lo,g->point.y+Shoulder-vertical);
            hi=std::min(hi,g->point.y+Shoulder+vertical);
        }
    }
    void MoveShoulder(const Coop::ClimbPad::Sticks& sticks,float dt,const Pose& raw,
                      const BuildingCampus& building,double time){
        const unsigned held=(grips_[0]?1u:0u)|(grips_[1]?2u:0u);
        const auto step=pad_.Step(held,sticks,dt);
        if(pad_.shoulder<0)return;
        if(leadGrip_!=pad_.shoulder)FollowGrip(pad_.shoulder,raw);
        if(step.x==0.f&&step.y==0.f)return;
        const auto& lead=*grips_[pad_.shoulder];
        const auto right=TransformDirection({1.f,0.f,0.f},XMMatrixRotationY(lead.driveYaw));
        auto delta=Add(Scale(right,step.x),{0.f,step.y,0.f});
        // Work directly from the current pose. A neutral stick has no
        // pending target, and reversing at full extension reacts immediately.
        const auto offset=[&](const Grip& g){
            return Sub(Add(ShoulderPoint(),g.shoulderOffset),g.point);
        };
        const auto arm=offset(lead);
        // Intersect the arm's reach sphere with the shoulder's movement
        // plane. This preserves lateral motion at full vertical extension.
        const float x=Dot(arm,right),y=arm.y;
        const float radius=std::sqrt(std::max(0.f,lead.reach*lead.reach-Dot(arm,arm)+x*x+y*y));
        const float distance=std::hypot(x+step.x,y+step.y);
        if(distance>radius&&distance>0.f){
            const float scale=radius/distance;
            delta=Add(Scale(right,(x+step.x)*scale-x),{0.f,(y+step.y)*scale-y,0.f});
        }
        delta.y=std::max(delta.y,ground_+ProneEye-body_.y);
        const auto safe=DesktopCamera(building,Add(body_,delta),time);
        delta=Sub(safe,body_);
        if(Length(Add(arm,delta))>lead.reach+.0001f)return;
        // The previous palm stays planted while in reach, but must
        // neither pin the new shoulder nor stretch beyond arm length.
        const unsigned other=1u-unsigned(pad_.shoulder);
        if(grips_[other]&&Length(Add(offset(*grips_[other]),delta))>grips_[other]->reach+.0001f){
            grips_[other].reset();
            restingHand_[other]=true;
            gripTravel_[other]=0.f;
        }
        MoveBody(Add(body_,delta));
    }
    static XMFLOAT3 ClosestAxis(XMFLOAT3 p,const CameraWood& w){
        const auto axis=Sub(w.b,w.a);const float l2=Dot(axis,axis);
        return Add(w.a,Scale(axis,l2>1.e-10f?std::clamp(Dot(Sub(p,w.a),axis)/l2,0.f,1.f):0.f));
    }
    bool CameraClear(XMFLOAT3 p,float radius)const{
        for(const auto& w:cameraWood_){
            const auto d=Sub(p,ClosestAxis(p,w));const float r=w.radius+radius;
            if(Dot(d,d)<r*r)return false;
        }
        return true;
    }
    XMFLOAT3 PushCameraOut(XMFLOAT3 p,XMFLOAT3 preferred,float radius)const{
        for(unsigned pass=0;pass<16;++pass){
            float deepest=0.f;XMFLOAT3 correction{};
            for(const auto& w:cameraWood_){
                const auto center=ClosestAxis(p,w);
                auto d=Sub(p,center);const float len=Length(d),r=w.radius+radius+CameraSkin;
                if(r-len<=deepest)continue;
                if(len<1.e-5f){
                    d=Sub(preferred,ClosestAxis(preferred,w));
                    if(Length(d)<1.e-5f){
                        const auto axis=Unit(Sub(w.b,w.a));
                        d=Cross3(axis,std::abs(axis.y)>.9f?XMFLOAT3{1,0,0}:XMFLOAT3{0,1,0});
                        if(Length(d)<1.e-5f)d={1,0,0};
                    }
                }
                deepest=r-len;correction=Scale(Unit(d),deepest);
            }
            if(deepest<=0.f)break;
            p=Add(p,correction);
        }
        return p;
    }
    // Exact sweep against the conservative capsule: cylinder plus endpoint
    // spheres. t is the fraction of the requested camera displacement.
    static float HitCameraWood(XMFLOAT3 start,XMFLOAT3 delta,const CameraWood& w,float radius){
        const float r=w.radius+radius;
        float hit=2.f;
        const float aa=Dot(delta,delta);
        if(aa<1.e-12f)return hit;
        auto sphere=[&](XMFLOAT3 center){
            const auto v=Sub(start,center);
            const float b=Dot(v,delta),c=Dot(v,v)-r*r;
            const float disc=b*b-aa*c;
            if(disc<0.f||b>=0.f)return;
            const float t=(-b-std::sqrt(disc))/aa;
            if(t>=0.f&&t<=1.f)hit=std::min(hit,t);
        };
        sphere(w.a);sphere(w.b);
        const auto ab=Sub(w.b,w.a);const float len=Length(ab);
        if(len>1.e-5f){
            const auto axis=Scale(ab,1.f/len),v=Sub(start,w.a);
            const float z=Dot(v,axis),dz=Dot(delta,axis);
            const auto m=Sub(v,Scale(axis,z)),d=Sub(delta,Scale(axis,dz));
            const float a=Dot(d,d),b=Dot(m,d),c=Dot(m,m)-r*r;
            const float disc=b*b-a*c;
            if(a>1.e-12f&&b<0.f&&disc>=0.f){
                const float t=(-b-std::sqrt(disc))/a,y=z+t*dz;
                if(t>=0.f&&t<=1.f&&y>=0.f&&y<=len)hit=std::min(hit,t);
            }
        }
        return hit;
    }
    XMFLOAT3 ConstrainCamera(XMFLOAT3 desired,XMFLOAT3 previous,float radius)const{
        auto start=PushCameraOut(previous,previous,radius);
        if(!CameraClear(start,radius)){
            // A rare overlapping fork may need a fresh escape direction.
            // Search outside the union, never choose a point inside wood.
            float best=1.e8f;std::optional<XMFLOAT3> escape;
            for(unsigned ring=1;ring<=8&&!escape;++ring){
                for(unsigned k=0;k<18;++k){
                    const float angle=XM_2PI*float(k%8u)/8.f;
                    const XMFLOAT3 dir=k<16u?Unit(XMFLOAT3{std::cos(angle),k<8u?0.f:.65f,std::sin(angle)}):
                        XMFLOAT3{0.f,k==16u?1.f:-1.f,0.f};
                    const auto q=PushCameraOut(Add(previous,Scale(dir,.25f*float(ring))),previous,radius);
                    if(!CameraClear(q,radius))continue;
                    const float d=Length(Sub(q,previous));
                    if(d<best){best=d;escape=q;}
                }
            }
            if(escape)start=*escape;
        }
        auto pos=start;
        auto target=desired;
        for(unsigned slide=0;slide<4;++slide){
            const auto delta=Sub(target,pos);const float len=Length(delta);
            if(len<1.e-5f)break;
            float hit=2.f;const CameraWood* contact=nullptr;
            for(const auto& w:cameraWood_){
                const float t=HitCameraWood(pos,delta,w,radius);
                if(t<hit){hit=t;contact=&w;}
            }
            if(!contact){if(CameraClear(target,radius))pos=target;break;}
            const auto impact=Add(pos,Scale(delta,hit));
            const auto normal=Unit(Sub(impact,ClosestAxis(impact,*contact)));
            pos=Add(pos,Scale(delta,std::max(0.f,hit-CameraSkin/len)));
            auto rest=Sub(target,impact);
            const float inward=Dot(rest,normal);
            if(inward<0.f)rest=Sub(rest,Scale(normal,inward));
            target=Add(pos,rest);
        }
        return CameraClear(pos,radius)?pos:start;
    }
    void GatherCameraWood(const BuildingCampus& building,XMFLOAT3 from,XMFLOAT3 to){
        cameraWood_.clear();
        const auto mid=Scale(Add(from,to),.5f);
        // Include a margin for the late-located HMD. The active tree is
        // always queried even when its leaning crown crosses a tile border.
        const float reach=.5f*Length(Sub(to,from))+1.5f;
        std::array<uint64_t,2u*25u*Forest::TreeSlotsPerCell+4u> visited{};size_t count=0;
        auto inspect=[&](uint64_t id){
            if(!id||std::find(visited.begin(),visited.begin()+count,id)!=visited.begin()+count)return;
            if(count==visited.size())return;
            visited[count++]=id;
            const auto t=Lookup(id);if(!t||Length(Sub(mid,t->pose.p))>t->bound+reach)return;
            const auto local=Scale(TransformPoint(mid,XMMatrixInverse(nullptr,Matrix(t->pose))),1.f/t->scale);
            for(const auto index:recipes_->at(t->assembly).solid){
                const auto& p=t->model->placements[index];
                const float r=std::max(p.radius0,p.radius1);
                const CameraWood model{p.root,p.tip,r};
                if(Length(Sub(local,ClosestAxis(local,model)))>r+reach/t->scale)continue;
                cameraWood_.push_back({Transform(Scale(p.root,t->scale),t->pose),
                    Transform(Scale(p.tip,t->scale),t->pose),r*t->scale});
            }
        };
        inspect(lastTree_);for(const auto& g:grips_)if(g)inspect(g->id);
        const auto visit=[&](XMFLOAT3 p){
            const auto cell=building.Territory().LocatePlant(p,scene_&&scene_->forestPopulation);if(!cell)return;
            for(int dz=-2;dz<=2;++dz)for(int dx=-2;dx<=2;++dx){
                const TerritorialCatalog::Cell c{cell->x+dx,cell->z+dz,cell->face};
                if(!scene_->forestPopulation&&!TerritorialCatalog::Valid(c))continue;
                for(unsigned o=0;o<(scene_->forestPopulation?Forest::TreeSlotsPerCell:2u);++o)inspect(TreeId(c,o));
            }
        };
        visit(from);visit(to);
    }
    static float Heading(XMFLOAT3 forward){return std::atan2(forward.x,forward.z);}
    static float AngleDelta(float angle){return std::remainder(angle,XM_2PI);}
    void FollowGrip(int hand,const Pose& raw){
        leadGrip_=hand;
        faceTrunk_=hand>=0&&grips_[size_t(hand)]->trunk;
        if(!faceTrunk_)return;
        physicalHeading_=Heading(TransformDirection({0.f,0.f,1.f},Matrix(raw)));
        torsoHeading_=Heading(TransformDirection({0.f,0.f,1.f},Matrix(raw)*XMLoadFloat4x4(&neutral_)));
        neckYaw_=0.f;
    }
    void UpdateLook(const Pose& raw,XMFLOAT2 turn,float speed,float dt,float alpha){
        const auto base=XMLoadFloat4x4(&neutral_);
        const auto head=TransformPoint(raw.p,base);
        float yaw=turn.x*speed*dt;
        lookPitch_=std::clamp(lookPitch_-turn.y*speed*dt,-.42f*XM_PI,.42f*XM_PI);
        if(faceTrunk_&&leadGrip_>=0&&grips_[size_t(leadGrip_)]){
            const auto physical=TransformDirection({0.f,0.f,1.f},Matrix(raw));
            const float headYaw=AngleDelta(Heading(physical)-physicalHeading_);
            const float headPitch=std::asin(std::clamp(physical.y,-1.f,1.f));
            neckYaw_+=yaw;
            if(std::abs(AngleDelta(headYaw+neckYaw_))>NeckYaw||
               std::abs(headPitch-lookPitch_)>NeckPitch)faceTrunk_=false;
            else{
                const auto inward=Sub(grips_[size_t(leadGrip_)]->axisPoint,body_);
                if(std::hypot(inward.x,inward.z)>.05f){
                    const float follow=AngleDelta(Heading(inward)-torsoHeading_)*alpha;
                    torsoHeading_+=follow;yaw+=follow;
                }
            }
        }
        if(yaw!=0.f)XMStoreFloat4x4(&neutral_,base*XMMatrixTranslation(-head.x,-head.y,-head.z)*
            XMMatrixRotationY(yaw)*XMMatrixTranslation(head.x,head.y,head.z));
    }
    XMMATRIX ViewRig(const Pose& raw)const{
        // Keep the reaching hand aligned with its rendered glove during freelook.
        // Held hands and their motion samples stay in the climbing frame.
        const auto p=raw.p;
        return XMMatrixTranslation(-p.x,-p.y,-p.z)*
            XMMatrixRotationX(pitch_+lookPitch_)*XMMatrixRotationZ(roll_)*
            XMMatrixTranslation(p.x,p.y,p.z)*XMLoadFloat4x4(&neutral_);
    }
    void Publish(const Pose& raw,XMFLOAT4X4& out){
        const auto rig=ViewRig(raw);
        XMStoreFloat4x4(&out,rig);
        lastHead_=TransformPoint(raw.p,rig);lastRaw_=raw;
    }
public:
    enum class Result {None,Climbing,Falling,Landed};
    void Bind(const SceneData& scene,const WorldRegistry& world){
        scene_=&scene;world_=&world;
        recipes_=std::make_shared<std::vector<Recipe>>();
        recipes_->reserve(scene.canopy.assemblies.size());
        for(const auto& a:scene.canopy.assemblies){
            auto& recipe=recipes_->emplace_back();
            recipe.grips=BuildClimbWoodSections(scene.canopy,a);
            for(uint32_t i=0;i<a.placements.size();++i)
                if(scene.canopy.parts[a.placements[i].part].sides)recipe.solid.push_back(i);
            float radius=0.f;
            for(const auto mesh:a.meshes){
                const auto b=scene.meshes.ranges.at(mesh).bounds;
                radius=std::max(radius,Length({b.x,b.y,b.z})+b.w);
            }
            recipe.bound=radius;
        }
    }
    void ResetDesktopCamera(){safeCamera_.reset();desktopSample_.reset();}
    XMFLOAT3 DesktopCamera(const BuildingCampus& building,XMFLOAT3 eye,double time){
        if(!scene_||!scene_->forestPopulation)return eye;
        const auto previous=safeCamera_.value_or(eye);
        // Static wood in couch play. Gather has a 1.5 m margin, so reuse
        // nearby capsules during small steps, turns and hand exchanges.
        if(!desktopSample_||sampledTree_!=lastTree_||time>=refreshWood_||
           Length(Sub(eye,*desktopSample_))>.65f||Length(Sub(previous,*desktopSample_))>.65f){
            GatherCameraWood(building,previous,eye);
            desktopSample_=eye;sampledTree_=lastTree_;
            refreshWood_=time+.25; // Newly streamed pages when standing still.
        }
        // Reserve a 16 cm head and another 5 cm between it and the bark.
        constexpr float clearance=CameraRadius+.05f;
        auto safe=ConstrainCamera(eye,previous,clearance);
        if(!CameraClear(safe,clearance)){
            // An overlapping fork or first frame inside a trunk can leave
            // no valid prior sample. Walk out past the outermost capsule.
            safe=previous;
            if(!CameraClear(safe,clearance)){
                for(const auto& w:cameraWood_)
                    safe.y=std::max(safe.y,std::max(w.a.y,w.b.y)+w.radius+clearance+CameraSkin);
                safe=ConstrainCamera(eye,safe,clearance);
            }
        }
        safeCamera_=safe;
        return safe;
    }
    // Early constraint for scene preparation, then the same solid set for
    // the final stereo locate. Only the camera transform is corrected:
    // grips, pull samples and virtual body remain in their original frame.
    void BeginCameraFrame(){cameraProtected_=false;if(!active_)safeCamera_.reset();}
    void ProtectCamera(const BuildingCampus& building,const Pose& raw,XMFLOAT4X4& rig){
        const auto desired=TransformPoint(raw.p,XMLoadFloat4x4(&rig));
        const auto previous=safeCamera_.value_or(desired);
        GatherCameraWood(building,previous,desired);
        const auto safe=ConstrainCamera(desired,previous,CameraRadius);
        const auto d=Sub(safe,desired);
        XMStoreFloat4x4(&rig,XMLoadFloat4x4(&rig)*XMMatrixTranslation(d.x,d.y,d.z));
        safeCamera_=safe;cameraProtected_=true;
    }
    void ProtectLastCamera(){cameraProtected_=safeCamera_.has_value();}
    bool LateCamera(XMFLOAT3& desired,float radius){
        if(!cameraProtected_||!safeCamera_)return true;
        // The late pose must not leave the neighbourhood selected earlier.
        const auto delta=Sub(desired,*safeCamera_);
        if(Length(delta)>1.f)desired=Add(*safeCamera_,Scale(Unit(delta),1.f));
        radius=std::max(CameraRadius,radius);
        desired=ConstrainCamera(desired,*safeCamera_,radius);
        return CameraClear(desired,radius);
    }
    bool Previewing()const{return previews_[0].has_value()||previews_[1].has_value();}
    XMFLOAT3 ApproachTrunk(XMFLOAT3 eye,float dt)const{
        // Advance with the reaching hands, never target a distant tree or
        // follow an overhead branch. Stop short of the camera guard.
        for(const auto& hold:previews_)if(hold&&hold->trunk){
            auto toward=Sub(hold->axisPoint,eye);toward.y=0.f;
            const float distance=Length(toward);
            const float gap=distance-Length(Sub(hold->point,hold->axisPoint));
            if(gap>.32f){
                const float advance=std::min(2.2f*std::clamp(dt,0.f,.05f),(gap-.32f)*(1.f-std::exp(-dt/.055f)));
                return Add(eye,Scale(toward,advance/distance));
            }
            break;
        }
        return eye;
    }
    void ClearPreview(){previews_={};gripTravel_={};previousHands_={};nextSearch_={};}
    void ReleaseForRespawn(){pad_={};restingHand_={};grips_={};ClearPreview();active_=falling_=rebase_=false;lastTime_=0.;lastTree_=0;pitch_=roll_=fallSpeed_=lookPitch_=0.f;leadGrip_=-1;faceTrunk_=false;cameraProtected_=false;safeCamera_.reset();cameraWood_.clear();}
    bool Active()const{return active_;}
    std::array<uint32_t,2> ForestSpomTargets()const{
        std::array<uint32_t,2> ids{};
        if(!active_||!scene_||!scene_->forestPopulation)return ids;
        for(unsigned h=0;h<2u;++h)if(grips_[h])ids[h]=grips_[h]->renderId;
        if(!ids[0]&&!ids[1]&&falling_&&Lookup(lastTree_))ids[0]=uint32_t(lastTree_);
        return ids;
    }
    XMFLOAT3 NominalLandedBody()const{return Add(body_,{0.f,1.20f,0.f});}
    void TrackingChanged(bool unknown){
        for(auto& g:grips_)if(g)g->sampled=false;
        ClearPreview();lastTime_=0.;rebase_|=unknown&&active_;
    }
    Result Step(const FrameInput& in,const Pose& raw,ActionId grab,ActionId hands,
                BuildingCampus& building,FXMMATRIX walking,bool allow,XMFLOAT2 turn,float yawSpeed,XMFLOAT4X4& out,
                std::optional<float> padGround=std::nullopt,const Coop::ClimbPad::Sticks& sticks={}){
        if(!scene_||!world_)return Result::None;
        const bool starting=!active_;
        if(starting){
            pad_={};restingHand_={};
            if(!allow||!in.focused){ClearPreview();return Result::None;}
            XMStoreFloat4x4(&neutral_,walking);
            body_=TransformPoint(raw.p,walking);
            const auto ground=padGround?padGround:building.GroundHeight(body_);
            if(!ground){ClearPreview();return Result::None;}
            ground_=*ground;goalY_=body_.y;goalXZ_=body_;
            lastTree_=0;traverseDirection_={};leadGrip_=-1;hangPullGrace_=0.f;faceTrunk_=false;lookPitch_=0.f;
        }
        if(rebase_){
            const auto yaw=[](const Pose& pose){
                const auto f=TransformDirection({0.f,0.f,1.f},Matrix(pose));return std::atan2(f.x,f.z);
            };
            const auto basis=FromMatrix(XMLoadFloat4x4(&neutral_));
            const auto rotation=XMMatrixRotationQuaternion(XMLoadFloat4(&basis.q));
            XMStoreFloat4x4(&neutral_,XMMatrixTranslation(-raw.p.x,-raw.p.y,-raw.p.z)*
                XMMatrixRotationY(yaw(lastRaw_)-yaw(raw))*rotation*
                XMMatrixTranslation(lastHead_.x,lastHead_.y,lastHead_.z));
            FollowGrip(leadGrip_,raw);
            rebase_=false;
        }
        const double elapsed=lastTime_?in.time-lastTime_:0.;
        const float dt=in.focused&&elapsed>0.&&elapsed<=.25?float(std::min(elapsed,.05)):0.f;
        lastTime_=in.time;
        const float alpha=1.f-std::exp(-dt/.10f);
        if(!in.focused){
            for(auto& g:grips_)if(g)g->sampled=false;
            ClearPreview();
            if(!active_)return Result::None;
            Publish(raw,out);return falling_?Result::Falling:Result::Climbing;
        }
        bool released=false,newGrip=false;
        for(unsigned h=0;h<2;++h)if(grips_[h]){
            if((in.State(grab).active[h]&&in.Analog(grab,h)<=GripRelease)||!Refresh(*grips_[h])){
                lastTree_=grips_[h]->id;grips_[h].reset();released=true;
            }
        }
        for(unsigned h=0;h<2;++h){
            const auto& hand=in.PoseState(hands,h);
            const float value=std::clamp(in.Analog(grab,h),0.f,1.f);
            // An outstretched passive hand cannot steal control every
            // frame. A fresh squeeze, or release of the lead, rearms it.
            if(restingHand_[h]){
                if(value>GripRelease&&grips_[1u-h])continue;
                if(value>=GripLock)gripTravel_[h]=1.f;
                restingHand_[h]=false;previousHands_[h].reset();nextSearch_[h]=0.;
            }
            const auto physical=hand.tracked?std::optional<XMFLOAT3>(VirtualHand(raw,hand.pose,false)):std::nullopt;
            const auto prev=previousHands_[h];previousHands_[h]=physical;
            if(grips_[h]){previews_[h].reset();gripTravel_[h]=1.f;continue;}
            if(!hand.tracked||value<=GripBegin){
                previews_[h].reset();gripTravel_[h]=0.f;nextSearch_[h]=0.;continue;
            }
            auto& candidate=previews_[h];
            const auto* support=grips_[1u-h]?&*grips_[1u-h]:nullptr;
            const uint64_t preferred=support?support->id:lastTree_;
            const auto shoulderOffset=padGround?TransformDirection({h?.155f:-.155f,0.f,0.f},
                XMLoadFloat4x4(&neutral_)):XMFLOAT3{};
            const auto shoulder=Add(ShoulderPoint(),shoulderOffset);
            if(candidate&&(!Refresh(*candidate)||Length(Sub(candidate->point,shoulder))>AssistedArm+(padGround?0.f:.10f))){
                candidate.reset();nextSearch_[h]=0.;
            }
            if(!candidate&&in.time>=nextSearch_[h]){
                // Do not scan the forest every render frame for a grip held
                // in open air. The first intentional squeeze is immediate.
                nextSearch_[h]=in.time+(falling_?.025:.05);
                const bool resting=support&&hand.pose.p.y-raw.p.y<-.45f;
                if(!padGround&&!resting)candidate=Acquire(building,*physical,shoulder,preferred,support,false);
                // A gamepad supplies no physical Z travel. Sweep the virtual
                // palm out from the shoulder, still using exact ring hits.
                if(padGround&&!resting){
                    const auto reach=Sub(*physical,shoulder);
                    for(float scale:{.40f,1.f,1.65f}){
                        const auto forward=TransformDirection({0,0,1},ViewRig(raw));
                        auto target=Add(*physical,Scale(forward,(scale-1.f)*Dot(reach,forward)));
                        target.y=physical->y;
                        candidate=Acquire(building,target,shoulder,preferred,support,false);
                        if(candidate)break;
                    }
                }
                // A swept sample accepts a controller that crossed the bark
                // between frames, without needing a perfect outside pose.
                if(!candidate&&!resting&&prev&&Length(Sub(*physical,*prev))<.85f){
                    for(float t:{.25f,.50f,.75f}){
                        candidate=Acquire(building,Add(*prev,Scale(Sub(*physical,*prev),t)),shoulder,preferred,support,false);
                        if(candidate)break;
                    }
                }
                if(!candidate&&active_){
                    const auto virtualHand=VirtualHand(raw,hand.pose,true);
                    if(!resting)candidate=Acquire(building,virtualHand,shoulder,preferred,support,false);
                    if(!candidate&&support){
                        // A free hand may rest on a thigh. A deliberate grip
                        // selects a nearby next hold on the supporting tree.
                        auto target=Add(support->point,{0.f,.36f,0.f});
                        if(support->horizontal){
                            auto along=support->axis;along.y=0.f;along=Unit(along);
                            const auto right=TransformDirection({h?1.f:-1.f,0.f,0.f},XMLoadFloat4x4(&neutral_));
                            const auto preferredDirection=Length(traverseDirection_)>.1f?traverseDirection_:right;
                            if(Dot(along,preferredDirection)<0.f)along=Scale(along,-1.f);
                            auto requested=Sub(virtualHand,support->point);requested.y=0.f;
                            // An explicit reach may reverse direction; resting
                            // hands keep the established traverse direction.
                            if(!resting&&Length(requested)>.25f&&Dot(Unit(requested),along)<-.55f)
                                along=Scale(along,-1.f);
                            target=Add(support->point,Scale(along,.38f));
                        }
                        candidate=Acquire(building,target,shoulder,preferred,support,true);
                        if(!candidate&&resting)candidate=Acquire(building,*physical,shoulder,preferred,support,false);
                    }
                    // Falling: do not invent a distant hold. A press can catch
                    // wood within assisted reach, even if the hand is on a lap.
                    if(!candidate&&falling_&&preferred)
                        candidate=Acquire(building,shoulder,shoulder,preferred,nullptr,true);
                }
            }
            if(!candidate){gripTravel_[h]=0.f;continue;}
            const float latch=falling_?.48f:GripLock;
            const float desired=std::clamp((value-GripBegin)/(latch-GripBegin),0.f,1.f);
            // Full digital squeezes must still show the glove approaching.
            // A falling re-grab retains the original instantaneous catch.
            gripTravel_[h]=padGround&&!falling_?std::min(desired,gripTravel_[h]+dt/.18f):desired;
            if(value<latch||gripTravel_[h]<1.f)continue;
            auto g=*candidate;
            g.shoulderOffset=shoulderOffset;
            g.reach=std::max(Arm,Length(Sub(g.point,shoulder))+.025f);
            if(padGround)g.reach=std::min(AssistedArm,g.reach);
            g.driveYaw=Heading(TransformDirection({0.f,0.f,1.f},XMLoadFloat4x4(&neutral_)));
            g.rawStart=Sub(hand.pose.p,raw.p);g.sampled=true;
            grips_[h]=g;
            float lo{},hi{};Bounds(body_,lo,hi);
            if(lo>hi){grips_[h].reset();continue;}
            candidate.reset();gripTravel_[h]=1.f;
            if(support&&g.horizontal){
                auto d=Sub(g.point,support->point);d.y=0.f;
                if(Length(d)>.12f)traverseDirection_=Unit(d);
            }
            lastTree_=g.id;newGrip=true;active_=true;
            FollowGrip(int(h),raw);
            if(falling_){falling_=false;fallSpeed_=0.f;goalY_=body_.y;goalXZ_=body_;}
        }
        if(!active_)return Result::None;
        if(leadGrip_>=0&&!grips_[size_t(leadGrip_)])
            FollowGrip(grips_[0]?0:grips_[1]?1:-1,raw);
        if(!grips_[0]&&!grips_[1]&&!falling_){
            falling_=true;fallSpeed_=0.f;goalY_=body_.y;goalXZ_=body_;
        }
        if(padGround){
            if(falling_)pad_={};
            else MoveShoulder(sticks,dt,raw,building,in.time);
        }else if(!falling_){
            float lo{},hi{};Bounds(body_,lo,hi);
            if(lo>hi){
                // Losing a wood route/constraint is not a controller-position
                // penalty. Keep any individually valid supporting hand.
                for(unsigned h=0;h<2;++h)if(grips_[h]){
                    const auto other=1u-h;
                    if(!grips_[other])continue;
                    const auto save=grips_[other];grips_[other].reset();Bounds(body_,lo,hi);
                    if(lo<=hi){released=true;break;}
                    grips_[other]=save;
                }
                Bounds(body_,lo,hi);
                if(lo>hi){grips_={};falling_=true;fallSpeed_=0.f;}
            }
            if(!falling_){
                if(released){
                    // No artificial .75 m drop at hand transfer. The
                    // remaining anchor holds the current body position.
                    goalY_=body_.y;goalXZ_=body_;
                }
                float pull=0.f,effortDistance=0.f;unsigned arm=0;
                XMFLOAT3 strafe{};
                for(unsigned h=0;h<2;++h)if(auto& g=grips_[h]){
                    const auto& hand=in.PoseState(hands,h);
                    if(!hand.tracked||dt==0.f){g->sampled=false;continue;}
                    const auto current=Sub(hand.pose.p,raw.p);
                    if(!g->sampled){
                        g->rawStart=current;g->lastGesture={};g->pullFloor=0.f;g->sampled=true;
                        g->driveYaw=Heading(TransformDirection({0.f,0.f,1.f},XMLoadFloat4x4(&neutral_)));
                        continue;
                    }
                    const auto deadband=[](float x){return std::copysign(std::max(0.f,std::abs(x)-.006f),x);};
                    const auto delta=Sub(g->rawStart,current);
                    const auto gesture=XMFLOAT3{deadband(delta.x),deadband(delta.y),deadband(delta.z)};
                    const auto increment=Sub(gesture,g->lastGesture);
                    g->lastGesture=gesture;
                    // Branch holds can extend again without releasing the grip.
                    const float dy=g->branch||g->horizontal?increment.y:std::max(0.f,gesture.y-g->pullFloor);
                    g->pullFloor=std::max(g->pullFloor,gesture.y);
                    const auto step=TransformDirection({increment.x,0.f,increment.z},XMMatrixRotationY(g->driveYaw));
                    const float effort=std::abs(dy)+Length(step);
                    if(effort>effortDistance){pull=dy;strafe=step;effortDistance=effort;arm=h;}
                }
                if(!newGrip&&effortDistance>0.f){
                    const auto& g=*grips_[arm];
                    auto toward=Sub(g.point,body_);toward.y=0.f;
                    const float distance=Length(toward);
                    if(!g.branch&&distance>.01f&&pull>0.f){
                        const float keep=g.horizontal?.04f:.30f;
                        const float assist=std::min(std::max(0.f,distance-keep),Gain*pull*(g.horizontal?1.f:.20f));
                        strafe=Add(strafe,Scale(toward,assist/(Gain*distance)));
                    }
                    goalXZ_=Add(goalXZ_,Scale(strafe,Gain));
                    goalY_+=Gain*pull;
                    for(const auto& hold:grips_)if(hold&&hold->trunk){
                        auto normal=hold->normal;normal.y=0.f;normal=Unit(normal);
                        const auto skin=std::min(.21f,Dot(Sub(body_,hold->point),normal));
                        const auto inset=skin-Dot(Sub(goalXZ_,hold->point),normal);
                        if(inset>0.f)goalXZ_=Add(goalXZ_,Scale(normal,inset));
                    }
                    // Stay inside the common reach of both anchors. Clamp the
                    // target itself so extension never piles up against a stop.
                    float targetLo{},targetHi{};
                    Bounds(goalXZ_,targetLo,targetHi);
                    if(targetLo>targetHi){
                        const auto delta=Sub(goalXZ_,body_);
                        float lower=0.f,upper=1.f;
                        for(unsigned i=0;i<8;++i){
                            const float mid=(lower+upper)*.5f;
                            Bounds(Add(body_,Scale(delta,mid)),targetLo,targetHi);
                            if(targetLo<=targetHi)lower=mid;
                            else upper=mid;
                        }
                        goalXZ_=Add(body_,Scale(delta,lower));
                    }
                }
                // Keep a short pause between pull strokes. Once the arm
                // relaxes, settle into its reach limit while the hand stays put.
                const bool branchHang=std::all_of(grips_.begin(),grips_.end(),
                    [](const auto& grip){return !grip||grip->branch;});
                if(!branchHang)hangPullGrace_=0.f;
                else if(newGrip||released||pull>.04f*dt)hangPullGrace_=.20f;
                else hangPullGrace_=std::max(0.f,hangPullGrace_-dt);
                const bool settling=branchHang&&hangPullGrace_==0.f;
                if(!newGrip){
                    auto next=body_;
                    next.x=std::lerp(body_.x,goalXZ_.x,alpha);
                    next.z=std::lerp(body_.z,goalXZ_.z,alpha);
                    float nextLo{},nextHi{};Bounds(next,nextLo,nextHi);
                    if(nextLo<=nextHi&&body_.y>=nextLo-Arm&&body_.y<=nextHi+Arm){
                        lo=nextLo;hi=nextHi;
                    }else next=body_;
                    goalY_=settling?lo:std::clamp(goalY_,lo,hi);
                    const float verticalAlpha=settling?1.f-std::exp(-dt/.24f):alpha;
                    next.y=std::clamp(std::lerp(body_.y,goalY_,verticalAlpha),lo,hi);
                    MoveBody(next);
                }
                const float effort=dt>0.f?std::clamp(effortDistance/dt,0.f,1.f):0.f;
                pitch_=std::lerp(pitch_,MaxPitch*effort*(arm?1.f:-1.f),alpha);
                roll_=std::lerp(roll_,MaxRoll*effort*(arm?1.f:-1.f),alpha);
            }
        }
        if(leadGrip_>=0&&!grips_[size_t(leadGrip_)])
            FollowGrip(grips_[0]?0:grips_[1]?1:-1,raw);
        if(falling_){
            faceTrunk_=false;
            lookPitch_=std::lerp(lookPitch_,0.f,alpha);
            pitch_=std::lerp(pitch_,0.f,alpha);roll_=std::lerp(roll_,0.f,alpha);
            if(const auto ground=padGround?padGround:building.GroundHeight(body_))ground_=*ground;
            fallSpeed_+=9.81f*dt;
            auto next=body_;next.y-=fallSpeed_*dt;
            if(next.y<=ground_+ProneEye){
                next.y=ground_+ProneEye;MoveBody(next);
                pitch_=roll_=lookPitch_=0.f;active_=falling_=false;grips_={};ClearPreview();lastTime_=0.;
                Publish(raw,out);return Result::Landed;
            }
            MoveBody(next);
        }
        UpdateLook(raw,turn,yawSpeed,dt,alpha);
        Publish(raw,out);
        return falling_?Result::Falling:Result::Climbing;
    }
    void ApplyGloves(std::array<std::optional<Pose>,HandCount>& gloves)const{
        for(unsigned h=0;h<2;++h){
            const auto* g=grips_[h]?&*grips_[h]:previews_[h]?&*previews_[h]:nullptr;
            if(!g)continue;
            const auto y=g->normal;
            auto z=Sub(XMFLOAT3{0.f,1.f,0.f},Scale(y,y.y));
            if(Length(z)<.01f)z=Sub(g->axis,Scale(y,Dot(g->axis,y)));
            if(Length(z)<.01f)z=Sub(XMFLOAT3{0.f,0.f,1.f},Scale(y,y.z));
            z=Unit(z);const auto x=Unit(Cross3(y,z));
            // Palm lies against the exact canonical ring surface; the glove
            // origin is inside the hand, so its center has a small offset.
            const auto point=Add(g->point,Scale(y,.025f));
            const auto anchor=FromMatrix(XMMatrixSet(x.x,x.y,x.z,0.f,y.x,y.y,y.z,0.f,
                z.x,z.y,z.z,0.f,point.x,point.y,point.z,1.f));
            if(grips_[h])gloves[h]=anchor;
            else if(gloves[h])gloves[h]=Blend(*gloves[h],anchor,gripTravel_[h]);
        }
    }
};
}

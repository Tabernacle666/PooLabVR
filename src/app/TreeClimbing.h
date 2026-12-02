#pragma once
#include "BuildingCampus.h"
#include "SolarPassage.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace OASIS {
// BETA kinematic climbing. Canopy recipes and resident identities remain
// authoritative; no collider population, physics dependency or GPU route.
class TreeClimbing {
    static constexpr float Gain=2.5f, Arm=.75f, Shoulder=.25f, Reach=.15f;
    static constexpr float ProneEye=.45f, MaxPitch=3.f*XM_PI/180.f, MaxRoll=2.f*XM_PI/180.f;
    struct Grip {
        uint64_t id{};
        uint32_t assembly{},renderId{},placement{};
        XMFLOAT3 local{},localNormal{},point{},normal{};
        float pullFloor{};
        bool sampled{};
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
    std::array<std::optional<XMFLOAT3>,2> handPositions_{};
    XMFLOAT4X4 neutral_{};
    XMFLOAT3 body_{},lastHead_{};
    Pose lastRaw_{};
    float goalY_{},pitch_{},roll_{},fallSpeed_{},ground_{};
    bool active_{},falling_{},rebase_{};
    double lastTime_{};
    static XMFLOAT3 Cross3(XMFLOAT3 a,XMFLOAT3 b){
        XMFLOAT3 r;XMStoreFloat3(&r,XMVector3Cross(XMLoadFloat3(&a),XMLoadFloat3(&b)));return r;
    }
    std::optional<Tree> Lookup(uint64_t id)const{
        const auto* plant=world_->FindCanopyPlant(id);
        if(!plant||plant->assembly>=scene_->canopy.assemblies.size())return {};
        uint32_t index{};
        const auto* tile=world_->Resident().FindResidentOwner(plant->routes[0],index);
        if(!tile||index>=tile->objects.size())return {};
        const auto& r=tile->objects[index];
        if(!r.enabled||r.identity!=plant->routes[0]||r.scale.x<=0.f||
           std::abs(r.scale.x-r.scale.y)>.001f||std::abs(r.scale.x-r.scale.z)>.001f)return {};
        return Tree{&scene_->canopy.assemblies[plant->assembly],plant->assembly,r.renderId,
            {{r.position.x,r.position.y,r.position.z},{r.rotation.x,r.rotation.y,r.rotation.z,r.rotation.w}},r.scale.x,r.cellRadius};
    }
    static void Place(Grip& g,const Tree& t){
        g.point=Transform(Scale(g.local,t.scale),t.pose);
        g.normal=Unit(TransformDirection(g.localNormal,Matrix(t.pose)));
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
    std::optional<Grip> Acquire(const BuildingCampus& building,XMFLOAT3 hand,XMFLOAT3 shoulder,
                                uint64_t preferred)const{
        const auto cell=building.Territory().Locate(hand.x,hand.z);
        if(!cell)return {};
        float best=Reach*Reach;
        std::optional<Grip> found;
        auto inspect=[&](uint64_t id){
            const auto t=Lookup(id);if(!t||Length(Sub(hand,t->pose.p))>t->bound+Reach)return;
            const auto local=Scale(TransformPoint(hand,XMMatrixInverse(nullptr,Matrix(t->pose))),1.f/t->scale);
            for(uint32_t index=0;index<t->model->placements.size();++index){
                const auto& p=t->model->placements[index];
                const auto kind=scene_->canopy.parts[p.part].kind;
                if(kind!=CanopyPartKind::Trunk&&kind!=CanopyPartKind::Branch)continue;
                const auto axis=Sub(p.tip,p.root);
                const float len2=Dot(axis,axis);
                if(len2<1.e-8f)continue;
                const auto v=Sub(local,p.root);
                const float u=Dot(v,axis)/len2;
                if(u<0.f||u>1.f)continue;
                const auto center=Add(p.root,Scale(axis,u));
                const auto radial=Sub(local,center);
                const float radius=std::lerp(p.radius0,p.radius1,u);
                if(radius*t->scale<.025f||Length(radial)<1.e-5f)continue;
                const auto normal=Unit(radial);
                Grip g{};g.id=id;g.assembly=t->assembly;g.renderId=t->renderId;g.placement=index;
                g.local=Add(center,Scale(normal,radius));g.localNormal=normal;
                Place(g,*t);
                const auto d=Sub(g.point,hand);
                const float d2=Dot(d,d);
                if(d2>=best||Length(Sub(g.point,shoulder))>Arm)continue;
                best=d2;found=g;
            }
        };
        if(preferred){inspect(preferred);return found;}
        // Only on a new grip, query nearby canonical territorial identities.
        for(int dz=-2;dz<=2;++dz)for(int dx=-2;dx<=2;++dx){
            const TerritorialCatalog::Cell c{cell->x+dx,cell->z+dz};
            if(!TerritorialCatalog::Valid(c))continue;
            for(unsigned ordinal=0;ordinal<2;++ordinal)
                inspect(TerritorialCatalog::Identity(TerritorialProducer::Tree,c,2u*ordinal));
        }
        return found;
    }
    XMFLOAT3 ShoulderPoint()const{return Add(body_,{0.f,-Shoulder,0.f});}
    XMFLOAT3 VirtualHand(const Pose& raw,const Pose& hand,bool amplify)const{
        auto p=TransformPoint(hand.p,XMLoadFloat4x4(&neutral_));
        if(!amplify)return p;
        const auto h=TransformPoint(raw.p,XMLoadFloat4x4(&neutral_));
        // Amplify the available upward reach relative to the shoulder, not
        // the absolute room-space controller height. Bound the virtual arm.
        const auto shoulder=Add(h,{0.f,-Shoulder,0.f});
        auto delta=Sub(p,shoulder);
        delta.y*=Gain;
        const float length=Length(delta);
        if(length>Arm)delta=Scale(delta,Arm/length);
        return Add(shoulder,delta);
    }
    void MoveBody(XMFLOAT3 next){
        const auto d=Sub(next,body_);body_=next;
        XMStoreFloat4x4(&neutral_,XMLoadFloat4x4(&neutral_)*XMMatrixTranslation(d.x,d.y,d.z));
    }
    void Bounds(XMFLOAT3 body,float& lo,float& hi)const{
        lo=ground_+ProneEye;hi=1.e8f;
        for(const auto& g:grips_)if(g){
            const float dx=g->point.x-body.x,dz=g->point.z-body.z;
            const float remaining=Arm*Arm-dx*dx-dz*dz;
            if(remaining<0.f){lo=1.f;hi=0.f;return;}
            const float vertical=std::sqrt(remaining);
            lo=std::max(lo,g->point.y+Shoulder-vertical);
            hi=std::min(hi,g->point.y+Shoulder+vertical);
        }
    }
    void Publish(const Pose& raw,XMFLOAT4X4& out){
        const auto base=XMLoadFloat4x4(&neutral_);
        // Additive rig attitude about the tracked head, never replace its pose.
        const auto p=raw.p;
        XMStoreFloat4x4(&out,XMMatrixTranslation(-p.x,-p.y,-p.z)*
            XMMatrixRotationX(pitch_)*XMMatrixRotationZ(roll_)*
            XMMatrixTranslation(p.x,p.y,p.z)*base);
        lastHead_=TransformPoint(raw.p,base);lastRaw_=raw;
    }
public:
    enum class Result {None,Climbing,Falling,Landed};
    void Bind(const SceneData& scene,const WorldRegistry& world){scene_=&scene;world_=&world;}
    bool Active()const{return active_;}
    XMFLOAT3 NominalLandedBody()const{return Add(body_,{0.f,1.20f,0.f});}
    void TrackingChanged(bool unknown){
        for(auto& g:grips_)if(g)g->sampled=false;
        lastTime_=0.;rebase_|=unknown&&active_;
    }
    Result Step(const FrameInput& in,const Pose& raw,ActionId grab,ActionId hands,
                BuildingCampus& building,FXMMATRIX walking,bool allow,XMFLOAT4X4& out){
        if(!scene_||!world_)return Result::None;
        const bool starting=!active_;
        if(starting){
            if(!allow||!in.focused||(!in.Pressed(grab,0)&&!in.Pressed(grab,1)))return Result::None;
            XMStoreFloat4x4(&neutral_,walking);
            body_=TransformPoint(raw.p,walking);
            const auto ground=building.GroundHeight(body_);if(!ground)return Result::None;
            ground_=*ground;goalY_=body_.y;
        }
        if(rebase_){
            const auto yaw=[](const Pose& pose){
                const auto f=TransformDirection({0.f,0.f,1.f},Matrix(pose));
                return std::atan2(f.x,f.z);
            };
            const auto basis=FromMatrix(XMLoadFloat4x4(&neutral_));
            const auto rotation=XMMatrixRotationQuaternion(XMLoadFloat4(&basis.q));
            XMStoreFloat4x4(&neutral_,XMMatrixTranslation(-raw.p.x,-raw.p.y,-raw.p.z)*
                XMMatrixRotationY(yaw(lastRaw_)-yaw(raw))*rotation*
                XMMatrixTranslation(lastHead_.x,lastHead_.y,lastHead_.z));
            rebase_=false;
        }
        const double elapsed=lastTime_?in.time-lastTime_:0.;
        const float dt=in.focused&&elapsed>0.&&elapsed<=.25?float(std::min(elapsed,.05)):0.f;
        lastTime_=in.time;
        const float alpha=1.f-std::exp(-dt/.10f);
        if(!in.focused){
            for(auto& g:grips_)if(g)g->sampled=false;
            if(!active_)return Result::None;
            Publish(raw,out);return falling_?Result::Falling:Result::Climbing;
        }
        bool released=false;
        if(!falling_){
            for(unsigned h=0;h<2;++h)if(grips_[h]){
                if((in.State(grab).active[h]&&!in.Down(grab,h))||!Refresh(*grips_[h])){
                    grips_[h].reset();released=true;
                }
            }
            for(unsigned h=0;h<2;++h){
                const auto& hand=in.PoseState(hands,h);
                if(grips_[h]||!hand.tracked||!in.Pressed(grab,h))continue;
                const auto preferred=grips_[1u-h]?grips_[1u-h]->id:0;
                auto g=Acquire(building,VirtualHand(raw,hand.pose,!starting),ShoulderPoint(),preferred);
                if(!g)continue;
                g->pullFloor=hand.pose.p.y-raw.p.y;g->sampled=true;
                grips_[h]=*g;
                float lo{},hi{};Bounds(body_,lo,hi);
                if(lo>hi){grips_[h].reset();continue;}
                active_=true;
            }
            if(!active_){lastTime_=0.;return Result::None;}
            if(!grips_[0]&&!grips_[1]){
                falling_=true;fallSpeed_=0.f;goalY_=body_.y;
            }else{
                float lo{},hi{};Bounds(body_,lo,hi);
                if(lo>hi){falling_=true;fallSpeed_=0.f;grips_={};}
                else{
                    // Release the lower constraint before continuing the next
                    // stroke. A lone arm can settle by at most its own length.
                    if(released)goalY_=std::clamp(std::max(lo,body_.y-Arm),lo,hi);
                    float pull=0.f;unsigned arm=0;
                    for(unsigned h=0;h<2;++h)if(auto& g=grips_[h]){
                        const auto& hand=in.PoseState(hands,h);
                        if(!hand.tracked||dt==0.f){g->sampled=false;continue;}
                        const float y=hand.pose.p.y-raw.p.y;
                        if(!g->sampled){g->pullFloor=y;g->sampled=true;continue;}
                        // Each grip has one stroke; oscillating on the same
                        // anchor cannot accumulate unlimited upward travel.
                        const float delta=std::max(0.f,g->pullFloor-y);
                        g->pullFloor=std::min(g->pullFloor,y);
                        if(delta>pull){pull=delta;arm=h;}
                    }
                    auto next=body_;
                    if(pull>0.f&&grips_[arm]){
                        // Follow a leaning trunk or an outward branch during a
                        // stroke, without snapping the head or stretching
                        // either supporting arm. No second collision world.
                        const auto& g=*grips_[arm];
                        auto outward=Sub(body_,g.point);outward.y=0.f;
                        if(Length(outward)<.01f)outward={g.normal.x,0.f,g.normal.z};
                        if(Length(outward)>.01f){
                            const auto target=Add(g.point,Scale(Unit(outward),.40f));
                            const float weight=std::clamp(Gain*pull*1.2f,0.f,.15f);
                            next.x=std::lerp(body_.x,target.x,weight);
                            next.z=std::lerp(body_.z,target.z,weight);
                            float nextLo{},nextHi{};Bounds(next,nextLo,nextHi);
                            if(nextLo<=nextHi&&body_.y>=nextLo-.05f&&body_.y<=nextHi+.05f){
                                lo=nextLo;hi=nextHi;
                            }else next=body_;
                        }
                    }
                    goalY_=std::clamp(goalY_+Gain*pull,lo,hi);
                    next.y=std::clamp(std::lerp(body_.y,goalY_,alpha),lo,hi);
                    MoveBody(next);
                    const float effort=dt>0.f?std::clamp(pull/dt/1.0f,0.f,1.f):0.f;
                    pitch_=std::lerp(pitch_,MaxPitch*effort*(arm?1.f:-1.f),alpha);
                    roll_=std::lerp(roll_,MaxRoll*effort*(arm?1.f:-1.f),alpha);
                }
            }
        }
        if(falling_){
            pitch_=std::lerp(pitch_,0.f,alpha);roll_=std::lerp(roll_,0.f,alpha);
            if(const auto ground=building.GroundHeight(body_))ground_=*ground;
            fallSpeed_+=9.81f*dt;
            auto next=body_;next.y-=fallSpeed_*dt;
            if(next.y<=ground_+ProneEye){
                next.y=ground_+ProneEye;MoveBody(next);
                pitch_=roll_=0.f;active_=falling_=false;grips_={};handPositions_={};lastTime_=0.;
                Publish(raw,out);return Result::Landed;
            }
            MoveBody(next);
        }
        for(unsigned h=0;h<2;++h){
            const auto& hand=in.PoseState(hands,h);
            handPositions_[h]=hand.tracked?std::optional<XMFLOAT3>(VirtualHand(raw,hand.pose,!falling_)):std::nullopt;
        }
        Publish(raw,out);
        return falling_?Result::Falling:Result::Climbing;
    }
    void ApplyGloves(std::array<std::optional<Pose>,HandCount>& gloves)const{
        if(!active_)return;
        for(unsigned h=0;h<2;++h){
            if(const auto& g=grips_[h]){
                const auto y=g->normal;
                auto z=Sub(XMFLOAT3{0.f,1.f,0.f},Scale(y,y.y));
                if(Length(z)<.01f)z=Sub(XMFLOAT3{0.f,0.f,1.f},Scale(y,y.z));
                z=Unit(z);const auto x=Unit(Cross3(y,z));
                const auto p=Add(g->point,Scale(y,.025f));
                gloves[h]=FromMatrix(XMMatrixSet(x.x,x.y,x.z,0.f,y.x,y.y,y.z,0.f,
                    z.x,z.y,z.z,0.f,p.x,p.y,p.z,1.f));
            }else if(gloves[h]&&handPositions_[h])gloves[h]->p=*handPositions_[h];
        }
    }
};
}

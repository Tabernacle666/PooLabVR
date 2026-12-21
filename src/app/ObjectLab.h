#pragma once
#include "ObjectRecipe.h"
#include "ObjectShovel.h"
#include "ObjectAudio.h"
#include "WorldRegistry.h"
#include "Assets.h"
#include "VrInputMapping.h"
#include <xinput.h>

namespace OASIS::Objects94 {
class Session {
    struct Piece {Part part;WorldObject body;uint64_t id{};};
    Site site_;
    Lab lab_;
    Shovel shovel_;
    Sound sound_;
    WorldRegistry& world_;
    RenderContributions base_{};
    std::vector<Piece> fixtures_,moving_;
    std::array<uint32_t,std::size(palette)> materials_{};
    uint32_t box_{};
    std::vector<uint64_t> wires_;
    Gesture gesture_{},helper_{};
    std::optional<V> tip_,cursor_;
    Pose held_{};
    int selected_{-1},phase_{};
    double last_{-1.},nextStrike_{},nextPad_{},nextSound_{},kick_{};
    bool armed_{},pad_{},padHeld_{};
    uint64_t tracking_{};

    static XMFLOAT3 F(V v){return {float(v.x),float(v.y),float(v.z)};}
    static V Point(XMFLOAT3 v){return {v.x,v.y,v.z};}
    static XMVECTOR Axis(V v){return XMVectorSet(float(v.x),float(v.y),float(v.z),0);}
    XMMATRIX Basis()const{return XMMATRIX(Axis(site_.x),Axis(site_.y),Axis(site_.z),XMVectorSet(0,0,0,1));}
    WorldObject Base(uint32_t mesh,uint32_t mat)const{
        WorldObject o{};o.mesh=mesh;o.material=mat;o.origin=site_.origin;
        o.current=o.previous=FromMatrix(Basis());o.tileLayer=94;o.boundRadius=11;
        return o;
    }
    WorldObject Segment(V a,V b,Paint paint,double width)const{
        auto o=Base(box_,materials_[paint]);
        V u=unit(b-a);if(u.Length()<.5)u={1,0,0};
        const V v=unit(cross(std::abs(u.y)<.95?V{0,1,0}:V{0,0,1},u)),w=cross(u,v);
        o.origin=site_.World((a+b)*.5);
        const auto axes=XMMATRIX(Axis(u),Axis(v),Axis(w),XMVectorSet(0,0,0,1));
        o.current=o.previous=FromMatrix(axes*Basis());
        o.scale={float((b-a).Length()+width*.65),float(width),float(width)};o.boundRadius=.87f;
        return o;
    }
    void Leads(){
        std::vector<WorldObject> add;
        for(auto& t:targets)if(t.role==Role::Lead){
            auto c=t.bounds.c;
            auto paint=t.wire==Feed?Red:Blue;
            for(double s:{-1.,1.}){
                const auto start=c+V{s*t.bounds.size.x*.5,0,0};
                const auto mid=V{lab_.split[t.wire],c.y,c.z};
                if(lab_.net.edges[t.wire].joined){
                    add.push_back(Segment(start,mid,paint,.027));
                    add.push_back(Segment(mid,mid+V{.042*s,0,0},Iron,.038));
                }else{
                    const auto end=mid+V{.087*s,-.055,0};
                    add.push_back(Segment(start,end,paint,.027));
                    add.push_back(Segment(end,end+V{-.045*s,-.012,0},Amber,.012));
                }
            }
        }
        wires_=world_.ApplyBatch({},wires_,add);
    }
    void Refresh(){
        std::vector<WorldRegistry::Change> edits;
        for(auto& p:fixtures_){
            const bool on=Visible(p.part,lab_,phase_);
            if(on==p.body.enabled)continue;
            p.body.enabled=on;edits.push_back({p.id,p.body});
        }
        if(!edits.empty())world_.ApplyBatch(edits,{},{});
    }
    void Changed(Action a,double now){
        if(!a)return;
        if(a.effect==Result::Score){
            auto& stroke=lab_.marks.back();
            const bool bark=targets[stroke.id].strength.minimumEdge>.5;
            world_.Create(Segment(stroke.a,stroke.b,bark?Trim:Gray,bark?.008:.013));
        }else{
            if(a.effect==Result::Sever||a.effect==Result::Join)Leads();
            Refresh();
        }
        if(a.effect!=Result::Score||now>=nextSound_){sound_.Event(a.effect);nextSound_=now+.13;}
    }
    static uint32_t Mesh(SceneData& scene,const std::vector<Triangle>& data){
        auto& m=scene.meshes;
        MeshRange range{};
        range.firstVertex=uint32_t(m.vertices.size());range.firstIndex=uint32_t(m.indices.size());
        range.firstMeshlet=uint32_t(m.meshlets.size());
        for(auto t:data){
            const auto n=F(unit(cross(t.b-t.a,t.c-t.a)));
            for(auto p:{t.a,t.b,t.c}){
                m.indices.push_back(uint32_t(m.vertices.size()));m.vertices.push_back({F(p),n,{}});
            }
        }
        FinishRange(m,range);
        const auto index=uint32_t(m.ranges.size());
        m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();
        return index;
    }
    void Draw(RenderScene& scene,const FrameInput& input)const{
        const auto eye=site_.Local(Point(input.head.p)+input.headResidual);
        if(lab_.Light()&&eye.Length()<20.){
            for(int i=0;i<2;++i){
                SceneLight l{};l.position=F(site_.World(i?V{0,2.35,2.55}:V{0,2.32,5}));
                l.color={1,.79f,.52f};l.power=i?17.f:34.f;l.radius=5.f;l.id=0x19400001u+unsigned(i);
                scene.lights.push_back(l);
            }
            scene.lightCount=uint32_t(scene.lights.size());
        }
        for(auto& p:moving_){
            RenderObject obj{};obj.mesh=p.body.mesh;obj.material=p.body.material;obj.flags=NoCollision;
            V origin=site_.origin;
            if(p.part==Tip){
                if(!cursor_)continue;
                origin=site_.World(*cursor_);obj.current=p.body.current;obj.material=materials_[Light];
            }else if(p.part>=SnowA&&p.part<=SnowC){
                if(!Visible(p.part,lab_,phase_)||eye.Length()>25.)continue;
                obj.current=p.body.current;
            }else{
                if(selected_<=0||selected_>=Count)continue;
                if(p.part==Load){if(selected_!=Spade||!shovel_.Volume())continue;}
                else if(int(p.part)!=GripSpade+selected_-1)continue;
                obj.current=held_;
            }
            obj.previous=obj.current;
            scene.AttachOrigin(scene.objects.size(),origin);scene.objects.push_back(obj);
        }
        scene.count=uint32_t(scene.objects.size());
    }
    // A second local user can work at the receiver. Both grips operate on
    // the same contact and topology, never directly on the screen state.
    void Assistant(double now,double dt,bool live){
        if(!live){helper_={};padHeld_=true;return;}
        if(!pad_&&now<nextPad_)return;
        XINPUT_STATE state{};
        pad_=XInputGetState(0,&state)==ERROR_SUCCESS;
        if(!pad_){nextPad_=now+2.;helper_={};padHeld_=true;return;}
        const auto& pad=state.Gamepad;
        const bool close=pad.bLeftTrigger>150,join=pad.bRightTrigger>150;
        if(close==join){helper_={};padHeld_=false;return;}
        const auto c=targets[2].bounds.c;
        const auto hit=lab_.Cast({lab_.split[Coax],c.y,c.z-.28},{0,0,1},.36);
        auto action=lab_.Use(helper_,tools[close?Pliers:Hand],hit,0.,close&&!padHeld_,dt);
        Changed(action,now);padHeld_=true;
    }
public:
    Session(SceneData& scene,WorldRegistry& world,V floor):site_(floor),world_(world){
        box_=AppendBuildingBox(scene);
        for(unsigned i=0;i<std::size(palette);++i){
            auto c=palette[i];
            AssetMaterial m{};m.colorRoughness={c.r,c.g,c.b,c.rough};
            m.emissionMetallic={c.r*c.glow,c.g*c.glow,c.b*c.glow,c.metal};
            if(i==Glass){m.alphaMode=2;m.alpha=.34f;m.doubleSided=1;}
            materials_[i]=uint32_t(scene.materials.size());scene.materials.push_back(m);
            scene.materialNames.emplace_back("Objets 1994");
        }
        const Recipe recipe;
        std::vector<WorldObject> initial;
        for(const auto& [key,triangles]:recipe.pieces){
            const auto [part,paint]=key;
            auto material=materials_[paint];
            if(part==TestCard||(part>=SnowA&&part<=SnowC)){
                auto m=scene.materials[material];m.unlit=1;
                material=uint32_t(scene.materials.size());scene.materials.push_back(m);
                scene.materialNames.emplace_back("CRT 1994");
            }
            auto o=Base(Mesh(scene,triangles),material);
            if(paint==Glass)o.flags|=AlphaBlendObject;
            if(part>=Tip||(part>=SnowA&&part<=SnowC)){moving_.push_back({part,o});continue;}
            o.enabled=Visible(part,lab_,phase_);
            initial.push_back(o);fixtures_.push_back({part,o});
        }
        scene.meshes.skin.resize(scene.meshes.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3u,Invalid);
        const auto ids=world_.CreateBatch(initial);
        for(size_t i=0;i<ids.size();++i)fixtures_[i].id=ids[i];
        Leads();
    }
    RenderContributions Bind(RenderContributions base){
        base_=base;
        base.context=this;
        base.appendContext=[](void* p,RenderScene& s,const FrameInput& in,double t){
            auto& self=*static_cast<Session*>(p);
            if(self.base_.appendContext)self.base_.appendContext(self.base_.context,s,in,t);
            self.Draw(s,in);
        };
        if(base.lightContext)base.lightContext=[](void* p,SceneLight& l,double t){
            auto& self=*static_cast<Session*>(p);self.base_.lightContext(self.base_.context,l,t);
        };
        if(base.residentTiles)base.residentTiles=[](void* p){
            auto& self=*static_cast<Session*>(p);return self.base_.residentTiles(self.base_.context);
        };
        return base;
    }
    void Suspend(){sound_.Ambient(0,0);armed_=false;tip_.reset();gesture_={};helper_={};last_=-1.;}
    bool Tick(const FrameInput& in,int selection,bool live){
        const auto& a=StandardVrActions();
        const auto& grip=in.PoseState(a.handPose,1);
        const auto& aim=in.PoseState(a.aimPose,1);
        const double now=in.worldTime>=0.?in.worldTime:in.time;
        const double dt=last_<0.?0.:std::max(0.,now-last_);
        last_=now;phase_=int(std::fmod(std::max(0.,now)*24.,3.));
        const bool done=lab_.kitchen.cooked>=1.;
        lab_.Tick(dt);
        if(!done&&lab_.kitchen.cooked>=1.){Refresh();if(live)sound_.Event(Result::Switch);}
        Assistant(now,std::min(dt,.05),in.focused&&live);
        const V eye=site_.Local(Point(in.head.p)+in.headResidual);
        const auto gain=[&](V p){return live?.25f/float(1.+dot(eye-p,eye-p)*.44):0.f;};
        sound_.Ambient(lab_.Screen()==Picture::Snow?gain({1.32,1.33,6.13}):0.f,
            lab_.Heat()&&lab_.kitchen.degrees>96.?gain({-1.24,1.16,6.39}):0.f);
        cursor_.reset();
        if(!live||selection<0||selection>=Count||!grip.tracked||!aim.tracked){
            armed_=false;selected_=-1;tip_.reset();gesture_={};return false;
        }
        if(selection!=selected_||tracking_!=in.trackingRevision||dt>.1){
            armed_=false;tip_.reset();gesture_={};tracking_=in.trackingRevision;
        }
        selected_=selection;
        auto p=lab_.Carried(selection);
        const auto low=grip.positionLow;
        const V origin=Point(grip.pose.p)+V{low.x,low.y,low.z};
        const V start=site_.Local(origin);
        const auto forward=Point(TransformDirection({0,0,1},Matrix(aim.pose)));
        const V dir=unit(site_.Axis(forward));
        const auto tip=start+dir*p.reach;
        const bool down=in.Down(a.secondary,1);
        if(!down){gesture_={};armed_=true;}
        const bool held=armed_&&down,press=held&&in.Pressed(a.secondary,1);
        auto hit=lab_.Cast(start,dir,2.);
        if(hit.id>=0){
            cursor_=hit.at-dir*.009;
            if(gesture_.joining>0.)cursor_=*cursor_+V{.024*std::sin(gesture_.joining*25.),.024*std::cos(gesture_.joining*25.),0};
        }
        if(press)kick_=now+.16;
        held_=aim.pose;
        const auto assist=std::clamp((kick_-now)/.16,0.,1.);
        const auto stroke=std::sin(assist*std::numbers::pi);
        const double slide=hit.id>=0?std::clamp(hit.distance-p.reach,-.27,.22):.13;
        held_.p=F(origin-site_.origin+forward*(slide*stroke));
        Action act{};
        if(held){
            const double slice=std::min(dt,.05);
            const double roll=dot(Point(grip.angularVelocity),forward)*slice;
            // A held stroke can abrade or twist, but cannot repeatedly strike.
            if(press||p.grip||(hit.id>=0&&targets[hit.id].role==Role::Surface))
                act=lab_.Use(gesture_,p,hit,3.1,press,slice,roll);
            else gesture_={};
            if(press&&!act&&hit.id==-1&&p.scoop&&ActivePlanetSoil&&
                shovel_.Use(*ActivePlanetSoil,origin,forward,hit.distance))act.effect=Result::Dig;
        }else if(tip_&&dt>.002&&dt<.08&&now>nextStrike_&&p.kg>0.){
            const auto travel=tip-*tip_;const double length=travel.Length(),speed=length/dt;
            // The tracked velocity excludes stick travel, unlike the world-space tip.
            const auto physical=Point(grip.velocity)+cross(Point(aim.angularVelocity),forward*p.reach);
            if(speed>1.35&&speed<10.&&length<.35&&physical.Length()>1.1){
                auto sweep=lab_.Cast(*tip_,unit(travel),length);
                if(sweep.id>=0&&hit.distance>=p.reach-length-.04){
                    act=lab_.Use(gesture_,p,sweep,std::min(speed,physical.Length()),false,0.);
                    if(act)nextStrike_=now+.16;
                }
            }
        }
        tip_=tip;Changed(act,now);
        return act&&(act.effect!=Result::Score||press);
    }
};
}

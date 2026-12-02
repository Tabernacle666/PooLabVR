#pragma once
#include "TerrBench.h"
#include "VehicleBigRedSession.h"
#include "VehicleEngineAudio.h"
#include <limits>
#include <memory>

namespace OASIS {
// Ground vehicles share ownership, rig publication and audio lifecycle;
// model-specific steering, mechanics and features remain in each session.
class BetaVehicleManager {
    struct Slot {
        virtual ~Slot()=default;
        virtual XMFLOAT3 SeatPosition()const=0;
        virtual bool Mounted()const=0;
        virtual bool Seated()const=0;
        virtual bool HandLampActive()const=0;
        virtual void Tick(FrameInput&,const Pose*,XMFLOAT4X4&,const XMFLOAT4X4*)=0;
        virtual void Idle(const FrameInput&)=0;
        virtual void ToggleLamp()=0;
        virtual void HandLamp(const PoseActionState&,FXMMATRIX)=0;
        virtual void Append(RenderScene&)=0;
        virtual void Lights(SceneLight&)const=0;
        virtual void Publish(std::vector<SceneNode>&)=0;
        virtual void TrackingChanged(TrackingEvent)=0;
        virtual void UpdateAudio(bool)=0;
        virtual VehicleLab::BigRedTelemetry BigRedState()const{return {};}
    };
    static SceneData Load(const wchar_t* env){
        const DWORD n=GetEnvironmentVariableW(env,nullptr,0);
        if(!n)Fail("BETA vehicle asset missing from launcher");
        std::wstring path(n,L'\0');
        const DWORD len=GetEnvironmentVariableW(env,path.data(),n);
        if(!len||len>=n)Fail("BETA vehicle path");
        path.resize(len);
        return LoadSceneGLTF(path,false,true);
    }
    template<class Session> class Model final : public Slot {
        SceneData source_;
        Session session_;
        LiveRigOffsets offsets_{};
        std::vector<RenderObject> parts_;
        std::vector<MeshMotion> motions_;
        std::vector<XMFLOAT4X4> world_;
        std::unique_ptr<VehicleLab::VehicleEngineAudio> audio_;
        uint32_t identity_{};
    public:
        Model(SceneData& scene,const BuildingCampus& building,XMFLOAT3 site,const wchar_t* env,uint32_t identity,const VehicleLab::BigRedTuning& tuning,bool night=false)
            :source_(Load(env)),session_(source_,building.LodExtent(),false,&building,
              [](const void* p,XMFLOAT3 pos){return static_cast<const BuildingCampus*>(p)->GroundHeight(pos);}),
              identity_(identity){
            if constexpr(requires{session_.BindTuning(tuning);})session_.BindTuning(tuning);
            session_.Relocate(site.x,site.z);session_.Start();
            if constexpr(requires{session_.EnableNightTestLighting();})if(night)session_.EnableNightTestLighting();
            world_.resize(source_.nodes.size());
            const auto first=scene.objects.size(),firstLight=scene.lights.size();
            offsets_=AppendLiveRig(scene,source_);
            scene.objects.resize(first);
            for(size_t i=firstLight;i<scene.lights.size();++i)scene.lights[i].id=0x64000000u+identity_*4096u+uint32_t(i-firstLight);
            const uint32_t morphNode=uint32_t(scene.nodes.size());
            bool localMorph=false;
            for(size_t i=offsets_.mesh;i<scene.meshes.motions.size();++i){
                auto& motion=scene.meshes.motions[i];
                if(motion.boneCount)continue;
                if(motion.morphCount){motion.node=morphNode;localMorph=true;}
                else motion.node=Invalid;
            }
            if(localMorph){scene.nodes.emplace_back();scene.nodeOrder.push_back(morphNode);}
            parts_=std::move(source_.objects);motions_=std::move(source_.meshes.motions);
            source_.meshes={};source_.textures={};source_.materials={};source_.samplers={};
        }
        XMFLOAT3 SeatPosition()const override{return session_.SeatPosition();}
        bool Mounted()const override{return session_.Mounted();}
        bool Seated()const override{return session_.Seated();}
        bool HandLampActive()const override{return session_.HandLampActive();}
        void Tick(FrameInput& f,const Pose* raw,XMFLOAT4X4& transform,const XMFLOAT4X4* walking)override{
            session_.Tick(f,raw,transform,walking);
        }
        void Idle(const FrameInput& f)override{session_.IdleInteraction(f);}
        void ToggleLamp()override{session_.ToggleHandLamp();}
        void HandLamp(const PoseActionState& aim,FXMMATRIX tracking)override{session_.UpdateHandLamp(aim,tracking);}
        void TrackingChanged(TrackingEvent e)override{const auto map=session_.Mapping();map.event(map.context,e);}
        void Publish(std::vector<SceneNode>& nodes)override{
            const auto& pose=*source_.liveNodePoses;
            std::copy(pose.begin(),pose.end(),nodes.begin()+offsets_.node);
        }
        void Lights(SceneLight& light)const override{
            if(light.animationNode==Invalid||light.animationNode<offsets_.node||
               light.animationNode-offsets_.node>=world_.size())return;
            light.animationNode-=offsets_.node;session_.AdjustLight(light);light.animationNode+=offsets_.node;
        }
        void Append(RenderScene& render)override{
            const auto mirror=XMMatrixScaling(1.f,1.f,-1.f);
            const auto& pose=*source_.liveNodePoses;
            for(auto index:source_.nodeOrder){
                const auto& node=pose[index];
                auto world=node.matrixOnly?XMLoadFloat4x4(&node.matrix):
                    XMMatrixScaling(node.scale.x,node.scale.y,node.scale.z)*Matrix(node.pose);
                if(node.parent!=Invalid)world=world*XMLoadFloat4x4(&world_[node.parent]);
                XMStoreFloat4x4(&world_[index],world);
            }
            const auto first=render.objects.size();
            render.objects.insert(render.objects.end(),parts_.begin(),parts_.end());
            session_.AppendPilotLamps(render);
            for(size_t i=first;i<render.objects.size();++i){
                auto& object=render.objects[i];
                const auto& motion=motions_.at(object.mesh);
                if(motion.node!=Invalid&&!motion.boneCount){
                    const auto world=mirror*XMLoadFloat4x4(&world_[motion.node])*mirror;
                    XMVECTOR scale,rotation,translation;
                    if(!XMMatrixDecompose(&scale,&rotation,&translation,world))Fail("vehicle part transform");
                    XMStoreFloat3(&object.current.p,translation);
                    XMStoreFloat4(&object.current.q,rotation);
                    XMStoreFloat3(&object.scale,scale);
                    object.previous=object.current;
                    if(!motion.morphCount)object.flags&=~uint32_t(DeformedObject);
                }
                object.mesh+=offsets_.mesh;object.material+=offsets_.material;
                object.id=0x60000000u|object.mesh;
                // Ground vehicles already publish native OASIS world metres.
                // SolarWorldVisual is reserved for visual-only cosmos contributors.
                object.flags=(object.flags&~uint32_t(SolarWorldVisual))|DynamicObject;
            }
            if constexpr(requires{session_.AppendMicroLights(render,world_);})session_.AppendMicroLights(render,world_);
            render.count=uint32_t(render.objects.size());
        }
        VehicleLab::BigRedTelemetry BigRedState()const override{
            if constexpr(requires{session_.Telemetry();})return session_.Telemetry();
            else return {};
        }
        void UpdateAudio(bool enabled)override{
            if(enabled&&session_.Running()){
                if(!audio_)audio_=std::make_unique<VehicleLab::VehicleEngineAudio>(Session::SoundModel);
                audio_->Update(session_.EngineSound());
            }else if(!session_.Running())audio_.reset();
            else if(audio_)audio_->Update({});
        }
    };
    VehicleLab::BigRedTuning bigRedTuning_;
    std::vector<std::unique_ptr<Slot>> slots_;
    std::vector<SceneNode> poses_;
    std::vector<float> weights_;
    Slot* rider_{};
    RenderContributions base_{};
    XMFLOAT4X4 boardFrom_{};
    bool releaseBeforeBoard_{},bHeld_{};
    static XMFLOAT3 Spawn(const BuildingCampus& building,const TerrBenchFlora& flora,const Pose& player){
        float best=std::numeric_limits<float>::max();
        std::optional<XMFLOAT3> selected;
        auto consider=[&](float x,float z){
            XMFLOAT3 p{x,player.p.y,z};
            float d=std::numeric_limits<float>::max();
            for(const auto& letter:building.Letters()){
                const auto& def=letter->Definition();
                const auto a=letter->Scene({0.f,0.f,0.f});
                const auto b=letter->Scene({def.width,0.f,def.depth});
                const float xx=std::clamp(x,std::min(a.x,b.x),std::max(a.x,b.x));
                const float zz=std::clamp(z,std::min(a.z,b.z),std::max(a.z,b.z));
                d=std::min(d,std::hypot(x-xx,z-zz));
            }
            if(std::abs(d-20.f)>.015f)return;
            const float score=std::hypot(x-player.p.x,z-player.p.z);
            if(score>=best)return;
            const auto y=building.GroundHeight(p);
            if(!y)return;
            p.y=*y;
            if(!flora.VehicleSpawnClear(building,p,2.f,2.4f))return;
            best=score;selected=p;
        };
        for(const auto& letter:building.Letters()){
            const auto& def=letter->Definition();
            const auto a=letter->Scene({0.f,0.f,0.f});
            const auto b=letter->Scene({def.width,0.f,def.depth});
            const float left=std::min(a.x,b.x),right=std::max(a.x,b.x);
            const float front=std::min(a.z,b.z),back=std::max(a.z,b.z);
            for(float x=left;x<=right;x+=.5f){consider(x,front-20.f);consider(x,back+20.f);}
            for(float z=front;z<=back;z+=.5f){consider(left-20.f,z);consider(right+20.f,z);}
        }
        if(!selected)Fail("BETA Big Red: no tree-free spawn at 20 m");
        return *selected;
    }
public:
    BetaVehicleManager(SceneData& scene,const BuildingCampus& building,const TerrBenchFlora& flora,const Pose& player,bool night=false){
        slots_.push_back(std::make_unique<Model<VehicleLab::BigRedSession>>(scene,building,Spawn(building,flora,player),L"OASIS_BIGRED_GLB",0u,bigRedTuning_,night));
        poses_=scene.nodes;weights_=scene.weights;
        for(const auto& slot:slots_)slot->Publish(poses_);
        scene.liveNodePoses=&poses_;scene.liveMorphWeights=&weights_;
    }
    VehicleLab::BigRedTuning& BigRedSettings(){return bigRedTuning_;}
    VehicleLab::BigRedTelemetry BigRedState()const{return slots_.empty()?VehicleLab::BigRedTelemetry{}:slots_.front()->BigRedState();}
    bool Mounted()const{return rider_!=nullptr;}
    bool HandLampActive()const{for(const auto& slot:slots_)if(slot->HandLampActive())return true;return false;}
    bool Frame(FrameInput& frame,const Pose* raw,const XMFLOAT4X4& walking,bool allowBoard,XMFLOAT4X4& out){
        const auto& a=StandardVrActions();
        const auto walk=XMLoadFloat4x4(&walking);
        const bool b=frame.Down(a.shuttle,1);
        const bool bPressed=b&&!bHeld_;
        bHeld_=b;
        if(frame.Analog(a.grab,0)<.05f&&frame.Analog(a.grab,1)<.05f)releaseBeforeBoard_=false;
        Slot* closest=nullptr;
        if(raw&&frame.focused&&allowBoard&&!rider_){
            const auto head=TransformPoint(raw->p,walk);
            float distance=VehicleInteraction::ApproachMeters;
            for(const auto& slot:slots_){
                const float d=Length(Sub(head,slot->SeatPosition()));
                if(d<distance){distance=d;closest=slot.get();}
            }
        }
        if(!rider_&&closest&&bPressed){
            closest->ToggleLamp();
            releaseBeforeBoard_=true;
        }
        Slot* target=rider_?rider_:(!releaseBeforeBoard_?closest:nullptr);
        bool owns=false;
        if(target){
            const bool was=target->Mounted(),seated=target->Seated();
            FrameInput vehicleFrame=frame;out=walking;
            target->Tick(vehicleFrame,raw,out,was?nullptr:&walking);
            if(target->Mounted()){
                if(!was)boardFrom_=walking;
                rider_=target;owns=true;
                if(!target->Seated()){
                    const auto from=FromMatrix(XMLoadFloat4x4(&boardFrom_));
                    const auto to=FromMatrix(XMLoadFloat4x4(&out));
                    const float grip=std::max(frame.Analog(a.grab,0),frame.Analog(a.grab,1));
                    XMStoreFloat4x4(&out,Matrix(Blend(from,to,std::clamp(grip,0.f,1.f))));
                }
            }else if(was){
                rider_=nullptr;releaseBeforeBoard_=true;owns=true;
                if(!seated)out=boardFrom_;
            }
        }
        for(const auto& slot:slots_){
            if(slot.get()!=target)slot->Idle(frame);
            if(slot->HandLampActive())slot->HandLamp(frame.PoseState(a.aimPose,1),owns?XMLoadFloat4x4(&out):walk);
            slot->Publish(poses_);
        }
        return owns;
    }
    void TrackingChanged(TrackingEvent e){for(const auto& slot:slots_)slot->TrackingChanged(e);}
    void UpdateAudio(bool enabled){for(const auto& slot:slots_)slot->UpdateAudio(enabled);}
    RenderContributions Bind(RenderContributions base){
        base_=base;base.context=this;
        base.appendContext=[](void* p,RenderScene& render,const FrameInput& frame,double time){
            auto& self=*static_cast<BetaVehicleManager*>(p);
            if(self.base_.appendContext)self.base_.appendContext(self.base_.context,render,frame,time);
            for(const auto& slot:self.slots_)slot->Append(render);
        };
        base.lightContext=[](void* p,SceneLight& light,double time){
            auto& self=*static_cast<BetaVehicleManager*>(p);
            if(self.base_.lightContext)self.base_.lightContext(self.base_.context,light,time);
            for(const auto& slot:self.slots_)slot->Lights(light);
        };
        if(base.residentTiles)base.residentTiles=[](void* p)->const GpuSceneCache*{
            auto& self=*static_cast<BetaVehicleManager*>(p);return self.base_.residentTiles(self.base_.context);
        };
        return base;
    }
};
}

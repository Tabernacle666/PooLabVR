#pragma once
#include "TerrBench.h"
#include "VehicleBigRedSession.h"
#include "VehicleBikeSession.h"
#include "VehicleTruckSession.h"
#include "VehicleFSeriesSession.h"
#include "VehicleEngineAudio.h"
#include <limits>
#include <memory>

namespace OASIS {
// The shared master facade frame is independent of the world's axes.
// Distances are physical metres, from the actual ground-level glyph band.
inline std::optional<XMFLOAT3> BetaFacadeSite(const BuildingCampus& campus,const TerrBenchFlora& flora,
    const Pose& player,float distance,bool rear,float clearance,float height){
    const auto& master=campus.MasterSpawn();const auto& d=master.Definition();
    float best=std::numeric_limits<float>::max();std::optional<XMFLOAT3> selected;
    const auto consider=[&](XMFLOAT3 p){
        const auto y=campus.GroundHeight(p);if(!y)return;p.y=*y;
        const float score=std::hypot(p.x-player.p.x,p.z-player.p.z);
        if(score>=best||!flora.VehicleSpawnClear(campus,p,clearance,height))return;
        for(float dx:{-clearance,0.f,clearance})for(float dz:{-clearance,0.f,clearance}){
            if(dx*dx+dz*dz>clearance*clearance+.001f)continue;
            const auto q=Add(p,master.PlaceDirection({dx,0,dz}));
            const auto support=campus.GroundHeight(q);
            if(!support||std::abs(*support-p.y)>.25f)return;
        }
        best=score;selected=p;
    };
    // Fixed local reservations make the same anchors available after relaunch
    // or forest tuning. The search below is only a fallback.
    consider(campus.MasterFacadePoint(distance,rear));
    if(selected)return selected;
    const float z=rear?d.depth+distance:-distance;
    for(const auto band:Buildings::GlyphBands(d,0)){
        if(band.left>=band.right)continue;
        const float step=.5f/d.xScale;
        for(float x=band.left+step*.5f;x<band.right;x+=step)
            consider(master.Scene({x,0.f,z}));
    }
    return selected;
}
// Ground vehicles share ownership, rig publication and audio lifecycle;
// model-specific steering, mechanics and features remain in each session.
class BetaVehicleManager {
    struct Slot {
        virtual ~Slot()=default;
        virtual XMFLOAT3 SeatPosition()const=0;
        virtual bool Mounted()const=0;
        virtual void LeaveSeat()=0;
        virtual bool Seated()const=0;
        virtual bool HandLampActive()const=0;
        virtual bool SupportsHandLamp()const=0;
        virtual void Tick(FrameInput&,const Pose*,XMFLOAT4X4&,const XMFLOAT4X4*)=0;
        virtual void Idle(const FrameInput&)=0;
        virtual void ToggleLamp()=0;
        virtual void HandLamp(const PoseActionState&,FXMMATRIX)=0;
        virtual void Append(RenderScene&)=0;
        virtual void Lights(SceneLight&)const=0;
        virtual void Publish(std::vector<SceneNode>&,std::vector<float>&)=0;
        virtual void TrackingChanged(TrackingEvent)=0;
        virtual void UpdateAudio(bool,const Pose*)=0;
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
        const BuildingCampus& building_;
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
            :building_(building),source_(Load(env)),session_(source_,building.LodExtent(),false,&building,
              [](const void* p,XMFLOAT3 pos){return static_cast<const BuildingCampus*>(p)->GroundHeight(pos);}),
              identity_(identity){
            if constexpr(requires{session_.BindTuning(tuning);})session_.BindTuning(tuning);
            session_.Relocate(site.x,site.z);session_.Start();
            if constexpr(requires{session_.EnableNightTestLighting();})if(night)session_.EnableNightTestLighting();
            world_.resize(source_.nodes.size());
            if constexpr(requires{session_.UseWorldLights(source_);})session_.UseWorldLights(source_);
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
        void LeaveSeat()override{session_.LeaveSeat();}
        bool Seated()const override{return session_.Seated();}
        bool HandLampActive()const override{return session_.HandLampActive();}
        bool SupportsHandLamp()const override{if constexpr(requires{Session::SupportsHandLamp;})return Session::SupportsHandLamp;else return true;}
        void Tick(FrameInput& f,const Pose* raw,XMFLOAT4X4& transform,const XMFLOAT4X4* walking)override{
            session_.Tick(f,raw,transform,walking);
        }
        void Idle(const FrameInput& f)override{session_.IdleInteraction(f);}
        void ToggleLamp()override{session_.ToggleHandLamp();}
        void HandLamp(const PoseActionState& aim,FXMMATRIX tracking)override{session_.UpdateHandLamp(aim,tracking);}
        void TrackingChanged(TrackingEvent e)override{const auto map=session_.Mapping();map.event(map.context,e);}
        void Publish(std::vector<SceneNode>& nodes,std::vector<float>& weights)override{
            const auto& pose=*source_.liveNodePoses;
            for(size_t i=0;i<pose.size();++i){
                auto node=pose[i];
                if(node.parent!=Invalid)node.parent+=offsets_.node;
                node.weightStart+=offsets_.weight;
                nodes[offsets_.node+i]=node;
            }
            if(source_.liveMorphWeights){
                const auto& local=*source_.liveMorphWeights;
                std::copy(local.begin(),local.end(),weights.begin()+offsets_.weight);
            }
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
            if constexpr(requires{session_.AppendWorldLights(render,world_);})session_.AppendWorldLights(render,world_);
            if constexpr(requires{session_.AppendMicroLights(render,world_);})session_.AppendMicroLights(render,world_);
            render.count=uint32_t(render.objects.size());
        }
        VehicleLab::BigRedTelemetry BigRedState()const override{
            if constexpr(requires{session_.Telemetry();})return session_.Telemetry();
            else return {};
        }
        void UpdateAudio(bool enabled,const Pose* listener)override{
            if constexpr(requires{Session::SoundModel;session_.EngineSound();}){
                if(enabled&&session_.Running()){
                    if(!audio_)audio_=std::make_unique<VehicleLab::VehicleEngineAudio>(Session::SoundModel);
                    auto engine=session_.EngineSound();
                    if constexpr(requires{session_.TiresSolo();})if(session_.TiresSolo())engine.gain=0.f;
                    if constexpr(requires{session_.TireSound(listener,[](XMFLOAT3){return VehicleLab::TireSurface::Neutral;});})
                        audio_->Update(engine,session_.TireSound(listener,[&](XMFLOAT3 p){return building_.AudioSurface(p);}));
                    else audio_->Update(engine);
                }else if(!session_.Running())audio_.reset();
                else if(audio_)audio_->Update({});
            }
        }
    };
    VehicleLab::BigRedTuning bigRedTuning_,bikeTuning_{VehicleLab::FactoryBike};
    XMFLOAT3 bigRedSpawn_;
    std::vector<std::unique_ptr<Slot>> slots_;
    std::vector<SceneNode> poses_;
    std::vector<float> weights_;
    Slot* rider_{};
    RenderContributions base_{};
    XMFLOAT4X4 boardFrom_{};
    bool releaseBeforeBoard_{},bHeld_{};
    static XMFLOAT3 Spawn(const BuildingCampus& building,const TerrBenchFlora& flora,const Pose& player){
        if(building.VehicleLabMode())return building.LabPoint(-45.f,-10.f);
        const auto selected=BetaFacadeSite(building,flora,player,20.f,false,2.f,2.4f);
        if(!selected)Fail("BETA Big Red: no master front facade spawn at 20 m");
        char line[160];std::snprintf(line,sizeof(line),"beta_bigred master=%llu facade_m=20 xyz=%.3f,%.3f,%.3f\r\n",
            static_cast<unsigned long long>(building.MasterSpawn().Definition().id),selected->x,selected->y,selected->z);
        DiagnosticLine(line);
        return *selected;
    }
    static XMFLOAT3 BikeSpawn(const BuildingCampus& building,const TerrBenchFlora& flora,XMFLOAT3 ship){
        if(building.VehicleLabMode())return building.LabPoint(-35.f,-10.f);
        // Reserve a small pad alongside the actual rear parking position.
        // Search only the neighbouring parking strip, never a second forest.
        const auto& master=building.MasterSpawn();
        for(float distance:{6.f,7.f,8.f,10.f,12.f})for(float sign:{1.f,-1.f}){
            auto p=Add(ship,master.PlaceDirection({sign*distance,0.f,0.f}));
            const auto y=building.GroundHeight(p);if(!y)continue;p.y=*y;
            if(!flora.VehicleSpawnClear(building,p,1.3f,2.1f))continue;
            bool supported=true;
            for(float x:{-1.f,1.f})for(float z:{-1.f,1.f}){
                const auto q=Add(p,master.PlaceDirection({x,0.f,z}));
                const auto ground=building.GroundHeight(q);
                if(!ground||std::abs(*ground-p.y)>.25f)supported=false;
            }
            if(!supported)continue;
            return p;
        }
        Fail("BETA XL500R: no clear site beside shuttle");
    }
    static XMFLOAT3 SeriesSpawn(const BuildingCampus& building,const TerrBenchFlora& flora,
                              const Pose& player,XMFLOAT3 bigRed,XMFLOAT3 bike,std::optional<XMFLOAT3> truck={}){
        if(building.VehicleLabMode())return building.LabPoint(-7.f,-10.f);
        // Cover the entire 256-inch frame, plus the front bumper, with overlapping pads.
        const auto fits=[&](XMFLOAT3& p){
            auto h=building.GroundHeight(p);if(!h)return false;
            p.y=*h;
            for(int step=0;step<=10;++step){
                const auto q=Add(p,{0.f,0.f,-float(step)+.25f});
                if(truck&&std::hypot(q.x-truck->x,q.z-truck->z)<7.f)return false;
                if(std::hypot(q.x-bigRed.x,q.z-bigRed.z)<4.f||std::hypot(q.x-bike.x,q.z-bike.z)<4.f||
                   std::hypot(q.x-player.p.x,q.z-player.p.z)<3.f)return false;
                for(float dx:{-1.2f,1.2f}){
                    const auto ground=building.GroundHeight(Add(q,{dx,0.f,0.f}));
                    if(!ground||std::abs(*ground-p.y)>.25f)return false;
                }
                if(!flora.VehicleSpawnClear(building,q,1.55f,3.3f))return false;
            }
            return true;
        };
        auto site=building.MasterTruckSite();if(fits(site))return site;
        for(float radius:{9.f,14.f,21.f,30.f,45.f,64.f,96.f,128.f}){
            for(int i=0;i<48;++i){
                const float a=6.28318531f*float(i)/48.f;
                auto p=Add(bigRed,{radius*std::sin(a),0.f,radius*std::cos(a)});
                if(fits(p))return p;
            }
        }
        Fail("F-Series: no clear ground under full chassis");
    }
    static XMFLOAT3 TruckSpawn(const BuildingCampus& building,const TerrBenchFlora& flora,
                              const Pose& player,XMFLOAT3 bigRed,XMFLOAT3 bike){
        if(building.VehicleLabMode())return building.LabPoint(-20.f,-10.f);
        const auto& master=building.MasterSpawn();
        const auto supported=[&](XMFLOAT3& p){
            const auto y=building.GroundHeight(p);if(!y)return false;p.y=*y;
            for(float dx:{-1.1f,1.1f})for(float dz:{-4.1f,1.f}){
                const auto ground=building.GroundHeight(Add(p,{dx,0.f,dz}));
                if(!ground||std::abs(*ground-p.y)>.25f)return false;
            }
            return true;
        };
        // The campus excludes vegetation at this exact anchor before building
        // its catalogue, just as it does for the other permanent parking pads.
        auto reserved=building.MasterTruckSite();
        if(supported(reserved)&&std::hypot(reserved.x-bigRed.x,reserved.z-bigRed.z)>=7.f&&
            std::hypot(reserved.x-bike.x,reserved.z-bike.z)>=7.f){
            char line[160];std::snprintf(line,sizeof(line),"ford_f150 spawn=reserved xyz=%.3f,%.3f,%.3f\r\n",reserved.x,reserved.y,reserved.z);
            DiagnosticLine(line);
            return reserved;
        }
        // Secondary search only if the reserved support or separation is invalid.
        for(float radius:{8.f,12.f,16.f,24.f,32.f,48.f,64.f,96.f,128.f}){
            for(unsigned i=0;i<24;++i){
                const float angle=float(i)*6.28318530718f/24.f;
                auto p=Add(bigRed,master.PlaceDirection({radius*std::cos(angle),0.f,radius*std::sin(angle)}));
                if(std::hypot(p.x-bigRed.x,p.z-bigRed.z)<7.f||std::hypot(p.x-bike.x,p.z-bike.z)<7.f||std::hypot(p.x-player.p.x,p.z-player.p.z)<5.f)continue;
                if(!supported(p))continue;
                // Check the actual elongated chassis footprint, not a large
                // empty disk around the front axle.
                bool clear=true;
                for(float z:{-.25f,-1.6f,-2.95f,-3.65f}){
                    if(!flora.VehicleSpawnClear(building,Add(p,{0.f,0.f,z}),1.5f,2.4f)){clear=false;break;}
                }
                if(!clear)continue;
                char line[160];std::snprintf(line,sizeof(line),"ford_f150 spawn xyz=%.3f,%.3f,%.3f\r\n",p.x,p.y,p.z);
                DiagnosticLine(line);
                return p;
            }
        }
        Fail("Ford F150: no clear supported parking site near Big Red");
    }
public:
    BetaVehicleManager(SceneData& scene,const BuildingCampus& building,const TerrBenchFlora& flora,const Pose& player,XMFLOAT3 ship,bool night=false)
        :bigRedSpawn_(Spawn(building,flora,player)){
        slots_.push_back(std::make_unique<Model<VehicleLab::BigRedSession>>(scene,building,bigRedSpawn_,L"OASIS_BIGRED_GLB",0u,bigRedTuning_,night));
        const auto bikeSite=BikeSpawn(building,flora,ship);
        slots_.push_back(std::make_unique<Model<VehicleLab::BikeSession>>(scene,building,bikeSite,L"OASIS_BIKE_GLB",1u,bikeTuning_,night));
        std::optional<XMFLOAT3> truckSite;
        if(!building.VehicleLabMode()&&GetEnvironmentVariableW(L"OASIS_TRUCK_GLB",nullptr,0)){
            truckSite=TruckSpawn(building,flora,player,bigRedSpawn_,bikeSite);
            slots_.push_back(std::make_unique<Model<VehicleLab::TruckSession>>(scene,building,*truckSite,L"OASIS_TRUCK_GLB",2u,bigRedTuning_));
        }
        if(GetEnvironmentVariableW(L"OASIS_FSERIES_GLB",nullptr,0)){
            const auto site=SeriesSpawn(building,flora,player,bigRedSpawn_,bikeSite,truckSite);
            slots_.push_back(std::make_unique<Model<VehicleLab::FSeriesSession>>(scene,building,site,L"OASIS_FSERIES_GLB",3u,bigRedTuning_,night));
        }
        if(slots_.size()<3)Fail("Vehicle lab: no truck or F-Series asset");
        poses_=scene.nodes;weights_=scene.weights;
        for(const auto& slot:slots_)slot->Publish(poses_,weights_);
        scene.liveNodePoses=&poses_;scene.liveMorphWeights=&weights_;
    }
    XMFLOAT3 BigRedSpawnSite()const{return bigRedSpawn_;}
    VehicleLab::BigRedTuning& BigRedSettings(){return bigRedTuning_;}
    VehicleLab::BigRedTuning& BikeSettings(){return bikeTuning_;}
    VehicleLab::BigRedTelemetry BikeState()const{return slots_.size()<2?VehicleLab::BigRedTelemetry{}:slots_[1]->BigRedState();}
    VehicleLab::BigRedTelemetry BigRedState()const{return slots_.empty()?VehicleLab::BigRedTelemetry{}:slots_.front()->BigRedState();}
    void ReleaseForRespawn(){if(rider_){rider_->LeaveSeat();rider_->Publish(poses_,weights_);rider_=nullptr;}releaseBeforeBoard_=true;}
    bool Mounted()const{return rider_!=nullptr;}
    VehicleLab::BigRedTelemetry RiderState()const{return rider_?rider_->BigRedState():VehicleLab::BigRedTelemetry{};}
    bool RiderBike()const{return slots_.size()>1&&rider_==slots_[1].get();}
    bool RiderTruck()const{return rider_&&slots_.size()>2&&std::any_of(slots_.begin()+2,slots_.end(),[&](const auto& slot){return slot.get()==rider_;});}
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
        if(!rider_&&closest&&bPressed&&closest->SupportsHandLamp()){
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
            slot->Publish(poses_,weights_);
        }
        return owns;
    }
    void TrackingChanged(TrackingEvent e){for(const auto& slot:slots_)slot->TrackingChanged(e);}
    void UpdateAudio(bool enabled,const Pose* listener=nullptr){for(const auto& slot:slots_)slot->UpdateAudio(enabled,listener);}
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

#pragma once
#include "TerrBench.h"
#include "EarthArrival.h"
#include "VehicleBigRedSession.h"
#include "VehicleFourTraxSession.h"
#include "MunicipalSession.h"
#include "AdventureSession.h"
#include "PlanetOcclusion.h"
#include "VehicleBikeSession.h"
#include "SpxSession.h"
#include <type_traits>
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
        virtual VehicleLab::RoadPose Parking()const=0;
        virtual bool RestoreParking(const VehicleLab::RoadPose&)=0;
        virtual WorldPoint SeatPosition()const=0;
        virtual std::array<VehicleLab::GrassWheel,4> GrassWheels()const=0;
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
        virtual void Publish(std::vector<SceneNode>&)=0;
        virtual void TrackingChanged(TrackingEvent)=0;
        virtual bool AwaitRider(const VehicleLab::RoadPose&)=0;
        virtual void UpdateAudio(bool,float)=0;
        virtual void ResetParking()=0;
        virtual bool LeftHandFree()const{return false;}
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
        std::vector<uint8_t> roadNodes_;
        std::unique_ptr<VehicleLab::VehicleEngineAudio> audio_;
        uint32_t identity_{};
        bool sharedRigid_{};
        XMFLOAT3 parking_{};
        float parkingYaw_{};
        const BuildingCampus* building_{};
        NativeMudTerrain* activeSoil_{};
    public:
        Model(SceneData& scene,const BuildingCampus& building,XMFLOAT3 site,const wchar_t* env,uint32_t identity,const VehicleLab::BigRedTuning& tuning,bool night=false,const Model* existing=nullptr)
            :source_(Load(env)),session_(source_,EarthFreeRoam()?XMFLOAT4{building.LodExtent().x,building.LodExtent().y,building.LodExtent().z,30000.f}:building.LodExtent(),false,&building,
              [](const void* p,XMFLOAT3 pos){return static_cast<const BuildingCampus*>(p)->GroundHeight(pos);}),
              identity_(identity),parking_(site),parkingYaw_(building.MudExperiment()?building.MudExperiment()->ParkingYaw():0.f),building_(&building){
            if constexpr(requires{session_.BindTuning(tuning);})session_.BindTuning(tuning);
            if constexpr(requires{session_.BindSurface(building.Territory().Body(),building.LodExtent().w);})
                if(!building.MudExperiment())session_.BindSurface(building.Territory().Body(),building.LodExtent().w);
            if constexpr(requires{session_.BindSoil(std::declval<VehicleLab::AtcSoilDrive&>(),source_);}){
                for(auto* mud:building.MudSites())mud->Drive().SetGroundQuery(&building,[](const void* context,double x,double z,double datum){
                    return static_cast<const BuildingCampus*>(context)->MudBaseHeight(x,z,datum);
                });
                if(auto* mud=building.MudExperiment()){
                    activeSoil_=mud;session_.BindSoil(mud->Drive(),source_);
                }
            }
            ResetParking();session_.Start();

            if constexpr(requires{session_.EnableNightTestLighting();})if(night)session_.EnableNightTestLighting();
            world_.resize(source_.nodes.size());
            roadNodes_.resize(world_.size());
            if constexpr(requires{session_.RoadRoot();}){
                for(auto id:source_.nodeOrder){
                    const auto parent=source_.nodes[id].parent;
                    roadNodes_[id]=id==session_.RoadRoot()||(parent!=Invalid&&roadNodes_[parent]);
                }
            }
            if constexpr(requires{session_.UseWorldLights(source_);})session_.UseWorldLights(source_);
            const auto first=scene.objects.size(),firstLight=scene.lights.size();
            // A second rigid machine needs its own transform hierarchy
            // and lights. Its immutable geometry and materials stay shared.
            sharedRigid_=existing&&!source_.bones.size()&&source_.weights.empty()&&
                std::none_of(source_.meshes.motions.begin(),source_.meshes.motions.end(),
                    [](const auto& m){return m.morphCount||m.boneCount;});
            if(sharedRigid_){
                offsets_=existing->offsets_;
                offsets_.node=uint32_t(scene.nodes.size());
                for(auto n:source_.nodes){
                    if(n.parent!=Invalid)n.parent+=offsets_.node;
                    scene.nodes.push_back(n);
                }
                for(auto i:source_.nodeOrder)scene.nodeOrder.push_back(i+offsets_.node);
                for(auto light:source_.lights){
                    if(light.animationNode!=Invalid)light.animationNode+=offsets_.node;
                    scene.lights.push_back(light);
                }
            }else offsets_=AppendLiveRig(scene,source_);
            scene.objects.resize(first);
            for(size_t i=firstLight;i<scene.lights.size();++i)scene.lights[i].id=0x64000000u+identity_*4096u+uint32_t(i-firstLight);
            const uint32_t morphNode=uint32_t(scene.nodes.size());
            bool localMorph=false;
            if(!sharedRigid_)for(size_t i=offsets_.mesh;i<scene.meshes.motions.size();++i){
                auto& motion=scene.meshes.motions[i];
                if(motion.boneCount)continue;
                if(motion.morphCount){motion.node=morphNode;localMorph=true;}
                else motion.node=Invalid;
            }
            if(localMorph){scene.nodes.emplace_back();scene.nodeOrder.push_back(morphNode);}
            parts_=std::move(source_.objects);motions_=std::move(source_.meshes.motions);
            source_.meshes={};source_.textures={};source_.materials={};source_.samplers={};
        }
        void ApproachShore(WorldPoint head){session_.Approach(head);}
        void ResetParking()override{
            if constexpr(std::is_same_v<Session,VehicleLab::MunicipalSession>){
                if(identity_==10u){
                    const auto& body=building_->Territory().Body();
                    const auto p=Pavement::Origin(body)+WorldPoint{0.,body.center.y+Planet::Radius,6.};
                    const auto up=body.Up(p);
                    const auto right=Canada::UnitVector(WorldPoint{1.,0.,0.}-up*up.x);
                    const VehicleLab::RoadPose launch{up*Planet::Radius,right,0.};
                    if(!(session_.Mounted()?session_.RestoreParking(launch):session_.AwaitRider(launch)))
                        Fail("Municipal boulevard parking");
                    return;
                }
            }
            if constexpr(std::is_same_v<Session,VehicleLab::FourTraxSession>){
                if(EarthFreeRoam()){
                    const bool beach=KenoMode==KenoPass::Beach||KenoMode==KenoPass::Adventure;
                    const auto q=beach?KenogamiLaunch::Quad():
                        KenoMode==KenoPass::Works?KenogamiSurvey::Works().FourTrax():KenogamiSurvey::Quad();
                    const auto axis=beach?EarthGeo::LongitudeEast(EarthGeo::Geographic(q).lon):
                        KenogamiSurvey::BankRight(q,KenogamiSurvey::Across());
                    const VehicleLab::RoadPose launch{q,axis,beach?KenogamiLaunch::QuadYaw:0.f};
                    if(!(session_.Mounted()?session_.RestoreParking(launch):session_.AwaitRider(launch)))
                        Fail("TERRE FourTrax launch");
                    return;
                }
            }
            session_.Relocate(parking_.x,parking_.z,parkingYaw_);
        }
        VehicleLab::RoadPose Parking()const override{
            if constexpr(requires{session_.Parking();})return session_.Parking();
            return {};
        }
        bool RestoreParking(const VehicleLab::RoadPose& p)override{
            if constexpr(requires{session_.RestoreParking(p);})return session_.RestoreParking(p);
            return false;
        }
        WorldPoint SeatPosition()const override{
            if constexpr(requires{session_.WorldSeat();})return session_.WorldSeat();
            const auto p=session_.SeatPosition();
            return {p.x,p.y,p.z};
        }
        std::array<VehicleLab::GrassWheel,4> GrassWheels()const override{
            std::array<VehicleLab::GrassWheel,4> out{};const auto wheels=session_.GrassWheels();
            std::copy(wheels.begin(),wheels.end(),out.begin());return out;
        }
        bool Mounted()const override{return session_.Mounted();}
        void LeaveSeat()override{session_.LeaveSeat();}
        bool Seated()const override{return session_.Seated();}
        bool HandLampActive()const override{return session_.HandLampActive();}
        bool SupportsHandLamp()const override{if constexpr(requires{Session::SupportsHandLamp;})return Session::SupportsHandLamp;else return true;}
        void Tick(FrameInput& f,const Pose* raw,XMFLOAT4X4& transform,const XMFLOAT4X4* walking)override{
            if constexpr(requires{session_.SwitchSoil(std::declval<VehicleLab::AtcSoilDrive&>());}){
                if(EarthFreeRoam()){
                    const auto p=SeatPosition();
                    if(auto* site=building_->MudAt({float(p.x),float(p.y),float(p.z)},2.f);site&&site!=activeSoil_){
                        session_.SwitchSoil(site->Drive());activeSoil_=site;
                    }
                }
            }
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
            if constexpr(requires{session_.RoadOrigin();}){
                const auto p=session_.RoadOrigin();
                render.roadOrigin={float(p.x),float(p.y),float(p.z)};
            }
            for(auto index:source_.nodeOrder){
                const auto& node=pose[index];
                auto world=node.matrixOnly?XMLoadFloat4x4(&node.matrix):
                    XMMatrixScaling(node.scale.x,node.scale.y,node.scale.z)*Matrix(node.pose);
                if(node.parent!=Invalid)world=world*XMLoadFloat4x4(&world_[node.parent]);
                if constexpr(requires{session_.RoadOrigin();}){
                    if(index==session_.RoadRoot()){
                        const auto anchor=render.roadOrigin;
                        const auto low=RelativeTo(session_.RoadOrigin(),{anchor.x,anchor.y,anchor.z});
                        world.r[3]=XMVectorSet(low.x,low.y,-low.z,1.f);
                    }
                }
                XMStoreFloat4x4(&world_[index],world);
            }
            const auto first=render.objects.size();
            if constexpr(requires{session_.VisiblePart(uint32_t{});}){
                for(const auto& part:parts_)
                    if(session_.VisiblePart(motions_.at(part.mesh).node))render.objects.push_back(part);
            }else render.objects.insert(render.objects.end(),parts_.begin(),parts_.end());
            session_.AppendPilotLamps(render);
            for(size_t i=first;i<render.objects.size();++i){
                auto& object=render.objects[i];
                const auto& motion=motions_.at(object.mesh);
                if(motion.node!=Invalid&&!motion.boneCount){
                    auto world=mirror*XMLoadFloat4x4(&world_[motion.node])*mirror;
                    WorldPoint origin{render.roadOrigin.x,render.roadOrigin.y,render.roadOrigin.z};
                    bool anchored=roadNodes_[motion.node]!=0;
                    if constexpr(requires{session_.ParkedPart(motion.node,origin,world);})
                        anchored=session_.ParkedPart(motion.node,origin,world)||anchored;
                    if(anchored)render.AttachOrigin(i,origin);
                    XMVECTOR scale,rotation,translation;
                    if(!XMMatrixDecompose(&scale,&rotation,&translation,world))Fail("vehicle part transform");
                    XMStoreFloat3(&object.current.p,translation);
                    XMStoreFloat4(&object.current.q,rotation);
                    XMStoreFloat3(&object.scale,scale);
                    object.previous=object.current;
                    if(!motion.morphCount)object.flags&=~uint32_t(DeformedObject);
                }
                if constexpr(requires{session_.LoadMaterial(motion.node,object.material);})
                    object.material=session_.LoadMaterial(motion.node,object.material);
                object.mesh+=offsets_.mesh;object.material+=offsets_.material;
                object.id=(sharedRigid_?0x61000000u:0x60000000u)|object.mesh;
                // Ground vehicles already publish native OASIS world metres.
                // SolarWorldVisual is reserved for visual-only cosmos contributors.
                object.flags=(object.flags&~uint32_t(SolarWorldVisual))|DynamicObject;
            }
            // Light producers still consume absolute glTF coordinates.
            if constexpr(requires{session_.RoadOrigin();}){
                const auto beam=session_.RoadLamp();
                if(beam<world_.size()&&roadNodes_[beam]){
                    const auto& m=world_[beam];
                    render.roadLamp={m._41,m._42,-m._43};
                    render.roadLampNode=offsets_.node+beam;
                }
                const auto p=render.roadOrigin;
                for(auto index:source_.nodeOrder)if(roadNodes_[index]){
                    auto& m=world_[index];m._41+=p.x;m._42+=p.y;m._43-=p.z;
                }
            }
            if constexpr(requires{session_.AppendWorldLights(render,world_);})session_.AppendWorldLights(render,world_);
            if constexpr(requires{session_.AppendMicroLights(render,world_);})session_.AppendMicroLights(render,world_);
            render.count=uint32_t(render.objects.size());
        }
        bool LeftHandFree()const override{
            if constexpr(requires{session_.LeftHandFree();})return session_.LeftHandFree();
            return false;
        }
        VehicleLab::BigRedTelemetry BigRedState()const override{
            if constexpr(requires{session_.Telemetry();})return session_.Telemetry();
            else return {};
        }
        bool AwaitRider(const VehicleLab::RoadPose& pose)override{
            if constexpr(requires{session_.AwaitRider(pose);})return session_.AwaitRider(pose);
            return false;
        }
        void UpdateAudio(bool enabled,float gain)override{
            if(enabled&&session_.Running()){
                if(!audio_)audio_=std::make_unique<VehicleLab::VehicleEngineAudio>(Session::SoundModel);
                auto sound=session_.EngineSound();
                sound.gain*=gain;
                if constexpr(requires{session_.RadioSound();})audio_->Update(sound,session_.RadioSound());
                else audio_->Update(sound);
            }else if(!session_.Running())audio_.reset();
            else if(audio_)audio_->Update({});
        }
    };
    const TerrBenchFlora& flora_;
    WorldPoint planetCenter_{};
    VehicleLab::BigRedTuning bigRedTuning_,bikeTuning_{VehicleLab::FactoryBike};
    XMFLOAT3 bigRedSpawn_;
    std::vector<std::unique_ptr<Slot>> slots_;
    std::vector<SceneNode> poses_;
    std::vector<float> weights_;
    Slot* rider_{};
    Model<VehicleLab::SpxSession>* spx_{};
    Slot* adventure_{};
    Slot* municipal_{};
    Slot* boulevard_{};
    bool Hydraulic(const Slot* s)const{return s&&(s==municipal_||s==boulevard_);}
    VehicleLab::MunicipalStick hydraulicStick_{};
    bool externalView_{true};
    XMFLOAT2 orbitStick_{};
    Slot* workQuad_{};
    VehicleLab::BigRedTuning workQuadTuning_{VehicleLab::FactoryFourTrax};
    unsigned earthResetCycle_{};
    RenderContributions base_{};
    XMFLOAT4X4 boardFrom_{};
    WorldPoint boardOrigin_{};
    bool releaseBeforeBoard_{},bHeld_{};
    NativeMudTerrain* mud_{};
    std::vector<NativeMudTerrain*> mudSites_;
    static XMFLOAT3 Spawn(const BuildingCampus& building,const TerrBenchFlora& flora,const Pose& player){
        if(EarthFreeRoam())return building.ReceptionSpawn(5.f);
        if(auto* mud=building.MudExperiment())return mud->ParkingSite(false);
        if(FirstPlanetReception)return building.ReceptionSpawn(5.f);
        const auto selected=BetaFacadeSite(building,flora,player,20.f,false,2.f,2.4f);
        if(!selected)Fail("BETA Big Red: no master front facade spawn at 20 m");
        char line[160];std::snprintf(line,sizeof(line),"beta_bigred master=%llu facade_m=20 xyz=%.3f,%.3f,%.3f\r\n",
            static_cast<unsigned long long>(building.MasterSpawn().Definition().id),selected->x,selected->y,selected->z);
        DiagnosticLine(line);
        return *selected;
    }
    static XMFLOAT3 BikeSpawn(const BuildingCampus& building,const TerrBenchFlora& flora,XMFLOAT3 ship){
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
public:
    BetaVehicleManager(SceneData& scene,const BuildingCampus& building,const TerrBenchFlora& flora,const Pose& player,XMFLOAT3 ship,bool night=false,bool includeBike=true)
        :flora_(flora),planetCenter_(building.Territory().Body().center),bigRedSpawn_(Spawn(building,flora,player)),mud_(building.MudExperiment()),mudSites_(building.MudSites()){
        if(EarthFreeRoam()&&KenoMode==KenoPass::Works){
            slots_.push_back(std::make_unique<Model<VehicleLab::MunicipalSession>>(scene,building,bigRedSpawn_,L"OASIS_MUNICIPAL_GLB",0u,bigRedTuning_,night));
            municipal_=slots_.back().get();
        }else if(GetEnvironmentVariableW(L"OASIS_FOURTRAX_GLB",nullptr,0)){
            bigRedTuning_=VehicleLab::FactoryFourTrax;
            slots_.push_back(std::make_unique<Model<VehicleLab::FourTraxSession>>(scene,building,bigRedSpawn_,L"OASIS_FOURTRAX_GLB",0u,bigRedTuning_,night));
        }else slots_.push_back(std::make_unique<Model<VehicleLab::BigRedSession>>(scene,building,bigRedSpawn_,L"OASIS_BIGRED_GLB",0u,bigRedTuning_,night));
        if(includeBike&&!mud_)slots_.push_back(std::make_unique<Model<VehicleLab::BikeSession>>(scene,building,BikeSpawn(building,flora,ship),L"OASIS_BIKE_GLB",1u,bikeTuning_,night));
        if(EarthFreeRoam()){
            slots_.push_back(std::make_unique<Model<VehicleLab::SpxSession>>(scene,building,bigRedSpawn_,L"OASIS_SPX_GLB",7u,bigRedTuning_,night));
            spx_=static_cast<Model<VehicleLab::SpxSession>*>(slots_.back().get());
            slots_.push_back(std::make_unique<Model<VehicleLab::AdventureSession>>(scene,building,bigRedSpawn_,L"OASIS_90_GLB",9u,bigRedTuning_,night));
            adventure_=slots_.back().get();
            if(KenoMode==KenoPass::Beach||KenoMode==KenoPass::Adventure){
                slots_.push_back(std::make_unique<Model<VehicleLab::MunicipalSession>>(scene,building,bigRedSpawn_,L"OASIS_MUNICIPAL_GLB",2u,bigRedTuning_,night));
                municipal_=slots_.back().get();
            }else if(KenoMode==KenoPass::Works){
                slots_.push_back(std::make_unique<Model<VehicleLab::FourTraxSession>>(scene,building,bigRedSpawn_,L"OASIS_FOURTRAX_GLB",8u,workQuadTuning_,night));
                workQuad_=slots_.back().get();
            }
        }
        if(municipal_&&UrbanReception()){
            using Machine=Model<VehicleLab::MunicipalSession>;
            auto city=std::make_unique<Machine>(scene,building,bigRedSpawn_,L"OASIS_MUNICIPAL_GLB",
                10u,bigRedTuning_,night,static_cast<Machine*>(municipal_));
            boulevard_=city.get();slots_.push_back(std::move(city));
        }
        poses_=scene.nodes;weights_=scene.weights;
        for(const auto& slot:slots_)slot->Publish(poses_);
        scene.liveNodePoses=&poses_;scene.liveMorphWeights=&weights_;
    }
    bool ArrivalClear(const BuildingCampus& building,WorldPoint p,double radius)const{
        if(!ReceptionHasTrees()||ReceptionTreeProfile==ReceptionTrees::None)return true;
        return flora_.VehicleSpawnClear(building,{float(p.x),float(p.y),float(p.z)},float(radius),2.1f);
    }
    bool AwaitArrival(const Planet& body,const EarthArrival& arrival){
        if(rider_||slots_.empty())return false;
        auto* slot=arrival.vehicle==ArrivalVehicle::Municipal?municipal_:slots_.front().get();
        const VehicleLab::RoadPose pose{body.Up(arrival.parking)*Planet::Radius,arrival.right,0.};
        if(!slot||!slot->AwaitRider(pose))return false;
        slot->Publish(poses_);
        releaseBeforeBoard_=true;
        earthResetCycle_=0;
        return true;
    }
    VehicleLab::RoadPose BigRedParking()const{return slots_.front()->Parking();}
    bool RestoreBigRed(const VehicleLab::RoadPose& p){
        if(!slots_.front()->RestoreParking(p))return false;
        slots_.front()->Publish(poses_);
        return true;
    }
    XMFLOAT3 BigRedSpawnSite()const{return bigRedSpawn_;}
    // Actual separate wheel footprints: front and two rear ATC; front and rear moto.
    std::array<VehicleLab::GrassWheel,5> GrassWheelContacts()const{
        const auto atc=(rider_?rider_:slots_[0].get())->GrassWheels();
        const auto bike=slots_.size()>1?slots_[1]->GrassWheels():std::array<VehicleLab::GrassWheel,4>{};
        if(atc[3].touching)return {atc[0],atc[1],atc[2],atc[3],{}};
        return {atc[0],atc[1],atc[2],bike[0],bike[1]};
    }
    VehicleLab::BigRedTuning& BigRedSettings(){return bigRedTuning_;}
    VehicleLab::BigRedTuning& BikeSettings(){return bikeTuning_;}
    VehicleLab::BigRedTelemetry BikeState()const{return slots_.size()<2||slots_[1].get()==spx_?VehicleLab::BigRedTelemetry{}:slots_[1]->BigRedState();}
    VehicleLab::BigRedTelemetry BigRedState()const{return slots_.empty()?VehicleLab::BigRedTelemetry{}:slots_.front()->BigRedState();}
    // Bind the parked rig to the admitted gravel apron once. The distant
    // beach and the unfinished native terrain have different support heights.
    void PrepareWorksParking(){
        if(!municipal_)return;
        municipal_->ResetParking();
        municipal_->Publish(poses_);
        releaseBeforeBoard_=true;
    }
    void ReleaseForRespawn(){
        if(rider_){rider_->LeaveSeat();rider_->Publish(poses_);rider_=nullptr;}
        if(EarthFreeRoam()&&!slots_.empty()){
            // Menu respawn works even after dismounting on another continent.
            if(adventure_&&KenoMode==KenoPass::Adventure){adventure_->ResetParking();adventure_->Publish(poses_);}
            if(workQuad_){workQuad_->ResetParking();workQuad_->Publish(poses_);}
            if(spx_){spx_->ResetParking();spx_->Publish(poses_);}
            slots_.front()->ResetParking();
            slots_.front()->Publish(poses_);
            earthResetCycle_=0;
        }
        releaseBeforeBoard_=true;
    }
    std::vector<SceneNode>& LivePoses(){return poses_;}
    bool SpxSeated()const{return rider_&&rider_==spx_&&rider_->Seated();}
    bool Mounted()const{return rider_!=nullptr;}
    void ResetCurrentVehicle(){if(rider_){rider_->ResetParking();rider_->Publish(poses_);}}
    void EarthResetCycle(){
        if(!rider_)return;
        if(KenoMode==KenoPass::Adventure||KenoMode==KenoPass::Works||!EarthFreeRoam()||rider_!=slots_.front().get()||earthResetCycle_==0){
            ResetCurrentVehicle();
        }else{
            constexpr EarthGeo::Coord sites[]={{-85.,40.},{24.,15.},{45.505,-73.587}};
            const auto site=sites[earthResetCycle_-1];
            const VehicleLab::RoadPose p{EarthGeo::Direction(site.lat,site.lon)*Planet::Radius,
                EarthGeo::LongitudeEast(site.lon),0.};
            if(!rider_->RestoreParking(p))return;
            rider_->Publish(poses_);
        }
        if(EarthFreeRoam()&&rider_==slots_.front().get())earthResetCycle_=(earthResetCycle_+1)%4;
    }
    bool FreeLeftHand()const{return rider_&&rider_->LeftHandFree();}
    WorldPoint AdventureRight()const{return adventure_->Parking().right;}
    bool DrivingAdventure()const{
        return rider_&&rider_==adventure_&&rider_->Seated();
    }
    std::optional<WorldPoint> BigRedObservationFocus()const{
        if(!rider_||!rider_->Seated())return std::nullopt;
        return rider_->SeatPosition();
    }
    VehicleLab::BigRedTelemetry RiderState()const{return rider_?rider_->BigRedState():VehicleLab::BigRedTelemetry{};}
    void ExternalView(bool enabled){externalView_=enabled;}
    XMFLOAT2 ObservationStick(const FrameInput& input)const{
        if(Hydraulic(rider_))return orbitStick_;
        return input.Vector(StandardVrActions().move);
    }
    bool RiderBike()const{return slots_.size()>1&&slots_[1].get()!=spx_&&rider_==slots_[1].get();}
    bool HandLampActive()const{for(const auto& slot:slots_)if(slot->HandLampActive())return true;return false;}
    bool Frame(FrameInput& frame,const Pose* raw,const XMFLOAT4X4& walking,WorldPoint walkingOrigin,bool allowBoard,XMFLOAT4X4& out){
        const auto& a=StandardVrActions();
        const auto walk=XMLoadFloat4x4(&walking);
        const bool b=frame.Down(a.shuttle,1);
        const bool bPressed=b&&!bHeld_;
        bHeld_=b;
        if(frame.Analog(a.grab,0)<.05f&&frame.Analog(a.grab,1)<.05f)releaseBeforeBoard_=false;
        if(spx_&&raw&&frame.focused&&allowBoard&&rider_&&rider_!=spx_)
            spx_->ApproachShore(rider_->SeatPosition());
        Slot* closest=nullptr;
        if(raw&&frame.focused&&allowBoard&&!rider_){
            const auto dHead=TransformDirection(raw->p,walk);
            const auto head=walkingOrigin+WorldPoint{dHead.x,dHead.y,dHead.z};
            if(spx_)spx_->ApproachShore(head);
            double distance=VehicleInteraction::ApproachMeters;
            for(const auto& slot:slots_){
                const double d=(head-slot->SeatPosition()).Length();
                if(d<distance){distance=d;closest=slot.get();}
            }
        }
        if(!rider_&&closest&&bPressed&&closest->SupportsHandLamp()){
            closest->ToggleLamp();
            releaseBeforeBoard_=true;
        }
        Slot* target=rider_?rider_:(!releaseBeforeBoard_?closest:nullptr);
        bool owns=false;
        orbitStick_={};
        if(!Hydraulic(rider_))hydraulicStick_={};
        if(target){
            if(target==rider_&&target->Seated()&&frame.Pressed(a.recenter,0))EarthResetCycle();
            const bool was=target->Mounted(),seated=target->Seated();
            FrameInput vehicleFrame=frame;vehicleFrame.trackingResidual={};out=walking;
            if(Hydraulic(target)&&seated){
                const auto stick=frame.Vector(a.move);
                if(hydraulicStick_.Route(stick.x,stick.y,frame.Analog(a.grab,0),frame.Analog(a.grab,1),externalView_)){
                    vehicleFrame.State(a.move).vector={};
                    if(externalView_)orbitStick_=stick;
                }
            }
            target->Tick(vehicleFrame,raw,out,was?nullptr:&walking);
            if(target==adventure_){
                if(target->Seated())frame.State(a.handPose)=vehicleFrame.State(a.handPose);
                else if(!was){
                    frame.State(a.equipRightTool).pressed[1]=false;
                    frame.State(a.gravity).pressed[0]=false;
                }
            }
            if(target->Seated()||(was&&seated&&!target->Mounted()))
                frame.trackingResidual=vehicleFrame.trackingResidual;
            if(target->Mounted()){
                if(!was){boardFrom_=walking;boardOrigin_=walkingOrigin;}
                rider_=target;owns=true;
                if(!target->Seated()){
                    const auto from=FromMatrix(XMLoadFloat4x4(&boardFrom_));
                    const auto to=FromMatrix(XMLoadFloat4x4(&out));
                    const float grip=std::max(frame.Analog(a.grab,0),frame.Analog(a.grab,1));
                    const auto targetOrigin=WorldPoint{out._41,out._42,out._43}+vehicleFrame.trackingResidual;
                    const float t=std::clamp(grip,0.f,1.f);
                    const auto origin=boardOrigin_+(targetOrigin-boardOrigin_)*t;
                    auto blended=Blend(from,to,t);
                    blended.p={float(origin.x),float(origin.y),float(origin.z)};
                    XMStoreFloat4x4(&out,Matrix(blended));
                    frame.trackingResidual=origin-WorldPoint{out._41,out._42,out._43};
                }
            }else if(was){
                rider_=nullptr;releaseBeforeBoard_=true;owns=true;
                if(!seated){
                    out=boardFrom_;
                    frame.trackingResidual=boardOrigin_-WorldPoint{out._41,out._42,out._43};
                }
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
    void UpdateAudio(bool enabled,const FrameInput* listener=nullptr){
        for(const auto& slot:slots_){
            float gain=1.f;
            if(listener&&EarthFreeRoam()&&!slot->Mounted()){
                const auto p=listener->head.p;
                const double d=(WorldPoint{p.x,p.y,p.z}+listener->headResidual-slot->SeatPosition()).Length();
                gain=float(1.5/std::max(1.5,d));
            }
            slot->UpdateAudio(enabled,gain);
        }
    }
    RenderContributions Bind(RenderContributions base){
        base_=base;base.context=this;
        base.appendContext=[](void* p,RenderScene& render,const FrameInput& frame,double time){
            auto& self=*static_cast<BetaVehicleManager*>(p);
            if(self.base_.appendContext)self.base_.appendContext(self.base_.context,render,frame,time);
            // Rig anchors are per object. Leave the shared headlight origin with the quad.
            const auto headPosition=frame.head.p;
            const auto eye=WorldPoint{headPosition.x,headPosition.y,headPosition.z}+frame.headResidual-self.planetCenter_;
            auto append=[&](const auto& slot){
                if(EarthFreeRoam()&&!slot->Mounted()&&PlanetOccludes(eye,slot->SeatPosition()-self.planetCenter_))return;
                slot->Append(render);
            };
            for(const auto& slot:self.slots_)if(slot.get()!=self.slots_.front().get())append(slot);
            if(!self.slots_.empty())append(self.slots_.front());
            for(auto* mud:self.mudSites_)mud->AppendClods(render);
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

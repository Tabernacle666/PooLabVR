#pragma once
#include "TerrBench.h"
#include "VehicleLook.h"
#include <iomanip>
#include <fstream>
#include "Departure94.h"
#include "EarthArrival.h"
#include "VehicleBigRedSession.h"
#include "VehicleFourTraxSession.h"
#include "MunicipalSession.h"
#include "VehicleBikeSession.h"
#include "SpxSession.h"
#include <type_traits>
#include "CanadaSession.h"
#include "RouteServices.h"
#include "VehicleFinish.h"
#include "VehicleEngineAudio.h"
#include <limits>
#include <memory>
#include <string_view>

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
        bool visible=true;
        virtual ~Slot()=default;
        virtual VehicleLab::RoadPose Parking()const=0;
        virtual bool RestoreParking(const VehicleLab::RoadPose&)=0;
        virtual uint32_t Identity()const=0;
        virtual const VehicleLab::RiderCamera& ViewAnchor()const=0;
        virtual double ViewSpeed()const=0;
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
        virtual void UpdateAudio(bool,float,bool,WorldPoint,const AtmosphereSettings*)=0;
        virtual bool Blowing()const{return false;}
        virtual void ResetParking()=0;
        virtual VehicleLab::BigRedTelemetry BigRedState()const{return {};}
    };
    static SceneData Load(const wchar_t* env,std::vector<uint32_t>* instances=nullptr){
        const DWORD n=GetEnvironmentVariableW(env,nullptr,0);
        if(!n)Fail("BETA vehicle asset missing from launcher");
        std::wstring path(n,L'\0');
        const DWORD len=GetEnvironmentVariableW(env,path.data(),n);
        if(!len||len>=n)Fail("BETA vehicle path");
        path.resize(len);
        return LoadSceneGLTF(path,false,true,instances);
    }
    static SceneData LoadVehicle(const wchar_t* env,std::vector<uint32_t>& instances){
        auto vehicle=Load(env,std::wstring_view(env)==L"OASIS_F190_GLB"?&instances:nullptr);
        return vehicle;
    }
    template<class Session> class Model final : public Slot {
        std::vector<uint32_t> instanceNodes_;
        SceneData source_;
        Session session_;
        LiveRigOffsets offsets_{};
        std::vector<RenderObject> parts_;
        std::vector<MeshMotion> motions_;
        std::vector<XMFLOAT4X4> world_;
        std::vector<uint8_t> roadNodes_;
        std::unique_ptr<VehicleLab::VehicleEngineAudio> audio_;
        uint32_t identity_{};
        VehicleLab::TyreWarmth warmth_{};
        std::optional<VehicleLab::RoadPose> home_;
        XMFLOAT3 parking_{};
        float parkingYaw_{};
        const BuildingCampus* building_{};
        NativeMudTerrain* activeSoil_{};
    public:
        Model(SceneData& scene,const BuildingCampus& building,XMFLOAT3 site,const wchar_t* env,uint32_t identity,const VehicleLab::BigRedTuning& tuning,bool night=false,std::optional<VehicleLab::RoadPose> home=std::nullopt)
            :source_(LoadVehicle(env,instanceNodes_)),session_(source_,EarthFreeRoam()?XMFLOAT4{building.LodExtent().x,building.LodExtent().y,building.LodExtent().z,30000.f}:building.LodExtent(),false,&building,
              [](const void* p,XMFLOAT3 pos){return static_cast<const BuildingCampus*>(p)->GroundHeight(pos);}),
              identity_(identity),home_(home),parking_(site),parkingYaw_(building.MudExperiment()?building.MudExperiment()->ParkingYaw():0.f),building_(&building){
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
            if(EarthFreeRoam())VehicleLab::ApplyVehicleFinish(source_,env,identity_);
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
        Session& Vehicle(){return session_;}
        void ResetParking()override{
            if(home_){
                const auto& pose=*home_;
                if constexpr(std::is_same_v<Session,VehicleLab::CanadaSession<VehicleLab::TourRig::F190>>){
                    session_.ParkTruck(building_->Territory().Body().center+pose.radial,KenogamiSurvey::BankRight(pose.right,pose.radial));
                }else if constexpr(std::is_same_v<Session,VehicleLab::BikeSession>){
                    session_.ParkBike(pose);
                }else if constexpr(std::is_same_v<Session,VehicleLab::BigRedSession>){
                    session_.Relocate(0.f,0.f,0.f,&pose);
                }else if constexpr(std::is_same_v<Session,VehicleLab::MunicipalSession>||std::is_same_v<Session,VehicleLab::FourTraxSession>){
                    if(!(session_.Mounted()?session_.RestoreParking(pose):session_.AwaitRider(pose)))Fail("Montreal parking");
                }
                return;
            }
            if constexpr(std::is_same_v<Session,VehicleLab::CanadaSession<VehicleLab::TourRig::F190>>){
                if(BridgeTrial::enabled){session_.ParkAtCut();return;}
            }
            if constexpr(std::is_same_v<Session,VehicleLab::FourTraxSession>||
                         std::is_same_v<Session,VehicleLab::MunicipalSession>){
                if(BridgeTrial::enabled){
                    constexpr bool quad=std::is_same_v<Session,VehicleLab::FourTraxSession>;
                    constexpr auto layer=quad?BridgeTrial::Layer::Hill:BridgeTrial::Layer::Fill;
                    const BridgeTrial::Frame chart(building_->Territory().Body(),layer);
                    const auto q=quad?chart.Point(0.,BridgeTrial::QuadZ):
                        chart.Point(BridgeTrial::LocalX(layer,BridgeTrial::LoaderS),BridgeTrial::LoaderZ);
                    const auto right=KenogamiSurvey::BankRight(q,quad?chart.north:chart.east);
                    const VehicleLab::RoadPose place{q,right,0.};
                    if(!(session_.Mounted()?session_.RestoreParking(place):session_.AwaitRider(place)))
                        Fail("Bridge trial parking");
                    return;
                }
            }
            if constexpr(std::is_same_v<Session,VehicleLab::FourTraxSession>){
                if(EarthFreeRoam()){
                    const auto q=identity_==0u?Yard::Point(0.,-38.):KenoMode==KenoPass::Beach?KenogamiLaunch::Quad():
                        KenoMode==KenoPass::Works?KenogamiSurvey::Works().FourTrax():KenogamiSurvey::Quad();
                    const auto axis=identity_==0u?Yard::East():KenoMode==KenoPass::Beach?EarthGeo::LongitudeEast(EarthGeo::Geographic(q).lon):
                        KenogamiSurvey::BankRight(q,KenogamiSurvey::Across());
                    const VehicleLab::RoadPose launch{q,axis,KenoMode==KenoPass::Beach?KenogamiLaunch::QuadYaw:0.f};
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
        uint32_t Identity()const override{return identity_;}
        const VehicleLab::RiderCamera& ViewAnchor()const override{return session_.ViewAnchor();}
        double ViewSpeed()const override{return session_.ViewSpeed();}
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
            if constexpr(requires{session_.TyreWork();}){
                if(identity_<render.tyreHeat.size())
                    render.tyreHeat[identity_]=warmth_.Update(render.time,session_.TyreWork(),session_.Seated());
            }
            if constexpr(requires{session_.Navigation();}){
                if(session_.Dashboard().PanelOpen()||session_.Inspection().paused>=0)render.gt94Map=session_.Navigation().screen;
            }
            const auto lampOrigin=render.roadOrigin;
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
            if constexpr(requires{session_.VisiblePart(0u);}){
                for(const auto& part:parts_)if(session_.VisiblePart(motions_.at(part.mesh).node))
                    render.objects.push_back(part);
            }else render.objects.insert(render.objects.end(),parts_.begin(),parts_.end());
            session_.AppendPilotLamps(render);
            for(size_t i=first;i<render.objects.size();++i){
                auto& object=render.objects[i];
                const auto& motion=motions_.at(object.mesh);
                const auto partNode=instanceNodes_.empty()?motion.node:instanceNodes_.at(object.id);
                if(partNode!=Invalid&&!motion.boneCount){
                    auto world=mirror*XMLoadFloat4x4(&world_[partNode])*mirror;
                    WorldPoint origin{render.roadOrigin.x,render.roadOrigin.y,render.roadOrigin.z};
                    bool anchored=roadNodes_[partNode]!=0;
                    if constexpr(requires{session_.ParkedPart(partNode,origin,world);})
                        anchored=session_.ParkedPart(partNode,origin,world)||anchored;
                    if(anchored)render.AttachOrigin(i,origin);
                    XMVECTOR scale,rotation,translation;
                    if(!XMMatrixDecompose(&scale,&rotation,&translation,world))Fail("vehicle part transform");
                    XMStoreFloat3(&object.current.p,translation);
                    XMStoreFloat4(&object.current.q,rotation);
                    XMStoreFloat3(&object.scale,scale);
                    object.previous=object.current;
                    if(!motion.morphCount)object.flags&=~uint32_t(DeformedObject);
                }
                if constexpr(requires{session_.LoadMaterial(partNode,object.material);})
                    object.material=session_.LoadMaterial(partNode,object.material);
                object.mesh+=offsets_.mesh;object.material+=offsets_.material;
                object.id=instanceNodes_.empty()?(0x60000000u|object.mesh):(0x65000000u|object.id);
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
            if constexpr(requires{session_.RoadLamp();})if(session_.RoadLamp()==Invalid)render.roadOrigin=lampOrigin;
            render.count=uint32_t(render.objects.size());
        }
        VehicleLab::BigRedTelemetry BigRedState()const override{
            if constexpr(requires{session_.Telemetry();})return session_.Telemetry();
            else return {};
        }
        bool AwaitRider(const VehicleLab::RoadPose& pose)override{
            if constexpr(requires{session_.AwaitRider(pose);})return session_.AwaitRider(pose);
            return false;
        }
        bool Blowing()const override{
            if constexpr(requires{session_.Blowing();})return session_.Blowing();
            return false;
        }
        void UpdateAudio(bool enabled,float gain,bool outside,WorldPoint centre,const AtmosphereSettings* settings)override{
            if(enabled&&session_.Running()){
                if(!audio_)audio_=std::make_unique<VehicleLab::VehicleEngineAudio>(Session::SoundModel);
                auto t=session_.EngineSound();
                t.exterior=outside||!Seated();
                if(settings){
                    const auto& s=*settings;
                    t.mix={s.mixBlock,s.mixIntake,s.mixTurbo,s.mixTail,s.mixBox,s.mixTyres,s.mixWind,s.mixBody};
                    t.cabin=unsigned(std::lround(s.mixCabin));
                }
                if constexpr(requires{session_.TyreWork();}){
                    const auto work=session_.TyreWork();
                    t.rollingSpeed=float(std::abs(work[0]));
                    t.braking=float(work[1]);t.slipSpeed=float(work[2]);
                }
                if(t.rollingSpeed>.1f){
                    if(EarthFreeRoam())t.pavement=Canada::At(SeatPosition()-centre).Paved()?1.f:0.f;
                    const auto wheels=session_.GrassWheels();
                    float footprint=0.f,supported=0.f;
                    for(const auto& w:wheels){
                        footprint+=w.halfWidth;
                        if(w.touching)supported+=w.halfWidth;
                    }
                    t.contact=footprint>0.f?supported/footprint:0.f;
                }
                t.gain*=gain;audio_->Update(t);
            }else if(!session_.Running())audio_.reset();
            else if(audio_)audio_->Update({});
            if constexpr(requires{session_.BlowerSound();})
                if(audio_)audio_->UpdateBlower(enabled&&Blowing()?session_.BlowerSound():VehicleLab::EngineTelemetry{});
        }
    };
    const TerrBenchFlora& flora_;
    VehicleLab::BigRedTuning bigRedTuning_,bikeTuning_{VehicleLab::FactoryBike};
    XMFLOAT3 bigRedSpawn_;
    std::vector<std::unique_ptr<Slot>> slots_;
    Model<VehicleLab::MunicipalSession>* municipal_{};
    using Watercraft=VehicleLab::CanadaSession<VehicleLab::TourRig::Water>;
    Model<Watercraft>* watercraft_{};
    using Pomona=VehicleLab::CanadaSession<VehicleLab::TourRig::Pomona>;
    Model<Pomona>* pomona_{};
    using ShortFrame=VehicleLab::CanadaSession<VehicleLab::TourRig::F190>;
    Model<ShortFrame>* shortFrame_{};
    Model<VehicleLab::FourTraxSession>* quad_{};
    Canada::Roadside services_;
    WorldPoint centre_{};
    std::vector<SceneLight> departureLights_,arrivalLights_;
    VehicleLab::RoadPose MontrealBay(double offset)const{
        const auto id=Canada::network.checks.back().index;
        const auto p=Canada::Spine()[id].p,up=Canada::UnitVector(p);
        const auto side=Canada::Across(Canada::Axis(id),up);
        const auto normal=Canada::UnitVector(p+Canada::Across(up,side)*offset-side*24.);
        return {normal*Planet::Radius,KenogamiSurvey::BankRight(normal,side),0.};
    }
    WorldPoint arrival_{};
    void Christmas(SceneData& scene,const PlanetSurface& surface){
        if(Canada::network.checks.empty())return;
        const auto id=Canada::network.checks.back().index;
        const auto p=Canada::Spine()[id].p;
        const auto up=Canada::UnitVector(p),side=Canada::Across(Canada::Axis(id),up);
        const auto along=Canada::Across(up,side);
        const auto place=[&](double x,double z){
            const auto q=centre_+p+along*x+side*z;
            return surface.RadialContact(q).value_or(q);
        };
        arrival_=place(0.,-20.);
        for(int j=0;j<5;++j){
            const auto q=place(-24.+12.*j,-29.)+up*6.8;
            SceneLight lamp{};lamp.id=0x64199500u+unsigned(j);
            lamp.position={float(q.x),float(q.y),float(q.z)};
            const auto aim=Canada::UnitVector(up*(-1.)+side*.74);
            lamp.direction={float(aim.x),float(aim.y),float(aim.z)};
            lamp.outerCos=.2f;lamp.innerCos=.72f;lamp.power=56.f;lamp.radius=21.f;
            lamp.color=j%2?XMFLOAT3{1.f,.42f,.18f}:XMFLOAT3{.87f,.96f,1.f};
            arrivalLights_.push_back(lamp);
        }
    }
    void DepartureLights(const PlanetSurface& surface){
        const auto& v=Canada::network.village;
        const auto up=Canada::UnitVector(v.p);
        const auto ground=[&](WorldPoint r){
            const auto q=centre_+r;
            return surface.RadialContact(q).value_or(q);
        };
        for(const auto& l:Departure94::lamps){
            const auto foot=Departure94::Foot(v,ground,l.x,l.z);
            const auto pos=foot+v.side*l.reach+up*(l.height-.23);
            SceneLight lamp{};
            lamp.id=0x64199400u+uint32_t(departureLights_.size());
            lamp.position={float(pos.x),float(pos.y),float(pos.z)};
            lamp.direction={-float(up.x),-float(up.y),-float(up.z)};
            lamp.outerCos=.28f;lamp.innerCos=.79f;
            lamp.color=l.reach?XMFLOAT3{1.f,.52f,.16f}:XMFLOAT3{.87f,.98f,.82f};
            lamp.power=l.reach?37.f:23.f;lamp.radius=l.reach?17.f:12.f;
            departureLights_.push_back(lamp);
        }
    }
    void RoadsideEquipment(WorldPoint eye){
        if(BridgeTrial::enabled||!EarthFreeRoam()||(!watercraft_&&!municipal_&&!quad_))return;
        const auto p=eye-centre_;
        if(!(p.Length()>1.))return;
        const auto old=services_;
        const auto inUse=[&](Slot* slot){
            return slot&&slot->visible&&(slot==rider_||(slot->SeatPosition()-eye).Length()<45.);
        };
        if(watercraft_)services_.Update(p,inUse(watercraft_),true,true);
        if(watercraft_){
            watercraft_->visible=services_.boat.has_value();
            if(services_.boat&&(!old.boat||(services_.boat->p-old.boat->p).Length()>.01))
                watercraft_->Vehicle().Moor(services_.boat->p,services_.boat->heading);
        }

        if(auto* gt=RiderGT();gt&&(gt->Dashboard().mapOpen||gt->Dashboard().selected==GT94::MapTile)){
            auto& live=gt->Navigation().live;
            live={};
            // Slot identity is stable even as service vehicles come and go.
            for(const auto& slot:slots_)if(slot->visible&&slot.get()!=pomona_){
                const auto id=slot->Identity();
                constexpr const char* labels[]={"FOURTRAX","XL500R","PEPINE","BIG RED","GT94","F190","BERCOMAC","MOTOMARINE"};
                if(id<live.size())live[id]={labels[id],slot->SeatPosition()-centre_};
            }
            if(quad_&&services_.blower)
                live[6]={"BERCOMAC",quad_->Blowing()?quad_->SeatPosition()-centre_:services_.blower->Stand()};
        }
    }
    std::vector<SceneNode> poses_;
    std::vector<float> weights_;
    Slot* rider_{};
    VehicleLab::VehicleLook look_{};
    VehicleLab::SeatAdjustment seat_{};
    int roadRequest_{};
    double lastSavedStation_=-1.;
    int resumeCheck_=-1,resumeDrive_{};
    std::string album_;
    unsigned long long persisted_{};
    void SaveInspection(const VehicleLab::Gt94Driver& d){
        if(d.paused<0||!d.saved||d.arrivalId==persisted_||tripFolder_.empty())return;
        const auto tmp=tripFolder_/"roadtrip94-1.tmp";
        std::ofstream out(tmp);out.imbue(std::locale::classic());
        out<<d.paused<<' '<<d.console.state[GT94::Drive]<<' '<<std::setprecision(16)
           <<Canada::network.checks.at(size_t(d.paused)).stop<<' '<<album_<<'\n';
        out.close();
        if(out&&MoveFileExW(tmp.c_str(),(tripFolder_/"roadtrip94-1.txt").c_str(),
            MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))persisted_=d.arrivalId;
        else DiagnosticLine("RoadTrip94 inspection save failed\r\n");
    }
    std::filesystem::path tripFolder_;
    double SavedStation()const{
        std::ifstream in(tripFolder_/"roadtrip94-km.txt");
        in.imbue(std::locale::classic());
        double metres=-1.,length=0.;
        if(!(in>>metres>>length)||!(metres>=0.&&metres<=Canada::Spine().back().station)||
            !(std::abs(length-Canada::Spine().back().station)<1.))return -1.;
        return metres;
    }
    void SaveProgress(double station){
        if(tripFolder_.empty()||station<0.||std::abs(station-lastSavedStation_)<200.)return;
        const auto tmp=tripFolder_/"roadtrip94-km.tmp";
        std::ofstream out(tmp);out.imbue(std::locale::classic());
        out<<std::setprecision(16)<<station<<' '<<Canada::Spine().back().station<<'\n';
        out.close();
        std::error_code ec;
        if(out)std::filesystem::rename(tmp,tripFolder_/"roadtrip94-km.txt",ec);
        if(!out||ec)DiagnosticLine("roadtrip94 checkpoint failed\r\n");
        lastSavedStation_=station;
    }
    void RoadAction(const Pose& raw,WorldPoint here){
        const int action=roadRequest_;roadRequest_=0;
        if(!pomona_||!Canada::touring||tripFolder_.empty())return;
        auto& car=pomona_->Vehicle();
        if(action>=3){
            const auto relative=here-centre_;
            const auto geo=EarthGeo::Geographic(relative);
            const auto site=Canada::At(relative);
            std::ofstream notes(tripFolder_/"roadtrip94-notes.csv",std::ios::app);
            notes.imbue(std::locale::classic());
            notes<<(action==3?"REVOIR":"RETRAVAILLER")<<','<<std::setprecision(12)
                 <<geo.lat<<','<<geo.lon<<','<<(site.Distance()<260.?site.station*.001:-1.)<<'\n';
            if(!notes)DiagnosticLine("roadtrip94 note failed\r\n");
            return;
        }
        if(rider_&&(rider_!=pomona_||std::abs(car.ViewSpeed())>.2))return;
        const double saved=action==2?SavedStation():-1.;
        if(action==2&&saved<0.)return;
        car.CallGT(here,raw,saved);
        pomona_->visible=true;rider_=pomona_;look_={};lastView_=0;exterior_=false;
        pomona_->Publish(poses_);
        lastSavedStation_=car.RouteStation();
    }
    int64_t lastView_{};
    bool exterior_=true,optionsLast_{};
    void UpdateView(FrameInput& frame,XMFLOAT4X4& out,double dt){
        // Strip only the anchor, preserving lean, suspension and the tracked HMD.
        // Keep Earth-scale translation in double precision throughout.
        const auto local=rider_->ViewAnchor().Local(0,0);
        auto rig=XMLoadFloat4x4(&out);
        rig.r[3]=XMVectorSet(0,0,0,1);
        const auto basis=XMMatrixInverse(nullptr,local)*rig;
        const auto front=TransformDirection({0,0,1},basis);
        const WorldPoint nose{front.x,front.y,front.z};
        const auto delta=rider_->SeatPosition()-centre_;
        const auto up=EarthFreeRoam()?delta*(1./std::max(1.,delta.Length())):WorldPoint{0,1,0};
        const auto east=EarthFreeRoam()?EarthGeo::LongitudeEast(EarthGeo::Geographic(up).lon):WorldPoint{1,0,0};
        const WorldPoint north{east.y*up.z-east.z*up.y,east.z*up.x-east.x*up.z,east.x*up.y-east.y*up.x};
        const auto bearing=std::atan2(EarthGeo::Dot(nose,east),EarthGeo::Dot(nose,north));
        const auto slope=std::asin(std::clamp(double(EarthGeo::Dot(nose,up)),-1.,1.));
        auto stick=frame.Vector(StandardVrActions().turn);
        if(RiderMunicipal())stick=municipal_->Vehicle().OrbitInput(frame);
        if(auto* truck=RiderTruck();truck&&std::hypot(stick.x,stick.y)<.2f)stick=truck->PadLook();
        if(auto* car=RiderGT();car&&std::hypot(stick.x,stick.y)<.2f)stick=car->PadLook();
        const auto key=[](int k){return int((GetAsyncKeyState(k)&0x8000)!=0);};
        look_.Step(dt,bearing,slope,rider_->ViewSpeed(),stick.x+key(VK_RIGHT)-key(VK_LEFT),
                   stick.y+key(VK_UP)-key(VK_DOWN));
        if(exterior_||BridgeTrial::enabled||!RiderGT())return;
        // Orient the virtual anchor toward the world horizon. Real head motion
        // still composes on top. The seat translation follows the chassis.
        const auto axis=[](WorldPoint v){return XMVectorSet(float(v.x),float(v.y),float(v.z),0);};
        const XMMATRIX level(axis(east),axis(up),axis(north),XMVectorSet(0,0,0,1));
        const auto turn=XMMatrixRotationRollPitchYaw(float(-look_.pitch),float(look_.yaw),0)*level;
        const auto shift=XMMatrixTranslation(float(seat_.lateral),float(seat_.height),float(seat_.forward));
        auto view=local*turn;
        view.r[3]=XMVectorAdd(view.r[3],XMVectorSetW((shift*basis).r[3],0.f));
        const auto offset=view.r[3];
        const auto exact=WorldPoint{out._41,out._42,out._43}+frame.trackingResidual+
            WorldPoint{XMVectorGetX(offset),XMVectorGetY(offset),XMVectorGetZ(offset)};
        XMStoreFloat4x4(&out,view);
        out._41=float(exact.x);out._42=float(exact.y);out._43=float(exact.z);
        frame.trackingResidual=exact-WorldPoint{out._41,out._42,out._43};
    }
    Slot* spx_{};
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
        :flora_(flora),bigRedSpawn_(Spawn(building,flora,player)),mud_(building.MudExperiment()),mudSites_(building.MudSites()){
        if(BridgeTrial::enabled){
            centre_=building.Territory().Body().center;
            bigRedTuning_=VehicleLab::FactoryFourTrax;
            auto quad=std::make_unique<Model<VehicleLab::FourTraxSession>>(scene,building,bigRedSpawn_,L"OASIS_FOURTRAX_GLB",0u,bigRedTuning_,night);
            quad_=quad.get();slots_.push_back(std::move(quad));
            auto machine=std::make_unique<Model<VehicleLab::MunicipalSession>>(scene,building,bigRedSpawn_,L"OASIS_MUNICIPAL_GLB",2u,bigRedTuning_,night);
            municipal_=machine.get();slots_.push_back(std::move(machine));
            auto truck=std::make_unique<Model<ShortFrame>>(scene,building,bigRedSpawn_,L"OASIS_F190_GLB",5u,bigRedTuning_,night);
            shortFrame_=truck.get();slots_.push_back(std::move(truck));
        }else if(EarthFreeRoam()){
            centre_=building.Territory().Body().center;
            if(Canada::touring){
                const PlanetSurface surface{building.Territory().Body(),TerritorialCatalog::Side*.5};
                DepartureLights(surface);Christmas(scene,surface);
            }
            const auto p=centre_+(Canada::touring?Canada::Spawn():Yard::Point(-3.,-38.));
            const XMFLOAT3 bay{float(p.x),float(p.y),float(p.z)};
            auto gt=std::make_unique<Model<Pomona>>(scene,building,bay,L"OASIS_GT94_GLB",4u,bigRedTuning_,night);
            pomona_=gt.get();slots_.push_back(std::move(gt));
            if(Canada::touring&&!Canada::network.checks.empty()){
                // Leave the loader's right-hand tool rack a clear bay at -12 m.
                slots_.push_back(std::make_unique<Model<VehicleLab::BikeSession>>(scene,building,bay,L"OASIS_BIKE_GLB",1u,bikeTuning_,night,MontrealBay(18.)));
                slots_.push_back(std::make_unique<Model<VehicleLab::BigRedSession>>(scene,building,bay,L"OASIS_BIGRED_GLB",3u,bigRedTuning_,night,MontrealBay(11.)));
                auto quad=std::make_unique<Model<VehicleLab::FourTraxSession>>(scene,building,bay,L"OASIS_FOURTRAX_GLB",0u,workQuadTuning_,night,MontrealBay(4.));
                quad_=quad.get();slots_.push_back(std::move(quad));
                auto machine=std::make_unique<Model<VehicleLab::MunicipalSession>>(scene,building,bay,L"OASIS_MUNICIPAL_GLB",2u,bigRedTuning_,night,MontrealBay(-20.));
                municipal_=machine.get();slots_.push_back(std::move(machine));
                auto truck=std::make_unique<Model<ShortFrame>>(scene,building,bay,L"OASIS_F190_GLB",5u,bigRedTuning_,night,MontrealBay(-4.));
                shortFrame_=truck.get();slots_.push_back(std::move(truck));
            }
            DiagnosticLine("GT94 ready: Canada\r\n");
        }else{
            // Legacy non-planet laboratory keeps its own controls and assets.
            if(GetEnvironmentVariableW(L"OASIS_FOURTRAX_GLB",nullptr,0)){
                bigRedTuning_=VehicleLab::FactoryFourTrax;
                auto quad=std::make_unique<Model<VehicleLab::FourTraxSession>>(scene,building,bigRedSpawn_,L"OASIS_FOURTRAX_GLB",0u,bigRedTuning_,night);
                quad_=quad.get();slots_.push_back(std::move(quad));
            }else slots_.push_back(std::make_unique<Model<VehicleLab::BigRedSession>>(scene,building,bigRedSpawn_,L"OASIS_BIGRED_GLB",0u,bigRedTuning_,night));
            if(includeBike&&!mud_)slots_.push_back(std::make_unique<Model<VehicleLab::BikeSession>>(scene,building,BikeSpawn(building,flora,ship),L"OASIS_BIKE_GLB",1u,bikeTuning_,night));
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
        if(pomona_)return true; // On foot. Keep the GT at its actual parking position.
        switch(arrival.vehicle){
        case ArrivalVehicle::FourTrax:{
            const VehicleLab::RoadPose pose{body.Up(arrival.parking)*Planet::Radius,arrival.right,0.};
            if(!slots_.front()->AwaitRider(pose))return false;
            slots_.front()->Publish(poses_);
            releaseBeforeBoard_=true;
            earthResetCycle_=0;
            return true;
        }}
        return false;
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
        if(rider_){
            const auto w=rider_->GrassWheels();return {w[0],w[1],w[2],w[3],{}};
        }
        const auto atc=slots_[0]->GrassWheels();
        const auto bike=slots_.size()>1?slots_[1]->GrassWheels():std::array<VehicleLab::GrassWheel,4>{};
        if(atc[3].touching)return {atc[0],atc[1],atc[2],atc[3],{}};
        return {atc[0],atc[1],atc[2],bike[0],bike[1]};
    }
    VehicleLab::BigRedTuning& BigRedSettings(){return bigRedTuning_;}
    VehicleLab::BigRedTuning& BikeSettings(){return bikeTuning_;}
    VehicleLab::BigRedTelemetry BikeState()const{return slots_.size()<2||slots_[1].get()==spx_||slots_[1].get()==municipal_?VehicleLab::BigRedTelemetry{}:slots_[1]->BigRedState();}
    VehicleLab::BigRedTelemetry BigRedState()const{return rider_?rider_->BigRedState():slots_.empty()?VehicleLab::BigRedTelemetry{}:slots_.front()->BigRedState();}
    void ReleaseForRespawn(){
        if(rider_){rider_->LeaveSeat();rider_->Publish(poses_);rider_=nullptr;}
        if(EarthFreeRoam()&&!slots_.empty()){
            // Menu respawn works even after dismounting on another continent.
            if(BridgeTrial::enabled&&shortFrame_){shortFrame_->ResetParking();shortFrame_->Publish(poses_);}
            if(BridgeTrial::enabled&&municipal_){municipal_->ResetParking();municipal_->Publish(poses_);}
            if(workQuad_){workQuad_->ResetParking();workQuad_->Publish(poses_);}
            if(spx_){spx_->ResetParking();spx_->Publish(poses_);}
            services_.blower=nullptr;
            slots_.front()->ResetParking();
            slots_.front()->Publish(poses_);
            earthResetCycle_=0;
        }
        releaseBeforeBoard_=true;
    }
    std::vector<SceneNode>& LivePoses(){return poses_;}
    bool SpxSeated()const{return rider_&&(rider_==spx_||rider_==watercraft_)&&rider_->Seated();}
    bool Mounted()const{return rider_!=nullptr;}
    bool Blowing()const{return rider_&&rider_->Blowing();}
    void ResetCurrentVehicle(){if(rider_){if(rider_==quad_)services_.blower=nullptr;rider_->ResetParking();rider_->Publish(poses_);}}
    std::optional<WorldPoint> BigRedObservationFocus()const{
        if(!rider_||!rider_->Seated())return std::nullopt;
        return rider_->SeatPosition();
    }
    VehicleLab::BigRedTelemetry RiderState()const{return rider_?rider_->BigRedState():VehicleLab::BigRedTelemetry{};}
    bool RiderFourTrax()const{return rider_&&(rider_==quad_||rider_==workQuad_);}
    bool RiderMunicipal()const{return municipal_&&rider_==municipal_;}
    bool OnTunnelRoad()const{
        return BridgeTrial::enabled&&((RiderMunicipal()&&municipal_->Vehicle().OnTunnelRoad())||
            (quad_&&rider_==quad_&&quad_->Vehicle().OnTunnelRoad())||
            (RiderTruck()&&RiderTruck()->OnTunnelRoad()));
    }
    Pomona* TourCar()const{return pomona_?&pomona_->Vehicle():nullptr;}
    Pomona* RiderGT()const{return pomona_&&rider_==pomona_?&pomona_->Vehicle():nullptr;}
    ShortFrame* RiderTruck()const{return shortFrame_&&rider_==shortFrame_?&shortFrame_->Vehicle():nullptr;}
    void WheelView(bool& exterior)const{
        if(!exterior_)exterior=false;
        if(auto* car=RiderGT())car->WheelView(exterior);
        else if(auto* truck=RiderTruck())truck->WheelView(exterior);
    }
    bool RiderTour()const{return RiderTruck()||(watercraft_&&rider_==watercraft_)||RiderGT()!=nullptr;}
    bool RiderBike()const{return !RiderMunicipal()&&slots_.size()>1&&rider_==slots_[1].get();}
    bool HandLampActive()const{for(const auto& slot:slots_)if(slot->HandLampActive())return true;return false;}
    void SetExterior(bool value){exterior_=value;}
    const VehicleLab::VehicleLook& Look()const{return look_;}
    void LoadSeat(const std::filesystem::path& path,const std::filesystem::path& legacy){
        seat_.Load(path,legacy);
        if(Canada::touring){
            tripFolder_=path.parent_path();
            std::error_code ec;std::filesystem::create_directories(tripFolder_,ec);
            std::ifstream in(tripFolder_/"roadtrip94-1.txt");in.imbue(std::locale::classic());
            int id,drive;double s;
            if(in>>id>>drive>>s&&id>=0&&size_t(id)<Canada::network.checks.size()&&drive>=0&&drive<4&&
               std::abs(Canada::network.checks[size_t(id)].stop-s)<.01){
                resumeCheck_=id;resumeDrive_=drive;
                std::string name;
                if(in>>name&&name.size()<64&&name.find_first_not_of("0123456789TZ_")==std::string::npos)
                    album_=name;
            }
        }
        if(pomona_)pomona_->Vehicle().SeatOffsets(seat_.forward,seat_.height,seat_.lateral,seat_.tiltDeg);
    }
    std::string& InspectionAlbum(){return album_;}
    void PersistInspection(){if(auto* car=TourCar())SaveInspection(car->Inspection());}
    void RequestRoadAction(int request){roadRequest_=request;}
    bool Frame(FrameInput& frame,const Pose* raw,const XMFLOAT4X4& walking,WorldPoint walkingOrigin,bool allowBoard,XMFLOAT4X4& out){
        const auto& a=StandardVrActions();
        const auto walk=XMLoadFloat4x4(&walking);
        const bool b=frame.Down(a.shuttle,1);
        const bool bPressed=b&&!bHeld_;
        bHeld_=b;
        if(frame.Analog(a.grab,0)<.05f&&frame.Analog(a.grab,1)<.05f)releaseBeforeBoard_=false;
        if(raw&&frame.focused){
            const auto v=TransformDirection(raw->p,walk);
            if(resumeCheck_>=0&&pomona_&&!rider_&&allowBoard&&!frame.pauseFrame){
                auto& car=pomona_->Vehicle();
                car.CallGT(centre_+Canada::Spawn(),*raw,Canada::network.checks[size_t(resumeCheck_)].stop);
                car.RestoreCheck(resumeCheck_,resumeDrive_);
                persisted_=car.Inspection().arrivalId;
                resumeCheck_=-1;rider_=pomona_;exterior_=false;lastView_=0;
                pomona_->Publish(poses_);
            }
            if(roadRequest_&&(rider_||allowBoard)&&!frame.pauseFrame)
                RoadAction(*raw,rider_?rider_->SeatPosition():walkingOrigin+WorldPoint{v.x,v.y,v.z});
            RoadsideEquipment(rider_?rider_->SeatPosition():walkingOrigin+WorldPoint{v.x,v.y,v.z});
        }
        Slot* closest=nullptr;
        if(raw&&frame.focused&&allowBoard&&!rider_){
            const auto dHead=TransformDirection(raw->p,walk);
            const auto head=walkingOrigin+WorldPoint{dHead.x,dHead.y,dHead.z};
            double distance=VehicleInteraction::ApproachMeters;
            for(const auto& slot:slots_){
                if(!slot->visible)continue;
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
        if(target){

            const bool was=target->Mounted(),seated=target->Seated();
            FrameInput vehicleFrame=frame;vehicleFrame.trackingResidual={};out=walking;
            const double viewDt=lastView_?std::clamp(double(frame.targetDisplayTime-lastView_)*1.e-9,0.,.15):0.;
            // The physical driver sees the original controls. No camera modifier.
            auto* car=pomona_&&target==pomona_?&pomona_->Vehicle():nullptr;
            if(car)car->SeatOffsets(seat_.forward,seat_.height,seat_.lateral,seat_.tiltDeg);
            target->Tick(vehicleFrame,raw,out,was?nullptr:&walking);
            if(car){
                if(Canada::touring&&target->Seated()&&!car->Inspection().Crossing())SaveProgress(car->RouteStation());
                const auto& crt=car->Dashboard();
                if(crt.optionsOpen&&!optionsLast_)exterior_=false;
                optionsLast_=crt.optionsOpen;
                if(was&&crt.optionsOpen&&seat_.Set(crt.forwardCm,crt.heightCm,crt.lateralCm,crt.tiltDeg)&&!seat_.Save())
                    DiagnosticLine("vehicle_seat=save_failed\r\n");
            }else optionsLast_=false;
            if(target->Seated()||(was&&seated&&!target->Mounted()))
                frame.trackingResidual=vehicleFrame.trackingResidual;
            if(target->Mounted()){
                if(!was){boardFrom_=walking;boardOrigin_=walkingOrigin;}
                rider_=target;owns=true;
                if(!seated)look_={};
                if((RiderGT()||Canada::touring||BridgeTrial::enabled)&&target->Seated()&&raw&&frame.focused){
                    UpdateView(frame,out,seated?viewDt:0.);
                    lastView_=frame.targetDisplayTime;
                }else lastView_=0;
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
            if(!slot->visible)continue;
            if(slot.get()!=target)slot->Idle(frame);
            if(slot->HandLampActive())slot->HandLamp(frame.PoseState(a.aimPose,1),owns?XMLoadFloat4x4(&out):walk);
            slot->Publish(poses_);
        }
        return owns;
    }
    void TrackingChanged(TrackingEvent e){for(const auto& slot:slots_)slot->TrackingChanged(e);}
    void UpdateAudio(bool enabled,const FrameInput* listener=nullptr,bool outside=false,const AtmosphereSettings* settings=nullptr){
        for(const auto& slot:slots_){
            float gain=1.f;
            if(listener&&EarthFreeRoam()&&!slot->Mounted()){
                const auto p=listener->head.p;
                const double d=(WorldPoint{p.x,p.y,p.z}+listener->headResidual-slot->SeatPosition()).Length();
                gain=float(1.5/std::max(1.5,d));
            }
            slot->UpdateAudio(enabled&&slot->visible,gain,outside,centre_,settings);
        }
    }
    RenderContributions Bind(RenderContributions base){
        base_=base;base.context=this;
        if(pomona_)base.shuttleCrt=true;
        base.appendContext=[](void* p,RenderScene& render,const FrameInput& frame,double time){
            auto& self=*static_cast<BetaVehicleManager*>(p);
            if(self.base_.appendContext)self.base_.appendContext(self.base_.context,render,frame,time);
            if(!self.departureLights_.empty()){
                const auto h=frame.head.p;
                const auto eye=WorldPoint{h.x,h.y,h.z}+frame.headResidual;
                if(!self.arrivalLights_.empty()&&(eye-self.arrival_).Length()<850.){
                    render.lights.insert(render.lights.end(),self.arrivalLights_.begin(),self.arrivalLights_.end());
                }
                if((eye-self.centre_-Canada::network.village.p).Length()<245.)
                    render.lights.insert(render.lights.end(),self.departureLights_.begin(),self.departureLights_.end());
            }
            for(const auto& slot:self.slots_)if(slot->visible)slot->Append(render);
            for(auto* mud:self.mudSites_)mud->AppendClods(render);
        };
        base.lightContext=[](void* p,SceneLight& light,double time){
            auto& self=*static_cast<BetaVehicleManager*>(p);
            if(self.base_.lightContext)self.base_.lightContext(self.base_.context,light,time);
            for(const auto& slot:self.slots_)if(slot->visible)slot->Lights(light);
        };
        if(base.residentTiles)base.residentTiles=[](void* p)->const GpuSceneCache*{
            auto& self=*static_cast<BetaVehicleManager*>(p);return self.base_.residentTiles(self.base_.context);
        };
        return base;
    }
};
}

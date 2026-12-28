#pragma once
#include "TerrBench.h"
#include "EarthArrival.h"
#include "AtvFollower.h"
#include "VehicleBigRedSession.h"
#include "VehicleFourTraxSession.h"
#include "MunicipalSession.h"
#include "VehicleBikeSession.h"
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
        virtual void Follow(VehicleLab::AtcCommand,double)=0;
        virtual void EndFollow()=0;
        virtual void ToggleLamp()=0;
        virtual void HandLamp(const PoseActionState&,FXMMATRIX)=0;
        virtual void Append(RenderScene&)=0;
        virtual void Lights(SceneLight&)const=0;
        virtual void Publish(std::vector<SceneNode>&)=0;
        virtual void TrackingChanged(TrackingEvent)=0;
        virtual bool AwaitRider(const VehicleLab::RoadPose&)=0;
        virtual void UpdateAudio(bool,float,const FrameInput*,bool)=0;
        virtual void ResetParking()=0;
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
        XMFLOAT3 parking_{};
        float parkingYaw_{};
        const BuildingCampus* building_{};
        NativeMudTerrain* activeSoil_{};
    public:
        Model(SceneData& scene,const BuildingCampus& building,XMFLOAT3 site,const wchar_t* env,uint32_t identity,const VehicleLab::BigRedTuning& tuning,bool night=false)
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
            session_.Relocate(site.x,site.z,parkingYaw_);session_.Start();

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
        void ResetParking()override{session_.Relocate(parking_.x,parking_.z,parkingYaw_);}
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
        void Follow(VehicleLab::AtcCommand pedals,double dt)override{
            if constexpr(requires{session_.Follow(pedals,dt);})session_.Follow(pedals,dt);
        }
        void EndFollow()override{
            if constexpr(requires{session_.EndFollow();})session_.EndFollow();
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
            render.objects.insert(render.objects.end(),parts_.begin(),parts_.end());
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
                object.id=0x60000000u|object.mesh;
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
        VehicleLab::BigRedTelemetry BigRedState()const override{
            if constexpr(requires{session_.Telemetry();})return session_.Telemetry();
            else return {};
        }
        bool AwaitRider(const VehicleLab::RoadPose& pose)override{
            if constexpr(requires{session_.AwaitRider(pose);})return session_.AwaitRider(pose);
            return false;
        }
        void UpdateAudio(bool enabled,float gain,const FrameInput* listener,bool walking)override{
            VehicleLab::SnowWheels work{};
            if constexpr(requires{session_.TakeSnowAudio();})work=session_.TakeSnowAudio();
            if(enabled&&session_.Running()){
                if(!audio_)audio_=std::make_unique<VehicleLab::VehicleEngineAudio>(Session::SoundModel);
                auto sound=session_.EngineSound();
                if constexpr(requires{session_.Follow(VehicleLab::AtcCommand{},0.);}){
                    if(EarthFreeRoam()&&!session_.Mounted()&&session_.Telemetry().gear==int(VehicleLab::AtcGear::Neutral))
                        gain*=std::sqrt(VehicleLab::EngineProfile(Session::SoundModel).idleCharge);
                }
                sound.gain*=gain;
                if constexpr(requires{session_.TyreWork();}){
                    const auto w=session_.TyreWork();
                    sound.rollingSpeed=float(std::abs(w[0]));
                    sound.braking=float(w[1]);sound.slipSpeed=float(w[2]);
                    sound.gear=session_.Telemetry().gear;
                    if constexpr(requires{session_.TransferDisconnected();})
                        sound.transferOpen=session_.TransferDisconnected();
                    sound.steer=session_.Steering();
                    float footprint=0.f,supported=0.f;
                    for(const auto& wheel:session_.GrassWheels()){
                        footprint+=wheel.halfWidth;
                        if(wheel.touching)supported+=wheel.halfWidth;
                    }
                    sound.contact=footprint>0.f?supported/footprint:0.f;
                    if(EarthFreeRoam()&&ActiveEarthAtlas){
                        const auto rel=SeatPosition()-building_->Territory().Body().center;
                        sound.pavement=EarthMatter::Technical(rel,*ActiveEarthAtlas)?0.f:1.f;
                    }
                }
                if constexpr(requires{session_.TakeSnowAudio();}){
                    if(listener&&std::any_of(work.begin(),work.end(),[](const auto& w){return w.swept+w.crushed>0.;})){
                        const auto head=listener->head.p;
                        const auto ear=WorldPoint{head.x,head.y,head.z}+listener->headResidual;
                        const auto basis=Matrix(listener->head);
                        const auto right=TransformDirection({1,0,0},basis),front=TransformDirection({0,0,1},basis);
                        const auto project=[](WorldPoint d,XMFLOAT3 axis){
                            const double r=d.Length();
                            return r>0.?float(std::clamp((d.x*axis.x+d.y*axis.y+d.z*axis.z)/r,-1.,1.)):0.f;
                        };
                        auto& mix=sound.snow;
                        const auto center=SeatPosition()-ear;
                        mix.pan=project(center,right);mix.front=project(center,front);
                        mix.separate=Mounted()||(walking&&center.Length()<1.);
                        const auto wheels=session_.GrassWheels();
                        const auto& setup=session_.SnowSetup();
                        for(unsigned i=0;i<wheels.size();++i){
                            const auto d=wheels[i].Position()-ear;
                            if(walking&&d.Length()<1.)mix.separate=true;
                            const auto& w=work[i];
                            const double rho=Matter::PowderSnow.bulkDensityKgM3;
                            auto& t=mix.tyres[i];
                            t=VehicleLab::SnowExcitation((w.swept+w.crushed)*rho,w.duration,w.area,w.load,rho,
                                setup.treadShearDepthM,w.width,setup.gravity,VehicleLab::VehicleEngineDsp::SampleRate);
                            t.pan=project(d,right);t.front=project(d,front);
                        }
                        for(unsigned i=0;i<wheels.size();++i){
                            const double distance=mix.separate?(wheels[i].Position()-ear).Length():center.Length();
                            mix.tyres[i].gain*=float(1./std::max(1.,distance));
                        }
                    }
                }
                audio_->Update(sound);
            }else if(!session_.Running())audio_.reset();
            else if(audio_)audio_->Update({});
        }
    };
    const TerrBenchFlora& flora_;
    VehicleLab::BigRedTuning bigRedTuning_,bikeTuning_{VehicleLab::FactoryBike};
    Slot* trike_{};
    XMFLOAT3 bigRedSpawn_;
    Slot* municipal_{};
    const BuildingCampus* municipalBuilding_{};
    std::vector<std::unique_ptr<Slot>> slots_;
    std::vector<SceneNode> poses_;
    std::vector<float> weights_;
    Slot* rider_{};
    Slot* following_{};
    int64_t followTime_{};
    VehicleLab::AtvFollower driver_{std::random_device{}()};
    void ClearDriver(){following_=nullptr;followTime_=0;driver_.Reset();}
    void ResetFollow(){
        if(following_){following_->EndFollow();following_->Publish(poses_);}
        ClearDriver();
    }
    void FollowRider(const FrameInput& frame){
        if(!trike_)return;
        if(rider_==municipal_&&municipal_){if(following_)ResetFollow();return;}
        if(!rider_||!rider_->Seated()){
            if(following_)ResetFollow();
            return;
        }
        if(!frame.focused){followTime_=0;return;}
        auto* partner=rider_==trike_?slots_.front().get():trike_;
        if(partner!=following_){ResetFollow();following_=partner;}
        const double dt=followTime_?std::clamp(double(frame.targetDisplayTime-followTime_)*1.e-9,0.,.1):0.;
        followTime_=frame.targetDisplayTime;
        if(dt<=0.||driver_.Waiting())return;
        const auto lead=rider_->Parking(),trail=partner->Parking();
        const auto heading=[](const VehicleLab::RoadPose& p,double angle){
            const auto up=p.radial*(1./Planet::Radius),r=p.right;
            const WorldPoint f{r.y*up.z-r.z*up.y,r.z*up.x-r.x*up.z,r.x*up.y-r.y*up.x};
            return r*std::sin(angle)+f*std::cos(angle);
        };
        const auto setup=partner==trike_?VehicleLab::AtcSoilSetup{}:VehicleLab::FourTraxSoilSetup();
        const auto pedals=driver_.Control(dt,trail.radial,lead.radial,heading(lead,lead.yaw),
            rider_->BigRedState().speed,heading(trail,trail.yaw+std::numbers::pi/2.),heading(trail,trail.yaw),
            partner->BigRedState().speed,setup);
        if(driver_.Waiting()){
            partner->AwaitRider(trail);
            DiagnosticLine("planet_follower=stuck neutral_idle=1\r\n");
        }else partner->Follow(pedals,dt);
    }
    std::optional<EarthArrival> traceSite_;
    uint32_t markerMesh_{Invalid},markerDark_{},markerBright_{};
    void AppendMarker(RenderScene& render)const{
        if(!traceSite_)return;
        const auto& a=*traceSite_;
        const auto right=XMVectorSet(float(a.right.x),float(a.right.y),float(a.right.z),0.f);
        const auto up=XMVectorSet(float(markerUp_.x),float(markerUp_.y),float(markerUp_.z),0.f);
        const auto forward=XMVector3Normalize(XMVector3Cross(right,up));
        const XMMATRIX basis(XMVector3Cross(up,forward),up,forward,XMVectorSet(0,0,0,1));
        uint32_t id=0x65000000u;
        const auto box=[&](float height,XMFLOAT3 size,uint32_t material){
            RenderObject o{};
            o.id=id++;o.mesh=markerMesh_;o.material=material;
            o.flags=DynamicObject|NoShadow|NoCollision;
            o.scale=size;
            XMStoreFloat3(&o.current.p,XMVectorScale(up,height));
            XMStoreFloat4(&o.current.q,XMQuaternionRotationMatrix(basis));
            o.previous=o.current;
            render.AttachOrigin(render.objects.size(),a.site);
            render.objects.push_back(o);
        };
        // Crossed panels show a black-bordered fluorescent cross from every azimuth.
        constexpr float unit=float(ParkingClearance);
        // Keep the sight line clear when the first survey is taken on foot.
        box(4*unit,{unit/4,4*unit,unit/4},markerDark_);
        for(bool crosswise:{false,true}){
            const auto panel=[&](float width,float height,float depth,uint32_t material){
                box(6*unit,crosswise?XMFLOAT3{depth,height,width}:XMFLOAT3{width,height,depth},material);
            };
            panel(4*unit,2*unit,unit/8,markerDark_);
            panel(3*unit,unit/2,unit/4,markerBright_);
            panel(unit/2,1.5f*unit,unit/3,markerBright_);
        }
        render.count=uint32_t(render.objects.size());
    }
    WorldPoint markerUp_{};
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
        if(GetEnvironmentVariableW(L"OASIS_FOURTRAX_GLB",nullptr,0)){
            bigRedTuning_=VehicleLab::FactoryFourTrax;
            slots_.push_back(std::make_unique<Model<VehicleLab::FourTraxSession>>(scene,building,bigRedSpawn_,L"OASIS_FOURTRAX_GLB",0u,bigRedTuning_,night));
            if(EarthFreeRoam()&&!mud_&&GetEnvironmentVariableW(L"OASIS_BIGRED_GLB",nullptr,0)){
                auto site=bigRedSpawn_;
                site.x+=float(2.*ParkingClearance);
                auto trike=std::make_unique<Model<VehicleLab::BigRedSession>>(scene,building,site,L"OASIS_BIGRED_GLB",3u,VehicleLab::FactoryBigRed,night);
                trike_=trike.get();slots_.push_back(std::move(trike));
            }
        }else slots_.push_back(std::make_unique<Model<VehicleLab::BigRedSession>>(scene,building,bigRedSpawn_,L"OASIS_BIGRED_GLB",0u,bigRedTuning_,night));
        if(EarthFreeRoam()&&!mud_&&GetEnvironmentVariableW(L"OASIS_MUNICIPAL_GLB",nullptr,0)){
            auto machine=std::make_unique<Model<VehicleLab::MunicipalSession>>(scene,building,
                bigRedSpawn_,L"OASIS_MUNICIPAL_GLB",2u,bigRedTuning_,night);
            municipalBuilding_=&building;municipal_=machine.get();slots_.push_back(std::move(machine));
        }
        if(includeBike&&!mud_)slots_.push_back(std::make_unique<Model<VehicleLab::BikeSession>>(scene,building,BikeSpawn(building,flora,ship),L"OASIS_BIKE_GLB",1u,bikeTuning_,night));
        if(EarthFreeRoam()){
            markerMesh_=AppendBuildingBox(scene);
            if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3,Invalid);
            const auto paint=[&](XMFLOAT4 color){
                AssetMaterial m{};m.unlit=1;m.colorRoughness=color;
                scene.materials.push_back(m);scene.materialNames.emplace_back("Planet trace marker");
                return uint32_t(scene.materials.size()-1);
            };
            markerDark_=paint({0,0,0,1});markerBright_=paint({1,0,1,1});
        }
        poses_=scene.nodes;weights_=scene.weights;
        for(const auto& slot:slots_)slot->Publish(poses_);
        scene.liveNodePoses=&poses_;scene.liveMorphWeights=&weights_;
    }
    bool ArrivalClear(const BuildingCampus& building,WorldPoint p,double radius)const{
        if(!ReceptionHasTrees()||ReceptionTreeProfile==ReceptionTrees::None)return true;
        return flora_.VehicleSpawnClear(building,{float(p.x),float(p.y),float(p.z)},float(radius),2.1f);
    }
    static constexpr double ParkingClearance=1.35; // EarthArrival::Plan
    template<class Ground,class Clear>
    bool ParkPartner(const Planet& body,EarthArrival& plan,Ground ground,Clear clear)const{
        if(!trike_)return true;
        // Same landing, opposite side. Check the actual three tyre centres
        // before accepting the orientation, while Plan can still rotate it.
        const auto at=body.Surface(plan.parking-plan.right*(2.*ParkingClearance));
        const auto normal=body.Up(at);
        const auto tangent=plan.right-normal*EarthGeo::Dot(plan.right,normal);
        const auto side=tangent*(1./tangent.Length());
        const WorldPoint axis{side.y*normal.z-side.z*normal.y,side.z*normal.x-side.x*normal.z,side.x*normal.y-side.y*normal.x};
        const auto water=ActiveEarthAtlas->At(plan.site-body.center).Water();
        if(ActiveEarthAtlas->At(at-body.center).Water()!=water)return false;
        const double h=ground(at);
        const auto parked=body.Surface(at,h);
        if(!clear(parked,ParkingClearance))return false;
        const VehicleLab::AtcSoilSetup setup{};
        const auto supported=[&](double x,double z){
            const auto p=body.Surface(at+side*x+axis*z);
            return ActiveEarthAtlas->At(p-body.center).Water()==water&&std::abs(ground(p)-h)<=.35;
        };
        if(!supported(0.,setup.frontOffsetM)||!supported(-setup.rearTrackM*.5,setup.rearOffsetM)||
           !supported(setup.rearTrackM*.5,setup.rearOffsetM))return false;
        plan.secondParking=parked;plan.secondRight=side;
        return true;
    }
    bool AwaitArrival(const Planet& body,const EarthArrival& arrival){
        if(rider_||slots_.empty())return false;
        ResetFollow();
        switch(arrival.vehicle){
        case ArrivalVehicle::FourTrax:{
            const VehicleLab::RoadPose pose{body.Up(arrival.parking)*Planet::Radius,arrival.right,0.};
            if(!slots_.front()->AwaitRider(pose))return false;
            if(trike_){
                if(!trike_->AwaitRider({body.Up(arrival.secondParking)*Planet::Radius,arrival.secondRight,0.}))return false;
                trike_->Publish(poses_);
            }
            slots_.front()->Publish(poses_);
            if(municipal_){
                // Keep the two existing parking positions. Reserve the opposite side
                // for the folded machine, outside the backhoe working radius.
                const auto normal=body.Up(arrival.parking);
                const auto side=arrival.right;
                const WorldPoint axis{side.y*normal.z-side.z*normal.y,side.z*normal.x-side.x*normal.z,side.x*normal.y-side.y*normal.x};
                const double reach=VehicleLab::MunicipalDynamics::ratedReachM;
                auto at=arrival.parking+side*(reach+ParkingClearance);
                const bool water=ActiveEarthAtlas->At(arrival.site-body.center).Water();
                // Do not veto the player's landing if the forest is dense.
                for(auto offset:{side,axis,axis*(-1.),side*(-1.)}){
                    const auto q=body.Surface(arrival.site+offset*(reach+2.*ParkingClearance));
                    if(ActiveEarthAtlas->At(q-body.center).Water()!=water)continue;
                    const auto& building=*municipalBuilding_;
                    const PlanetSurface surface{body,TerritorialCatalog::Side*.5};
                    const auto contact=surface.RadialContact(q);
                    if(contact&&ArrivalClear(building,*contact,reach)){at=*contact;break;}
                }
                municipal_->AwaitRider({body.Up(at)*Planet::Radius,arrival.right,0.});
                municipal_->Publish(poses_);
            }
            traceSite_.reset();
            releaseBeforeBoard_=true;
            earthResetCycle_=0;
            return true;
        }}
        return false;
    }
    const char* TraceRider()const{return !rider_?"foot":rider_==municipal_?"municipal":rider_==trike_?"bigred":"fourtrax";}
    const EarthArrival* TraceReturn(const BuildingCampus& building,WorldPoint head){
        if(markerMesh_==Invalid||!ActiveEarthAtlas||slots_.empty()||(rider_&&!rider_->Seated()))return nullptr;
        const auto& body=building.Territory().Body();
        if(!traceSite_){
            const auto ground=[&](WorldPoint p){
                if(const auto floor=building.LocalMatterFloor(p))return body.Altitude(*floor);
                const PlanetSurface surface{body,TerritorialCatalog::Side*.5};
                if(const auto q=surface.RadialContact(p))return body.Altitude(*q);
                return double(ActiveEarthAtlas->At(p-body.center).height);
            };
            const auto clear=[&](WorldPoint p,double r){return ArrivalClear(building,p,r);};
            const auto east=EarthGeo::LongitudeEast(EarthGeo::Geographic(head-body.center).lon);
            traceSite_=EarthArrival::Plan(body,*ActiveEarthAtlas,head,east,ground,clear,
                [&](EarthArrival& a){return ParkPartner(body,a,ground,clear);});
            if(!traceSite_)return nullptr;
            markerUp_=body.Up(traceSite_->site);
        }
        ResetFollow();
        const auto& a=*traceSite_;
        const auto park=[&](Slot* slot,WorldPoint p,WorldPoint right){
            if(!slot->RestoreParking({body.Up(p)*Planet::Radius,right,0.}))return false;
            slot->Publish(poses_);
            return true;
        };
        if(!park(slots_.front().get(),a.parking,a.right)||
           (trike_&&!park(trike_,a.secondParking,a.secondRight)))return nullptr;
        return &a;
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
        if(trike_&&rider_==trike_){
            const auto w=trike_->GrassWheels();
            return {w[0],w[1],w[2],{},{}};
        }
        const auto atc=slots_[0]->GrassWheels();
        const auto bike=slots_.size()>1?slots_[1]->GrassWheels():std::array<VehicleLab::GrassWheel,4>{};
        if(atc[3].touching)return {atc[0],atc[1],atc[2],atc[3],{}};
        return {atc[0],atc[1],atc[2],bike[0],bike[1]};
    }
    VehicleLab::BigRedTuning& BigRedSettings(){return bigRedTuning_;}
    VehicleLab::BigRedTuning& BikeSettings(){return bikeTuning_;}
    VehicleLab::BigRedTelemetry BikeState()const{return trike_||slots_.size()<2?VehicleLab::BigRedTelemetry{}:slots_[1]->BigRedState();}
    VehicleLab::BigRedTelemetry BigRedState()const{return slots_.empty()?VehicleLab::BigRedTelemetry{}:slots_.front()->BigRedState();}
    void ReleaseForRespawn(bool globe=false){
        ResetFollow();
        if(rider_){rider_->LeaveSeat();rider_->Publish(poses_);rider_=nullptr;}
        if(globe){
            traceSite_.reset();
            earthResetCycle_=0;
        }else if(EarthFreeRoam()&&!slots_.empty()){
            // Menu respawn works even after dismounting on another continent.
            if(trike_){trike_->ResetParking();trike_->Publish(poses_);}
            slots_.front()->ResetParking();
            slots_.front()->Publish(poses_);
            earthResetCycle_=0;
        }
        releaseBeforeBoard_=true;
    }
    bool Mounted()const{return rider_!=nullptr;}
    void ResetCurrentVehicle(){if(rider_){rider_->ResetParking();rider_->Publish(poses_);}}
    void EarthResetCycle(){
        if(!rider_)return;
        if(!EarthFreeRoam()||rider_!=slots_.front().get()||earthResetCycle_==0){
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
    std::optional<WorldPoint> BigRedObservationFocus()const{
        if(!rider_||!rider_->Seated())return std::nullopt;
        return rider_->SeatPosition();
    }
    VehicleLab::BigRedTelemetry RiderState()const{return rider_?rider_->BigRedState():VehicleLab::BigRedTelemetry{};}
    bool RiderBike()const{return rider_!=trike_&&slots_.size()>1&&rider_==slots_[1].get();}
    bool HandLampActive()const{for(const auto& slot:slots_)if(slot->HandLampActive())return true;return false;}
    bool Frame(FrameInput& frame,const Pose* raw,const XMFLOAT4X4& walking,WorldPoint walkingOrigin,bool allowBoard,XMFLOAT4X4& out){
        const auto& a=StandardVrActions();
        const auto walk=XMLoadFloat4x4(&walking);
        const bool b=frame.Down(a.shuttle,1);
        const bool bPressed=b&&!bHeld_;
        bHeld_=b;
        if(frame.Analog(a.grab,0)<.05f&&frame.Analog(a.grab,1)<.05f)releaseBeforeBoard_=false;
        Slot* closest=nullptr;
        if(raw&&frame.focused&&allowBoard&&!rider_){
            const auto dHead=TransformDirection(raw->p,walk);
            const auto head=walkingOrigin+WorldPoint{dHead.x,dHead.y,dHead.z};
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
        if(target){
            if(target!=municipal_&&target==rider_&&target->Seated()&&frame.Pressed(a.recenter,0))EarthResetCycle();
            const bool was=target->Mounted(),seated=target->Seated();
            FrameInput vehicleFrame=frame;vehicleFrame.trackingResidual={};out=walking;
            target->Tick(vehicleFrame,raw,out,was?nullptr:&walking);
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
                if(seated&&trike_&&target!=municipal_){
                    ClearDriver();
                    for(auto* parked:{slots_.front().get(),trike_})parked->AwaitRider(parked->Parking());
                }
                rider_=nullptr;releaseBeforeBoard_=true;owns=true;
                if(!seated){
                    out=boardFrom_;
                    frame.trackingResidual=boardOrigin_-WorldPoint{out._41,out._42,out._43};
                }
            }
        }
        FollowRider(frame);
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
            slot->UpdateAudio(enabled,gain,listener,!rider_);
        }
    }
    RenderContributions Bind(RenderContributions base){
        base_=base;base.context=this;
        base.appendContext=[](void* p,RenderScene& render,const FrameInput& frame,double time){
            auto& self=*static_cast<BetaVehicleManager*>(p);
            if(self.base_.appendContext)self.base_.appendContext(self.base_.context,render,frame,time);
            for(const auto& slot:self.slots_){
                if(slot.get()!=self.municipal_){slot->Append(render);continue;}
                // Mounted ATV lamps retain their own world origin.
                const auto previous=render.roadOrigin;
                slot->Append(render);
                render.roadOrigin=previous;
            }
            self.AppendMarker(render);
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

#pragma once

#include "VehicleBikeSession.h"
#include "VehicleBigRedSession.h"
#include "VehicleTruckSession.h"
#include <cwchar>
#include <array>
#include <memory>
#include <type_traits>
#include <utility>

namespace OASIS::VehicleLab {

inline SceneData LoadVehicleModel(const wchar_t* variable,bool liveRig=true) {
    const DWORD count=GetEnvironmentVariableW(variable,nullptr,0);
    if(!count)Fail("Vehicle yard asset absent from launcher");
    std::wstring path(count,L'\0');
    const DWORD length=GetEnvironmentVariableW(variable,path.data(),count);
    if(!length||length>=count)Fail("Vehicle model path");
    path.resize(length);
    auto model=LoadSceneGLTF(path,false,liveRig);
    if(model.objects.empty())Fail("Vehicle yard asset has no visible parts");
    return model;
}

inline std::array<XMFLOAT3,5> VehicleLampSites(XMFLOAT4 bounds) {
    constexpr float edge=4750.f;
    return {{{bounds.x,bounds.z,bounds.y},
             {bounds.x-edge,bounds.z,bounds.y-edge},{bounds.x-edge,bounds.z,bounds.y+edge},
             {bounds.x+edge,bounds.z,bounds.y-edge},{bounds.x+edge,bounds.z,bounds.y+edge}}};
}

class VehicleStreetLamps {
    static constexpr float Spacing=100.f;
    static constexpr float LightRadius=30.f;
    XMFLOAT4 bounds_;
    std::vector<RenderObject> parts_;
    const StreetProfile* street_;

    void AppendLamp(RenderScene& render,XMFLOAT3 site,uint32_t index,float yaw=0.f) const {
        const auto pose=XMMatrixRotationY(yaw)*XMMatrixTranslation(site.x,site.y,site.z);
        for(size_t i=0;i<parts_.size();++i){
            auto part=parts_[i];
            part.id=0x50000000u+uint32_t(index*parts_.size()+i);
            part.current=FromMatrix(Matrix(part.current)*pose);
            part.previous=part.current;
            render.objects.push_back(part);
        }
        SceneLight light;
        light.id=0x62000000u+index;
        light.position=TransformPoint({.886f,3.565f,0.f},pose);
        light.direction={0.f,-1.f,0.f};
        light.color={1.f,.58f,.23f};
        light.power=620.f;
        light.radius=LightRadius;
        light.outerCos=.14f;
        light.innerCos=.42f;
        light.flags=0u;
        render.lights.push_back(light);
    }

public:
    VehicleStreetLamps(SceneData& scene,XMFLOAT4 bounds,const StreetProfile* street=nullptr)
        :bounds_(bounds),street_(street) {
        auto lamp=LoadVehicleModel(L"OASIS_LAMP_GLB",false);
        for(size_t i=0;i<lamp.materialNames.size();++i)
            if(lamp.materialNames[i]=="ampoule_ambre")
                lamp.materials[i].emissionMetallic={7.f,2.6f,.38f,0.f};
        const auto registered=scene.mg2ForestParts.size();
        const auto offsets=AppendRigidAsset(scene,lamp);
        scene.mg2ForestParts.resize(registered);
        parts_=std::move(lamp.objects);
        for(auto& part:parts_){
            part.mesh+=offsets.firstMesh;
            part.material+=offsets.firstMaterial;
        }
    }

    bool AllowsTree(XMFLOAT3 pos,float radius) const {
        const auto dx=std::remainder(pos.x-bounds_.x,Spacing);
        const auto dz=std::remainder(pos.z-bounds_.y,Spacing);
        return std::hypot(dx,dz)>=4.f+radius;
    }

    void Append(RenderScene& render,const FrameInput& input) const {
        const auto head=input.head.p;
        const float reach=input.SceneFarZ()+LightRadius;
        const int edge=int(bounds_.w/Spacing);
        const int width=2*edge+1;
        const int minX=std::max(-edge,int(std::ceil((head.x-bounds_.x-reach)/Spacing)));
        const int maxX=std::min(edge,int(std::floor((head.x-bounds_.x+reach)/Spacing)));
        const int minZ=std::max(-edge,int(std::ceil((head.z-bounds_.y-reach)/Spacing)));
        const int maxZ=std::min(edge,int(std::floor((head.z-bounds_.y+reach)/Spacing)));
        const auto sites=VehicleLampSites(bounds_);
        for(size_t i=1;i<sites.size();++i){
            const auto& site=sites[i];
            if(std::hypot(head.x-site.x,head.z-site.z)<=reach)
                AppendLamp(render,site,uint32_t(width*width+i));
        }
        for(int z=minZ;z<=maxZ;++z){
            for(int x=minX;x<=maxX;++x){
                const XMFLOAT3 site{bounds_.x+Spacing*x,bounds_.z,bounds_.y+Spacing*z};
                if(std::hypot(head.x-site.x,head.z-site.z)<=reach)
                    AppendLamp(render,site,uint32_t((z+edge)*width+x+edge));
            }
        }
        if(street_){
            for(uint32_t i=0;i<6;++i){
                const float x=street_->x-87.5f+35.f*float(i),z=street_->z-6.05f;
                if(std::hypot(head.x-x,head.z-z)<=reach)
                    AppendLamp(render,{x,bounds_.z+street_->Height(x,z),z},uint32_t(width*width)+8u+i,-XM_PIDIV2);
            }
        }
        render.count=uint32_t(render.objects.size());
        render.lightCount=uint32_t(render.lights.size());
    }
};

inline void InstallVehicleYardProps(SceneData& scene,XMFLOAT4 bounds,const StreetProfile* street=nullptr) {
    struct YardProp {const wchar_t* variable;float x,z,yaw;};
    const std::array props{
        YardProp{L"OASIS_HYDRANT_MODEL",street?21.f:10.f,street?17.85f:0.f,street?XM_PI:-XM_PIDIV2},
        YardProp{L"OASIS_SHELTER_MODEL",street?-15.f:0.f,street?17.08f:10.f,street?XM_PI:0.f},
        YardProp{L"OASIS_SHED_MODEL",-10.f,0.f,XM_PIDIV2}
    };
    for(const auto& prop:props){
        auto asset=LoadVehicleModel(prop.variable,false);
        const auto registered=scene.mg2ForestParts.size();
        const auto offsets=AppendRigidAsset(scene,asset);
        scene.mg2ForestParts.resize(registered);
        const float x=bounds.x+prop.x,z=bounds.y+prop.z;
        const float ground=bounds.z+(street?street->Height(x,z):0.f);
        const auto placement=XMMatrixRotationY(prop.yaw)*XMMatrixTranslation(x,ground,z);
        for(auto part:asset.objects){
            part.mesh+=offsets.firstMesh;
            part.material+=offsets.firstMaterial;
            part.id=uint32_t(scene.objects.size());
            part.current=FromMatrix(Matrix(part.current)*placement);
            part.previous=part.current;
            scene.objects.push_back(part);
        }
    }
}

class VehicleYard {
public:
    struct Motion {
        double speed{},rpm{},x{},z{},yaw{};
    };
    struct Slot {
        SceneData source;
        LiveRigOffsets offsets{};
        size_t nodeCount{};
        const char* name;
        EngineModel sound;
        Slot(const wchar_t* variable,const char* tag,EngineModel model)
            :source(LoadVehicleModel(variable)),name(tag),sound(model){}
        virtual ~Slot()=default;
        virtual void Start()=0;
        virtual bool Complete() const=0;
        virtual bool Mounted() const=0;
        virtual float Travel() const=0;
        virtual void Leave()=0;
        virtual void ToggleLamp()=0;
        virtual void HandLamp(const PoseActionState&,FXMMATRIX)=0;
        virtual double Elapsed() const=0;
        virtual Motion Read() const=0;
        virtual EngineTelemetry EngineSound() const=0;
        virtual void Tick(FrameInput&,const Pose*,XMFLOAT4X4&,const XMFLOAT4X4*)=0;
        virtual void Event(TrackingEvent)=0;
        virtual void Lights(SceneLight&) const=0;
        virtual void Append(RenderScene&)=0;
    };

private:
    template<class Session>
    struct Vehicle final : Slot {
        Session session;
        HandlebarRider truckRider;
        bool demo{},running{};
        int64_t previousTime{};
        std::vector<RenderObject> parts;
        std::vector<MeshMotion> partMotions;
        std::vector<XMFLOAT4X4> partWorld;
        Vehicle(SceneData& scene,XMFLOAT4 bounds,const wchar_t* variable,const char* name,
                bool scripted,float x,float z,const StreetProfile* street)
            :Slot(variable,name,Session::SoundModel),session(source,bounds,scripted,street),demo(scripted) {
            session.Relocate(x,z);
            nodeCount=source.nodes.size();
            partWorld.resize(nodeCount);
            const auto firstObject=scene.objects.size();
            offsets=AppendLiveRig(scene,source);
            // All pieces are submitted with their assembled world pose. The
            // GPU only needs to deform meshes with weights or local morph targets.
            scene.objects.resize(firstObject);
            const auto localMorphNode=uint32_t(scene.nodes.size());
            bool hasLocalMorphs=false;
            for(size_t i=offsets.mesh;i<scene.meshes.motions.size();++i){
                auto& motion=scene.meshes.motions[i];
                if(motion.boneCount)continue;
                if(motion.morphCount){
                    motion.node=localMorphNode;
                    hasLocalMorphs=true;
                }else{
                    motion.node=Invalid;
                }
            }
            if(hasLocalMorphs){
                scene.nodes.emplace_back();
                scene.nodeOrder.push_back(localMorphNode);
            }
            parts=std::move(source.objects);
            partMotions=std::move(source.meshes.motions);
            // Keep the bind poses and live pointers owned by this slot.
            source.meshes={};
            source.materials={};
            source.textures={};
            source.samplers={};
        }
        void Start() override {running=true;session.Start();}
        bool Complete() const override {return session.Complete();}
        bool Mounted() const override {
            if(demo)return true;
            if constexpr(std::is_same_v<Session,TruckSession>)return truckRider.Mounted();
            else return session.Mounted();
        }
        float Travel() const override {
            if(demo)return 1.f;
            if constexpr(std::is_same_v<Session,TruckSession>)return truckRider.Travel();
            else return session.SeatTravel();
        }
        void Leave() override {
            if constexpr(std::is_same_v<Session,TruckSession>){truckRider={};session.Park();}
            else session.LeaveSeat();
        }
        void ToggleLamp() override {
            if constexpr(requires{session.ToggleHandLamp();})session.ToggleHandLamp();
        }
        void HandLamp(const PoseActionState& aim,FXMMATRIX tracking) override {
            if constexpr(requires{session.UpdateHandLamp(aim,tracking);})session.UpdateHandLamp(aim,tracking);
        }
        double Elapsed() const override {return session.Elapsed();}
        Motion Read() const override {
            const auto& state=session.State();
            return {state.speed,state.Rpm(),state.x,state.z,state.yaw};
        }
        EngineTelemetry EngineSound() const override {return Mounted()?session.EngineSound():EngineTelemetry{};}
        void Tick(FrameInput& frame,const Pose* raw,XMFLOAT4X4& transform,const XMFLOAT4X4* walking) override {
            if constexpr(std::is_same_v<Session,TruckSession>){
                if(!demo){
                    const auto& actions=StandardVrActions();
                    const bool active=running&&raw&&frame.focused;
                    const double dt=active&&previousTime?
                        std::clamp(double(frame.targetDisplayTime-previousTime)*1.e-9,0.,.1):0.;
                    previousTime=active?frame.targetDisplayTime:0;
                    const bool wasMounted=truckRider.Mounted();
                    const auto grip=[&](uint32_t hand){
                        return frame.PoseState(actions.handPose,hand).tracked?frame.Analog(actions.grab,hand):0.f;
                    };
                    truckRider.Update(dt,active,walking!=nullptr,grip(0),grip(1));
                    if(wasMounted!=truckRider.Mounted()){
                        Event(TrackingEvent::ReferenceSpaceChanged);
                        if(!truckRider.Mounted())session.Park();
                    }
                    if(!truckRider.Mounted())return;
                    if(!truckRider.Seated()){
                        FrameInput preview=frame;
                        preview.focused=false;
                        session.Tick(preview,raw,transform,walking);
                        return;
                    }
                }
            }
            session.Tick(frame,raw,transform,walking);
        }
        void Event(TrackingEvent event) override {
            previousTime=0;
            const auto mapping=session.Mapping();
            mapping.event(mapping.context,event);
        }
        void Lights(SceneLight& light) const override {
            if(light.animationNode==Invalid||light.animationNode<offsets.node||
               light.animationNode-offsets.node>=nodeCount)return;
            if constexpr(requires{session.AdjustLight(light);}){
                light.animationNode-=offsets.node;
                session.AdjustLight(light);
                light.animationNode+=offsets.node;
            }
        }
        void Append(RenderScene& render) override {
            // Mesh vertices were mirrored at import. Use the same basis
            // conversion as SceneAnimation, after composing the glTF hierarchy.
            const auto mirror=XMMatrixScaling(1.f,1.f,-1.f);
            const auto& poses=*source.liveNodePoses;
            for(const auto index:source.nodeOrder){
                const auto& node=poses[index];
                auto world=node.matrixOnly?XMLoadFloat4x4(&node.matrix):
                    XMMatrixScaling(node.scale.x,node.scale.y,node.scale.z)*Matrix(node.pose);
                if(node.parent!=Invalid)world=world*XMLoadFloat4x4(&partWorld[node.parent]);
                XMStoreFloat4x4(&partWorld[index],world);
            }
            const auto first=render.objects.size();
            render.objects.insert(render.objects.end(),parts.begin(),parts.end());
            if constexpr(requires{session.AppendPilotLamps(render);})
                session.AppendPilotLamps(render);
            for(size_t i=first;i<render.objects.size();++i){
                auto& object=render.objects[i];
                const auto& motion=partMotions[object.mesh];
                if(motion.node!=Invalid&&!motion.boneCount){
                    const auto world=mirror*XMLoadFloat4x4(&partWorld[motion.node])*mirror;
                    XMVECTOR scale,rotation,translation;
                    if(!XMMatrixDecompose(&scale,&rotation,&translation,world))
                        Fail("Vehicle part world transform");
                    XMStoreFloat3(&object.current.p,translation);
                    XMStoreFloat4(&object.current.q,rotation);
                    XMStoreFloat3(&object.scale,scale);
                    object.previous=object.current;
                    if(!motion.morphCount)object.flags&=~DeformedObject;
                }
                object.mesh+=offsets.mesh;
                object.material+=offsets.material;
                object.id=0x60000000u|object.mesh;
            }
            render.count=uint32_t(render.objects.size());
        }
    };

    std::vector<std::unique_ptr<Slot>> slots_;
    Slot* rider_{};
    StandardVrInput walking_;
    std::vector<SceneNode> poses_;
    std::vector<float> weights_;
    XMFLOAT4 bounds_;
    const StreetProfile* street_;
    XMFLOAT4X4 walkingBase_{},walkingTransform_{};
    Pose footPose_{};
    bool anchorFoot_{true};
    uint64_t revision_{},lastRevision_{};
    bool demo_{},releaseBeforeBoard_{};
    int64_t menuClick_{},exitTravelStart_{};
    XMFLOAT4X4 dismountFrom_{};

    static Pose OnFoot(const Motion& state,float height) {
        const float yaw=float(state.yaw);
        auto pose=FromMatrix(XMMatrixRotationY(yaw));
        pose.p={float(state.x)-std::cos(yaw),height,float(state.z)+std::sin(yaw)};
        return pose;
    }

    void PublishRig() {
        for(const auto& slot:slots_){
            const auto& source=slot->source;
            std::copy(source.liveNodePoses->begin(),source.liveNodePoses->end(),
                      poses_.begin()+slot->offsets.node);
            if(source.liveMorphWeights)
                std::copy(source.liveMorphWeights->begin(),source.liveMorphWeights->end(),
                          weights_.begin()+slot->offsets.weight);
        }
    }

    bool Frame(FrameInput& frame,const Pose* raw,bool stage,XMFLOAT4X4& transform) {
        const auto& actions=StandardVrActions();
        const auto updateFoot=[&]{
            if(anchorFoot_||frame.Pressed(actions.recenter)){
                walking_.SetInitialPose(footPose_);
                if(raw)anchorFoot_=false;
            }
            const auto mapping=walking_.Mapping();
            mapping.frame(mapping.context,frame,raw,stage,walkingBase_);
            walkingTransform_=walkingBase_;
            if(raw){
                footPose_=frame.head;
                if(street_){
                    const float lift=street_->Height(frame.head.p.x,frame.head.p.z);
                    frame.head.p.y+=lift;
                    walkingTransform_._42+=lift;
                }
            }
            transform=walkingTransform_;
        };

        const auto now=frame.targetDisplayTime;
        if(!demo_&&frame.focused&&frame.Pressed(actions.quit,0)){
            if(menuClick_&&now-menuClick_<=2000000000ll)return true;
            menuClick_=now;
            if(rider_)rider_->Leave();
            rider_=nullptr;
            exitTravelStart_=0;
            releaseBeforeBoard_=true;
            footPose_=OnFoot({0.,0.,bounds_.x,bounds_.y,0.},bounds_.z+1.55f);
            anchorFoot_=true;
            ++revision_;
        }
        if(frame.Analog(actions.grab,0)<.05f&&frame.Analog(actions.grab,1)<.05f)
            releaseBeforeBoard_=false;
        const auto incomingTransform=transform;
        Slot* previous=rider_;
        Slot* nearby=nullptr;
        if(rider_){
            const bool completedSeat=rider_->Travel()>=1.f;
            rider_->Tick(frame,raw,transform,nullptr);
            if(!rider_->Mounted()){
                if(completedSeat)footPose_=OnFoot(rider_->Read(),bounds_.z+1.55f);
                if(completedSeat&&rider_->sound==EngineModel::Ford300){
                    const auto side=TransformDirection({-1.3f,0,0},Matrix(footPose_));
                    footPose_.p=Add(footPose_.p,side);
                }
                anchorFoot_=true;
                rider_=nullptr;
                dismountFrom_=incomingTransform;
                exitTravelStart_=now;
                updateFoot();
            }
        }else{
            updateFoot();
            if(raw&&frame.focused){
                double closest=1.8;
                for(const auto& slot:slots_){
                    const auto state=slot->Read();
                    const bool truck=slot->sound==EngineModel::Ford300;
                    const double yaw=state.yaw;
                    const double seatX=truck?state.x-.58*std::cos(yaw)-1.31*std::sin(yaw):state.x;
                    const double seatZ=truck?state.z+.58*std::sin(yaw)-1.31*std::cos(yaw):state.z;
                    const double distance=std::hypot(frame.head.p.x-seatX,frame.head.p.z-seatZ);
                    if(distance<closest){closest=distance;nearby=slot.get();}
                }
                if(nearby&&!releaseBeforeBoard_&&!exitTravelStart_){
                    auto seatTransform=walkingTransform_;
                    FrameInput seated=frame;
                    nearby->Tick(seated,raw,seatTransform,&walkingTransform_);
                    if(nearby->Mounted()){
                        rider_=nearby;
                        frame.head=seated.head;
                        frame.farClipMeters=seated.farClipMeters;
                        frame.trackingRevision=seated.trackingRevision;
                        transform=seatTransform;
                    }
                }
            }
        }
        if(!demo_&&rider_&&rider_->Travel()<1.f){
            XMStoreFloat4x4(&transform,Matrix(Blend(FromMatrix(XMLoadFloat4x4(&walkingTransform_)),
                FromMatrix(XMLoadFloat4x4(&transform)),rider_->Travel())));
            if(raw)frame.head=FromMatrix(Matrix(*raw)*XMLoadFloat4x4(&transform));
        }else if(exitTravelStart_){
            const float travel=float(Clamp(double(now-exitTravelStart_)/280000000.,0.,1.));
            XMStoreFloat4x4(&transform,Matrix(Blend(FromMatrix(XMLoadFloat4x4(&dismountFrom_)),
                FromMatrix(XMLoadFloat4x4(&walkingTransform_)),travel)));
            if(raw)frame.head=FromMatrix(Matrix(*raw)*XMLoadFloat4x4(&transform));
            if(travel>=1.f)exitTravelStart_=0;
        }
        if(!demo_&&frame.focused&&frame.Pressed(actions.shuttle,1)){
            auto* target=rider_?rider_:nearby;
            if(target)target->ToggleLamp();
        }
        const auto& aim=frame.PoseState(actions.aimPose,1);
        for(const auto& slot:slots_)slot->HandLamp(aim,XMLoadFloat4x4(&transform));
        if(previous!=rider_||lastRevision_!=frame.trackingRevision)++revision_;
        lastRevision_=frame.trackingRevision;
        frame.trackingRevision=revision_;
        PublishRig();
        return false;
    }

public:
    VehicleYard(SceneData& scene,XMFLOAT4 bounds,const wchar_t* model,bool demo,
                const std::wstring& config,const std::filesystem::path& user,const StreetProfile* street=nullptr)
        :bounds_(bounds),street_(street),demo_(demo) {
        const bool all=!std::wcscmp(model,L"all");
        const float smallVehicleZ=bounds.y+(demo?0.f:(all?(street?11.f:16.f):4.f));
        if(all||!std::wcscmp(model,L"bike"))
            slots_.push_back(std::make_unique<Vehicle<BikeSession>>(scene,bounds,
                all?L"OASIS_BIKE_GLB":L"OASIS_VEHICLE_GLB","bike",demo,bounds.x-(all?2.5f:0.f),smallVehicleZ,street));
        if(all||!std::wcscmp(model,L"bigred"))
            slots_.push_back(std::make_unique<Vehicle<BigRedSession>>(scene,bounds,
                all?L"OASIS_BIGRED_GLB":L"OASIS_VEHICLE_GLB","bigred",demo,bounds.x+(all?2.5f:0.f),smallVehicleZ,street));
        if(all||!std::wcscmp(model,L"truck"))
            slots_.push_back(std::make_unique<Vehicle<TruckSession>>(scene,bounds,
                all?L"OASIS_TRUCK_GLB":L"OASIS_VEHICLE_GLB","truck",demo,bounds.x+(all?12.f:0.f),bounds.y+(demo?0.f:all?10.f:4.f),street));
        if(slots_.empty())Fail("Vehicle not connected");
        if(!all&&slots_.front()->Mounted())rider_=slots_.front().get();
        footPose_=OnFoot({0.,0.,bounds.x,bounds.y,0.},bounds.z+1.55f);
        if(!walking_.LoadConfiguration(config,user))DiagnosticLine("vehicle_walk_profile=factory\r\n");
        walking_.SetNavigationOptions(true,false);
        poses_=scene.nodes;
        weights_=scene.weights;
        PublishRig();
        scene.liveNodePoses=&poses_;
        scene.liveMorphWeights=&weights_;
    }

    const Slot* Rider() const {return rider_;}
    const Slot& TelemetrySlot() const {return rider_?*rider_:*slots_.front();}
    void Start(){for(const auto& slot:slots_)slot->Start();}
    bool Complete() const {return TelemetrySlot().Complete();}
    double Elapsed() const {return TelemetrySlot().Elapsed();}
    void Lights(SceneLight& light) const {for(const auto& slot:slots_)slot->Lights(light);}
    void Append(RenderScene& render){for(const auto& slot:slots_)slot->Append(render);}
    TrackingMapping Mapping() {
        return {this,[](void* ptr,FrameInput& frame,const Pose* raw,bool stage,XMFLOAT4X4& transform){
            return static_cast<VehicleYard*>(ptr)->Frame(frame,raw,stage,transform);
        },[](void* ptr,TrackingEvent event){
            auto& self=*static_cast<VehicleYard*>(ptr);
            for(const auto& slot:self.slots_)slot->Event(event);
            const auto walk=self.walking_.Mapping();
            walk.event(walk.context,event);
            if(event==TrackingEvent::ReferenceSpaceChanged)self.anchorFoot_=true;
        }};
    }
};

} // namespace OASIS::VehicleLab

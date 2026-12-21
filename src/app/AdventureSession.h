#pragma once
#include "AdventureControls.h"
#include "VehicleFourTraxSession.h"
namespace OASIS::VehicleLab {
class AdventureSession final {
    using D=AdventureDrive;
    using C=AdventureControls;
    D d;
    C controls;
    VehicleInteraction rider;
    RiderCamera camera;
    PlanetSurface surface{};
    std::shared_ptr<D::Region> region;
    WorldPoint origin{},east{},north{},up{},heading{};
    std::vector<SceneNode> nodes;
    std::unordered_map<std::string_view,uint32_t> names;
    uint32_t root{},pick{},relocation{},highlight=Invalid;
    int64_t last{};
    bool cover{},screen{},wiping{},bonnet{};
    double canvas{},glass{},wipe{},lid{},braking{};
    uint32_t Id(std::string_view name)const{return names.at(name);}
    SceneNode& Part(std::string_view name){return nodes[Id(name)];}
    // Convert rotation in the native cab frame into the mirrored rig basis.
    void Rotate(std::string_view name,FXMMATRIX m){
        const auto q=FromMatrix(m).q;
        Part(name).pose.q={-q.x,-q.y,q.z,q.w};
    }
    void Tilt(std::string_view name,double x,double y=0.,double z=0.){
        Rotate(name,XMMatrixRotationRollPitchYaw(float(x),float(y),float(z)));
    }
    XMMATRIX Orientation()const{
        auto v=[](WorldPoint p){return XMVectorSet(float(p.x),float(p.y),float(p.z),0.f);};
        return XMMatrixRotationRollPitchYaw(float(-d.pitch),float(d.yaw),float(d.roll))*
            XMMATRIX(v(east),v(up),v(north),XMVectorSet(0,0,0,1));
    }
    XMMATRIX Seat()const{return camera.Local(1.678f,-.239f)*XMMatrixTranslation(-.392f,0,0);}
    void SelectGround(){
        if(!ActivePlanetSoil||(region&&region->Owns(region->Local(origin))))return;
        const bool first=!region;
        region=ActivePlanetSoil->Acquire(origin);
        if(!region){d.speed=0.;return;}
        east=region->east;north=region->north;up=region->up;
        d.Locate(*region,origin,heading,first);
        origin=region->Position({d.x,d.z},d.height);
    }
    void View(FrameInput& f,FXMMATRIX local,XMFLOAT4X4& out){
        auto m=local*Orientation();
        const auto p=TransformPoint({0,0,0},m);
        const auto eye=origin+WorldPoint{p.x,p.y,p.z};
        m.r[3]=XMVectorSet(float(eye.x),float(eye.y),float(eye.z),1.f);
        XMStoreFloat4x4(&out,m);
        f.trackingResidual=eye-WorldPoint{out._41,out._42,out._43};
    }
    static constexpr const char* sticks[]{"Stick0","Stick1","Brake"};
    void Animate(double dt){
        const auto advance=[dt](double a,bool on,double duration){return std::clamp(a+(on?dt:-dt)/duration,0.,1.);};
        // Interlock in both directions: fold cloth first, lower the glass
        // only after the front hoop and the engine lid are out of the way.
        lid=advance(lid,bonnet&&glass>.998,.74);
        glass=advance(glass,screen||canvas>.002||bonnet||lid>.002,.86);
        canvas=advance(canvas,cover&&glass>.998,1.46);
        if(wiping||wipe>0.){
            wipe+=dt*5.7;
            if(wipe>=2.*D::pi)wipe=wiping?wipe-2.*D::pi:0.;
        }
        nodes[root].pose.p={float(origin.x),float(origin.y),float(-origin.z)};
        Rotate("Frame",Orientation());
        Tilt("Bonnet",-1.06*lid);
        Tilt("Screen",1.583-1.79*glass);
        for(auto w:{"Wiper0","Wiper1"})Tilt(w,0.,0.,-.96*(1.-cos(wipe)));
        Part("Hood").scale={1.f,float(.002+.998*std::min(1.,canvas*2.4)),float(.002+.998*canvas)};
        Part("Hub4").pose.p.y=d.spare?1.149f:-.8f;
        const float spareScale=d.spare?1.f:.001f;
        Part("Hub4").scale={spareScale,spareScale,spareScale};
        for(int i=0;i<4;++i){
            const auto suffix=std::to_string(i);
            auto& hub=Part("Hub"+suffix);
            hub.pose.p.y=float(.423+d.travel[i]);
            Tilt("Hub"+suffix,0.,d.angle[i]);
            Tilt("Wheel"+suffix,-d.spin[i]);
            Part("Spring"+suffix).pose.p.y=hub.pose.p.y;
            Part("Spring"+suffix).scale.y=float(1.-d.travel[i]/.31);
        }
        for(int j=0;j<2;++j){
            const auto a="Axle"+std::to_string(j),s="Shaft"+std::to_string(j);
            const double h=(d.travel[j*2]+d.travel[j*2+1])*.5;
            Part(a).pose.p.y=Part(s).pose.p.y=float(.423+h);
            Tilt(a,0.,0.,atan((d.travel[j*2+1]-d.travel[j*2])/D::track));
            Tilt(s,(j?1.:-1.)*h/1.18);
        }
        Rotate("Helm",XMMatrixRotationZ(float(-d.steer*2.01))*XMMatrixRotationX(.472f));
        Tilt("Dial0",0.,0.,2.3-std::abs(d.speed)*.1035);
        Tilt("Dial1",0.,0.,2.3-.00101*d.rpm);
        Tilt("Dial2",0.,0.,1.27-.86*d.load);
        for(int i=0;i<9;++i){
            const double w=(9.-i)/45.;
            Tilt("Whip"+std::to_string(i),d.bend*w,0.,d.sideBend*w);
        }
        // Lever travel is constrained to each linkage. Cross the neutral
        // rail before moving to another slot, even on a very fast gesture.
        const int lane=C::Lane(d.gear);
        const double goalX=d.gear?lane*.044:0.;
        const bool lateral=std::abs(goalX-controls.sx)>.009;
        controls.sz=D::Follow(controls.sz,lateral?0.:.076*C::Row(d.gear),dt*33.);
        if(!lateral||std::abs(controls.sz)<.016)controls.sx=D::Follow(controls.sx,goalX,dt*35.);
        controls.tx=D::Follow(controls.tx,d.locked?-.031:.031,dt*24.);
        controls.tz=D::Follow(controls.tz,-d.range*.051,dt*24.);
        controls.lift=D::Follow(controls.lift,d.park?1.:0.,dt*24.);
        Tilt(sticks[0],controls.sz/.257,0.,-controls.sx/.257);
        Tilt(sticks[1],controls.tz/.186,0.,-controls.tx/.186);
        Tilt(sticks[2],-.50*controls.lift);
        const auto h=controls.held[1]==C::Free?controls.hover:controls.held[1];
        highlight=h>=C::Main?Id(sticks[int(h)-int(C::Main)]):Invalid;
    }
    void Hands(FrameInput& f){
        const auto& a=StandardVrActions();
        const auto toHand=XMMatrixInverse(nullptr,Seat());
        for(unsigned i=0;i<2;i++){
            const auto held=controls.held[i];
            if(held==C::Free)continue;
            auto& pose=f.State(a.handPose).pose[i].pose;
            XMFLOAT3 local{};
            if(held==C::Wheel){
                const double angle=(i?0.:D::pi)-2.01*d.steer;
                local={float(-.392+.202*cos(angle)),float(1.213+.18*sin(angle)),float(.085+.092*sin(angle))};
            }else{
                const auto& n=Part(sticks[int(held)-int(C::Main)]);
                const XMFLOAT3 off=held==C::Brake?XMFLOAT3{0,.134f,-.245f}:XMFLOAT3{0,held==C::Main?.257f:.186f,0};
                local=TransformPoint(off,Matrix(n.pose));local.z=-local.z;
            }
            const double t=controls.travel[i];
            const auto to=TransformPoint(local,toHand);
            const float w=float(t*t*(3.-2.*t));
            pose.p=Add(Scale(pose.p,1.f-w),Scale(to,w));
        }
    }
    double Delta(const FrameInput& f){
        const double dt=f.focused&&last?std::clamp(double(f.targetDisplayTime-last)*1.e-9,0.,.08):0.;
        last=f.focused?f.targetDisplayTime:0;return dt;
    }
public:
    AdventureSession(SceneData& scene,XMFLOAT4,bool,const void*,std::optional<float>(*)(const void*,XMFLOAT3))
        :nodes(scene.nodes){
        for(uint32_t i=0;i<scene.nodeNames.size();++i)names.emplace(scene.nodeNames[i],i);
        root=Id("Frame");scene.liveNodePoses=&nodes;
        AssetMaterial m{};m.colorRoughness={.49f,.83f,.72f,.21f};m.emissionMetallic={.21f,.46f,.31f,.2f};
        pick=uint32_t(scene.materials.size());scene.materials.push_back(m);scene.materialNames.emplace_back("Grip");
    }
    uint32_t LoadMaterial(uint32_t id,uint32_t fallback)const{return id==highlight?pick:fallback;}
    void BindSurface(Planet body,double half){surface={body,half};}
    RoadPose Parking()const{return {surface.body.Up(origin)*Planet::Radius,KenogamiSurvey::BankRight(surface.body.Up(origin),heading),0.};}
    bool RestoreParking(const RoadPose& p){
        const auto ground=surface.RadialContact(surface.body.center+p.radial);
        if(!ground)return false;
        const bool spare=d.spare;
        d={};d.spare=spare;controls={};region.reset();last=0;++relocation;
        origin=*ground;up=surface.body.Up(origin);
        north=heading=KenogamiSurvey::BankRight(p.right,up)*cos(p.yaw)+p.right*sin(p.yaw);
        east=KenogamiSurvey::BankRight(up,heading);
        SelectGround();Animate(0.);
        return true;
    }
    bool AwaitRider(const RoadPose& p){
        if(Mounted()||!RestoreParking(p))return false;
        rider.StartParked();return true;
    }
    void Relocate(float,float,float){
        const RoadPose p{MacMac::Park(),MacMac::Right(),0.};
        if(!(Mounted()?RestoreParking(p):AwaitRider(p)))Fail("Mac-Mac SWB spawn");
    }
    WorldPoint RoadOrigin()const{return origin;}
    uint32_t RoadRoot()const{return root;}
    uint32_t RoadLamp()const{return Invalid;}
    WorldPoint WorldSeat()const{return origin+up*1.678-heading*.239-KenogamiSurvey::BankRight(up,heading)*.392;}
    XMFLOAT3 SeatPosition()const{auto p=WorldSeat();return {float(p.x),float(p.y),float(p.z)};}
    std::array<GrassWheel,4> GrassWheels()const{
        std::array<GrassWheel,4> wheels{};
        const auto dir=TransformDirection({0,0,d.speed<0.?-1.f:1.f},Orientation());
        for(int i=0;i<4;++i){
            const auto v=TransformDirection({float(D::Side(i)),0,float(D::Axle(i))},Orientation());
            const auto p=origin+WorldPoint{v.x,v.y,v.z};
            const XMFLOAT3 centre{float(p.x),float(p.y),float(p.z)};
            wheels[i]={centre,float(D::section*.5),true,dir,relocation,p-WorldPoint{centre.x,centre.y,centre.z}};
        }
        return wheels;
    }
    void Start(){}
    bool Running()const{return rider.Running();}
    bool Mounted()const{return rider.Occupied();}
    bool Seated()const{return rider.Seated();}
    void LeaveSeat(){controls={};rider.StartParked();last=0;d.speed=0.;d.park=true;}
    static constexpr bool SupportsHandLamp=false;
    bool HandLampActive()const{return false;}
    void ToggleHandLamp(){}
    void UpdateHandLamp(const PoseActionState&,FXMMATRIX){}
    void AdjustLight(SceneLight&)const{}
    void AppendPilotLamps(RenderScene&)const{}
    void IdleInteraction(const FrameInput& f){
        const auto& a=StandardVrActions();
        rider.Update(f.focused,false,f.Analog(a.grab,0),f.Analog(a.grab,1),false,f.targetDisplayTime);
        controls.hover=C::Free;
        Animate(Delta(f));
    }
    TrackingMapping Mapping(){
        return {this,nullptr,[](void* ptr,TrackingEvent e){
            auto& self=*static_cast<AdventureSession*>(ptr);self.last=0;self.controls={};self.camera.ResetTracking(e);
        }};
    }
    void Tick(FrameInput& f,const Pose* raw,XMFLOAT4X4& out,const XMFLOAT4X4* walking){
        const auto& a=StandardVrActions();
        const bool active=f.focused&&raw;
        const double dt=Delta(f);
        const bool was=Mounted();
        const auto event=rider.Update(active,walking!=nullptr,f.Analog(a.grab,0),f.Analog(a.grab,1),f.Down(a.shuttle,1),f.targetDisplayTime);
        if(event==VehicleInteraction::Event::Board&&raw){camera.Anchor(*raw);d.park=false;bonnet=false;}
        camera.UpdateAnchor(raw,false);
        if(event==VehicleInteraction::Event::Leave)LeaveSeat();
        if(active&&!was&&!Mounted()){
            if(f.Pressed(a.vehicleRearBrake,1)&&f.Analog(a.primary,0)>.5f){bonnet=!bonnet;if(bonnet)screen=true;}
            else if(f.Pressed(a.vehicleRearBrake,1)){cover=!cover;if(cover){screen=true;bonnet=false;}}
            if(f.Pressed(a.shuttle,1)){screen=!screen;if(!screen){cover=false;bonnet=false;}}
            if(f.Pressed(a.gravity,0))d.spare=!d.spare;
        }
        if(active&&Seated()){
            if(event==VehicleInteraction::Event::Feature){screen=!screen;if(!screen)cover=false;}
            if(f.Pressed(a.vehicleRearBrake,1)){wiping=!wiping;if(wiping)screen=true;}
            if(f.Pressed(a.gravity,0))d.park=!d.park;
            auto hand=[&](unsigned id){
                const auto& h=f.PoseState(a.handPose,id);
                const auto p=TransformPoint(h.pose.p,Seat());
                return C::Hand{p.x,p.y,p.z,f.Analog(a.grab,id),h.tracked};
            };
            controls.Update(d,hand(0),hand(1),f.Vector(a.move).x,dt);
            braking=f.Analog(a.primary,0);
            const int count=std::max(1,int(std::ceil(dt*120.)));
            for(int k=0;k<count&&dt>0.;++k){
                SelectGround();if(!region)break;
                d.Step(*region,f.Analog(a.secondary,1),braking,controls.turn,dt/count);
                origin=region->Position({d.x,d.z},d.height);
                heading=east*sin(d.yaw)+north*cos(d.yaw);
            }
        }else controls={};
        Animate(dt);
        if(Seated())Hands(f);
        View(f,Mounted()?Seat():camera.Local(1.65f,0)*XMMatrixTranslation(-1.54f,0,-.24f),out);
        if(raw)f.head=FromMatrix(Matrix(*raw)*XMLoadFloat4x4(&out));
        f.trackingRevision=camera.Revision();
    }
    static constexpr EngineModel SoundModel=EngineModel::Tdi2495;
    EngineTelemetry EngineSound()const{
        const double t=std::clamp((d.rpm-790.)/1080.,0.,1.);
        const double idle=1.-t*t*(3.-2.*t);
        EngineTelemetry out{float(d.rpm),float(d.gas),float(d.load),float(.94+1.13*idle)};
        out.roadHz=float((std::abs(d.speed)+d.slip)*36./(2.*D::pi*(D::radius-.025)));
        out.roadGrip=float(d.road);return out;
    }
    BigRedTelemetry Telemetry()const{
        return {float(d.rpm),d.gear+1,Running(),float(d.speed),float(d.pitch),float(1.-d.clutch),float(braking),wiping,Seated()};
    }
};
}

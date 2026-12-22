#pragma once
#include "AdventureControls.h"
#include "VehicleFourTraxSession.h"
#include "AdventureHandset.h"
#include "AdventureAxle.h"
namespace OASIS::VehicleLab {
class AdventureSession final {
    using D=AdventureDrive;
    using C=AdventureControls;
    D d;
    C controls;
    AdventureHandset mic;
    VehicleInteraction rider;
    RiderCamera camera;
    PlanetSurface surface{};
    std::shared_ptr<D::Region> region;
    WorldPoint origin{},east{},north{},up{},heading{};
    std::vector<SceneNode> nodes;
    std::unordered_map<std::string_view,uint32_t> names;
    uint32_t root{},pick{},relocation{},highlight=Invalid,hoodNode{},spareMount{},spareWheel{};
    uint32_t tell[4]{};
    int64_t last{};
    bool cover{},screen{},wiping{},bonnet{};
    double canvas{},glass{},wipe{},lid{},braking{},firing{},mountRoll{};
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
    // All rods are built down local +Z. The hinge reference is projected
    // into the joint plane so that the eye cannot flip about the rod.
    void Span(std::string_view name,XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 pin={1,0,0},float spin=0.f,bool sleeve=false){
        const auto direction=Unit(Sub(b,a));
        const auto z=XMLoadFloat3(&direction);
        const auto y=XMVector3Normalize(XMVector3Cross(z,XMLoadFloat3(&pin)));
        const auto axes=XMMATRIX(XMVector3Cross(y,z),y,z,XMVectorSet(0,0,0,1));
        const auto pivot=sleeve?b:a;
        Part(name).pose.p={pivot.x,pivot.y,-pivot.z};
        Rotate(name,XMMatrixRotationZ(spin)*axes);
    }
    void Suspension(){
        using A=AdventureAxle;
        using V=A::V;
        auto v=[](V p){return XMFLOAT3{float(p.x),float(p.y),float(p.z)};};
        const auto& steer=d.angle;
        for(int j=0;j<2;++j){
            const auto a=A::solve(j!=0,d.travel[2*j],d.travel[2*j+1]);
            const V base{0,.423,j?-1.18:1.18};
            auto fixed=[&](V p){return v(base+p);};
            auto point=[&](V p){return fixed(a.at(p));};
            auto axis=[](V p){return XMVectorSet(float(p.x),float(p.y),float(p.z),0);};
            const auto tilt=XMMATRIX(axis(a.x),axis(a.y),axis(a.z),XMVectorSet(0,0,0,1));
            const auto axle="Axle"+std::to_string(j);
            const auto centre=point({});
            Part(axle).pose.p={centre.x,centre.y,-centre.z};
            Rotate(axle,tilt);
            auto link=[&](std::string_view name,A::Bar bar,XMFLOAT3 pin={1,0,0}){
                Span(name,point(bar.local),fixed(bar.fixed),pin);
            };
            if(!j){
                link("Panhard",A::panhard(),{0,0,1});
                link("Upper",A::upper());
                Span("Link0",point(A::arm(-1,steer[0])),point(A::arm(1,steer[1])),{0,1,0});
                const V ball=a.at(A::arm(1,steer[1],true)),drop=a.pitman(ball);
                Span("Pitman",fixed(A::boxAxis),fixed(drop),{0,1,0});
                Span("Link1",fixed(drop),fixed(ball),{0,1,0});
                const auto clamp=TransformPoint({-.080f,.074f,-.166f},Matrix(Part("Link1").pose));
                const auto mount=point({.344,-.122,.387});
                const XMFLOAT3 end{clamp.x,clamp.y,-clamp.z};
                Span("SteerBody",mount,end,{0,0,1});
                Span("SteerPin",mount,end,{0,0,1},0,true);
            }else{
                // One triangle rotates about the common line of the two
                // chassis bushes. Its apex seats on the ball above the axle.
                Span("Wish",fixed({0,.28,.67}),point(A::wish(1).local));
            }
            for(int k=0;k<2;++k){
                const int i=2*j+k;
                const double side=k?1.:-1.;
                const auto suffix=std::to_string(i);
                const auto steering=XMMatrixRotationY(float(j?0.:steer[k]));
                const auto hub=Add(point(A::swivel(side)),TransformDirection({float(.153*side),0,0},steering*tilt));
                Part("Hub"+suffix).pose.p={hub.x,hub.y,-hub.z};
                Rotate("Hub"+suffix,steering*tilt);
                Tilt("Wheel"+suffix,-d.spin[i]);
                const auto seat=point(A::cup(side)),top=fixed(A::tower(side)),eye=fixed(A::shock(side));
                Span("Spring"+suffix,seat,top);
                Span("Foot"+suffix,seat,top);
                Span("Cap"+suffix,seat,top,{1,0,0},0,true);
                Part("Spring"+suffix).scale.z=Length(Sub(top,seat))/.314f;
                Span("Piston"+suffix,seat,eye);
                Span("Damper"+suffix,seat,eye,{1,0,0},0,true);
                link("Radius"+suffix,A::lower(side,j!=0));
            }
            const double in=j?1.:-1.;
            const auto joint=point({.20,0,.275*in});
            const XMFLOAT3 flange{.20f,.552f,j?-.251f:.119f};
            const auto spin=float(d.propAngle[j]*in);
            Span("Shaft"+std::to_string(j),joint,flange,{1,0,0},spin);
            Span("Slip"+std::to_string(j),joint,flange,{1,0,0},spin,true);
        }
    }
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
        Tilt("Screen",1.583-1.79*glass);
        for(auto w:{"Wiper0","Wiper1"})Tilt(w,0.,0.,-.96*(1.-cos(wipe)));
        Part("Hood").scale={1.f,float(.002+.998*std::min(1.,canvas*2.4)),float(.002+.998*canvas)};
        Suspension();
        // Soft mounts admit a small torque reaction. Keep it off the camera,
        // wheel and lever frames. Attenuate firing pulses above Nyquist.
        const double hz=d.rpm/30.;
        firing=std::remainder(firing+dt*2.*D::pi*hz,2.*D::pi);
        mountRoll=D::Follow(mountRoll,.014*d.load,dt*12.);
        const double pulse=.0028*sin(firing)*std::clamp((.5-hz*dt)*7.,0.,1.);
        Tilt("Diesel",0.,0.,mountRoll+pulse);
        Tilt("Bonnet",-1.06*lid,0.,(1.-lid)*(.12*pulse+.026*mountRoll));
        Rotate("Helm",XMMatrixRotationZ(float(-d.steer*2.01))*XMMatrixRotationX(.472f));
        Tilt("Dial0",0.,0.,2.3-std::abs(d.speed)*.1035);
        Tilt("Cluster",.47);
        Part("Cluster").pose.p.y=1.201f;
        Tilt("Radio",.36);
        Tilt("Dial1",0.,0.,2.3-.00092*d.rpm);
        Tilt("Dial2",0.,0.,.98-1.96*d.load);
        const double volts=12.4+1.65*std::clamp((d.rpm-600.)/390.,0.,1.)-.19*double(wiping);
        Tilt("Dial3",0.,0.,.98*(13.-volts)/3.);
        for(int i=0;i<9;++i){
            const double w=(9.-i)/45.;
            Tilt("Whip"+std::to_string(i),d.bend*w,0.,d.sideBend*w);
        }
        // Read the rendered nine-link whip back in frame space, including
        // free oscillation after the input impulse has gone away.
        XMFLOAT3 end{0,.174f,0};
        for(int i=8;i>=0;--i)end=TransformPoint(end,Matrix(Part("Whip"+std::to_string(i)).pose));
        mic.Antenna(end,float(dt));
        if(mic.Step(controls,float(dt))){
            const auto p=mic.pose.p;
            Part("Handset").pose.p={p.x,p.y,-p.z};
            Rotate("Handset",Matrix(mic.pose));
            mic.Wire([&](int i,XMFLOAT3 at,FXMMATRIX rotation,XMFLOAT3 scale){
                const auto name="Coil"+std::to_string(i);
                auto& part=Part(name);
                part.pose.p={at.x,at.y,-at.z};
                part.scale=scale;
                Rotate(name,rotation);
            });
        }
        Part("Press").pose.p.x=-.039f+.004f*mic.button;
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
        highlight=controls.hover==C::Handset&&controls.held[1]==C::Free?Id("Handset"):
            h>=C::Main&&h<=C::Brake?Id(sticks[int(h)-int(C::Main)]):Invalid;
    }
    void Hands(FrameInput& f){
        const auto& a=StandardVrActions();
        const auto toHand=XMMatrixInverse(nullptr,Seat());
        for(unsigned i=0;i<2;i++){
            const auto held=controls.held[i];
            if(held==C::Free||held==C::Handset)continue;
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
        for(size_t i=0;i<scene.materialNames.size();++i){
            const auto& name=scene.materialNames[i];
            auto& finish=scene.materials[i];
            // A single 6 mm polished fastener can otherwise request
            // scene reflection history for the entire stereo frame.
            if(name=="Nickel"||name=="Lens"||name=="Turn")finish.opticalPolicy.x=.25f;
            if(name=="Ivory"||name=="Fold"){
                finish.unlit=20u; // lit enamel with metric rest coordinates
                finish.colorRoughness.w=name=="Ivory"?.29f:.42f;
                finish.opticalPolicy.x=.25f; // broad sky/ground lobe, no per-pixel scene ray
            }
            if(name=="Signal cover"||name=="Stop cover"||name=="Fluted"||name=="Laminated"){
                finish.unlit=21u; // tinted dielectric over the actual reflector
                finish.opticalPolicy.x=0.f;
            }
        }
        root=Id("Frame");scene.liveNodePoses=&nodes;
        for(int i=0;i<4;++i)tell[i]=Id("Tell"+std::to_string(i));
        hoodNode=Id("Hood");spareMount=Id("Hub4");spareWheel=Id("Wheel4");
        AssetMaterial m{};m.colorRoughness={.49f,.83f,.72f,.21f};m.emissionMetallic={.21f,.46f,.31f,.2f};
        pick=uint32_t(scene.materials.size());scene.materials.push_back(m);scene.materialNames.emplace_back("Grip");
    }
    bool VisiblePart(uint32_t node)const{
        if(node==hoodNode)return canvas>0.;
        if(node==tell[0])return d.park;
        if(node==tell[1])return d.range<0;
        if(node==tell[2])return d.locked;
        if(node==tell[3])return d.gear<0;
        return d.spare||(node!=spareMount&&node!=spareWheel);
    }
    uint32_t LoadMaterial(uint32_t id,uint32_t fallback)const{return id==highlight?pick:fallback;}
    void BindSurface(Planet body,double half){surface={body,half};}
    RoadPose Parking()const{return {surface.body.Up(origin)*Planet::Radius,KenogamiSurvey::BankRight(surface.body.Up(origin),heading),0.};}
    bool RestoreParking(const RoadPose& p){
        const auto ground=surface.RadialContact(surface.body.center+p.radial);
        if(!ground)return false;
        const bool spare=d.spare;
        d={};d.spare=spare;controls.Suspend();mic={};region.reset();last=0;++relocation;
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
    bool LeftHandFree()const{return controls.held[0]==C::Free;}
    bool Seated()const{return rider.Seated();}
    void LeaveSeat(){controls.Suspend();mic.sound.mode=CbTarget::Off;rider.StartParked();last=0;d.speed=0.;d.park=true;}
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
            auto& self=*static_cast<AdventureSession*>(ptr);self.last=0;self.controls.Suspend();self.mic.sound.mode=CbTarget::Off;self.camera.ResetTracking(e);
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
            const double gas=f.Analog(a.secondary,1);
            if(controls.held[1]==C::Handset){
                const auto& right=f.PoseState(a.handPose,1);
                if(right.tracked)mic.hand=FromMatrix(Matrix(right.pose)*Seat());
                mic.head=FromMatrix(Matrix(*raw)*Seat());
            }
            braking=f.Analog(a.primary,0);
            const int count=std::max(1,int(std::ceil(dt*120.)));
            for(int k=0;k<count&&dt>0.;++k){
                SelectGround();if(!region)break;
                d.Step(*region,gas,braking,controls.turn,dt/count);
                origin=region->Position({d.x,d.z},d.height);
                heading=east*sin(d.yaw)+north*cos(d.yaw);
            }
        }else controls.Suspend();
        Animate(dt);
        if(Seated())Hands(f);
        View(f,Mounted()?Seat():camera.Local(1.65f,0)*XMMatrixTranslation(-1.54f,0,-.24f),out);
        if(raw)f.head=FromMatrix(Matrix(*raw)*XMLoadFloat4x4(&out));
        f.trackingRevision=camera.Revision();
    }
    static constexpr EngineModel SoundModel=EngineModel::Tdi2495;
    CbTarget RadioSound()const{return mic.sound;}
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

#pragma once
#include "MunicipalDynamics.h"
#include "MunicipalControls.h"
#include "VehicleFourTraxSession.h"

namespace OASIS::VehicleLab {
// MunicipalDynamics uses metres (right, forward, up). The GLB hierarchy uses
// (right, up, -forward). Model::Append mirrors to the native left-handed basis.
class MunicipalSession {
    using D=MunicipalDynamics;
    using P=D::Point;
    D d;
    MunicipalControls controls;
    std::vector<SceneNode> nodes;
    std::unordered_map<std::string_view,uint32_t> names;
    std::vector<bool> parked;
    std::array<std::array<uint32_t,10>,9> lines{};
    uint32_t root{},frontFill{},rearFill{},firstMaterial{};
    using Mix=Matter::SoilHistory;
public:
    static std::array<float,3> MatterColor(const Mix& h){
        const double mud=std::max(0.,1.-h.snowFraction-h.grassFraction-h.mossFraction-
                                        h.sandFraction-h.dryEarthFraction-h.gravelFraction);
        const auto channel=[&](double snow,double grass,double moss,double sand,
                               double earth,double gravel,double dark,double light){
            const double fun=std::min(mud,h.forgivingMudFraction);
            return float(snow*h.snowFraction+grass*h.grassFraction+moss*h.mossFraction+
                sand*h.sandFraction+earth*h.dryEarthFraction+gravel*h.gravelFraction+dark*(mud-fun)+light*fun);
        };
        return {channel(.87,.19,.12,.56,.27,.32,.145,.205),
                channel(.91,.31,.51,.40,.17,.31,.085,.137),
                channel(.94,.065,.045,.23,.085,.30,.045,.078)};
    }
private:
    inline static constexpr auto palette=[]{
        std::array<Mix,8> colors{};
        colors[1].forgivingMudFraction=1.;colors[2].grassFraction=1.;
        colors[3].mossFraction=1.;colors[4].sandFraction=1.;
        colors[5].gravelFraction=1.;colors[6].dryEarthFraction=1.;
        colors[7].snowFraction=1.;
        return colors;
    }();
    PlanetSurface surface{};
    WorldPoint origin{},depot{},home{},heading{},east{},up{},north{},parkForward{},parkRight{};
    uint32_t relocation{};
    std::shared_ptr<EarthSoilAdmission::Region> region;
    VehicleInteraction rider;
    RiderCamera camera;
    int64_t last{};
    uint32_t Id(std::string_view name)const{
        auto it=names.find(name);
        if(it==names.end())Fail("Missing municipal GLB pivot");
        return it->second;
    }
    static XMFLOAT3 Local(P p){return {float(p.x),float(p.h),float(-p.f)};}
    static XMMATRIX Axes(WorldPoint right,WorldPoint vertical,WorldPoint forward){
        auto v=[](WorldPoint p){return XMVectorSet(float(p.x),float(p.y),float(p.z),0.f);};
        return XMMATRIX(v(right),v(vertical),v(forward),XMVectorSet(0,0,0,1));
    }
    XMMATRIX Orientation()const{
        return XMMatrixRotationRollPitchYaw(float(-d.pitch),float(d.yaw),float(d.roll))*Axes(east,up,north);
    }
    SceneNode& PosePart(std::string_view name,double pitch,double yaw=0,double roll=0){
        auto& n=nodes[Id(name)];
        XMStoreFloat4(&n.pose.q,XMQuaternionRotationRollPitchYaw(float(pitch*D::R),float(-yaw*D::R),float(roll*D::R)));
        return n;
    }
    void Place(std::string_view name,P p,double pitch,double yaw,bool stored=false,double fill=1.){
        auto& n=PosePart(name,pitch,yaw);
        n.pose.p=Local(p);
        n.scale.y=float(std::max(.002,fill));
        n.scale.x=n.scale.z=fill>0.?1.f:.002f;
        parked[Id(name)]=stored;
    }
    void Span(uint32_t id,P a,P b,bool stored){
        auto& node=nodes[id];
        const auto v=b-a;
        const double len=std::max(.0001,std::hypot(v.x,v.h,v.f));
        node.pose.p=Local(a);node.scale.y=float(len);
        const auto q=XMVectorSet(float(-v.f),0,float(-v.x),float(len+v.h));
        XMStoreFloat4(&node.pose.q,len+v.h<1.e-9?XMVectorSet(1,0,0,0):XMQuaternionNormalize(q));
        parked[id]=stored;
    }
    void Ram(int i,P a,P b){
        const bool stored=i>=4&&d.box;
        const auto v=b-a;
        const double len=std::max(.001,std::hypot(v.x,v.f,v.h));
        constexpr double sleeve[]{.60,.60,.55,.55,.44,.44,.93,1.06,.86};
        const double barrel=std::clamp(sleeve[i]/len,.45,.86);
        const auto& ids=lines[i];
        Span(ids[0],a,a+v*barrel,stored);
        Span(ids[1],b,a+v*(barrel-.085),stored);
        for(int k=0;k<2;++k){
            auto p=a+P{.083,.04*k,0};
            for(int j=0;j<4;++j){
                const double t=(j+1)*.25,u=sin(t*std::numbers::pi);
                const double whip=.049*d.shock*sin(106.*d.shockAge+i*.57+k*.83);
                const auto q=a+v*(barrel*.8*t)+P{.083+(.088+whip)*u,.04*k,(-.124+whip)*u};
                Span(ids[2+k*4+j],p,q,stored);p=q;
            }
        }
    }
    void Animate(){
        auto& pose=nodes[root].pose;
        pose.p={float(origin.x),float(origin.y),float(-origin.z)};
        const auto q=FromMatrix(Orientation()).q;pose.q={-q.x,-q.y,q.z,q.w};
        for(int i=0;i<2;++i){
            const double s=i?1.:-1.;
            for(int j=0;j<2;++j){
                const int k=i+2*j;
                auto& n=PosePart(j?(i?"RearR":"RearL"):(i?"FrontR":"FrontL"),d.spin[k]/D::R,j?0:d.steering/D::R);
                const double radius=j?.70:.477;
                n.scale.y=n.scale.z=float(1.-d.deflection[k]/radius);
                n.scale.x=float(1.+.32*d.deflection[k]/radius);
            }
            PosePart(i?"DoorR":"DoorL",0,-s*77*d.door[i]);
            const double angle=d.PadAngle(i);
            const P base{s*.696,-1.76,.829},axis{s*sin(angle*D::R),0,cos(angle*D::R)};
            const auto leg=i?"LegR":"LegL";
            PosePart(leg,0,0,-s*angle);parked[Id(leg)]=d.box;
            Place(i?"PadR":"PadL",d.Pad(i),0,0,d.box);
            Ram(i,{s*.649,.458,.731},P{s*.649,D::A.f,D::A.h}.Arm(1.56,.137,d.lift));
            Ram(i+2,P{s*.602,D::A.f,D::A.h}.Arm(1.71,.301,d.lift),
                P{s*.602,d.B().f,d.B().h}.Arm(.092,.471,d.tilt));
            Ram(i+4,{s*.435,-1.77,1.219},base+axis*.74);
        }
        PosePart("Seat",0,d.seat*180.);
        auto& wheel=nodes[Id("Steering")];
        wheel.pose.q=FromMatrix(XMMatrixRotationY(float(-d.steering*6.))*XMMatrixRotationX(float(30*D::R))).q;
        PosePart("Window",-78*d.window);PosePart("Wiper",0,0,40.*(cos(d.wipe)-1.));
        PosePart("Needle0",0,125.-d.rpm*.106);PosePart("Needle1",0,110.-210.*d.pressure);
        PosePart("Lever0",18*d.valve[3]);PosePart("Lever1",18*d.valve[4]);
        PosePart("Lever2",18*d.valve[5]);PosePart("Lever3",18*d.valve[6]);
        PosePart("Lever4",18*d.valve[0],0,14*d.valve[1]);
        PosePart("Lift",d.lift);
        const auto b=d.blade?P{0,D::RackForward,.42}:d.B();
        Place("Bucket",b,d.tilt,0,d.blade);
        const double frontFraction=d.front.volume/.89;
        Place("FrontFill",b.Arm(0,-.2985*(1.-frontFraction),d.tilt),d.tilt,0,d.blade,frontFraction);
        Place("Plow",d.blade?d.B():P{0,D::RackForward,.41},0,d.plowYaw,!d.blade);
        Place("Grader",{0,-2.39,d.box?d.grader:.42},0,0,!d.box);
        Place("Carrier",D::C,0,0,d.box);
        Place("Swing",D::C,0,d.swing,d.box);
        Place("Boom",D::C,-d.boom,d.swing,d.box);
        Place("Dipper",d.Swing(d.D()),d.stick,d.swing,d.box);
        Place("Scoop",d.Swing(d.E()),d.curl,d.swing,d.box);
        const double rearFraction=d.rear.volume/.20;
        Place("RearFill",d.Swing(d.E().Arm(0,-.751*(1.-rearFraction),d.curl)),d.curl,d.swing,d.box,rearFraction);
        Ram(6,d.Swing({0,-1.93,.463}),d.Swing(D::C.Arm(-1.27,.037,-d.boom)));
        Ram(7,d.Swing(D::C.Arm(-1.31,.562,-d.boom)),d.Swing(d.D().Arm(.304,.12,d.stick)));
        Ram(8,d.Swing(d.D().Arm(-.465,-.208,d.stick)),d.Swing(d.E().Arm(-.33,-.141,d.curl)));
    }
    void SelectGround(){
        if(!ActivePlanetSoil||(region&&ActivePlanetSoil->Supports(*region,origin)))return;
        const bool first=!region;
        auto next=ActivePlanetSoil->AcquireChassis(origin,region?region->key.layer:BridgeTrial::Layer::Planet);
        if(!next){d.speed=0.;region.reset();return;}
        region=std::move(next);
        east=region->east;north=region->north;up=region->up;
        const auto base=BridgeTrial::enabled?depot-parkRight*D::RackRight:home;
        d.Locate(*region,origin,heading,base,parkForward,first);
        origin=region->Position({d.x,d.z},d.height);
    }
    void Simulate(MunicipalCommand command,double dt){
        SelectGround();
        if(!region)return;
        d.Buttons(command);
        const auto count=std::max(1,int(std::ceil(dt*120.)));
        for(int i=0;i<count&&dt>0.;++i){
            d.Step(*region,command,dt/count,ActivePlanetSoil);
            origin=region->Position({d.x,d.z},d.height);
            heading=east*sin(d.yaw)+north*cos(d.yaw);
            if(!ActivePlanetSoil->Supports(*region,origin)){
                SelectGround();
                if(!region)break;
            }
        }
        Animate();
    }
    void View(FrameInput& f,FXMMATRIX local,XMFLOAT4X4& out){
        auto m=local*Orientation();
        const auto p=TransformPoint({0,0,0},m);
        const auto eye=origin+WorldPoint{p.x,p.y,p.z};
        m.r[3]=XMVectorSet(float(eye.x),float(eye.y),float(eye.z),1.f);
        XMStoreFloat4x4(&out,m);
        f.trackingResidual=eye-WorldPoint{out._41,out._42,out._43};
    }
    XMMATRIX Seat()const{return XMMatrixRotationY(float(d.seat*XM_PI))*XMMatrixTranslation(0,0,-.592f);}
public:
    MunicipalSession(SceneData& scene,XMFLOAT4,bool,const void*,std::optional<float>(*)(const void*,XMFLOAT3))
        :nodes(scene.nodes),parked(nodes.size()){
        for(uint32_t i=0;i<scene.nodeNames.size();++i)names.emplace(scene.nodeNames[i],i);
        root=Id("MH_ROOT");
        frontFill=Id("FrontFill_mesh");rearFill=Id("RearFill_mesh");
        firstMaterial=uint32_t(scene.materials.size());
        for(const auto& mix:palette){
            const auto rgb=MatterColor(mix);
            AssetMaterial m{};
            m.colorRoughness={rgb[0],rgb[1],rgb[2],.88f};
            scene.materials.push_back(m);
            scene.materialNames.emplace_back("Municipal load");
        }
        for(int i=0;i<9;++i){
            const auto index=std::to_string(i);
            lines[i][0]=Id("Tube"+index);lines[i][1]=Id("Rod"+index);
            for(int j=0;j<8;++j)lines[i][2+j]=Id("Line"+index+"_"+std::to_string(j/4)+"_"+std::to_string(j%4));
        }
        scene.liveNodePoses=&nodes;
    }
    // Choose from immutable rig materials. Mixed loads keep their exact
    // composition in the solver and in the spray on discharge.
    uint32_t LoadMaterial(uint32_t node,uint32_t fallback)const{
        if(node!=frontFill&&node!=rearFill)return fallback;
        const auto& load=node==frontFill?d.front:d.rear;
        if(load.volume<=0.)return fallback;
        const auto target=MatterColor(load.mix);
        float best=4.f;
        for(unsigned i=0;i<std::size(palette);++i){
            const auto rgb=MatterColor(palette[i]);
            float error=0;
            for(int j=0;j<3;++j)error+=(rgb[j]-target[j])*(rgb[j]-target[j]);
            if(error<best){best=error;fallback=firstMaterial+i;}
        }
        return fallback;
    }
    void BindSurface(Planet body,double half){surface={body,half};}
    RoadPose Parking()const{
        return {surface.body.Up(origin)*Planet::Radius,KenogamiSurvey::BankRight(surface.body.Up(origin),heading),0.};
    }
    bool RestoreParking(const RoadPose& p){
        if(!(std::abs(p.radial.Length()-Planet::Radius)<.01)||!(std::abs(p.right.Length()-1.)<1.e-5))return false;
        const auto at=surface.body.center+p.radial;
        const auto ground=surface.RadialContact(at);
        if(!ground)return false;
        if(region&&ActivePlanetSoil&&(d.pads[0].volume>0.||d.pads[1].volume>0.))
            d.Shoes(*ActivePlanetSoil,*region,false);
        const auto front=d.front,rear=d.rear;
        controls.Reset();d=D{};d.front=front;d.rear=rear;
        origin=home=*ground;region.reset();last=0;++relocation;
        up=surface.body.Up(origin);
        const auto forward=KenogamiSurvey::BankRight(p.right,up);
        north=heading=parkForward=forward*cos(p.yaw)+p.right*sin(p.yaw);
        east=parkRight=KenogamiSurvey::BankRight(up,heading);
        // Keep the unattached implements off the reversing lane.
        depot=surface.RadialContact(home+parkRight*D::RackRight).value_or(home+parkRight*D::RackRight);
        if(BridgeTrial::enabled){
            // Park unused implements on the bank instead of in the quad lane.
            const auto rack=surface.body.center+BridgeTrial::Frame(surface.body,BridgeTrial::Layer::Fill).Point(-10.,-11.);
            depot=surface.RadialContact(rack).value_or(rack);
        }
        SelectGround();
        if(ActivePlanetSoil)if(auto floor=ActivePlanetSoil->Floor(depot))depot=*floor;
        Animate();
        return true;
    }
    bool AwaitRider(const RoadPose& p){
        if(Mounted()||!RestoreParking(p))return false;
        rider.StartParked();return true;
    }
    void Relocate(float,float,float){
        const auto& w=KenogamiSurvey::Works();
        const auto q=surface.body.Up(surface.body.center+KenogamiSurvey::Quad());
        const RoadPose site{q*Planet::Radius,KenogamiSurvey::BankRight(q,w.Forward()),0.};
        if(!(Mounted()?RestoreParking(site):AwaitRider(site)))Fail("Municipal launch");
    }
    WorldPoint RoadOrigin()const{return origin;}
    uint32_t RoadRoot()const{return root;}
    uint32_t RoadLamp()const{return Invalid;}
    bool ParkedPart(uint32_t id,WorldPoint& anchor,XMMATRIX& world)const{
        if(id>=parked.size())return false;
        if(!parked[id]&&(nodes[id].parent==Invalid||!parked[nodes[id].parent]))return false;
        const auto low=RelativeTo(origin,anchor);
        world=world*XMMatrixTranslation(-low.x,-low.y,-low.z)*XMMatrixTranspose(Orientation())*Axes(parkRight,surface.body.Up(home),parkForward);
        anchor=depot;return true;
    }
    // The wheel is hand-steered. Only unclaimed axes of the left stick
    // control the orbit. The right stick always belongs to the hydraulics.
    XMFLOAT2 OrbitInput(FrameInput& f)const{
        const auto& a=StandardVrActions();
        if(d.flipped||d.seat!=0.||f.Down(a.gravity,0)||f.Down(a.vehicleRearBrake,1))return {};
        auto stick=f.Vector(a.move);
        if(d.box)stick.y=0.f;
        return stick;
    }
    bool OnTunnelRoad()const{return region&&region->key.layer==BridgeTrial::Layer::Tunnel;}
    const RiderCamera& ViewAnchor()const{return camera;}
    double ViewSpeed()const{return d.speed;}
    WorldPoint WorldSeat()const{return origin+up*1.76-heading*.592;}
    XMFLOAT3 SeatPosition()const{auto p=WorldSeat();return {float(p.x),float(p.y),float(p.z)};}
    std::array<GrassWheel,4> GrassWheels()const{
        std::array<GrassWheel,4> wheels{};
        if(region&&region->key.layer==BridgeTrial::Layer::Tunnel)return wheels;
        const auto heading=TransformDirection({0,0,d.speed<0.?-1.f:1.f},Orientation());
        for(int i=0;i<4;++i){
            const auto tyre=i<2?D::frontTyre:D::rearTyre;
            const auto delta=TransformDirection({float((i%2?1.:-1.)*tyre.side),0,float(tyre.axle)},Orientation());
            const auto p=origin+WorldPoint{delta.x,delta.y,delta.z};
            XMFLOAT3 centre{float(p.x),float(p.y),float(p.z)};
            wheels[i]={centre,float(tyre.width*.5),true,heading,relocation,p-WorldPoint{centre.x,centre.y,centre.z}};
        }
        return wheels;
    }
    void Start(){}
    bool Running()const{return rider.Running();}
    bool Mounted()const{return rider.Occupied();}
    bool Seated()const{return rider.Seated();}
    void LeaveSeat(){controls.Reset();rider.StartParked();last=0;d.speed=0;}
    static constexpr bool SupportsHandLamp=false;
    bool HandLampActive()const{return false;}
    void ToggleHandLamp(){}
    void UpdateHandLamp(const PoseActionState&,FXMMATRIX){}
    void AdjustLight(SceneLight&)const{}
    void AppendPilotLamps(RenderScene&)const{}
    void IdleInteraction(const FrameInput& f){
        const auto& a=StandardVrActions();
        rider.Update(f.focused,false,f.Analog(a.grab,0),f.Analog(a.grab,1),false,f.targetDisplayTime);
        last=0;
    }
    TrackingMapping Mapping(){
        return {this,nullptr,[](void* ptr,TrackingEvent e){
            auto& self=*static_cast<MunicipalSession*>(ptr);self.last=0;self.controls.Reset();self.camera.ResetTracking(e);
        }};
    }
    void Tick(FrameInput& f,const Pose* raw,XMFLOAT4X4& out,const XMFLOAT4X4* walking){
        const auto& a=StandardVrActions();
        const bool active=f.focused&&raw;
        const auto event=rider.Update(active,walking!=nullptr,f.Analog(a.grab,0),f.Analog(a.grab,1),f.Down(a.shuttle,1),f.targetDisplayTime);
        if(event==VehicleInteraction::Event::Board&&raw)camera.Anchor(*raw);
        camera.UpdateAnchor(raw,false);
        const double dt=active&&last?std::clamp(double(f.targetDisplayTime-last)*1.e-9,0.,.08):0.;
        last=active?f.targetDisplayTime:0;
        if(event==VehicleInteraction::Event::Leave){d.speed=0.;rider.StartParked();}
        if(active&&Running()&&Seated()){
            const auto l=f.Vector(a.move),r=f.Vector(a.turn);
            const bool change=event==VehicleInteraction::Event::Feature;
            const bool tools=f.Pressed(a.gravity,0),cab=f.Pressed(a.vehicleRearBrake,1);
            const bool driving=!d.flipped&&d.seat==0.;
            if(driving){
                const auto hand=[&](uint32_t id){
                    const auto& pose=f.PoseState(a.handPose,id);
                    if(!pose.tracked)return MunicipalControls::Hand{};
                    const auto p=TransformPoint(pose.pose.p,camera.Local(0.f,0.f));
                    return MunicipalControls::Hand{p.x,p.y,p.z,f.Analog(a.grab,id),true};
                };
                const bool chord=f.Down(a.gravity,0)||f.Down(a.vehicleRearBrake,1);
                controls.Update(hand(0),hand(1),chord?0.:l.x,(chord||d.box)?0.:l.y,dt);
            }else controls.Reset();
            // Button combinations and the rear arm still read the raw stick.
            Simulate({driving&&!tools&&!cab?controls.steering:double(l.x),l.y,r.x,r.y,
                f.Analog(a.secondary,1),f.Analog(a.primary,0),change,tools,cab},dt);
        }else controls.Reset();
        const auto local=Mounted()?camera.Local(0,0)*XMMatrixTranslation(0,2.27f,0)*Seat():camera.Local(1.58f,0)*XMMatrixTranslation(-1.58f,0,-.54f);
        View(f,local,out);
        if(raw)f.head=FromMatrix(Matrix(*raw)*XMLoadFloat4x4(&out));
        f.trackingRevision=camera.Revision();
    }
    static constexpr EngineModel SoundModel=EngineModel::Turbo3900;
    EngineTelemetry EngineSound()const{
        const float load=float(std::clamp(std::max(d.pressure,(d.rpm-800.)/1400.),0.,1.));
        return {float(d.rpm),load,load,.77f};
    }
    BigRedTelemetry Telemetry()const{
        return {float(d.rpm),d.speed<-.04?0:d.speed>.04?2:1,Running(),float(d.speed),float(d.pitch),0,0,false,Seated(),false,float(d.front.volume/.89),d.blade};
    }
};
}

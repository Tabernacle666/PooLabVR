#pragma once
#include "MunicipalDynamics.h"
#include "G27Cab.h"
#include "VehicleFourTraxSession.h"

namespace OASIS::VehicleLab {
// MunicipalDynamics uses metres (right, forward, up). The GLB hierarchy uses
// (right, up, -forward). Model::Append mirrors to the native left-handed basis.
class MunicipalSession {
    using D=MunicipalDynamics;
    using P=D::Point;
    D d;
    G27::Controls rig;
    unsigned pilot[6]{};
    bool lit{},high{};
    bool Indicator(int i)const{
        return i<3?d.lock[i]:i==3?d.wiper:i==4?lit:d.vent;
    }
    void CabControls(){
        const int click=rig.Select(6);
        rig.Differentials(d.lock,click);
        if(rig.Edge(G27::Wiper)||click==3)d.wiper=!d.wiper;
        if(rig.Edge(G27::Lights)||click==4){lit=!lit;high=false;}
        if(rig.Edge(G27::Beam)){high=!high;lit=true;}
        if(click==5)d.vent=!d.vent;
    }
    std::vector<SceneNode> nodes;
    std::unordered_map<std::string_view,uint32_t> names;
    std::vector<bool> parked;
    std::array<std::array<uint32_t,10>,9> lines{};
    uint32_t root{},frontFill{},rearFill{},firstMaterial{};
    using Mix=Matter::SoilHistory;
    static constexpr Mix palette[]{
        {},{.forgivingMudFraction=1.},{.grassFraction=1.},{.mossFraction=1.},
        {.sandFraction=1.},{.gravelFraction=1.},{.dryEarthFraction=1.},
        {.snowFraction=1.},{.waterFraction=1.}
    };
    PlanetSurface surface{};
    WorldPoint origin{},depot{},home{},homeForward{},homeRight{},homeUp{};
    EarthSoilAdmission::Key homeKey{};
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
    XMMATRIX Basis(bool garage=false)const{
        auto v=[](WorldPoint p){return XMVectorSet(float(p.x),float(p.y),float(p.z),0.f);};
        if(region&&!garage)return XMMATRIX(v(region->east),v(region->up),v(region->north),XMVectorSet(0,0,0,1));
        return XMMATRIX(v(homeRight),v(homeUp),v(homeForward),XMVectorSet(0,0,0,1));
    }
    XMMATRIX Orientation()const{
        return XMMatrixRotationRollPitchYaw(float(-d.pitch),float(d.yaw),float(d.roll))*Basis();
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
        const auto b=d.blade?P{0,2.65,.42}:d.B();
        Place("Bucket",b,d.tilt,0,d.blade);
        const double frontFraction=d.front.volume/.89;
        Place("FrontFill",b.Arm(0,-.2985*(1.-frontFraction),d.tilt),d.tilt,0,d.blade,frontFraction);
        Place("Plow",d.blade?d.B():P{0,2.65,.41},0,d.plowYaw,!d.blade);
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
    void Simulate(MunicipalCommand command,double dt){
        if(!region&&ActivePlanetSoil){
            region=ActivePlanetSoil->Acquire(origin);
            if(region){
                const auto pos=region->Local(origin);
                d.x=d.depotX=pos.x;d.z=d.depotZ=pos.y;
                d.yaw=d.depotYaw=std::atan2(EarthGeo::Dot(homeForward,region->east),EarthGeo::Dot(homeForward,region->north));
                homeKey=region->key;d.height=region->soil.Height(pos);
            }
        }
        if(!region)return;
        d.Buttons(command);
        const auto count=std::max(1,int(std::ceil(dt*120.)));
        for(int i=0;i<count;++i){
            d.Step(*region,command,dt/count,ActivePlanetSoil);
            const Matter::Tangent2 pos{d.x,d.z};
            if(!region->Owns(pos)){
                const auto at=region->Position(pos,d.height);
                const auto next=ActivePlanetSoil->Acquire(at);
                if(!next){
                    const auto p=region->Local(origin);d.x=p.x;d.z=p.y;d.speed=0.;break;
                }
                const auto h=region->east*std::sin(d.yaw)+region->north*std::cos(d.yaw);
                const auto p=next->Local(at);
                d.x=p.x;d.z=p.y;
                d.yaw=std::atan2(EarthGeo::Dot(h,next->east),EarthGeo::Dot(h,next->north));
                for(auto& tyre:d.wheels)tyre.contacts.clear();
                region=next;d.atDepot=region->key==homeKey;
            }
        }
        origin=region->Position({d.x,d.z},d.height);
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
    {
        const auto it=std::find(scene.nodeNames.begin(),scene.nodeNames.end(),"MH_ROOT");
        if(it==scene.nodeNames.end())Fail("Missing municipal GLB root");
        root=uint32_t(it-scene.nodeNames.begin());
        const auto amber=G27::Material(scene,true);
        for(int i=0;i<6;++i){
            pilot[i]=G27::Part(scene,root,amber,{.024f,.004f,.025f});
            scene.nodes[pilot[i]].pose.p={.641f,1.635f,.14f+.13f*i};
        }
        nodes=scene.nodes;parked.resize(nodes.size());
        for(uint32_t i=0;i<scene.nodeNames.size();++i)names.emplace(scene.nodeNames[i],i);

        frontFill=Id("FrontFill_mesh");rearFill=Id("RearFill_mesh");
        firstMaterial=uint32_t(scene.materials.size());
        for(const auto& mix:palette){
            const auto rgb=Matter::MatterColor(mix);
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
        const auto target=Matter::MatterColor(load.mix);
        float best=4.f;
        for(unsigned i=0;i<std::size(palette);++i){
            const auto rgb=Matter::MatterColor(palette[i]);
            float error=0;
            for(int j=0;j<3;++j)error+=(rgb[j]-target[j])*(rgb[j]-target[j]);
            if(error<best){best=error;fallback=firstMaterial+i;}
        }
        return fallback;
    }
    void WheelView(bool& exterior)const{rig.View(exterior,d.speed,false);}
    bool VisiblePart(uint32_t id)const{
        if(id<pilot[0]||id>pilot[5])return true;
        const int i=int(id-pilot[0]);
        return Seated()&&(Indicator(i)||(rig.highlight>0.&&i==rig.selection&&rig.blink<.46));
    }
    void AppendWorldLights(RenderScene& scene,const std::vector<XMFLOAT4X4>&)const{
        if(!Running())return;
        const auto rot=Orientation();
        auto at=[&](XMFLOAT3 local){
            const auto q=TransformDirection(local,rot);
            return XMFLOAT3{float(origin.x+q.x),float(origin.y+q.y),float(origin.z+q.z)};
        };
        for(unsigned i=0;i<2;++i){
            const float x=i?.57f:-.57f;
            if(lit){
                SceneLight lamp{};ConfigureRoadHeadlamp(lamp);
                lamp.id=0x640070f0u+i;lamp.flags=1u;
                lamp.position=at({x,2.861f,.48f});
                lamp.direction=TransformDirection(high?XMFLOAT3{0,-.08f,.9968f}:XMFLOAT3{0,-.28f,.96f},rot);
                if(high){lamp.power=1100.f;lamp.radius=68.f;}
                scene.lights.push_back(lamp);
            }
            if(rig.Flash(i?1:-1)){
                G27::Signal(scene,at({x,2.86f,.50f}),TransformDirection({0,0,1},rot));
                G27::Signal(scene,at({x,2.86f,-1.58f}),TransformDirection({0,0,-1},rot));
            }
        }
        scene.lightCount=uint32_t(scene.lights.size());
    }
    void BindSurface(Planet body,double half){surface={body,half};}
    void PlaceAt(const Canada::Layby& site){
        const auto where=surface.body.center+site.Stand();
        home=surface.RadialContact(where).value_or(where);
        homeUp=surface.body.Up(home);
        homeRight=Canada::Across(homeUp,site.side);
        homeForward=Canada::Across(homeRight,homeUp);
        const auto tools=home+homeRight*5.;
        depot=surface.RadialContact(tools).value_or(tools);
        Relocate(0,0,0);
    }
    void Relocate(float,float,float){
        if(homeUp.Length()==0.)return;
        if(region&&ActivePlanetSoil&&(d.pads[0].volume>0.||d.pads[1].volume>0.))
            d.Shoes(*ActivePlanetSoil,*region,false);
        const auto front=d.front,rear=d.rear;
        rig.Reset();lit=high=false;
        d=D{};d.front=front;d.rear=rear;
        origin=home;region.reset();last=0;Animate();
    }
    WorldPoint RoadOrigin()const{return origin;}
    uint32_t RoadRoot()const{return root;}
    uint32_t RoadLamp()const{return Invalid;}
    bool ParkedPart(uint32_t id,WorldPoint& anchor,XMMATRIX& world)const{
        if(!parked[id]&&(nodes[id].parent==Invalid||!parked[nodes[id].parent]))return false;
        const auto low=RelativeTo(origin,anchor);
        world=world*XMMatrixTranslation(-low.x,-low.y,-low.z)*XMMatrixTranspose(Orientation())*Basis(true);
        anchor=depot;return true;
    }
    WorldPoint WorldSeat()const{
        const auto p=TransformDirection({0,1.76f,-.592f},Orientation());
        return origin+WorldPoint{p.x,p.y,p.z};
    }
    XMFLOAT3 SeatPosition()const{auto p=WorldSeat();return {float(p.x),float(p.y),float(p.z)};}
    std::array<GrassWheel,4> GrassWheels()const{
        std::array<GrassWheel,4> wheels{};
        const auto heading=TransformDirection({0,0,d.speed<0.?-1.f:1.f},Orientation());
        for(int i=0;i<4;++i){
            const auto tyre=i<2?D::frontTyre:D::rearTyre;
            const auto delta=TransformDirection({float((i%2?1.:-1.)*tyre.side),0,float(tyre.axle)},Orientation());
            const auto p=origin+WorldPoint{delta.x,delta.y,delta.z};
            XMFLOAT3 centre{float(p.x),float(p.y),float(p.z)};
            wheels[i]={centre,float(tyre.width*.5),true,heading,0,p-WorldPoint{centre.x,centre.y,centre.z}};
        }
        return wheels;
    }
    void Start(){}
    bool Running()const{return rider.Running();}
    bool Mounted()const{return rider.Occupied();}
    bool Seated()const{return rider.Seated();}
    std::array<double,3> TyreWork()const{
        if(!Running()||!region||d.speed==0.)return {};
        return {d.speed,d.tyreBrake,d.tyreSlip};
    }
    void LeaveSeat(){rig.Reset();rider.ResetSeat();last=0;d.speed=0;}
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
            auto& self=*static_cast<MunicipalSession*>(ptr);self.last=0;self.camera.ResetTracking(e);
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
        if(event==VehicleInteraction::Event::Leave)d.speed=0;
        if(!active||!Seated())rig.Reset();
        else{
            rig.Update(G27::Read(),dt,d.speed,1,6);
            if(rig.startStop&&event!=VehicleInteraction::Event::Start){rider.ToggleIgnition();d.speed=0.;}
            CabControls();
            for(int i=0;i<6;++i)
                nodes[pilot[i]].scale.x=rig.highlight>0.&&i==rig.selection?.044f:.024f;
        }
        if(active&&Running()){
            const auto l=f.Vector(a.move),r=f.Vector(a.turn);
            MunicipalCommand command{l.x,l.y,r.x,r.y,f.Analog(a.secondary,1),f.Analog(a.primary,0),
                event==VehicleInteraction::Event::Feature,f.Pressed(a.gravity,0),f.Pressed(a.vehicleRearBrake,1)};
            // Keep both sticks for digging, cab shortcuts and tool coupling.
            if(rig.driving&&!d.flipped&&d.seat==0.&&!command.cab&&!command.coupler){
                if(!rig.input.pad){
                    command.lx=rig.Steering();
                    command.serviceBrake=rig.input.brake;
                    const double gas=command.serviceBrake>.05?0.:rig.input.gas*rig.Engage(dt);
                    command.forward=rig.manual&&rig.gear<=0?0.:gas;
                    command.reverse=rig.manual&&rig.gear<0?gas:0.;
                }else if(command.forward<.05&&command.reverse<.05&&std::abs(l.x)<.2){
                    command.lx=rig.input.steer;command.forward=rig.input.gas;command.reverse=rig.input.brake;
                }
            }
            Simulate(command,dt);
        }
        const auto local=Mounted()?camera.Local(2.27f,0)*Seat():camera.Local(1.58f,0)*XMMatrixTranslation(-1.58f,0,-.54f);
        View(f,local,out);
        if(raw)f.head=FromMatrix(Matrix(*raw)*XMLoadFloat4x4(&out));
        f.trackingRevision=camera.Revision();
    }
    static constexpr EngineModel SoundModel=EngineModel::Turbo3900;
    EngineTelemetry EngineSound()const{
        const float load=float(std::clamp(std::max(d.pressure,(d.rpm-800.)/1400.),0.,1.));
        EngineTelemetry t{float(d.rpm),load,load,.77f};
        t.toolLoad=float(d.pressure);t.stoneSerial=d.strike;return t;
    }
    BigRedTelemetry Telemetry()const{
        return {float(d.rpm),d.speed<-.04?0:d.speed>.04?2:1,Running(),float(d.speed),float(d.pitch),0,0,false,Seated(),false};
    }
};
}

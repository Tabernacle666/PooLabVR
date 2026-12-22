#pragma once
#include "FSeries94Rig.h"
#include "VehicleEngineDsp.h"
#include "VehicleTireDsp.h"
#include "VehicleInteraction.h"
#include "VehicleStreetContact.h"
#include "VehicleLampOptics.h"
#include "VrInputMapping.h"
#include <string>
#include <string_view>
#include <unordered_map>

namespace OASIS::VehicleLab {

// Opt-in vehicle workshop. The GLB and rig use the same live-node convention
// as the other vehicles. All motion is referenced to the original bind pose.
class FSeriesSession {
    const std::vector<SceneNode>& bind_;
    std::vector<SceneNode> poses_;
    std::unordered_map<std::string_view,uint32_t> ids_;
    struct Lens { RenderObject part; uint32_t lit; std::string slot; };
    std::vector<Lens> optics_;
    FSeries94::Motion state_;
    FSeries94::Panel panel_{};
    int turn_{};
    bool flash_{},high_{};
    FSeries94::Layout layout_{};
    VehicleInteraction rider_;
    VehicleStreetContact contact_{};
    XMFLOAT4 bounds_;
    const void* context_;
    std::optional<float>(*height_)(const void*,XMFLOAT3);
    XMFLOAT3 origin_{};
    float heading_{};
    uint32_t root_{};
    int64_t last_{};
    uint64_t revision_{};
    bool anchored_{},lit_{},rangeReady_{},bus_{},wheelReady_{};
    double handAngle_{},steering_{};
    double entry_{},stopArm_{},driverWindow_{};
    bool entryTarget_{},stopTarget_{};
    int side_{};
    std::array<double,2> service_{};
    double lastHood_{-1.};
    uint32_t node(std::string_view name)const{
        auto it=ids_.find(name);
        if(it==ids_.end())Fail("PATCH-026 missing rig node");
        return it->second;
    }
    void rotate(std::string_view name,double angle,XMFLOAT3 axis={1,0,0}){
        XMStoreFloat4(&poses_[node(name)].pose.q,XMQuaternionRotationAxis(XMLoadFloat3(&axis),float(angle)));
    }
    void shift(std::string_view name,double x,double y,double z){
        const auto i=node(name);
        poses_[i].pose.p=Add(bind_[i].pose.p,{float(x),float(y),float(z)});
    }
    XMMATRIX world()const{
        return contact_.Rotation(float(state_.yaw))*XMMatrixTranslation(float(state_.x),contact_.height,float(state_.z));
    }
    void nose(){
        if(lastHood_==state_.hood)return;
        lastHood_=state_.hood;
        rotate("TILT_FRONT",-state_.hood*FSeries94::tiltMax);
        const auto path=FSeries94::restraint(state_.hood);
        for(int i=0;i<32;++i){
            const auto a=path[i],b=path[i+1];
            const auto tilt=XMQuaternionRotationAxis(XMVectorSet(1.f,0.f,0.f,0.f),float(-std::atan2(b.y-a.y,b.z-a.z)));
            const auto twist=XMQuaternionRotationAxis(XMVectorSet(0.f,1.f,0.f,0.f),float((i%2)*FSeries94::pi*.5));
            for(int j=0;j<2;++j){
                std::string n="CHECK_L_00";
                n[6]=j?'R':'L';n[8]=char('0'+i/10);n[9]=char('0'+i%10);
                auto& pose=poses_[node(n)].pose;
                pose.p={j?.605f:-.605f,float((a.z+b.z)*.5),float(-(a.y+b.y)*.5)};
                XMStoreFloat4(&pose.q,XMQuaternionMultiply(twist,tilt));
            }
        }
    }
    void door(int i){
        const auto& d=state_.doors[i];
        const double s=i?1.:-1.;
        const std::string k=i?"R":"L";
        rotate("DOOR_"+k,s*d.open*67.*FSeries94::pi/180.,{0,1,0});
        rotate("CRANK_"+k,s*d.window*6.*FSeries94::pi);
        rotate("GLASS_"+k,-s*.138*d.window,{0,0,1});
        shift("GLASS_"+k,-s*.009*d.window,-.558*d.window,0.);
        shift("DOOR_BASE_"+k,s*.252*d.detached(),.064*d.detached(),0.);
        for(int j=0;j<4;++j){
            auto n="DOOR_FIX_"+k+(j<2?"_0_":"_1_")+(j%2?"U":"D");
            const double f=std::clamp(d.screw[j],0.,1.);
            const double travel=.032*std::min(f*1.2,1.);
            rotate(n,s*2.*FSeries94::pi*travel/.001653);
            shift(n,s*(travel+.018*std::max(f*6.-5.,0.)),0.,0.);
        }
    }
    void apply(){
        const auto& m=state_;
        const double c=std::cos(m.yaw),s=std::sin(m.yaw);
        const auto ground=FSeries94::support(layout_,[&](double side,double fore){
            const XMFLOAT3 p{float(m.x+c*side+s*fore),bounds_.z,float(m.z-s*side+c*fore)};
            return height_?double(height_(context_,p).value_or(bounds_.z)):double(bounds_.z);
        });
        contact_={float(ground.height),float(ground.pitch),float(ground.roll)};
        auto& base=poses_[root_].pose;
        base.p={float(m.x),contact_.height,float(-m.z)};base.q=contact_.GltfRotation(float(m.yaw));
        const XMFLOAT3 up{0,1,0},forward{0,0,-1};
        constexpr const char* axle[]={"AXLE_F","AXLE_A","AXLE_B"};
        constexpr const char* roll[]={"ROLL_FL","ROLL_FR","ROLL_AL","ROLL_AR","ROLL_BL","ROLL_BR"};
        for(int i=0;i<layout_.axles;++i){
            shift(axle[i],0.,ground.rise[i],0.);
            rotate(axle[i],ground.bank[i],{0,0,1});
            for(int j=2*i;j<2*i+2;++j)rotate(roll[j],m.spin[j]);
        }
        for(int i=0;i<2;++i){
            rotate(i?"KNUCKLE_FR":"KNUCKLE_FL",-m.frontAngle(layout_,i),up);
            if(layout_.axles==3)rotate(i?"WALKING_BEAM_R":"WALKING_BEAM_L",ground.equaliser[i]);
            if(!bus_)door(i);
        }
        if(bus_){
            rotate("BUS_ENTRY_LEAF_1",entry_*82.*FSeries94::pi/180.,up);
            rotate("BUS_ENTRY_LEAF_2",-entry_*82.*FSeries94::pi/180.,up);
            rotate("BUS_STOP_ARM",-stopArm_*FSeries94::pi/2.,up);
            shift("BUS_DRIVER_WINDOW",0.,0.,-driverWindow_*.385);
        }
        rotate("STEERING",-m.steer*21.,{0,.49f,.8717f});
        rotate("BRAKE",.24*m.brake);rotate("THROTTLE",.24*m.pedal);
        shift("RANGE_INDEX",.024*m.range,0,0);
        rotate("RANGE",m.range*.22);
        const auto dial=[&](const char* n,double value,double span){
            rotate(n,(2.*std::clamp(value,0.,1.)-1.)*span*FSeries94::pi/180.,forward);
        };
        dial("NEEDLE_SPEED",std::abs(m.speed)*3.6/140.,126.);
        dial("NEEDLE_RPM",m.rpm/3500.,126.);
        dial("NEEDLE_FUEL",panel_.fuel,101.);
        dial("NEEDLE_TEMP",panel_.temperature,101.);
        dial("NEEDLE_OIL",panel_.oilPsi/80.,101.);
        dial("NEEDLE_AIR",panel_.airPsi/150.,101.);
        rotate("STALK",turn_*.18,forward);
        shift("LIGHTS",0.,0.,lit_?.021:0.);
        nose();
    }
    static XMFLOAT3 emission(std::string_view name){
        if(name=="BUS_warning"||name=="BUS_stop_upper"||name=="BUS_stop_lower")return {3.f,.025f,.01f};
        if(name=="BUS_amber")return {3.4f,.56f,.01f};
        if(name=="headGlass")return {3.5f,3.f,2.f};
        if(name=="high")return {.12f,.42f,3.f};
        if(name=="pilotL"||name=="pilotR")return {.1f,2.1f,.35f};
        if(name=="signalL"||name=="signalR"||name.substr(0,3)=="aux")return {3.4f,.56f,.01f};
        if(name=="alarmOil"||name=="alarmAir")return {3.f,.04f,.02f};
        if(name=="marker")return {3.4f,.56f,.01f};
        if(name=="tail"||name=="stopL"||name=="stopR")return {3.f,.035f,.015f};
        if(name=="reverse")return {3.f,2.8f,2.1f};
        if(name=="legend")return {.53f,1.65f,.72f};
        if(name=="pointer")return {2.f,.15f,.01f};
        return {};
    }
    void prepare(SceneData& scene){
        std::unordered_map<uint32_t,uint32_t> variants;
        std::erase_if(scene.objects,[&](const RenderObject& obj){
            const std::string key=scene.materialNames.at(obj.material);
            const auto rgb=emission(key);
            if(rgb.x==0)return false;
            if(!variants.count(obj.material)){
                auto on=scene.materials.at(obj.material);
                on.emissionMetallic={rgb.x,rgb.y,rgb.z,0.f};on.emissive=Invalid;
                variants.emplace(obj.material,uint32_t(scene.materials.size()));
                scene.materials.push_back(on);scene.materialNames.push_back("FSeries powered "+key);
            }
            optics_.push_back({obj,variants.at(obj.material),key});
            return true;
        });
    }
    void controls(FrameInput& in,double dt,VehicleInteraction::Event e){
        const auto& a=StandardVrActions();
        const auto left=in.Vector(a.move),right=in.Vector(a.turn);
        auto& m=state_;
        if(in.Pressed(a.gravity,0))lit_=!lit_;
        const bool parked=std::abs(m.speed)<.04&&m.range==0;
        if(parked&&e==VehicleInteraction::Event::Feature){
            if(bus_){
                if(in.Analog(a.primary,0)>.6f){
                    if(in.Analog(a.secondary,1)>.6f)hoodTarget_=!hoodTarget_;
                    else entryTarget_=!entryTarget_;
                }else stopTarget_=!stopTarget_;
            }else hoodTarget_=!hoodTarget_;
        }
        m.hood=FSeries94::approach(m.hood,hoodTarget_?1.:0.,dt*.6);
        const bool service=parked&&in.Analog(a.primary,0)>.6f;
        const auto dead=[](float v){return std::abs(v)>.22f?double(v):0.;};
        if(in.Pressed(a.vehicleRearBrake,1))high_=!high_;
        turn_=(!service&&std::abs(right.x)>.65f)?(right.x>0?1:-1):0;
        flash_=(in.targetDisplayTime/360000000)%2==0;
        if(service&&!bus_){
            rangeReady_=false;
            if(std::abs(right.x)>.7f)side_=right.x>0?1:0;
            auto& d=m.doors[side_];
            d.window=std::clamp(d.window-dt*dead(left.y)*.52,0.,1.);
            if(service_[side_]==0.)d.open=std::clamp(d.open+dt*dead(left.x),0.,1.);
            if(d.open>.92){
                auto& pos=service_[side_];
                pos=std::clamp(pos+dt*dead(right.y)*.8,0.,5.);
                for(int i=0;i<4;++i)d.screw[i]=std::clamp(pos-i,0.,1.);
                d.lift=std::max(0.,pos-4.);
            }
        }else if(std::abs(left.y)<.22f)rangeReady_=true;
        else if(rangeReady_&&std::abs(left.y)>.7f&&std::abs(m.speed)<.15&&m.hood==0.&&service_[0]==0.&&service_[1]==0.){
            if(!bus_||(!entryTarget_&&!stopTarget_&&entry_<=.001&&stopArm_<=.001))m.range=std::clamp(m.range+(left.y>0?1:-1),-1,1);
            rangeReady_=false;
        }
        double brake=std::max(double(in.Analog(a.secondary,1)),-dead(right.y));
        double wheel=dead(left.x),gas=dead(right.y);
        if(bus_){
            const auto l=in.PoseState(a.handPose,0),r=in.PoseState(a.handPose,1);
            const auto hands=TransformDirection(Sub(r.pose.p,l.pose.p),XMMatrixRotationY(-heading_));
            const bool valid=l.tracked&&r.tracked&&std::hypot(hands.x,hands.y)>.12f;
            if(valid){
                const double angle=std::atan2(double(-hands.y),double(hands.x));
                if(wheelReady_)steering_=std::clamp(steering_+std::remainder(angle-handAngle_,2.*FSeries94::pi)*3.,-9.73,9.73);
                else if(std::abs(right.y)<.22)wheelReady_=true;
                handAngle_=angle;
            }else{wheelReady_=false;gas=0.;brake=std::max(brake,.45);}
            wheel=steering_/9.73;
            if(service){driverWindow_=std::clamp(driverWindow_+dt*dead(left.y)*.52,0.,1.);rangeReady_=false;}
            if(!parked){entryTarget_=false;stopTarget_=false;}
            entry_=FSeries94::approach(entry_,entryTarget_?1.:0.,dt*.85);
            stopArm_=FSeries94::approach(stopArm_,stopTarget_?1.:0.,dt*1.4);
            if(entryTarget_||stopTarget_||entry_>.001||stopArm_>.001){gas=0.;brake=1.;}
        }
        m.step(layout_,dt,service?0.:wheel,service?0.:gas,service?1.:brake,rider_.Running(),bus_);
        const double edge=std::max(0.,double(bounds_.w)-layout_.tail-1.);
        m.x=std::clamp(m.x,bounds_.x-edge,bounds_.x+edge);
        m.z=std::clamp(m.z,bounds_.y-edge,bounds_.y+edge);
    }
    bool hoodTarget_{};
    bool frame(FrameInput& in,const Pose* raw,XMFLOAT4X4& out,bool nearSeat){
        const auto& a=StandardVrActions();
        const bool active=raw&&in.focused;
        const bool was=Mounted();
        const auto e=rider_.Update(active,nearSeat,in.Analog(a.grab,0),in.Analog(a.grab,1),in.Down(a.shuttle,1),in.targetDisplayTime);
        if(!Mounted()){
            if(was){
                if(raw&&riderExited(e))XMStoreFloat4x4(&out,XMMatrixTranslation(-raw->p.x,-raw->p.y,-raw->p.z)*
                    XMMatrixRotationY(-heading_)*XMMatrixTranslation(-2.35f,1.55f,-1.41f)*world());
                park();
            }
            return false;
        }
        if(!active){last_=0;return false;}
        if(!anchored_||in.Pressed(a.recenter)){
            origin_=raw->p;
            const auto dir=TransformDirection({0,0,1},Matrix(*raw));
            heading_=std::atan2(dir.x,dir.z);
            anchored_=true;++revision_;
        }
        const auto dt=last_?std::clamp(double(in.targetDisplayTime-last_)*1.e-9,0.,.1):0.;
        last_=in.targetDisplayTime;
        if(Seated())controls(in,dt,e);
        apply();
        const auto seat=XMMatrixTranslation(-origin_.x,-origin_.y,-origin_.z)*XMMatrixRotationY(-heading_)*
            XMMatrixTranslation(-.50f,1.955f,-1.413f)*world();
        XMStoreFloat4x4(&out,seat);
        in.head=FromMatrix(Matrix(*raw)*seat);in.trackingRevision=revision_;
        return false;
    }
    static bool riderExited(VehicleInteraction::Event e){return e==VehicleInteraction::Event::Leave;}
    void park(){
        state_.powertrain.reset();state_.range=0;state_.speed=state_.rpm=state_.pedal=state_.busRpm=state_.combustionLoad=0.;state_.brake=1.;
        last_=0;turn_=0;anchored_=rangeReady_=wheelReady_=false;steering_=0.;apply();
    }
public:
    FSeriesSession(SceneData& scene,XMFLOAT4 bounds,bool,const void* ctx,
             std::optional<float>(*height)(const void*,XMFLOAT3))
        :bind_(scene.nodes),poses_(scene.nodes),bounds_(bounds),context_(ctx),height_(height){
        if(scene.nodeNames.size()!=bind_.size())Fail("FSeries requires a live rig");
        for(uint32_t i=0;i<scene.nodeNames.size();++i)ids_.emplace(scene.nodeNames[i],i);
        using V=FSeries94::Variant;
        const V id=ids_.count("FORD_FT154")?V::FT154:ids_.count("FORD_F256")?V::F256:V::F190;
        root_=node(id==V::FT154?"FORD_FT154":id==V::F256?"FORD_F256":"FORD_F190");
        bus_=ids_.count("BUS_BODY_ROOT")!=0;
        if(bus_){node("BUS_ENTRY_LEAF_1");node("BUS_ENTRY_LEAF_2");node("BUS_STOP_ARM");node("BUS_DRIVER_WINDOW");}
        layout_=FSeries94::geometry(id);
        prepare(scene);scene.liveNodePoses=&poses_;
    }
    void SetPanel(const FSeries94::Panel& panel){
        panel_=panel;
        for(unsigned i=0;i<8;++i){
            // Stow the physical cover inside the dash, clear of the lens.
            shift("BLANK_0"+std::to_string(i),0.,0.,(panel.installed&(1u<<i))?-.042:0.);
        }
        apply();
    }
    static constexpr bool SupportsHandLamp=false;
    void Relocate(float x,float z){state_.x=x;state_.z=z;apply();}
    void Start(){}
    static constexpr EngineModel SoundModel=EngineModel::FordDiesel66;
    bool Running()const{return rider_.Running();}
    EngineTelemetry EngineSound()const{
        EngineTelemetry t{float(state_.rpm),float(state_.pedal),float(state_.combustionLoad),1.f};
        if(bus_){
            const auto& b=state_.powertrain;
            t.fuelFlowGps=float(b.fuelGps);t.airFlowGps=float(b.airGps);
            t.turboRpm=float(b.turboRpm);t.boostPa=float(b.boostPa);
            t.exhaustTemperatureK=float(b.exhaustK);t.turbineRpm=float(b.turbineRpm);
            t.converterTorqueNm=float(b.pumpTorqueNm);t.transmissionTorqueNm=float(b.turbineTorqueNm);
            t.gear=b.coupled?(state_.range<0?-1:b.gear):0;
            t.shifting=b.shiftRemaining>0.;
        }
        return t;
    }
    template<class Surface> TireTelemetry TireSound(const Pose* listener,Surface surface)const{
        TireTelemetry t{};t.enabled=Running()&&listener;
        if(!t.enabled)return t;
        const auto right=Sub(TransformPoint({1.f,0.f,0.f},Matrix(*listener)),listener->p);
        // Front wheels and the left/right dual rear contact groups. The bus
        // uses highway tread, not the agricultural Big Red lug signature.
        const float speed=float(state_.speed);
        for(unsigned i=0;i<4;++i){
            const float side=(i%2?1.f:-1.f)*(i<2?1.01727f:.907f);
            const auto at=TransformPoint({side,0.f,i<2?0.f:-float(layout_.wb)},world());
            const auto h=height_?height_(context_,at):std::optional<float>{};
            if(!h)continue;
            const auto delta=Sub(XMFLOAT3{at.x,*h+float(layout_.radius),at.z},listener->p);
            const float distance=std::max(.2f,Length(delta));
            const double curvature=std::tan(state_.steer)/layout_.wb;
            const double rolling=speed*(1.-side*curvature)/(i<2?std::cos(state_.frontAngle(layout_,i%2)):1.);
            auto& w=t.wheels[i];
            w={float(rolling),float(rolling/(2.*FSeries94::pi*layout_.radius)),
                std::clamp(Dot(delta,right)/distance,-1.f,1.f),1.f/(1.f+.32f*distance),surface(at),true};
            w.gain=i<2?1.f:1.35f;w.sing=.25f;w.singSpeed=65.f;
        }
        return t;
    }
    bool Mounted()const{return rider_.Occupied();}
    bool Seated()const{return rider_.Seated();}
    void LeaveSeat(){rider_.ResetSeat();park();}
    XMFLOAT3 SeatPosition()const{return TransformPoint({-.50f,1.955f,-1.413f},world());}
    void Tick(FrameInput& in,const Pose* raw,XMFLOAT4X4& out,const XMFLOAT4X4* walking){frame(in,raw,out,walking!=nullptr);}
    void IdleInteraction(const FrameInput& in){
        const auto& a=StandardVrActions();
        rider_.Update(in.focused,false,in.Analog(a.grab,0),in.Analog(a.grab,1),false,in.targetDisplayTime);
        last_=0;
    }
    TrackingMapping Mapping(){
        return {this,[](void* p,FrameInput& in,const Pose* raw,bool,XMFLOAT4X4& m){
            return static_cast<FSeriesSession*>(p)->frame(in,raw,m,false);
        },[](void* p,TrackingEvent event){
            auto& v=*static_cast<FSeriesSession*>(p);v.last_=0;
            if(event!=TrackingEvent::ReferenceSpaceRebased)v.anchored_=false;
        }};
    }
    void EnableNightTestLighting(){lit_=true;}
    bool HandLampActive()const{return false;}
    void ToggleHandLamp(){}
    void UpdateHandLamp(const PoseActionState&,FXMMATRIX){}
    void AdjustLight(SceneLight&)const{}
    void AppendPilotLamps(RenderScene& render)const{
        for(const auto& o:optics_){
            const auto& key=o.slot;
            bool on=lit_;
            if(key=="BUS_warning"||key=="BUS_stop_upper"||key=="BUS_stop_lower")on=bus_&&stopArm_>.01&&(key=="BUS_stop_lower"?!flash_:flash_);
            else if(key=="BUS_amber")on=bus_&&stopTarget_&&stopArm_<.01&&flash_;
            else if(key=="reverse")on=state_.range<0;
            else if(key=="high")on=lit_&&high_;
            else if(key=="alarmAir")on=panel_.warnAir;
            else if(key=="alarmOil")on=panel_.warnOil;
            else if(key=="stopL"||key=="stopR")
                on=turn_==(key.back()=='L'?-1:1)?flash_:(state_.brake>.05&&rider_.Running());
            else if(key=="pilotL"||key=="signalL")on=turn_<0&&flash_;
            else if(key=="pilotR"||key=="signalR")on=turn_>0&&flash_;
            else if(key.starts_with("aux"))on=panel_.active(unsigned(key.back()-'0'));
            auto part=o.part;if(on)part.material=o.lit;
            render.objects.push_back(part);
        }
    }
    void AppendWorldLights(RenderScene& render,const std::vector<XMFLOAT4X4>& transforms)const{
        if(!lit_)return;
        const auto mirror=XMMatrixScaling(1,1,-1);
        for(int i=0;i<2;++i){
            const auto m=mirror*XMLoadFloat4x4(&transforms[node(i?"HEADLIGHT_R":"HEADLIGHT_L")])*mirror;
            SceneLight light{};ConfigureRoadHeadlamp(light);light.id=0x640020f0u+uint32_t(i);light.flags=1u;
            if(high_){light.radius=58.f;light.power*=2.2f;light.innerCos=.98f;}
            light.position=TransformPoint({0,0,.06f},m);
            light.direction=Unit(TransformDirection({0,high_?-.012f:-.06f,1},m));
            render.lights.push_back(light);
        }
        render.lightCount=uint32_t(render.lights.size());
    }
};
} // namespace OASIS::VehicleLab

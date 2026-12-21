#pragma once
#include "MarineContact.h"
#include "VrInputMapping.h"
#include "WorldRegistry.h"
#include "marine/Reef.h"
#include "marine/Wrecks.h"
#include "marine/Upload.h"
#include "marine/Wayfinding.h"
#include "marine/ContactMesh.h"

namespace OASIS {
// A session-owned producer of regular OASIS objects. No swapchain, private
// terrain, camera, event loop or graphics resources belong to this producer.
class MarineLife {
    using P=WorldPoint;
    using Chart=MarineSurvey::Chart;
    static XMFLOAT3 F(P v){return {float(v.x),float(v.y),float(v.z)};}
    static P D(XMFLOAT3 v){return {v.x,v.y,v.z};}
    static double dot(P a,P b){return EarthGeo::Dot(a,b);}
    static P unit(P a){return a*(1./std::max(1.e-10,a.Length()));}
    static P cross(P a,P b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
    static XMMATRIX basis(P x,P y,P z){
        return XMMatrixSet(float(x.x),float(x.y),float(x.z),0,float(y.x),float(y.y),float(y.z),0,
                           float(z.x),float(z.y),float(z.z),0,0,0,0,1);
    }
    struct Station {
        P bottom,right,up,forward;
        P point(P q)const{return bottom+right*q.x+up*q.y+forward*q.z;}
        XMMATRIX axes()const{return basis(right,up,forward);}
    };
    PlanetSurface surface_;
    Station station_[4]{};
    struct Grip {P a,b;double radius;};
    std::vector<Grip> grips_;
    Pelagic::ContactMesh hull_[4];
    std::optional<P> surfacePoint(P p,double reach)const{
        for(int k=1;k<4;k++){
            const auto& s=station_[k];
            const auto r=p-s.bottom;
            if(dot(r,r)>22.*22.)continue;
            if(auto hit=hull_[k].contact({dot(r,s.right),dot(r,s.up),dot(r,s.forward)},reach))return s.point(*hit);
        }
        return {};
    }
    enum class Life {Still,Marker,Reef,Whale,Shark,Tuna,Octopus,Bell,Frond,Crab,Loose};
    struct Part {WorldObject object;uint64_t id{};uint32_t detailed{},distant{};};
    struct Animal {
        int site;Life kind;P centre;size_t begin,end;uint32_t node;
        std::vector<Pelagic::Joint> skeleton;
        int loose=-1;
        P flee{};
        double lastPose=-100.;
    };
    std::vector<SceneNode>& poses_;
    std::vector<Animal> fauna_;
    std::vector<Part> parts_;
    std::vector<WorldRegistry::Change> changes_;
    struct Loose {P p,v;double radius,buoyancy;int held=-1;bool buried=false;};
    std::vector<Loose> loose_;
    struct Hand {P last{},point{},anchor{};bool tracked{},closed{};int hold=-1;float buzz{};};
    Hand hands_[2]{};
    struct Ripple {P point,velocity;double when=-100.;};
    Ripple ripple_[2]{},cloud_[12]{};
    unsigned cohort_{};double lastSand_=-100.;
    double clock_{},previousTime_{};
    P velocity_{};
    std::optional<P> whale_;
    bool swimming_{};
    P exitFrom_{},exitSide_{};
    double exitTime_=1.;
    size_t polypStart_{},polypEnd_{},particles_{};
    bool budsVisible_{};
    size_t lampStart_{};
    struct Splash {P point{};double when=-100.,strength{};};
    Splash rings_[2][2]{};
    struct Palm {P point{};double last=-100.;int slot{};};
    Palm palms_[2]{};
    using Form=Pelagic::Form;
    using Paint=Pelagic::Finish;
    void make(SceneData& scene){
        Pelagic::Upload upload(scene);
        auto place=[&](int site,P point,Life kind,auto recipe,double r=0.,double lift=0.,bool buried=false){
            Form f;recipe(f);
            const auto& st=station_[site];
            if(kind==Life::Still)hull_[site].insert(f,point);
            const auto binding=upload.skin(f);
            Form distant(false);
            if(kind==Life::Whale)Pelagic::humpback(distant);
            Animal animal{site,kind,point,parts_.size(),0,binding.node,std::move(f.skeleton)};
            if(kind==Life::Loose){
                animal.loose=int(loose_.size());
                loose_.push_back({st.point(point),{},r,lift,-1,buried});
            }
            for(auto g:f.anchors)grips_.push_back({st.point(point+g.a),st.point(point+g.b),g.r});
            for(auto& [m,source]:f.surfaces){
                Part part{};auto& o=part.object;
                part.detailed=upload.mesh(source,binding);
                part.distant=kind==Life::Whale?upload.mesh(distant.surfaces.at(m),binding):part.detailed;
                o.mesh=part.distant;o.material=upload.paint(m);
                o.origin=st.point(point);o.tileLayer=73;
                o.current=FromMatrix(st.axes());o.previous=o.current;
                if(binding.boneCount)o.flags|=DeformedObject;
                const auto bounds=scene.meshes.ranges[part.detailed].bounds;
                o.boundRadius=float(P{bounds.x,bounds.y,bounds.z}.Length()+bounds.w)*1.23f;
                parts_.push_back(part);
            }
            animal.end=parts_.size();fauna_.push_back(std::move(animal));
            if(!f.buds.empty()){
                polypStart_=parts_.size();
                for(int variant=0;variant<3;variant++){
                    Form bud;Pelagic::polyp(bud,variant);
                    for(auto& [m,source]:bud.surfaces){
                        const auto mesh=upload.mesh(source,{}),paint=upload.paint(m);
                        for(auto& b:f.buds)if(b.form==variant){
                            const P x=Pelagic::lateral(b.axis);
                            Part part{};auto& o=part.object;
                            o.mesh=mesh;o.material=paint;o.tileLayer=74;
                            o.origin=st.point(point+b.p);
                            o.scale=F(P{1,1,1}*b.size);o.boundRadius=1.7f;o.enabled=false;
                            o.current=FromMatrix(basis(x,b.axis,cross(x,b.axis))*st.axes());
                            o.previous=o.current;parts_.push_back(part);
                        }
                    }
                }
                polypEnd_=parts_.size();
            }
        };
        place(1,{1.05,0,1.15},Life::Still,Pelagic::coral);
        place(1,{-1.09,0,.95},Life::Frond,[](Form& f){Pelagic::kelp(f,1.58,false);});
        place(1,{-.24,-.132,.42},Life::Loose,Pelagic::shell,.026,-1.7,true);
        place(1,{.27,.02,.38},Life::Loose,[](Form& f){Pelagic::relic(f,false);},.081,-2.8);
        place(1,{-.69,.11,.29},Life::Loose,Pelagic::stone,.142,-4.4);
        place(1,{.72,.88,1.27},Life::Loose,[](Form& f){Pelagic::relic(f,true);},.129,1.34);
        place(1,{-.14,.91,1.52},Life::Reef,[](Form& f){Pelagic::swimmer(f,Pelagic::Fish::Reef);});
        place(1,{-.38,-.02,.17},Life::Crab,[](Form& f){Pelagic::crab(f,false);});
        place(2,{1.,-.08,1.64},Life::Still,Pelagic::trawler);
        place(2,{-.38,.014,1.43},Life::Octopus,Pelagic::octopus);
        place(2,{1.06,1.74,2.4},Life::Bell,Pelagic::jelly);
        place(2,{0,5.48,8.2},Life::Whale,Pelagic::humpback);
        place(2,{-3.8,2.22,4.55},Life::Shark,[](Form& f){Pelagic::swimmer(f,Pelagic::Fish::Shark);});
        place(2,{1.,3.27,5.2},Life::Tuna,[](Form& f){Pelagic::swimmer(f,Pelagic::Fish::Tuna);});
        place(3,{0,-.02,0},Life::Still,Pelagic::aircraft);
        place(3,{.16,.18,5.86},Life::Frond,[](Form& f){Pelagic::kelp(f,4.96,true);});
        place(3,{.34,.014,1.37},Life::Crab,[](Form& f){Pelagic::crab(f,true);});
        for(int i=1;i<=3;i++){
            const double depth=-surface_.body.Altitude(station_[i].bottom);
            place(i,{i==1?3.6:i==2?-6.:7.,depth,0.},Life::Marker,
                  [&](Form& f){Pelagic::marker(f,i,depth);});
        }
        lampStart_=parts_.size();
        place(1,{},Life::Marker,Pelagic::diveLight);
        for(size_t i=lampStart_;i<parts_.size();i++){
            parts_[i].object.enabled=false;
            parts_[i].object.flags|=NoShadow;
        }
        particles_=parts_.size();
        Form grains;grains.pod(Paint::Silt,{},{.51,.32,.61},{},8);
        auto mesh=upload.mesh(grains.surfaces.at(Paint::Silt),{});
        auto paint=upload.paint(Paint::Silt);
        for(int i=0;i<168;i++){
            Part p{};auto& o=p.object;
            o.tileLayer=75;o.mesh=mesh;o.material=paint;o.origin=station_[1].bottom;
            o.flags=NoShadow|NoRayTracing;o.enabled=false;o.scale={.003f,.003f,.003f};
            parts_.push_back(p);
        }
        poses_.insert(poses_.end(),scene.nodes.begin()+poses_.size(),scene.nodes.end());
        scene.liveNodePoses=&poses_;
    }

    P Floor(P p)const{
        if(ActivePlanetSoil)if(auto floor=ActivePlanetSoil->Floor(p))return *floor;
        if(auto hit=surface_.RadialContact(p))return *hit;
        return surface_.Warp(surface_.body.Surface(p));
    }
    void release(Hand& h){
        if(h.hold>=0)loose_[h.hold].held=-1;
        h.hold=-1;
    }
    void grab(Hand& h,int side){
        double best=.31;
        for(int i=0;i<int(loose_.size());i++){
            auto& o=loose_[i];double d=(o.p-h.point).Length()-o.radius;
            if(!o.buried&&o.held<0&&d<best){h.hold=i;best=d;}
        }
        if(h.hold>=0)loose_[h.hold].held=side;
        else if(const auto contact=surfacePoint(h.point,.23)){
            h.hold=-2;h.anchor=*contact;
        }else for(const auto& g:grips_){
            P q=MarineContact::Nearest(h.point,g.a,g.b);
            double d=(h.point-q).Length()-g.radius;
            if(d<best){best=d;h.hold=-2;h.anchor=q+unit(h.point-q)*g.radius;}
        }
        if(h.hold!=-1)h.buzz=.58f;
    }
    void sift(Hand& h,double dt){
        if(!ActivePlanetSoil)return;
        auto* region=ActivePlanetSoil->Admit(h.point);
        if(!region)return;
        const auto uv=region->Local(h.point);
        if(!region->Owns(uv))return;
        const auto base=region->Position(uv,region->soil.Height(uv));
        if((h.point-base).Length()>.26)return;
        h.point=base+region->up*.028;
        if(MarineContact::Rake(region->patch,region->patch.Key(uv),dt)>.0001&&clock_-lastSand_>.12){
            h.buzz=.26f;lastSand_=clock_;cloud_[cohort_++%12]={h.point,region->up,clock_};
            ActivePlanetSoil->Ring(*region,uv,.22);
        }
    }
    void bearing(SolarPassage& rig,const Pose& raw,int n){
        auto forward=TransformDirection({0,0,1},Matrix(raw));
        const auto& st=station_[n];
        auto axes=XMMatrixRotationY(-std::atan2(forward.x,forward.z))*st.axes();
        rig.SetTrackingToFrame(axes,raw);
    }
    P wake(P p)const{
        P response{};
        for(const auto& w:ripple_){
            const double age=clock_-w.when;
            if(age>=2.)continue;
            const P d=p-w.point;
            const double f=std::max(0.,1.-std::abs(d.Length()-age*1.45)/.61)*(1.-age*.5);
            response=response+(unit(d)*.44+w.velocity)*f;
        }
        return MarineContact::Limit(response,1.);
    }
public:
    MarineLife(SceneData& scene,WorldRegistry& world,const Planet& body,std::vector<SceneNode>& poses)
        :surface_{body,TerritorialCatalog::Side*.5,ReceptionResidentRadius},poses_(poses){
        for(int i=0;i<4;i++){
            auto& st=station_[i];
            const auto& chart=MarineSurvey::Site();
            P q=body.center+chart.Radial(0,MarineSurvey::Stops[i]);
            st.up=body.Up(q);st.right=chart.east;st.forward=cross(st.right,st.up);
            st.bottom=Floor(q);
        }
        make(scene);
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3,Invalid);
        std::vector<WorldObject> objects;
        for(auto& part:parts_)objects.push_back(part.object);
        const auto ids=world.CreateBatch(objects);
        for(size_t i=0;i<ids.size();++i)parts_[i].id=ids[i];
    }
    bool Swimming()const{return swimming_;}
    std::optional<P> WhalePosition()const{return whale_;}
    std::array<float,2> HandWash()const{
        std::array<float,2> out{};
        for(int i=0;i<2;i++)if(swimming_&&hands_[i].tracked){
            const auto& w=ripple_[i];
            out[i]=float(w.velocity.Length()*std::exp(-6.*(clock_-w.when)));
        }
        return out;
    }
    void Reset(){
        for(auto& h:hands_){release(h);h={};}
        for(auto& w:ripple_)w={};
        velocity_={};swimming_=false;exitTime_=1.;
    }
    bool Exiting()const{return exitTime_<1.;}
    void BeginExit(SolarPassage& rig,P head){
        Reset();
        const P up=surface_.body.Up(head);
        rig.FollowUp(F(up));
        exitFrom_=head;
        exitSide_=unit(D(TransformDirection({1,0,0},rig.RigRotation())));
        exitTime_=0.;swimming_=true;
        rig.SetWorldHead(head);
    }
    bool Control(FrameInput& in,const Pose& raw,const Pose& previous,SolarPassage& rig,
                 XMFLOAT4X4& tracking,double elapsed,bool continuous,bool start=false,bool freeRight=true){
        const auto& a=StandardVrActions();
        const auto& body=surface_.body;
        if(start){
            Reset();bearing(rig,raw,0);
            rig.SetWorldHead(Floor(station_[0].bottom)+station_[0].up*1.65);
            return true;
        }
        P head=rig.WorldHead();
        const auto* site=MarineSurvey::Find(head-body.center);
        if(!site){Reset();return false;}
        if(!swimming_&&body.Altitude(head)>.35)return false;
        const P up=body.Up(head);
        const double dt=continuous?std::clamp(elapsed,0.,.05):0.;
        if(Exiting()){
            exitTime_=std::min(1.,exitTime_+dt/.72);
            const auto vertical=body.Up(exitFrom_);
            head=MarineContact::ExitArc(exitFrom_,exitSide_,vertical,body.Altitude(exitFrom_),exitTime_);
            head=head+vertical*std::max(0.,body.Altitude(Floor(head))+.33-body.Altitude(head));
            rig.SetWorldHead(head);rig.Publish(raw,in,tracking);
            return true;
        }
        const double bottom=body.Altitude(Floor(head));
        if(!swimming_&&bottom> -1.49)return false;
        if(swimming_&&bottom>-.12){
            Reset();rig.SetWorldHead(head+up*(bottom+1.65-body.Altitude(head)));
            rig.Publish(raw,in,tracking);return true;
        }
        swimming_=true;
        if(!continuous){velocity_={};for(auto& h:hands_){release(h);h={};}}
        if(in.Pressed(a.recenter,0)){
            bearing(rig,raw,0);rig.SetWorldHead(head);velocity_={};
        }
        const auto turn=in.Vector(a.turn),move=in.Vector(a.move);
        rig.RebaseHeading(float(dt)*1.35f*turn.x);
        const auto view=rig.RigRotation();
        const auto gaze=Matrix(raw)*view;
        const P forward=D(TransformDirection({0,0,1},gaze));
        const P right=D(TransformDirection({1,0,0},gaze));
        P pull{};int pinned=0;
        if(continuous)head=head+D(TransformDirection(Sub(raw.p,previous.p),view));
        for(int i=0;i<2;i++){
            auto& h=hands_[i];const auto& state=in.PoseState(a.handPose,i);
            const bool closed=in.Analog(a.grab,i)>(h.closed?.12f:.45f);
            if(!state.tracked){release(h);h.tracked=false;h.closed=false;h.buzz=0;continue;}
            const P current=D(state.pose.p);
            P delta=D(TransformDirection(F(current-h.last),view));
            if(!h.tracked||delta.Length()>.22||dt<=0.)delta={};
            h.last=current;h.tracked=true;
            const P speed=delta*(1./std::max(.001,dt));
            const bool scoop=(!i||freeRight)&&in.Down(i?a.secondary:a.primary,i);
            h.point=head+D(TransformDirection(Sub(state.pose.p,raw.p),view));
            if(scoop)h.point=h.point-up*.31;
            if(closed&&!h.closed&&(!i||freeRight))grab(h,i);
            if(!closed||(i&&!freeRight))release(h);
            h.closed=closed;
            if(h.hold==-2){
                pull=pull-delta*2.5;++pinned;
                h.point=h.anchor;
            }else if(h.hold<0){
                if(scoop&&dt>0)sift(h,dt);
            }
            if(speed.Length()>.13&&clock_-ripple_[i].when>.072&&h.hold!=-2)
                ripple_[i]={h.point,MarineContact::Limit(speed,.75),clock_};
        }
        const auto q=site->Local(head-body.center);
        const double wave=MarineSurvey::Wave(q.x,q.z,std::fmod(in.worldTime>=0.?in.worldTime:in.time,20.*std::numbers::pi));
        const P before=head;
        if(pinned){
            head=head+pull*(1./pinned);velocity_={};
        }else{
            const auto target=MarineContact::FreeFlight(forward*move.y+right*move.x)+
                              up*(std::abs(turn.y)>.12f?turn.y*3.:0.);
            velocity_=velocity_+(target-velocity_)*(1.-std::exp(-(target.Length()<velocity_.Length()?23.:7.)*dt));
            head=head+velocity_*dt;
        }
        const double ceiling=.038+.34*wave;
        if(body.Altitude(head)>ceiling){
            head=head+up*(ceiling-body.Altitude(head));
            velocity_=velocity_-up*std::max(0.,dot(velocity_,up));
        }
        // Do not skip thin wreck plating on a fast approach.
        const auto travel=head-before;
        const int steps=std::max(1,int(std::ceil(travel.Length()/.125)));
        for(int i=1;i<=steps;i++){
            const auto probe=before+travel*(double(i)/steps);
            if(auto hit=surfacePoint(probe,.166)){
                const auto normal=unit(probe-*hit);
                head=*hit+normal*.166;
                velocity_=velocity_-normal*std::min(0.,dot(normal,velocity_));
                break;
            }
        }
        const double bed=body.Altitude(Floor(head));
        const double lift=bed+MarineContact::ShoreClearance(bed)-body.Altitude(head);
        if(lift>0.){head=head+up*lift;velocity_=velocity_-up*std::min(0.,dot(velocity_,up));}
        rig.SetWorldHead(head);rig.FollowUp(F(body.Up(head)));
        rig.Publish(raw,in,tracking);
        return true;
    }
    void Gloves(XRFrame& f,XR& xr){
        if(!swimming_)return;
        for(unsigned i=0;i<2;i++){
            auto& h=hands_[i];
            if(h.tracked&&f.glovePoses[i]&&(h.hold==-2||f.input.Down(i?StandardVrActions().secondary:StandardVrActions().primary,i))){
                const auto p=SplitPosition(h.point);
                f.glovePoses[i]->p={p.high.x,p.high.y,p.high.z};f.gloveLow[i]=p.low;
            }
            if(h.buzz>0){
                xr.Haptic({i,h.buzz,.043f,f.input.frameId,StandardVrActions().feedback});h.buzz=0;
            }
        }
    }
    // A single packet in chart coordinates for both eyes. Hand positions here
    // have already passed through the vehicle or pedestrian tracking transform.
    void Effects(XRFrame& frame,WorldRegistry& world,bool light,bool seated){
        auto& in=frame.input;
        const auto& a=StandardVrActions();
        const auto& body=surface_.body;
        const auto& site=MarineSurvey::Site();
        const P head=D(in.head.p)+in.headResidual;
        const double phase=std::fmod(in.worldTime>=0.?in.worldTime:in.time,20.*std::numbers::pi);
        auto& fx=frame.marineFx;
        fx={};
        const auto& aim=in.PoseState(a.aimPose,1);
        const auto& hand=in.PoseState(a.handPose,1);
        const auto position=[](const auto& pose){
            const auto lo=pose.positionLow;
            return D(pose.pose.p)+P{lo.x,lo.y,lo.z};
        };
        const bool on=light&&in.focused&&hand.tracked&&aim.tracked;
        changes_.clear();
        if(on){
            const P dir=unit(D(TransformDirection({0,0,1},Matrix(aim.pose))));
            const P grip=position(hand);
            const auto origin=site.Local(grip+dir*.17-body.center);
            fx[4]={float(origin.x),float(origin.y),float(origin.z),1.f};
            fx[5]={float(dot(dir,site.east)),float(dot(dir,site.up)),float(dot(dir,site.north)),0.f};
            for(size_t i=lampStart_;i<particles_;i++){
                auto& part=parts_[i];auto& o=part.object;
                o.previous=o.current;
                if(!o.enabled||(grip-o.origin).Length()>4.){o.origin=grip;o.previous={{},aim.pose.q};}
                o.enabled=true;o.current={F(grip-o.origin),aim.pose.q};
                changes_.push_back({part.id,o});
            }
        }else for(size_t i=lampStart_;i<particles_;i++){
            auto& part=parts_[i];
            if(part.object.enabled){part.object.enabled=false;changes_.push_back({part.id,part.object});}
        }
        if(!changes_.empty())world.ApplyBatch(changes_,{},{});
        for(unsigned i=0;i<2;i++){
            auto& palm=palms_[i];
            const auto& grip=in.PoseState(a.handPose,i);
            if(in.focused&&grip.tracked&&frame.glovePoses[i]&&
               (!i||(!light&&frame.rightTool==RightHandTool::Empty))){
                P p=position(grip);
                const auto up=body.Up(head);
                // Seated reach assistance, progressive only below the chest.
                const double extra=seated?.38*MarineContact::Smooth((dot(head-p,up)-.32)/.34):0.;
                if(extra>0.){
                    const auto split=SplitPosition(p-up*extra);
                    frame.glovePoses[i]->p={split.high.x,split.high.y,split.high.z};
                    frame.gloveLow[i]=split.low;
                }
                p=p-up*(extra+.085);
                const auto q=site.Local(p-body.center);
                const double dt=clock_-palm.last;
                const double speed=dt>0&&dt<.12?(p-palm.point).Length()/dt:0.;
                if(std::abs(q.y-MarineSurvey::Wave(q.x,q.z,phase))<.125&&speed>.075&&
                   clock_-rings_[i][palm.slot].when>.29){
                    palm.slot^=1;
                    rings_[i][palm.slot]={q,clock_,std::clamp(speed*.82,.23,1.)};
                }
                palm.point=p;palm.last=clock_;
            }else palm.last=-100.;
            for(unsigned j=0;j<2;j++){
                const auto& r=rings_[i][j];
                const auto age=clock_-r.when;
                if(age<1.5)fx[2*i+j]={float(r.point.x),float(r.point.z),float(age),float(r.strength)};
            }
        }
    }
    void Tick(WorldRegistry& world,const FrameInput& in,double focal,double pixels){
        const double now=in.worldTime>=0.?in.worldTime:in.time;
        const double dt=std::clamp(now-previousTime_,0.,.05);
        previousTime_=now;
        const P eye=D(in.head.p)+in.headResidual;
        if(dt==0)return;
        clock_+=dt;
        const auto& body=surface_.body;
        changes_.clear();whale_.reset();
        for(auto& item:loose_){
            if(item.held>=0){
                const auto next=hands_[item.held].point;
                item.v=MarineContact::Limit((next-item.p)*(1./dt),2.8);
                item.p=next;continue;
            }
            if((item.p-eye).Length()>40)continue;
            auto bed=Floor(item.p);
            if(item.buried){
                if(body.Altitude(bed)>body.Altitude(item.p)+.012)continue;
                item.buried=false;
            }
            const P up=body.Up(item.p);
            const bool wet=body.Altitude(item.p)<0.;
            item.v=(item.v+up*((wet?item.buoyancy:-9.81)*dt))*std::exp(-dt*(wet?2.8:.12));
            item.p=item.p+item.v*dt;
            const double gap=dot(item.p-bed,up)-item.radius;
            if(gap<0){item.p=item.p-up*gap;item.v=(item.v-up*dot(item.v,up))*.72;}
        }
        const double t=clock_;
        const auto reefRange=(eye-station_[1].point({1.05,.79,1.15})).Length();
        const bool showBuds=Mg2Refine(.017,std::max(.001,reefRange-1.32),focal,pixels*(budsVisible_?.91:1.));
        if(showBuds!=budsVisible_){
            budsVisible_=showBuds;
            for(size_t i=polypStart_;i<polypEnd_;i++){
                auto& part=parts_[i];part.object.enabled=showBuds;
                changes_.push_back({part.id,part.object});
            }
        }
        for(auto& animal:fauna_){
            if(animal.kind==Life::Still||animal.kind==Life::Marker)continue;
            const auto& st=station_[animal.site];
            const double range=(eye-st.point(animal.centre)).Length();
            if(range>72.&&animal.loose<0)continue;
            if(range>22.&&t-animal.lastPose<1./24.&&animal.loose<0)continue;
            animal.lastPose=t;
            P local=animal.centre,spin{};
            const auto toLocal=[&](P v){return P{dot(v,st.right),dot(v,st.up),dot(v,st.forward)};};
            const auto flow=toLocal(wake(st.point(local)+st.up*.51));
            double power=1.;
            switch(animal.kind){
            case Life::Whale:case Life::Shark:case Life::Tuna:case Life::Reef:{
                const bool large=animal.kind==Life::Whale,isReefFish=animal.kind==Life::Reef,shark=animal.kind==Life::Shark;
                const double u=large?9.5:isReefFish?1.03:shark?3.9:5.75;
                const double v=large?4.1:isReefFish?.51:shark?2.9:2.35;
                const double d=large?.167:isReefFish?.92:shark?.38:.65;
                double a=d*t+animal.site*2.63+(shark?1.1:0.)+.067*std::sin(d*t*3.);
                local=local+P{u*std::sin(a),(large?.71:isReefFish?.16:.34)*std::sin(2*a+.4),v*std::cos(a)};
                P separation{};
                const double safe=large?3.8:isReefFish?.92:1.67;
                auto avoid=[&](P other){
                    const P delta=st.point(local+animal.flee)-other;
                    separation=separation+unit(delta)*satResponse(delta.Length()/safe);
                };
                avoid(eye);
                for(auto& h:hands_)if(h.tracked&&swimming_)avoid(h.point);
                auto prior=animal.flee;
                animal.flee=MarineContact::Limit(prior*std::exp(-dt*.93)+toLocal(separation)*(dt*safe*1.85),safe*.91);
                animal.flee.y=std::clamp(animal.flee.y,-.24,.39);
                local=local+animal.flee;
                auto tangent=P{d*u*std::cos(a),0,-d*v*std::sin(a)}+(animal.flee-prior)*(1./dt);
                spin={-.077*std::cos(2*a+.4),std::atan2(tangent.x,tangent.z),.117*std::sin(a+.12)};
                power=std::clamp(.81+.24*std::sin(a*1.73)+animal.flee.Length()*.55,.47,1.42);
                break;}
            case Life::Bell:
                local=local+P{.39*std::sin(t*.82),.27*std::sin(t*1.43),.23*std::cos(t*.8)};break;
            case Life::Crab:
                local.x+=.24*std::sin(t*.89);break;
            default:break;
            }
            const P target=animal.loose<0?st.point(local):loose_[animal.loose].p;
            if(animal.kind==Life::Whale)whale_=target;
            const auto orientation=FromMatrix(XMMatrixRotationRollPitchYaw(float(spin.x),float(spin.y),float(spin.z))*st.axes()).q;
            for(size_t i=1;i<animal.skeleton.size();i++){
                auto& j=animal.skeleton[i];auto& node=poses_[animal.node+i];
                auto f=flow;
                if(j.drive==Pelagic::Action::Kelp||j.drive==Pelagic::Action::Arm)
                    f=toLocal(wake(target+st.right*j.pivot.x+st.up*j.pivot.y+st.forward*j.pivot.z));
                const auto angle=Pelagic::drive(j,t,power,f);
                XMStoreFloat4(&node.pose.q,XMQuaternionRotationRollPitchYaw(float(-angle.x),float(-angle.y),float(angle.z)));
                if(j.drive==Pelagic::Action::Bell){
                    float pulse=.091f*float(std::sin(2.25*t));
                    node.scale={1.f+pulse,1.f-pulse*1.3f,1.f+pulse};
                }
            }
            for(size_t i=animal.begin;i<animal.end;i++){
                auto& part=parts_[i];auto& o=part.object;
                // Use the native stereo focal/error budget for the coarse skin.
                const bool full=part.detailed!=part.distant&&Mg2Refine(.019,
                    std::max(.01,(target-eye).Length()-7.2),focal,pixels*(o.mesh==part.detailed?.9:1.));
                const auto mesh=full?part.detailed:part.distant;
                if(o.mesh==mesh&&(target-o.Position(o.current)).Length()<.0002&&
                    animal.kind!=Life::Shark&&animal.kind!=Life::Whale&&animal.kind!=Life::Tuna&&animal.kind!=Life::Reef)continue;
                o.previous=o.current;o.current.p=F(target-o.origin);o.current.q=orientation;o.mesh=mesh;
                changes_.push_back({part.id,o});
            }
        }
        // A comb of decaying cohorts, so a held palm does not reset the cloud.
        for(size_t i=particles_;i<parts_.size();i++){
            auto& part=parts_[i];auto& o=part.object;
            const auto seed=unsigned(i-particles_);
            const auto& grain=cloud_[seed%12];
            const double age=clock_-grain.when;
            if(age>1.72){
                if(!o.enabled)continue;
                o.enabled=false;
            }else{
                const P n=grain.velocity;
                const auto x=Pelagic::lateral(n),z=cross(x,n);
                const double phase=Pelagic::noise(seed+127);
                const double u=age+.34*phase;
                const double a=seed*2.39996+u*.83;
                const double r=(.087+.15*u)*std::sqrt(Pelagic::noise(seed+66));
                const P offset=x*(r*std::sin(a)+u*.054)+n*(.018+u*(.08+.19*phase)-.089*u*u)+z*(r*std::cos(a));
                if(!o.enabled||(grain.point-o.origin).Length()>1.){
                    o.origin=grain.point;o.current.p=F(offset);
                }
                o.enabled=true;o.previous=o.current;o.current.p=F(grain.point-o.origin+offset);
                float scale=float(.00018+(.0017+.003*phase)*satResponse(age/1.72));
                o.scale={scale,scale,scale};
            }
            changes_.push_back({part.id,o});
        }
        if(!changes_.empty())world.ApplyBatch(changes_,{},{});
    }
private:
    static double satResponse(double u){return 1.-Pelagic::smooth(u);}
};
}

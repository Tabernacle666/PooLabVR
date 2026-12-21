#pragma once
#include "MarineContact.h"
#include "VrInputMapping.h"
#include "WorldRegistry.h"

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
    enum class Life {Still,Frond,Fish,Tail,Arm,Bell,Whale,Crab,Silt,Loose};
    struct Part {
        WorldObject object;
        uint64_t id{};
        Life kind{};
        int station{};
        P local{};
        float phase{};
        XMFLOAT4 rotation{};
    };
    std::vector<Part> parts_;
    std::vector<WorldRegistry::Change> changes_;
    struct Loose {P p,v;double radius,buoyancy;int held=-1;bool buried=false;};
    std::vector<Loose> loose_;
    struct Hand {P last{},point{},anchor{};bool tracked{},closed{};int hold=-1;float buzz{};};
    Hand hands_[2]{};
    struct Ripple {P point,velocity;double when=-100.;};
    Ripple ripple_[2]{},silt_{};
    double clock_{},previousTime_{};
    P velocity_{},fishOffset_{};
    float pitch_{};
    bool diving_{},swimming_{},assist_=true;
    int stage_{};
    uint32_t box_{},oval_{},rod_{},shell_{},blade_{};
    uint32_t rust_,bone_,blue_,dark_,mint_,gold_,red_,leaf_,pearl_,glass_,brass_;
    // Native indexed meshlets, using the same range finalization as imported assets.
    enum class Shape {Oval,Rod,Shell,Blade};
    static uint32_t ShapeMesh(SceneData& scene,Shape shape){
        auto& m=scene.meshes;
        MeshRange r{};
        r.firstVertex=uint32_t(m.vertices.size());r.firstIndex=uint32_t(m.indices.size());
        r.firstMeshlet=uint32_t(m.meshlets.size());
        const int rings=shape==Shape::Rod?3:20,sides=shape==Shape::Shell?96:32;
        for(int j=0;j<=rings;j++)for(int i=0;i<=sides;i++){
            float u=float(i)/sides,v=float(j)/rings,phi=u*XM_2PI;
            float x=std::cos(phi),z=std::sin(phi),s=std::max(0.f,std::sin(v*XM_PI));
            XMFLOAT3 p{},n{};
            if(shape==Shape::Rod){
                float a=j==0||j==3?.0001f:.5f;
                p={x*a,j<2?-.5f:.5f,z*a};n={x,0,z};
            }else if(shape==Shape::Blade){
                float a=.02f+.48f*std::pow(s,.7f);
                p={x*a+.13f*std::sin(8*v),v-.5f,.034f*z+.21f*std::sin(5*v+z*.31f)};
                n=Unit({x*.15f,0,z});
            }else{
                float a=.5f*s;
                if(shape==Shape::Shell)a*=.92f+.08f*std::cos(phi*17);
                n={x*s,-std::cos(v*XM_PI),z*s};p={x*a,n.y*.5f,z*a};
            }
            m.vertices.push_back({p,n,{u,v}});
            if(i&&j){
                uint32_t k=uint32_t(m.vertices.size())-1,b=k-uint32_t(sides+1);
                m.indices.insert(m.indices.end(),{b-1,k-1,k,b-1,k,b});
            }
        }
        FinishRange(m,r);
        uint32_t id=uint32_t(m.ranges.size());
        m.ranges.push_back(r);m.motions.emplace_back();m.deformations.emplace_back();
        m.skin.resize(m.vertices.size());return id;
    }
    void build(SceneData& scene){
        auto paint=[&](const char* name,XMFLOAT3 rgb,float rough=.64f,float metal=0,float glow=0){
            AssetMaterial m{};m.colorRoughness={rgb.x,rgb.y,rgb.z,rough};
            m.emissionMetallic={glow*rgb.x,glow*rgb.y,glow*rgb.z,metal};m.doubleSided=1;
            auto id=uint32_t(scene.materials.size());scene.materials.push_back(m);
            scene.materialNames.emplace_back(name);return id;
        };
        rust_=paint("Marine / oxydation",{.37f,.069f,.021f},.82f,.49f);
        bone_=paint("Marine / ivoire",{.89f,.88f,.71f},.42f,.13f);
        blue_=paint("Marine / email bleu",{.022f,.147f,.62f},.29f,.38f);
        dark_=paint("Marine / basalte",{.047f,.064f,.088f});
        mint_=paint("Marine / photophores",{.045f,.82f,.69f},.32f,0,.67f);
        gold_=paint("Marine / ecailles",{.97f,.39f,.023f},.27f,.18f);
        red_=paint("Marine / corail vermillon",{.87f,.041f,.018f},.63f,0,.045f);
        leaf_=paint("Marine / laminaire",{.089f,.39f,.066f},.33f);
        pearl_=paint("Marine / nacre",{.9f,.63f,.53f},.21f,.28f);
        glass_=paint("Marine / bouteille verte",{.017f,.25f,.119f},.11f,.19f);
        brass_=paint("Marine / cuivre",{.59f,.34f,.11f},.34f,.69f);
        box_=AppendBuildingBox(scene);oval_=ShapeMesh(scene,Shape::Oval);rod_=ShapeMesh(scene,Shape::Rod);
        shell_=ShapeMesh(scene,Shape::Shell);blade_=ShapeMesh(scene,Shape::Blade);
    }
    void add(int k,uint32_t mesh,uint32_t mat,P p,P size,Life kind=Life::Still,float phase=0,P rotation={}){
        Part part{};part.station=k;part.kind=kind;part.local=p;part.phase=phase;
        auto& o=part.object;o.mesh=mesh;o.material=mat;o.origin=station_[k].point(p);
        o.tileLayer=73;o.scale=F(size);o.boundRadius=mesh==box_?.87f:mesh==blade_?1.1f:.72f;
        o.current=FromMatrix(XMMatrixRotationRollPitchYaw(float(rotation.x),float(rotation.y),float(rotation.z))*station_[k].axes());
        o.previous=o.current;part.rotation=o.current.q;parts_.push_back(part);
    }
    void rail(int k,P a,P b,double radius,uint32_t mat){
        add(k,rod_,mat,(a+b)*.5,{radius*2,(b-a).Length(),radius*2});
        auto& part=parts_.back();auto& o=part.object;
        const P y=unit(b-a),x=unit(cross(y,std::abs(y.z)>.95?P{1,0,0}:P{0,0,1}));
        o.current=FromMatrix(basis(x,y,cross(x,y))*station_[k].axes());o.previous=o.current;
        grips_.push_back({station_[k].point(a),station_[k].point(b),radius});
    }
    void coral(P a,P direction,double r,int depth,double seed){
        P b=a+direction;rail(1,a,b,r,red_);
        if(!depth){add(1,oval_,pearl_,b,{.053,.081,.052});return;}
        for(int i=-1;i<=1;i++){
            double f=seed+i*2.39;
            P d=unit(direction+P{.43*i+.075*std::sin(f),.12,.22*std::cos(f)})*(direction.Length()*.77);
            coral(b,d,r*.67,depth-1,f*2.13);
        }
    }
    void object(uint32_t mesh,uint32_t material,P p,P scale,double radius,double lift,bool buried=false){
        add(1,mesh,material,p,scale,Life::Loose,float(loose_.size()));
        loose_.push_back({parts_.back().object.origin,{},radius,lift,-1,buried});
    }
    void reef(){
        coral({1.25,-.23,1.1},{0,.56,0},.139,4,1.8);
        for(int i=0;i<28;i++){
            const double a=i*2.39,h=.87+.66*std::sin(i*7.71);
            add(1,blade_,leaf_,{-1.16+.32*std::cos(a),h*.5-.16,.65+.37*std::sin(a)},
                {.105,h,.17},Life::Frond,float(a));
        }
        object(shell_,pearl_,{-.24,-.118,.42},{.153,.046,.14},.025,-1.8,true);
        object(rod_,rust_,{.27,.022,.38},{.135,.18,.135},.09,-2.8);
        object(oval_,dark_,{-.66,.095,.35},{.31,.26,.34},.14,-4.4);
        object(rod_,glass_,{.61,.8,1.45},{.08,.28,.08},.13,1.4);
        add(1,oval_,gold_,{0,.88,1.85},{.14,.26,.47},Life::Fish);
        for(double z:{-.1,.09})add(1,oval_,bone_,{0,.88,1.85+z},{.148,.25,.052},Life::Fish);
        for(double side:{-.054,.054})add(1,oval_,dark_,{side,.91,2.0},{.029,.029,.029},Life::Fish);
        add(1,blade_,gold_,{0,.88,1.555},{.17,.249,.16},Life::Tail);
        add(1,oval_,rust_,{-.41,.025,.17},{.17,.087,.13},Life::Crab);
        for(int i=0;i<8;i++)add(1,oval_,red_,{i%2?-.504:-.316,.012,.11+.038*(i/2)},
            {.092,.019,.022},Life::Crab,float(i));
        for(int i=0;i<36;i++)add(1,oval_,bone_,{0,-.6,0},{.01,.009,.012},Life::Silt,float(i));
    }
    void wreck(){
        add(2,box_,rust_,{.55,.13,5.7},{4.4,.39,6.8});
        for(double x:{-1.64,2.74}){
            rail(2,{x,1.73,2.3},{x,1.73,9.1},.053,brass_);
            for(int i=0;i<7;i++){
                rail(2,{x,.31,2.35+i},{x,1.73,2.35+i},.038,rust_);
                if(i!=2)add(2,box_,rust_,{x,.69,2.8+i},{.14,.93,.96});
            }
        }
        for(double x:{-.69,1.79})for(double z:{4.7,7.1})rail(2,{x,.21,z},{x,2.86,z},.085,bone_);
        rail(2,{.6,2.8,6},{1.31,6.4,6},.077,rust_);
        add(2,box_,bone_,{.55,2.84,5.9},{2.95,.15,2.81});
        add(2,oval_,red_,{-.32,.65,1.44},{.48,.63,.43});
        for(double x:{-.42,-.22})add(2,oval_,gold_,{x,.72,1.25},{.104,.087,.069});
        for(int i=0;i<8;i++)for(int j=0;j<9;j++)
            add(2,oval_,j%2?rust_:red_,{-.32,.6,1.44},{.16-j*.012,.16-j*.012,.196},Life::Arm,float(i*10+j));
        add(2,oval_,mint_,{1.25,1.63,2.11},{.56,.25,.56},Life::Bell);
        for(int i=0;i<9;i++)add(2,blade_,mint_,{1.25+.16*std::sin(i*2.39),1.24,2.11+.16*std::cos(i*2.39)},
            {.017,.73,.01},Life::Bell,float(i+1));
        add(2,oval_,dark_,{0,5.3,11},{2.6,2.38,11.9},Life::Whale);
        add(2,oval_,bone_,{0,4.69,11.9},{2.37,1.26,8.8},Life::Whale);
        for(double side:{-1.,1.}){
            add(2,oval_,dark_,{side*1.49,5.21,5.38},{3.55,.21,1.66},Life::Whale,1,{0,side*.34,0});
            add(2,oval_,dark_,{side*2.15,4.53,12},{3.64,.31,1},Life::Whale,0,{0,-side*.47,side*-.31});
        }
    }
    void aircraft(){
        for(int i=0;i<4;i++)for(int j=0;j<16;j++){
            auto ring=[&](double a){return P{std::cos(a),1.04+.91*std::sin(a),4.26+i*1.2};};
            rail(3,ring(j*XM_PI/8.),ring((j+1)*XM_PI/8.),.044,bone_);
        }
        add(3,oval_,bone_,{0,1,3.91},{2.09,1.81,2.55});
        add(3,oval_,blue_,{0,.79,3.79},{2.17,1.09,2.56});
        add(3,box_,blue_,{0,.39,6},{1.79,.36,3.96});
        add(3,box_,bone_,{0,1.92,6.77},{1.05,.084,2.32});
        for(double side:{-1.,1.}){
            add(3,box_,bone_,{side*3.37,.72,5.72},{5.47,.265,2.21},Life::Still,0,{0,-side*.12,0});
            add(3,box_,blue_,{side*5.75,.72,6},{.77,.29,2.25},Life::Still,0,{0,-side*.12,0});
            add(3,box_,blue_,{side*.93,.88,6},{.11,.62,3.88});
            P hub{side*2.31,1.05,3.72};
            add(3,oval_,blue_,hub+P{0,0,.91},{1.19,1.19,2.17});
            for(int i=0;i<3;i++){
                double a=i*XM_2PI/3+.24;
                P v{std::sin(a),std::cos(a),-.17};
                rail(3,hub,hub+v*1.31,.094,dark_);
                rail(3,hub+v*1.31,hub+v*1.45,.094,gold_);
            }
            add(3,oval_,bone_,hub,{.46,.46,.59});
        }
        add(3,oval_,bone_,{0,1.12,8.55},{1.71,1.61,5.49});
        add(3,box_,blue_,{0,1.25,10.65},{4.61,.15,1.21});
        add(3,box_,blue_,{0,1.96,10.65},{.14,2.09,1.18});
        for(int i=0;i<17;i++)add(3,blade_,mint_,{.46*std::sin(i*2.39),2,4.72+.59*std::cos(i*2.39)},
            {.105,3.8+std::sin(i*2.77),.11},Life::Frond,float(i));
        for(int j=0;j<9;j++)add(3,shell_,pearl_,{.31+.036*j,.059+.04*std::sin(j*.4),1.49},
            {.068,.084,.116},Life::Crab,float(j));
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
        else for(const auto& g:grips_){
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
        if(MarineContact::Rake(region->patch,region->patch.Key(uv),dt)>.0001&&clock_-silt_.when>.12){
            h.buzz=.26f;silt_={h.point,region->up,clock_};
            ActivePlanetSoil->Ring(*region,uv,.22);
        }
    }
    void bearing(SolarPassage& rig,const Pose& raw,int n){
        auto forward=TransformDirection({0,0,1},Matrix(raw));
        const auto& st=station_[n];
        auto axes=XMMatrixRotationY(-std::atan2(forward.x,forward.z))*st.axes();
        rig.SetTrackingToFrame(axes,raw);
    }
    void arrive(SolarPassage& rig,const Pose& raw,int n){
        stage_=std::clamp(n,0,3);
        Reset();
        bearing(rig,raw,stage_);
        const auto& st=station_[stage_];
        const double clearance=stage_==0?1.65:stage_==1?.69:1.55;
        rig.SetWorldHead(Floor(st.bottom)+st.up*clearance);
        diving_=swimming_=stage_!=0;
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
    MarineLife(SceneData& scene,WorldRegistry& world,const Planet& body)
        :surface_{body,TerritorialCatalog::Side*.5,ReceptionResidentRadius}{
        for(int i=0;i<4;i++){
            auto& st=station_[i];
            const auto& chart=MarineSurvey::Site(i==3);
            P q=body.center+chart.Radial(0,i==0?-24.:i==1?10.:i==2?1100.:0.);
            st.up=body.Up(q);st.right=chart.east;st.forward=cross(st.right,st.up);
            st.bottom=Floor(q);
        }
        silt_.point=station_[1].bottom;
        build(scene);reef();wreck();aircraft();
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3,Invalid);
        std::vector<WorldObject> objects;
        for(auto& part:parts_)objects.push_back(part.object);
        const auto ids=world.CreateBatch(objects);
        for(size_t i=0;i<ids.size();++i)parts_[i].id=ids[i];
    }
    bool Swimming()const{return swimming_;}
    void Reset(){
        for(auto& h:hands_){release(h);h={};}
        velocity_={};diving_=swimming_=false;pitch_=0;
    }
    bool Control(FrameInput& in,const Pose& raw,const Pose& previous,SolarPassage& rig,
                 XMFLOAT4X4& tracking,double elapsed,bool continuous,bool start=false){
        const auto& a=StandardVrActions();
        const auto& body=surface_.body;
        P head=rig.WorldHead();
        const auto* site=MarineSurvey::Find(head-body.center);
        if(!site&&!start){Reset();stage_=0;return false;}
        const bool next=in.Pressed(a.vehicleRearBrake,1),back=in.Pressed(a.shuttle,1);
        if(start||next||back){
            arrive(rig,raw,start?0:stage_+(next?1:-1));
            in.State(a.equipRightTool).pressed[1]=false;
            in.State(a.shuttle).pressed[1]=false;
            in.State(a.vehicleRearBrake).pressed[1]=false;
            rig.Publish(raw,in,tracking);
            return true;
        }
        if(body.Altitude(head)>.35&&!swimming_)return false;
        const P up=body.Up(head);
        const double bottom=body.Altitude(Floor(head));
        if(bottom>(swimming_?-1.28:-1.49)){
            if(swimming_){
                const auto was=head;
                Reset();stage_=0;rig.SetWorldHead(was+up*(bottom+1.65-body.Altitude(was)));
                rig.Publish(raw,in,tracking);return true;
            }
            return false;
        }
        swimming_=true;
        if(!site->hadal&&stage_==0)stage_=1;
        const double dt=continuous?std::clamp(elapsed,0.,.05):0.;
        if(!continuous){velocity_={};for(auto& h:hands_){release(h);h={};}}

        if(in.Pressed(a.gravity,0))assist_=!assist_;
        if(in.Pressed(a.recenter,0)){
            bearing(rig,raw,stage_);rig.SetWorldHead(head);pitch_=0;velocity_={};
        }
        const auto direction=TransformDirection({0,0,1},Matrix(raw));
        float heading=std::atan2(direction.x,direction.z);
        auto turn=in.Vector(a.turn),move=in.Vector(a.move);
        rig.RebaseHeading(float(dt)*1.35f*turn.x);
        const auto view=rig.ViewRotation(pitch_,heading);
        const auto horizontal=[&](P p){return unit(p-up*dot(p,up));};
        auto forward=horizontal(D(TransformDirection(direction,rig.RigRotation())));
        const auto right=cross(up,forward);
        const double clearance=body.Altitude(head)-bottom;
        P thrust{},pull{};int pinned=0;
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
            const bool scoop=in.Down(i?a.secondary:a.primary,i);
            h.point=head+D(TransformDirection(Sub(state.pose.p,raw.p),view));
            if(scoop)h.point=h.point-up*.31;
            if(closed&&!h.closed)grab(h,i);
            if(!closed)release(h);
            h.closed=closed;
            if(h.hold==-2){
                pull=pull-delta*TreeClimbing::TractionGain();++pinned;
                h.point=h.anchor;
            }else if(h.hold<0){
                if(scoop&&dt>0)sift(h,dt);
                else if(body.Altitude(h.point)<.08)thrust=thrust+MarineContact::Stroke(speed,clearance);
            }
            if(speed.Length()>.13&&clock_-ripple_[i].when>.072&&h.hold!=-2)
                ripple_[i]={h.point,MarineContact::Limit(speed,.75),clock_};
        }
        const auto q=site->Local(head-body.center);
        const double wave=MarineSurvey::Wave(q.x,q.z,std::fmod(in.worldTime>=0.?in.worldTime:in.time,20.*std::numbers::pi));
        if(turn.y<-.18f||dot(thrust,up)<-.41||pinned)diving_=true;
        if(pinned){
            head=head+pull*(1./pinned);velocity_=MarineContact::Limit(pull*(1./std::max(.001,dt*pinned)),1.7);
        }else{
            velocity_=MarineContact::Limit((velocity_+thrust*dt)*std::exp(-1.48*dt),6.8);
            head=head+(velocity_+(forward*move.y+right*move.x)*1.84+up*(turn.y*2.2))*dt;
        }
        if(diving_&&body.Altitude(head)>.065&&turn.y>=0&&!pinned)diving_=false;
        if(!diving_){
            head=head+up*(.038+.34*wave-body.Altitude(head));
            velocity_=velocity_-up*dot(velocity_,up);
        }
        const double gap=body.Altitude(head)-body.Altitude(Floor(head));
        if(gap<.33){head=head+up*(.33-gap);velocity_=velocity_-up*std::min(0.,dot(velocity_,up));}
        const double speed=velocity_.Length();
        const bool follow=assist_&&diving_&&!pinned&&speed>.33;
        const double pitch=follow?-std::asin(std::clamp(dot(velocity_,up)/speed,-.98,.98))*.76:0.;
        pitch_+=float(std::clamp(pitch-pitch_,-dt*1.25,dt*1.25));
        if(follow&&std::abs(turn.x)<.1f&&std::abs(dot(velocity_,up))<speed*.86){
            double error=std::atan2(dot(velocity_,right),dot(velocity_,forward));
            rig.RebaseHeading(float(dt*std::clamp(error,-.78,.78)));
        }
        rig.SetWorldHead(head);rig.FollowUp(F(body.Up(head)));
        rig.Publish(raw,in,tracking,0,pitch_,heading);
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
        f.rightTool=RightHandTool::Empty;
    }
    void Tick(WorldRegistry& world,const FrameInput& in){
        const double now=in.worldTime>=0.?in.worldTime:in.time;
        const double dt=std::clamp(now-previousTime_,0.,.05);
        previousTime_=now;
        const P eye=D(in.head.p)+in.headResidual;
        if(dt==0)return;
        clock_+=dt;
        const auto& body=surface_.body;
        changes_.clear();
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
        const double t=std::fmod(now,120.*std::numbers::pi);
        const P fishBase{1.16*std::sin(t*.7),.13*std::sin(t*1.3),.45*std::cos(t*.7)};
        P flee{};
        for(const auto& h:hands_)if(swimming_&&h.tracked){
            const P diff=station_[1].point(P{0,.88,1.85}+fishBase+fishOffset_)-h.point;
            flee=flee+unit(diff)*std::max(0.,1.-diff.Length());
        }
        fishOffset_=MarineContact::Limit(fishOffset_*std::exp(-2.*dt)+P{dot(flee,station_[1].right),0,dot(flee,station_[1].forward)}*(dt*5),.62);
        for(auto& part:parts_){
            if(part.kind==Life::Still)continue;
            auto& o=part.object;const auto& s=station_[part.station];
            if((eye-s.bottom).Length()>64.&&part.kind!=Life::Loose&&part.kind!=Life::Silt)continue;
            P local=part.local,spin{};double a=part.phase;
            switch(part.kind){
            case Life::Frond:{
                auto w=wake(s.point(local));
                spin={.12*std::sin(t*1.51+a)+dot(w,s.forward),a,.18*std::sin(t*1.2+a)-dot(w,s.right)};
                const double half=.5*o.scale.y;
                local=local+P{-half*std::sin(spin.z),-.5*half*(spin.x*spin.x+spin.z*spin.z),half*std::sin(spin.x)};
                break;}
            case Life::Fish:case Life::Tail:{
                const double yaw=std::atan2(1.16*std::cos(t*.7),-.45*std::sin(t*.7));
                const P center{0,.88,1.85};
                local=center+fishBase+fishOffset_+D(TransformDirection(F(local-center),XMMatrixRotationY(float(yaw))));
                spin.y=yaw+(part.kind==Life::Tail?.63*std::sin(11*t):0.);
                break;}
            case Life::Arm:{
                const double u=(int(a)%10+1)/9.,angle=std::floor(a/10.)*.785398+.27*std::sin(t+u*4);
                const auto bend=wake(s.point(local));
                local=local+P{std::sin(angle)*u*.82,-.47*u+.062*std::sin(5*u+t),std::cos(angle)*u*.82}
                    +P{dot(bend,s.right),.28*std::abs(dot(bend,s.up)),dot(bend,s.forward)}*(u*.22);
                break;}
            case Life::Bell:
                local=local+P{.29*std::sin(t*.7),.2*std::sin(t*1.53),.17*std::cos(t*.78)};
                if(a)spin.z=.18*std::sin(t*2+a);else o.scale.x=o.scale.z=.55f+.063f*float(std::sin(t*3));
                break;
            case Life::Whale:{
                const P center{0,5.3,11};
                const double heading=t*.15+XM_PIDIV2;
                local=center+P{11*std::sin(t*.15),.49*std::sin(t*.55)+a*.63*std::sin(1.1*t),4*std::cos(t*.15)}
                    +D(TransformDirection(F(local-center),XMMatrixRotationY(float(heading))));
                spin.y=heading;break;}
            case Life::Crab:
                local.x+=.29*std::sin(t*.85)+.013*std::sin(t*8+a);break;
            case Life::Silt:{
                const double age=clock_-silt_.when;
                if(age>1.65&&!o.enabled)continue;
                o.enabled=age<=1.65;
                if(o.enabled&&(silt_.point-o.origin).Length()>32.){
                    o.origin=silt_.point;
                    o.current.p={};
                }
                double radius=.032+age*.17;
                local=age>1.65?P{0,-1,0}:P{radius*std::sin(a*2.4)+age*.083,age*(.13+.09*std::sin(a*7))-.079*age*age,radius*std::cos(a*2.4)};
                o.scale.x=o.scale.y=o.scale.z=float(std::max(.002,.021*(1-age/1.65)));
                break;}
            default:break;
            }
            const auto target=part.kind==Life::Loose?loose_[size_t(a)].p:
                part.kind==Life::Silt?(o.enabled?silt_.point+unit(cross(silt_.velocity,s.forward))*local.x+
                    silt_.velocity*local.y+unit(cross(s.right,silt_.velocity))*local.z:o.origin):s.point(local);
            const auto diff=target-o.origin;
            if(part.kind==Life::Loose&&(target-o.Position(o.current)).Length()<.0005)continue;
            o.previous=o.current;o.current.p=F(diff);
            if(part.kind!=Life::Loose){
                const auto initial=XMMatrixRotationQuaternion(XMLoadFloat4(&part.rotation));
                const auto turn=XMMatrixRotationRollPitchYaw(float(spin.x),float(spin.y),float(spin.z));
                const auto localAxes=s.axes();
                o.current.q=FromMatrix(initial*XMMatrixTranspose(localAxes)*turn*localAxes).q;
            }
            changes_.push_back({part.id,o});
        }
        if(!changes_.empty())world.ApplyBatch(changes_,{},{});
    }
};
}

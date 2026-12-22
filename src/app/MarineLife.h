#pragma once
#include "MarineContact.h"
#include "VrInputMapping.h"
#include "WorldRegistry.h"
#include "marine/Reef.h"
#include "marine/Upload.h"
#include "marine/DiveLight.h"
#include "marine/ContactMesh.h"
#include "marine/Ocean.h"
#include "marine/Optics.h"
#include "marine/Colossus.h"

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
    // The first frames are pose donors. Only the two migratory animals and
    // the page instances have world positions. No fixed exhibition sites.
    Station station_[5]{};
    bool active_{},fresh_{},routeClear_{},denClear_{};
    int routeX_=0,routeZ_=-1;
    double routePhase_{},level_{};
    double heightOf(P p)const{return surface_.body.Altitude(p)-level_;}
    size_t populationStart_{};
    void corridor(P radial){
        using namespace Pelagic;
        const OceanGrid grid(1200.);
        const auto c=EarthGeo::Geographic(radial);
        const int z=grid.row(c.lat),x=grid.wrap(grid.column(c.lon,z),z);
        if(z==routeZ_&&x==routeX_)return;
        routeX_=x;routeZ_=z;
        const Chart frame(grid.point(x,z));
        const auto geo=ActiveEarthAtlas->At(frame.centre);
        auto& st=station_[4];
        st={surface_.body.center+frame.up*(Planet::Radius+geo.height),frame.east,frame.up,frame.north};
        routePhase_=tau*noise(unsigned(x)*12347u+unsigned(z));
        routeClear_=navigable(frame,*ActiveEarthAtlas);
        whale_.reset();
        denClear_=squidHabitat(frame.centre,geo);
        if(denClear_){
            auto& den=station_[3];
            den=st;
            den.bottom=st.bottom-st.up*std::min(1000.,geo.Depth()*.70);
            squid_=Den;
        }
    }
    enum class Life {Lamp,Coral,Squid,Reef,Whale,Shark,Tuna,Octopus,Bell,Frond,Crab,Loose};
    struct Part {
        WorldObject object;
        uint64_t id{};
        bool dirty{},migrant{};
        WorldRegistry::RouteIdentity sleeping{};
        double vertical{};
    };
    struct Animal {
        int site;Life kind;P centre;size_t begin,end;uint32_t node;
        std::vector<Pelagic::Joint> skeleton;
        int loose=-1;
        P flee{};
        Pelagic::Timing timing{};
    };
    std::vector<SceneNode>& poses_;
    std::vector<Animal> fauna_;
    std::vector<Part> parts_;
    std::vector<WorldRegistry::Change> changes_;
    std::vector<uint64_t> removed_;
    std::vector<WorldObject> added_;
    std::vector<WorldRegistry::RouteIdentity> resumed_;
    std::vector<size_t> waking_;
    struct Loose {P p,v;double radius,buoyancy;int held=-1;bool buried=false;};
    std::vector<Loose> loose_;
    // Preserve the position of dislodged finds for the duration of the visit.
    using FindKey=std::array<int,2>;
    FindKey findKey_{-1,-1};
    bool finds_{};
    std::map<FindKey,std::vector<Loose>> moved_;
    void finds(P radial){
        const Pelagic::OceanGrid grid(100.);
        auto c=EarthGeo::Geographic(radial);
        int z=grid.row(c.lat),x=grid.wrap(grid.column(c.lon,z),z);
        if(findKey_==FindKey{x,z})return;
        if(std::any_of(loose_.begin(),loose_.end(),[](const Loose& o){return o.held>=0;}))return;
        if(finds_)moved_[findKey_]=loose_;
        findKey_={x,z};
        const Chart chart(grid.point(x,z));
        const auto g=ActiveEarthAtlas->At(chart.centre);
        finds_=g.Marine()&&g.Depth()>=1.7&&g.Depth()<=48.&&g.bottom==WaterBed::Sand;
        if(!finds_)return;
        auto& a=station_[1];
        a={Floor(surface_.body.center+chart.up*Planet::Radius),chart.east,chart.up,chart.north};
        if(auto it=moved_.find(findKey_);it!=moved_.end()){loose_=it->second;return;}
        for(auto& animal:fauna_)if(animal.loose>=0){
            auto& item=loose_[animal.loose];
            item.p=Floor(a.point(animal.centre))+a.up*animal.centre.y;
            item.v={};item.buried=animal.centre.y<0.;
        }
    }
    struct Hand {P last{},point{},anchor{};bool tracked{},closed{},digging{};int hold=-1;float buzz{};};
    Hand hands_[2]{};
    struct Ripple {P point,velocity;double when=-100.;};
    Ripple ripple_[2]{},cloud_[12]{};
    unsigned cohort_{};double lastSand_=-100.;
    double clock_{},previousTime_{};
    P velocity_{};
    std::optional<P> whale_;
    Pelagic::PoseEnvelope whaleBounds_;
    bool swimming_{};
    P exitFrom_{},exitSide_{};
    double exitTime_=1.;
    size_t particles_{};
    P squid_{Pelagic::Den};
    double squidYaw_{},squidPitch_{};
    Pelagic::Timing grainTime_{};
    size_t lampStart_{};
    struct Splash {P point{};double when=-100.,strength{};};
    Splash rings_[2][2]{};
    struct Palm {P point{};double last=-100.;int slot{};};
    Palm palms_[2]{};
    using Form=Pelagic::Form;
    using Paint=Pelagic::Finish;
    struct Colony {
        Pelagic::Habitat seed{};
        size_t begin{},end{};
        Station frame{};
        bool occupied{};
        P drift{};
        Pelagic::Timing timing{};
    };
    struct Page {int x=-10000000,z=-10000000;};
    Page pages_[Pelagic::PageCount*Pelagic::PageCount]{};
    std::vector<Colony> colonies_;
    Pelagic::ContactMesh reefShell_;
    std::optional<P> colonyContact(P p,double reach)const{
        for(const auto& slot:colonies_){
            if(!slot.occupied||slot.seed.kind!=Pelagic::Stock::Coral)continue;
            const auto& s=slot.frame;
            const auto d=p-s.bottom;
            const double k=slot.seed.scale;
            if(dot(d,d)>Pelagic::sq(3.*k+reach))continue;
            P local{dot(d,s.right)/k,dot(d,s.up)/k,dot(d,s.forward)/k};
            if(auto h=reefShell_.contact(local,reach/k))return s.point(*h*k);
        }
        return {};
    }
    static constexpr Life stockLife[]={Life::Coral,Life::Frond,Life::Reef,Life::Tuna,Life::Shark,Life::Crab,Life::Bell,Life::Crab,Life::Octopus};
    using SkinRequests=std::array<bool,size_t(Life::Loose)+1>;
    void stockShelf(){
        using namespace Pelagic;
        for(int i=0;i<PageCount*PageCount*PerPage;i++){
            const auto kind=seedHabitat(0,0,i%PerPage).kind;
            const auto it=std::find_if(fauna_.begin(),fauna_.end(),[&](auto& a){
                return a.kind==stockLife[int(kind)]&&(a.kind!=Life::Crab||((kind==Stock::Bottom)==(a.site==3)));
            });
            if(it==fauna_.end())Fail("Marine catalogue missing species");
            const auto& model=*it;
            Colony slot{};
            slot.begin=parts_.size();
            for(size_t j=model.begin;j<model.end;j++){
                Part part=parts_[j];part.object.enabled=false;
                parts_.push_back(part);
            }
            slot.end=parts_.size();colonies_.push_back(slot);
        }
    }
    void installPage(int x,int z){
        using namespace Pelagic;
        const auto index=pageSlot(x,z);
        auto& page=pages_[index];
        if(page.x==x&&page.z==z)return;
        page={x,z};
        auto& body=surface_.body;
        const OceanGrid grid;
        const auto zone=coastalClimate(*ActiveEarthAtlas,grid.point(x,z));
        for(int n=0;n<PerPage;n++){
            auto& slot=colonies_[index*PerPage+n];
            auto seed=seedHabitat(x,z,n);
            const auto coord=grid.point(x,z,seed.x/PageSize-x,seed.z/PageSize-z);
            const auto relative=EarthGeo::Direction(coord.lat,coord.lon)*Planet::Radius;
            const auto geo=ActiveEarthAtlas->At(relative);
            const bool admitted=oceanStock(seed,geo,coord.lat,zone);
            if(!admitted&&!slot.occupied)continue;
            slot.occupied=admitted;slot.timing={};slot.drift={};
            if(admitted){
                auto& s=slot.frame;
                s.bottom=Floor(body.center+relative);
                s.up=body.Up(s.bottom);s.forward=unit(cross(EarthGeo::LongitudeEast(coord.lon),s.up));s.right=cross(s.up,s.forward);
                const double h=geo.height-body.Altitude(s.bottom);
                auto actual=geo;actual.waterDepth=float(h);
                if(!oceanStock(seed,actual,coord.lat,zone))slot.occupied=false;
                if(seed.kind==Stock::Kelp)seed.scale=std::min(h*.47,2.65*seed.scale);
                if(seed.kind==Stock::Coral)seed.scale=std::min(h*.42,seed.scale*1.28);
                if(seed.kind==Stock::Bell)s.bottom=s.bottom+s.up*(1.+seed.depth*(h-2.));
                else if(seed.kind==Stock::Coral||seed.kind==Stock::Kelp||seed.kind==Stock::Bottom||seed.kind==Stock::Crab||seed.kind==Stock::Octopus){
                    const double c=std::cos(seed.phase),sn=std::sin(seed.phase);
                    auto r=s.right*c-s.forward*sn;
                    s.forward=s.forward*c+s.right*sn;s.right=r;
                }else{
                    double altitude=seed.kind==Stock::Reef?.75+seed.depth*std::min(5.,h*.42):
                        h-std::min(h*.77,2.5+seed.depth*std::min(26.,h*.68));
                    s.bottom=s.bottom+s.up*std::min(h-.55,altitude);
                }
                slot.seed=seed;
            }
            for(size_t j=slot.begin;j<slot.end;j++){
                auto& part=parts_[j];auto& o=part.object;o.enabled=slot.occupied;
                if(o.enabled){
                    o.origin=slot.frame.bottom;
                    o.scale=F(P{1,1,1}*seed.scale);
                    o.previous=o.current=FromMatrix(slot.frame.axes());
                }
                part.dirty=true;
            }
        }
    }
    P lastEye_{},lastLook_{};
    double cameraSpeed_{},angularSpeed_{},turbulence_{};
    bool due(Pelagic::Timing& sample,P at,double dt,double speed,double radius,double focal,double error){
        auto d=at-lastEye_;
        double range=std::max(.05,d.Length()-radius);
        return sample.due(clock_,dt,range,speed+cameraSpeed_,focal,error,dot(unit(d),lastLook_),angularSpeed_,range<2.);
    }
    void shelf(double dt,double focal,double error,SkinRequests& skins){
        using namespace Pelagic;
        if(!ActiveEarthAtlas)return;
        auto radial=lastEye_-surface_.body.center;
        const auto c=EarthGeo::Geographic(radial);
        const OceanGrid grid;
        const int cz=grid.row(c.lat);
        for(int j=-PageCount/2;j<=PageCount/2;j++){
            int z=cz+j;
            if(z<0||z>=grid.rows)continue;
            const int cx=grid.column(c.lon,z);
            for(int i=-PageCount/2;i<=PageCount/2;i++)installPage(grid.wrap(cx+i,z),z);
        }
        for(auto& slot:colonies_){
            const auto& seed=slot.seed;
            if(!slot.occupied||seed.kind==Stock::Coral)continue;
            const auto& s=slot.frame;
            const bool blade=seed.kind==Stock::Kelp,shark=seed.kind==Stock::Shark;
            const auto height=heightOf(s.bottom);
            const double extent=blade?5.*seed.scale:shark?14.:seed.kind==Stock::Tuna?7.:4.;
            if(!transmitted(heightOf(lastEye_),height,(s.bottom-lastEye_).Length(),extent,extent))continue;
            const double speed=blade?.33:shark?2.7:seed.kind==Stock::Reef?.84:2.1;
            const double elapsed=std::clamp(clock_-slot.timing.last,.001,.08);
            if(!due(slot.timing,s.bottom,dt,speed,blade?4.:shark?6.:3.,focal,error))continue;
            // A visible nearby instance can request its shared skin even
            // when the reference animal is far away or behind the camera.
            skins[size_t(stockLife[int(seed.kind)])]=true;
            P offset{},spin{};
            if(seed.kind==Stock::Bottom||seed.kind==Stock::Crab||seed.kind==Stock::Octopus){
                offset={.16*std::sin(.81*clock_+seed.phase),.012,0.};
                auto avoid=[&](P point){
                    const auto d=s.bottom-point;
                    const double push=1.-smooth(d.Length()/1.36);
                    offset.x+=dot(d,s.right)*push;offset.z+=dot(d,s.forward)*push;
                };
                avoid(lastEye_);
                for(auto& h:hands_)if(h.tracked&&swimming_)avoid(h.point);
                offset.y+=dot(Floor(s.point(offset))-s.bottom,s.up);
            }else if(seed.kind==Stock::Bell){
                offset={.49*std::sin(.71*clock_+seed.phase),.31*std::cos(clock_+seed.phase),.27*std::sin(.5*clock_)};
            }else if(blade){
                P flow=wake(s.bottom+s.up*seed.scale)+wake(s.bottom+s.up*(seed.scale*.37))*.7;
                spin={.08*std::sin(clock_+seed.phase)+.29*dot(flow,s.forward),0,
                      .12*std::sin(.73*clock_+.2*seed.x+.13*seed.z)-.31*dot(flow,s.right)};
            }else{
                const double run=shark?4.35:seed.kind==Stock::Tuna?2.63:.94;
                // Siblings share the current. Tail phase and avoidance vary per fish.
                const double a=clock_*speed/run+.16*seed.phase+.033*seed.x+.021*seed.z;
                P course{std::cos(a),.11*std::cos(1.7*a),-.69*std::sin(a)};
                offset={run*std::sin(a),.24*std::sin(1.7*a+seed.phase),run*.69*std::cos(a)};
                auto d=s.point(offset)+slot.drift-lastEye_;
                auto prev=slot.drift;
                double avoid=shark?3.7:1.9;
                slot.drift=MarineContact::Limit(prev*std::exp(-elapsed*1.25)+unit(d)*
                    ((1.-smooth(d.Length()/avoid))*elapsed*avoid*2.8),avoid);
                const auto turn=(slot.drift-prev)*(1./elapsed);
                course=course*speed+P{dot(turn,s.right),dot(turn,s.up),dot(turn,s.forward)};
                spin={-.082*std::cos(a),std::atan2(course.x,course.z)+.055*std::sin(5.*clock_+seed.phase),.12*std::sin(a)};
                disturb(d.Length(),shark?2.9:seed.kind==Stock::Tuna?1.75:.64,speed);
            }
            const auto rotation=FromMatrix(XMMatrixRotationRollPitchYaw(float(spin.x),float(spin.y),float(spin.z))*s.axes()).q;
            for(auto j=slot.begin;j<slot.end;j++){
                auto& part=parts_[j];auto& o=part.object;
                o.previous=o.current;o.current={F(s.point(offset)+slot.drift-o.origin),rotation};
                part.dirty=true;
            }
        }
    }
    void disturb(double distance,double radius,double speed){
        turbulence_=std::max(turbulence_,Pelagic::sat(speed*.4)*(1.-Pelagic::smooth(distance/radius)));
    }
    void make(SceneData& scene){
        Pelagic::Upload upload(scene);
        auto place=[&](int site,P point,Life kind,auto recipe,double r=0.,double lift=0.,bool buried=false){
            Form f;recipe(f);
            const auto& st=station_[site];
            if(kind==Life::Coral){
                reefShell_.insert(f,{});
                Pelagic::openPolyps(f);
            }
            if(kind==Life::Whale)whaleBounds_.build(f);
            const auto firstMesh=uint32_t(scene.meshes.ranges.size());
            const auto firstOrder=uint32_t(scene.nodeOrder.size());
            const auto binding=upload.skin(f);
            Animal animal{site,kind,point,parts_.size(),0,binding.node,std::move(f.skeleton)};
            if(kind==Life::Loose){
                animal.loose=int(loose_.size());
                loose_.push_back({st.point(point),{},r,lift,-1,buried});
            }
            for(auto& [m,source]:f.surfaces){
                Part part{};auto& o=part.object;
                const bool bends=binding.boneCount&&Pelagic::needsSkin(source);
                o.mesh=upload.mesh(source,bends?binding:MeshMotion{});o.material=upload.paint(m);
                o.origin=st.point(point);o.tileLayer=73;
                o.current=FromMatrix(st.axes());o.previous=o.current;
                if(bends)o.flags|=DeformedObject;
                else if(binding.boneCount)o.flags|=DynamicObject;
                part.migrant=kind==Life::Whale||kind==Life::Squid||kind==Life::Loose;
                if(kind==Life::Lamp||site==3)o.flags|=NoShadow|NoRayTracing;
                const bool reef=kind==Life::Coral;
                if(reef||(!bends&&binding.boneCount)){
                    // Ordinary rigid MG2 registration. The continental plant ABI
                    // is reserved for terrestrial species. Separate static tiles
                    // from animated skins so fish motion never dirties the reef.
                    scene.mg2ForestParts.push_back({o.mesh,o.material,false});
                    if(reef)o.tileLayer=76;
                }
                const auto bounds=scene.meshes.ranges[o.mesh].bounds;
                o.boundRadius=float(P{bounds.x,bounds.y,bounds.z}.Length()+bounds.w)*1.23f;
                part.vertical=o.boundRadius;
                parts_.push_back(part);
            }
            if(binding.boneCount)scene.residentRigs.push_back({firstMesh,uint32_t(scene.meshes.ranges.size()),
                binding.node,firstOrder,binding.boneStart,binding.boneCount});
            animal.end=parts_.size();fauna_.push_back(std::move(animal));
        };
        place(1,{},Life::Coral,Pelagic::coral);
        place(1,{},Life::Frond,[](Form& f){Pelagic::kelp(f,1.58,false);});
        place(1,{-.24,-.132,.42},Life::Loose,Pelagic::shell,.026,-1.7,true);
        place(1,{-.69,.142,.29},Life::Loose,Pelagic::stone,.142,-4.4);
        place(1,{},Life::Reef,[](Form& f){Pelagic::swimmer(f,Pelagic::Fish::Reef);});
        place(1,{},Life::Crab,[](Form& f){Pelagic::crab(f,false);});
        place(2,{},Life::Octopus,Pelagic::octopus);
        place(2,{},Life::Bell,Pelagic::jelly);
        place(4,{},Life::Whale,Pelagic::leviathan);
        place(2,{},Life::Shark,[](Form& f){Pelagic::swimmer(f,Pelagic::Fish::Shark);});
        place(2,{},Life::Tuna,[](Form& f){Pelagic::swimmer(f,Pelagic::Fish::Tuna);});
        place(3,Pelagic::Den,Life::Squid,Pelagic::colossus);
        place(3,{},Life::Crab,[](Form& f){Pelagic::crab(f,true);});
        populationStart_=parts_.size();
        stockShelf();
        lampStart_=parts_.size();
        place(1,{},Life::Lamp,Pelagic::diveLight);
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
        for(int i=0;finds_&&i<int(loose_.size());i++){
            auto& o=loose_[i];double d=(o.p-h.point).Length()-o.radius;
            if(!o.buried&&o.held<0&&d<best){h.hold=i;best=d;}
        }
        if(h.hold>=0)loose_[h.hold].held=side;
        else if(const auto contact=colonyContact(h.point,.23)){
            h.hold=-2;h.anchor=*contact;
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
        const double clearance=dot(h.point-base,region->up);
        if(clearance>.26||clearance<-.81)return;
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
        for(auto& st:station_)st={body.center,P{1.,0.,0.},P{0.,1.,0.},P{0.,0.,1.}};
        make(scene);
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3,Invalid);
        // Only persistent hand and grain slots. Register the actual inhabitants
        // on demand, never hundreds of disabled copies at the master station.
        std::vector<WorldObject> objects;
        for(size_t i=lampStart_;i<parts_.size();++i)objects.push_back(parts_[i].object);
        const auto ids=world.CreateBatch(objects);
        for(size_t i=0;i<ids.size();++i)parts_[lampStart_+i].id=ids[i];
    }
    bool Active()const{return active_;}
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
        if(start){Reset();return false;}
        P head=rig.WorldHead();
        const auto* site=MarineSurvey::Find(head-body.center);
        if(!site){if(swimming_)Reset();return false;}
        level_=site->level;
        if(!swimming_&&heightOf(head)>.35)return false;
        station_[0]={body.center,site->east,site->up,site->north};
        const P up=body.Up(head);
        const double dt=continuous?std::clamp(elapsed,0.,.05):0.;
        if(Exiting()){
            exitTime_=std::min(1.,exitTime_+dt/.72);
            const auto vertical=body.Up(exitFrom_);
            head=MarineContact::ExitArc(exitFrom_,exitSide_,vertical,heightOf(exitFrom_),exitTime_);
            head=head+vertical*std::max(0.,heightOf(Floor(head))+.33-heightOf(head));
            rig.SetWorldHead(head);rig.Publish(raw,in,tracking);
            return true;
        }
        const double bottom=heightOf(Floor(head));
        if(!swimming_&&bottom> -1.49)return false;
        if(swimming_&&bottom>-.12){
            Reset();rig.SetWorldHead(head+up*(bottom+1.65-heightOf(head)));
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
            h.digging=scoop;
            if(scoop)h.point=h.point-up*.31;
            if(!site->fresh&&closed&&!h.closed&&(!i||freeRight))grab(h,i);
            if(!closed||(i&&!freeRight))release(h);
            h.closed=closed;
            if(h.hold==-2){
                pull=pull-delta*2.5;++pinned;
                h.point=h.anchor;
            }else if(h.hold<0){
                if(!site->fresh&&scoop&&dt>0)sift(h,dt);
                else if(speed.Length()>.21&&heightOf(h.point)<bottom+.21&&
                        clock_-lastSand_>.12&&(!i||freeRight)){
                    const auto bed=Floor(h.point);
                    if((h.point-bed).Length()<.24){
                        lastSand_=clock_;cloud_[cohort_++%12]={bed+up*.02,up,clock_};
                    }
                }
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
        if(heightOf(head)>ceiling){
            head=head+up*(ceiling-heightOf(head));
            velocity_=velocity_-up*std::max(0.,dot(velocity_,up));
        }
        // Resolve contact along the whole motion through the reef.
        const auto travel=head-before;
        const int steps=std::max(1,int(std::ceil(travel.Length()/.125)));
        for(int i=1;i<=steps;i++){
            const auto probe=before+travel*(double(i)/steps);
            if(!site->fresh)if(auto hit=colonyContact(probe,.166)){
                const auto normal=unit(probe-*hit);
                head=*hit+normal*.166;
                velocity_=velocity_-normal*std::min(0.,dot(normal,velocity_));
                break;
            }
        }
        const auto floorPoint=Floor(head);
        const double bed=heightOf(floorPoint);
        if(heightOf(head)-bed<.55&&velocity_.Length()>.87&&clock_-lastSand_>.14){
            lastSand_=clock_;cloud_[cohort_++%12]={floorPoint+up*.02,up,clock_};
        }
        const double lift=bed+MarineContact::ShoreClearance(bed)-heightOf(head);
        if(lift>0.){head=head+up*lift;velocity_=velocity_-up*std::min(0.,dot(velocity_,up));}
        rig.SetWorldHead(head);rig.FollowUp(F(body.Up(head)));
        rig.Publish(raw,in,tracking);
        return true;
    }
    void Gloves(XRFrame& f,XR& xr){
        if(!swimming_)return;
        for(unsigned i=0;i<2;i++){
            auto& h=hands_[i];
            if(h.tracked&&f.glovePoses[i]&&(h.hold==-2||(h.digging&&f.input.Down(i?StandardVrActions().secondary:StandardVrActions().primary,i)))){
                const auto p=SplitPosition(h.point);
                f.glovePoses[i]->p={p.high.x,p.high.y,p.high.z};f.gloveLow[i]=p.low;
            }
            if(h.buzz>0){
                xr.Haptic({i,h.buzz,.043f,f.input.frameId,StandardVrActions().feedback});h.buzz=0;
            }
        }
    }
    // Keep the emitter in world space until the renderer locates both eyes. Hands
    // have already passed through the vehicle or pedestrian tracking transform.
    void Effects(XRFrame& frame,WorldRegistry& world,bool light,bool seated){
        frame.marineFx={};
        // Ocean compositing follows the eyes, even outside the fauna activation range.
        frame.marineFx[6]={0.f,float(clock_),float(Pelagic::DryOpaque),float(Pelagic::WetOpaque)};
        frame.marineEmitter={};
        if(!active_&&!parts_[lampStart_].object.enabled)return;
        auto& in=frame.input;
        const auto& a=StandardVrActions();
        const auto& body=surface_.body;
        const P head=D(in.head.p)+in.headResidual;
        const auto* chart=active_?MarineSurvey::Find(head-body.center):nullptr;
        const double phase=std::fmod(in.worldTime>=0.?in.worldTime:in.time,20.*std::numbers::pi);
        auto& fx=frame.marineFx;
        const auto& aim=in.PoseState(a.aimPose,1);
        const auto& hand=in.PoseState(a.handPose,1);
        const auto position=[](const auto& pose){
            const auto lo=pose.positionLow;
            return D(pose.pose.p)+P{lo.x,lo.y,lo.z};
        };
        const bool on=active_&&chart&&light&&in.focused&&(hand.tracked||aim.tracked);
        changes_.clear();
        if(on){
            const auto axis=aim.tracked?Matrix(aim.pose):XMMatrixRotationRollPitchYaw(1.5707963f,0,0)*Matrix(hand.pose);
            const auto rotation=FromMatrix(axis).q;
            const P dir=unit(D(TransformDirection({0,0,1},axis)));
            const P grip=position(hand.tracked?hand:aim);
            frame.marineEmitter=grip+dir*.17;
            fx[4]={float(aim.tracked),float(hand.tracked),float(Pelagic::TorchReach),1.f};
            fx[5]={float(dir.x),float(dir.y),float(dir.z),0.f};
            for(size_t i=lampStart_;i<particles_;i++){
                auto& part=parts_[i];auto& o=part.object;
                o.previous=o.current;
                if(!o.enabled||(grip-o.origin).Length()>4.){o.origin=grip;o.previous={{},rotation};}
                o.enabled=true;o.current={F(grip-o.origin),rotation};
                changes_.push_back({part.id,o});
            }
        }else for(size_t i=lampStart_;i<particles_;i++){
            auto& part=parts_[i];
            if(part.object.enabled){part.object.enabled=false;changes_.push_back({part.id,part.object});}
        }
        if(!changes_.empty())world.ApplyBatch(changes_,{},{});
        if(!chart||!active_)return;
        const auto& site=*chart;
        fx[6].x=float(turbulence_);
        for(int i=0;i<4;i++){
            auto& plume=cloud_[(cohort_+11-i)%12];
            double age=clock_-plume.when;
            if(age<1.24){
                auto q=site.Local(plume.point-body.center);
                fx[7+i]={float(q.x),float(q.y),float(q.z),float(age+.001)};
            }
        }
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
        changes_.clear();
        const auto radial=eye-body.center;
        const auto* chart=MarineSurvey::Find(radial);
        if(chart)level_=chart->level;
        const double eyeHeight=heightOf(eye);
        const bool visit=chart&&eyeHeight<6.;
        if(!visit||(chart->fresh&&!fresh_)){
            if(!active_&&!visit)return;
            if(!visit)Reset();
            // A lake uses the same swimmer, optics and lamp. Release any
            // salt-water residents on entry, even when both sites are wet.
            active_=fresh_=visit;
            finds_=false;
            removed_.clear();
            for(size_t i=0;i<lampStart_;++i){
                auto& part=parts_[i];
                if(part.id){
                    part.sleeping=world.IdentityForDormancy(part.id);
                    removed_.push_back(part.id);part.id=0;
                }
            }
            for(size_t i=particles_;i<parts_.size();++i){
                auto& part=parts_[i];
                if(part.object.enabled){part.object.enabled=false;changes_.push_back({part.id,part.object});}
            }
            if(!removed_.empty()||!changes_.empty())world.ApplyBatch(changes_,removed_,{},{},{},true);
            lastEye_={};whale_.reset();turbulence_=0.;
            for(auto& animal:fauna_){animal.timing={};animal.flee={};}
            for(auto& slot:colonies_){slot.timing={};slot.drift={};}
            return;
        }
        if(chart->fresh)return;
        fresh_=false;
        active_=true;
        corridor(radial);
        finds(radial);
        const auto look=unit(D(TransformDirection({0,0,1},Matrix(in.head))));
        cameraSpeed_=lastEye_.Length()>0.?(eye-lastEye_).Length()/dt:0.;
        angularSpeed_=(look-lastLook_).Length()/dt;
        lastEye_=eye;lastLook_=look;
        turbulence_*=std::exp(-4.8*dt);
        if(swimming_&&cameraSpeed_<60.)disturb(0.,1.,std::max(0.,cameraSpeed_-.55)*.61);
        SkinRequests skins{};
        shelf(dt,focal,pixels,skins);
        if(finds_)for(auto& item:loose_){
            if(item.held>=0){
                const auto next=hands_[item.held].point;
                item.v=MarineContact::Limit((next-item.p)*(1./dt),2.8);
                item.p=next;continue;
            }
            if((item.p-eye).Length()>40)continue;
            auto bed=Floor(item.p);
            if(item.buried){
                if(heightOf(bed)>heightOf(item.p)+.012)continue;
                item.buried=false;
            }
            const P up=body.Up(item.p);
            const bool wet=heightOf(item.p)<0.;
            item.v=(item.v+up*((wet?item.buoyancy:-9.81)*dt))*std::exp(-dt*(wet?2.8:.12));
            item.p=item.p+item.v*dt;
            const double gap=dot(item.p-bed,up)-item.radius;
            if(gap<0){item.p=item.p-up*gap;item.v=(item.v-up*dot(item.v,up))*.72;}
        }
        const double t=clock_;
        for(auto& animal:fauna_){
            if(animal.kind==Life::Lamp||animal.kind==Life::Coral)continue;
            // Only page instances request the shared poses. Never render a
            // template at its modelling origin.
            const bool donor=animal.kind!=Life::Squid&&animal.kind!=Life::Whale&&animal.loose<0;
            if(donor&&!skins[size_t(animal.kind)])continue;
            if(animal.loose>=0){
                const auto& item=loose_[animal.loose];
                const bool visible=finds_&&!item.buried;
                for(auto i=animal.begin;i<animal.end;++i)parts_[i].object.enabled=visible;
                if(!visible)continue;
            }
            const auto& st=station_[animal.site];
            const auto kind=animal.kind;
            const bool mobile=kind==Life::Whale||kind==Life::Squid||kind==Life::Shark||kind==Life::Tuna;
            const auto radius=kind==Life::Whale?62.:kind==Life::Squid?16.:mobile?7.:2.;
            P centre=animal.centre;
            if(kind==Life::Whale){
                centre=Pelagic::migration(t,routePhase_);
                if(routeClear_)whale_=st.point(centre);
            }
            const auto position=animal.loose>=0?loose_[animal.loose].p:st.point(centre);
            if(kind==Life::Whale||kind==Life::Squid){
                bool inRange=(position-eye).Length()<radius+Pelagic::WetOpaque+4.;
                if(kind==Life::Whale)inRange=inRange&&routeClear_;
                else inRange=inRange&&denClear_;
                if(inRange!=parts_[animal.begin].object.enabled){
                    for(auto i=animal.begin;i<animal.end;++i)parts_[i].object.enabled=inRange;
                    animal.timing={};animal.flee={};
                    if(kind==Life::Squid)squid_=Pelagic::Den;
                }
                if(!inRange)continue;
            }
            const bool resume=t-animal.timing.last>.5;
            const double elapsed=std::clamp(t-animal.timing.last,.001,.08);
            if(!donor&&!due(animal.timing,position,dt,mobile?4.6:.75,radius,focal,pixels)&&animal.loose<0)continue;
            P local=animal.centre,spin{};
            const auto toLocal=[&](P v){return P{dot(v,st.right),dot(v,st.up),dot(v,st.forward)};};
            const auto flow=donor?P{}:toLocal(wake(st.point(local)+st.up*.51));
            double power=1.;
            switch(animal.kind){
            case Life::Squid:{
                const P observer=toLocal(eye-st.bottom);
                const P goal=Pelagic::stalk(observer,t);
                squid_=squid_+MarineContact::Limit((goal-squid_)*(1.-std::exp(-1.6*elapsed)),1.32*elapsed);
                local=squid_;
                const P sight=unit(observer-local);
                const double focus=MarineContact::Smooth((25.-(observer-local).Length())/14.);
                const double yaw=std::atan2(sight.x,sight.z)+Pelagic::FacingAngle+.08*std::sin(.33*t);
                const double error=std::remainder(yaw-squidYaw_,Pelagic::tau);
                squidYaw_=resume?yaw:squidYaw_+std::clamp(error,-elapsed*.64,elapsed*.64);
                squidPitch_+=(-.55*std::asin(std::clamp(sight.y,-1.,1.))*focus-squidPitch_)*(1.-std::exp(-elapsed*1.1));
                spin={squidPitch_,squidYaw_,0.};
                break;}
            case Life::Whale:{
                constexpr double u=Pelagic::TrackRadius,v=-u,d=4.6/u;
                const double a=d*t+routePhase_;
                local=centre;
                P separation{};
                constexpr double safe=9.8;
                auto avoid=[&](P other){
                    P closest=st.point(local+animal.flee);
                    {
                        const auto spine=unit(st.right*(u*std::cos(a))-st.forward*(v*std::sin(a)));
                        closest=closest+spine*std::clamp(dot(other-closest,spine),-24.,26.);
                    }
                    const P delta=closest-other;
                    separation=separation+unit(delta)*satResponse(delta.Length()/safe);
                };
                avoid(eye);
                for(auto& h:hands_)if(h.tracked&&swimming_)avoid(h.point);
                auto prior=animal.flee;
                animal.flee=MarineContact::Limit(prior*std::exp(-elapsed*.93)+toLocal(separation)*(elapsed*safe*1.85),safe*.91);
                animal.flee.y=std::clamp(animal.flee.y,-.24,.39);
                local=local+animal.flee;
                auto tangent=P{d*u*std::cos(a),0,-d*v*std::sin(a)}+
                    MarineContact::Limit((animal.flee-prior)*(1./elapsed),1.);
                spin={-.077*std::cos(2*a+.4),std::atan2(tangent.x,tangent.z),.117*std::sin(a+.12)};
                power=std::clamp(.81+.24*std::sin(a*1.73)+animal.flee.Length()*.55,.47,1.42);
                break;}
            default:break; // Geographic instances own their trajectories and avoidance.
            }
            const P target=animal.loose<0?st.point(local):loose_[animal.loose].p;
            if(kind==Life::Whale)whale_=target;
            if(!donor&&mobile&&!animal.skeleton.empty()){
                const auto& o=parts_[animal.begin].object;
                double speed=(target-o.Position(o.current)).Length()/elapsed;
                auto rel=toLocal(eye-target);
                if(kind==Life::Whale){
                    const P spine{std::sin(spin.y),0,std::cos(spin.y)};
                    rel=rel-spine*std::clamp(dot(rel,spine),-25.,27.);
                }
                disturb(rel.Length(),kind==Life::Whale?10.:kind==Life::Squid?4.:mobile?2.1:.76,speed);
            }
            const auto orientation=FromMatrix(XMMatrixRotationRollPitchYaw(float(spin.x),float(spin.y),float(spin.z))*st.axes()).q;
            for(size_t i=1;i<animal.skeleton.size();i++){
                auto& j=animal.skeleton[i];auto& node=poses_[animal.node+i];
                auto f=flow;
                if(j.drive==Pelagic::Action::Kelp)f={}; // palm deflection is per instance
                if(!donor&&j.drive==Pelagic::Action::Arm)
                    f=toLocal(wake(target+st.right*j.pivot.x+st.up*j.pivot.y+st.forward*j.pivot.z));
                auto angle=Pelagic::drive(j,kind==Life::Whale?t*.52:t,power,f);
                if(kind==Life::Whale)whaleBounds_.joint(i,j,angle);
                if(j.drive==Pelagic::Action::Gaze){
                    // Undo root yaw/pitch. Each pupil converges on the tracked eye.
                    const auto v=toLocal(eye-target);
                    double c=std::cos(spin.y),sn=std::sin(spin.y);
                    double z=sn*v.x+c*v.z;
                    const P dest{c*v.x-sn*v.z,v.y*std::cos(spin.x)+z*std::sin(spin.x),
                                 z*std::cos(spin.x)-v.y*std::sin(spin.x)};
                    const auto gaze=unit(dest-j.pivot);
                    angle={-std::asin(std::clamp(gaze.y,-.85,.85)),std::atan2(gaze.x,gaze.z),0.};
                }
                XMStoreFloat4(&node.pose.q,XMQuaternionRotationRollPitchYaw(float(-angle.x),float(-angle.y),float(angle.z)));
                if(j.drive==Pelagic::Action::Bell){
                    float pulse=.091f*float(std::sin(2.25*t));
                    node.scale={1.f+pulse,1.f-pulse*1.3f,1.f+pulse};
                }
            }
            if(donor)continue;
            const double crest=kind==Life::Whale?whaleBounds_.top(spin):0.;
            for(size_t i=animal.begin;i<animal.end;i++){
                auto& part=parts_[i];auto& o=part.object;
                if(kind==Life::Whale)part.vertical=crest;
                if(!mobile&&(target-o.Position(o.current)).Length()<.0002)continue;
                if((target-o.origin).Length()>600.){
                    o.origin=target;o.current.p={};o.current.q=orientation;
                }
                o.previous=o.current;o.current.p=F(target-o.origin);o.current.q=orientation;
                part.dirty=true;
            }
        }
        // Simulation, contact and position ownership continue even when the
        // water is opaque. Send just transitions and visible pose changes.
        // A disabled WorldObject still carries deformation and RT ownership.
        // Use engine dormancy so the render ID survives without the GPU work.
        removed_.clear();added_.clear();resumed_.clear();waking_.clear();
        for(size_t i=0;i<lampStart_;++i){
            auto& part=parts_[i];
            const auto& o=part.object;
            if(!o.enabled&&!part.id)continue;
            const P p=o.Position(o.current);
            bool show=o.enabled&&(i>=populationStart_||part.migrant)&&Pelagic::transmitted(eyeHeight,heightOf(p),
                (eye-p).Length(),o.boundRadius*o.scale.x,part.vertical*o.scale.x);
            if(show&&!part.id){
                added_.push_back(o);added_.back().previous=o.current;
                resumed_.push_back(part.sleeping);
                waking_.push_back(i);
            }else if(!show&&part.id){
                part.sleeping=world.IdentityForDormancy(part.id);
                removed_.push_back(part.id);part.id=0;
            }else if(show&&part.dirty)changes_.push_back({part.id,o});
            part.dirty=false;
        }
        // A comb of decaying cohorts, so a held palm does not reset the cloud.
        if(due(grainTime_,cloud_[(cohort_+11)%12].point,dt,.43,.7,focal,pixels))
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
        if(!changes_.empty()||!added_.empty()||!removed_.empty()){
            const auto handles=world.ApplyBatch(changes_,removed_,added_,{},resumed_,true);
            for(size_t i=0;i<waking_.size();++i)parts_[waking_[i]].id=handles[i];
        }
    }
private:
    static double satResponse(double u){return 1.-Pelagic::smooth(u);}
};
}

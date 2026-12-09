#pragma once
#include "Assets.h"
#include "WorldRegistry.h"
#include "LocalProfile.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <unordered_map>
#include <utility>
#include <vector>

namespace OASIS {
// Small native rigid prototypes, shared by all agents. The engine owns
// rasterization, reflection, DXR and all acceleration structures.
struct GhostAssets {
    static constexpr unsigned Poses=4;
    std::array<uint32_t,Poses> visible{},burst{};
    std::array<uint32_t,Poses> proxy{};
    uint32_t material{Invalid};
    bool Valid()const noexcept{return material!=Invalid;}
    static uint64_t Mix(uint64_t x){x+=0x9e3779b97f4a7c15ull;x=(x^(x>>30))*0xbf58476d1ce4e5b9ull;x=(x^(x>>27))*0x94d049bb133111ebull;return x^(x>>31);}
    static float Rand(uint64_t k){return float(Mix(k)>>40)/16777216.f;}
    static float Normal(uint64_t k){return std::sqrt(-2.f*std::log(std::max(1.e-6f,Rand(k))))*std::cos(XM_2PI*Rand(k+1));}
    static uint32_t BuildMesh(SceneData& scene,unsigned pose,bool fragment,bool shadow){
        auto& m=scene.meshes;MeshRange range{};
        range.firstVertex=uint32_t(m.vertices.size());range.firstIndex=uint32_t(m.indices.size());range.firstMeshlet=uint32_t(m.meshlets.size());
        const auto lobe=[&](XMFLOAT3 center,XMFLOAT3 r){
            const std::array<XMFLOAT3,6> p{{{center.x+r.x,center.y,center.z},{center.x-r.x,center.y,center.z},{center.x,center.y+r.y,center.z},{center.x,center.y-r.y,center.z},{center.x,center.y,center.z+r.z},{center.x,center.y,center.z-r.z}}};
            constexpr unsigned faces[8][3]={{0,2,4},{4,2,1},{1,2,5},{5,2,0},{4,3,0},{1,3,4},{5,3,1},{0,3,5}};
            for(const auto& f:faces){
                const auto a=p[f[0]],b=p[f[1]],c=p[f[2]];
                XMFLOAT3 n;XMStoreFloat3(&n,XMVector3Normalize(XMVector3Cross(XMVectorSubtract(XMLoadFloat3(&b),XMLoadFloat3(&a)),XMVectorSubtract(XMLoadFloat3(&c),XMLoadFloat3(&a)))));
                for(auto v:{a,b,c}){m.indices.push_back(uint32_t(m.vertices.size()));m.vertices.push_back({v,n,{0,0}});}
            }
        };
        // Visible matter is a cloud of small tetrahedral grains. All four
        // faces share a seed, so the shader moves each grain rigidly.
        // The original octahedra above remain exclusively for the proxy.
        const auto grain=[&](XMFLOAT3 c,XMFLOAT3 r,float seed,float drift,unsigned generationSlot){
            const std::array<XMFLOAT3,4> p{{
                {c.x+r.x,c.y+r.y,c.z+r.z},{c.x-r.x,c.y-r.y,c.z+r.z},
                {c.x-r.x,c.y+r.y,c.z-r.z},{c.x+r.x,c.y-r.y,c.z-r.z}}};
            constexpr unsigned faces[4][3]={{0,1,2},{0,3,1},{0,2,3},{1,3,2}};
            for(const auto& f:faces){
                const auto a=p[f[0]],b=p[f[1]],d=p[f[2]];
                XMFLOAT3 n;XMStoreFloat3(&n,XMVector3Normalize(XMVector3Cross(XMVectorSubtract(XMLoadFloat3(&b),XMLoadFloat3(&a)),XMVectorSubtract(XMLoadFloat3(&d),XMLoadFloat3(&a)))));
                for(auto v:{a,b,d}){
                    m.indices.push_back(uint32_t(m.vertices.size()));
                    if(fragment){
                        // 12-bit parent seed, 5-bit drift, 5-bit hierarchy slot.
                        // Exactly representable as a float; center is shared by every face.
                        const unsigned packed=unsigned(seed*4095.f)|(unsigned(std::clamp((drift-.008f)/.012f,0.f,1.f)*31.f)<<12u)|(generationSlot<<17u);
                        m.vertices.push_back({v,n,{c.x,c.y},{c.z,float(packed)}});
                    }else m.vertices.push_back({v,n,{0,0},{seed,drift}});
                }
            }
        };
        unsigned body=0;
        const auto volume=[&](XMFLOAT3 c,XMFLOAT3 r){
            const unsigned id=body++;
            if(shadow){lobe(c,r);return;}
            // Rest distribution is identical for intact and burst prototypes.
            // Only the latter carries the local two-generation fragment tree.
            for(unsigned i=0;i<40;++i){
                const uint64_t k=uint64_t(id)*1009u+i*29u+17u;
                const float y=2.f*Rand(k)-1.f,angle=XM_2PI*Rand(k+1);
                const float radial=std::sqrt(std::max(0.f,1.f-y*y));
                const float x=radial*std::cos(angle),z=radial*std::sin(angle);
                const float spread=std::cbrt(Rand(k+2));
                // Keep the finest grains in the limbs as well as the torso.
                const float size=.13f+.12f*Rand(k+3);
                const float drift=.008f+.012f*Rand(k+5);
                const XMFLOAT3 center{c.x+x*r.x*spread,c.y+y*r.y*spread,c.z+z*r.z*spread};
                const XMFLOAT3 radius{r.x*size,r.y*size,r.z*size};
                // Parent + four children + sixteen grandchildren. The GPU
                // collapses unborn/expired generations to degenerate triangles.
                const unsigned count=fragment?21u:1u;
                for(unsigned slot=0;slot<count;++slot)grain(center,radius,Rand(k+6),drift,slot);
            }
        };
        const bool seated=pose==1u;
        const float stride=pose==2u?.20f:pose==3u?-.20f:0.f;
        volume({0,seated?1.12f:1.61f,0},{.115f,.145f,.105f});
        volume({0,seated?.81f:1.23f,0},{.235f,.27f,.145f});
        volume({0,seated?.48f:.94f,0},{.185f,.14f,.13f});
        for(float side:{-1.f,1.f}){
            volume({side*.245f,seated?.85f:1.23f,side*stride*.5f},{.085f,.19f,.085f});
            volume({side*.235f,seated?.67f:.92f,seated?.20f:side*stride},{.075f,.17f,.075f});
            if(seated){volume({side*.105f,.45f,.15f},{.105f,.10f,.23f});volume({side*.105f,.23f,.32f},{.08f,.23f,.09f});}
            else{volume({side*.10f,.72f,side*stride*.5f},{.105f,.25f,.105f});volume({side*.10f,.25f,side*stride},{.083f,.25f,.085f});}
        }
        FinishRange(m,range);
        if(!shadow)range.bounds.w+=fragment?1.25f:.04f; // conservative animated envelope
        const auto index=uint32_t(m.ranges.size());
        m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();m.skin.resize(m.vertices.size());return index;
    }
    void Install(SceneData& scene){
        if(Valid())return;
        AssetMaterial black{};black.colorRoughness={.006f,.006f,.009f,1.f};black.doubleSided=1;black.opticalPolicy={0.f,.04f,.9f,0.f};
        material=uint32_t(scene.materials.size());scene.materials.push_back(black);scene.materialNames.resize(material);scene.materialNames.emplace_back("Ghost worker / black");
        for(unsigned p=0;p<Poses;++p){proxy[p]=BuildMesh(scene,p,false,true);visible[p]=BuildMesh(scene,p,false,false);burst[p]=BuildMesh(scene,p,true,false);}
    }
};
struct GhostClock {
    double epoch_{},last_{},savedDay_{-1.},retry_{};
    bool active_{};
    bool Active()const noexcept{return active_;}
    void Stop()noexcept{active_=false;}
    std::pair<double,double> Sample(const std::filesystem::path& path,double pausedSeconds=0.){
        const double wall=std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count()-pausedSeconds;
        if(!active_){
            std::ifstream in(path);double epoch{},last{};
            if(in>>epoch>>last&&std::isfinite(epoch)&&std::isfinite(last)&&epoch>0.&&last>=epoch){epoch_=epoch;last_=std::max(last_,last);}
            if(epoch_<=0.)epoch_=wall;
            active_=true;savedDay_=-1.;retry_=0.;
        }
        last_=std::max(last_,wall);const double day=std::floor((last_-epoch_)/86400.);
        if(day!=savedDay_&&last_>=retry_){
            retry_=last_+30.;
            if(WriteLocalProfile(path,[&](std::ostream& out){out<<uint64_t(epoch_)<<' '<<uint64_t(last_)<<'\n';}))savedDay_=day;
        }
        return {last_,std::max(0.,last_-epoch_)};
    }
};
struct GhostDesk {uint64_t host{};int level{};XMFLOAT3 home{},window{};float yaw{},windowYaw{};};
struct GhostSeat {XMFLOAT3 position{};float yaw{};};
struct GhostMeeting {uint64_t id{};std::vector<GhostSeat> seats;};
struct GhostToilet {int level{};unsigned wing{};XMFLOAT3 position{};};

class GhostWorkers {
    static constexpr double WorkDay=28800.;
    struct Event {double start{},arrive{},leave{},end{};XMFLOAT3 destination{};float yaw{};bool seated{};};
    struct Worker {
        GhostDesk desk;XMFLOAT3 basement{},position{},migrationFrom{};
        uint64_t key{};float height{1},width{1},depth{1},speed{1.2f},yaw{};unsigned pose{1u};
        std::vector<Event> events;
        std::array<uint64_t,2> handles{};
        std::array<WorldRegistry::RouteIdentity,2> dormant{};
        double migrateStart{},migrateEnd{},skipUntil{},fade{},fadeTime{},nextWake{};
        bool playerNearby{},migrating{},bursting{},reforming{};
        XMFLOAT3 burstOrigin{};float burstYaw{};unsigned burstPose{};
        double burstStart{},reformStart{},burstInitial{};
    };
    struct Reservation {double begin{},end{};};
    std::vector<Worker> workers_;
    std::vector<GhostMeeting> meetings_;
    std::vector<GhostToilet> toilets_;
    using Wake=std::pair<double,size_t>;
    std::priority_queue<Wake,std::vector<Wake>,std::greater<Wake>> wake_;
    int64_t cycle_{-1};bool enabled_{},night_{},lastNear_{};XMFLOAT3 lastHead_{};
    static float Distance(XMFLOAT3 a,XMFLOAT3 b){return Length(Sub(a,b));}
    static XMFLOAT3 Lerp(XMFLOAT3 a,XMFLOAT3 b,double t){return Add(a,Scale(Sub(b,a),float(std::clamp(t,0.,1.))));}
    static float Facing(XMFLOAT3 a,XMFLOAT3 b,float fallback){const auto d=Sub(b,a);return std::hypot(d.x,d.z)>.01f?std::atan2(d.x,d.z):fallback;}
    static bool Free(const Worker& w,double a,double b){return std::none_of(w.events.begin(),w.events.end(),[&](const Event& e){return a<e.end&&b>e.start;});}
    static double Travel(const Worker& w,XMFLOAT3 p){return std::max(1.,double(Distance(w.desk.home,p)/w.speed));}
    static bool AddEvent(Worker& w,double arrival,double duration,XMFLOAT3 p,float yaw,bool seated){
        const double travel=Travel(w,p),start=arrival-travel,end=arrival+duration+travel;
        if(start<0.||end>WorkDay||!Free(w,start,end))return false;
        w.events.push_back({start,arrival,arrival+duration,end,p,yaw,seated});return true;
    }
    void BuildDay(int64_t cycle,double age){
        cycle_=cycle;for(auto& w:workers_)w.events.clear();
        if(!meetings_.empty()){
            size_t first=0,slot=0;
            while(first+1<workers_.size()){
                const auto& room=meetings_[slot%meetings_.size()];const size_t n=std::min(room.seats.size(),workers_.size()-first);
                if(n<2){++first;continue;}
                const double arrival=2400.+double(slot/meetings_.size())*2700.;
                if(arrival>=WorkDay-2400.)break; // time available, not population cap
                for(size_t j=0;j<n;++j)AddEvent(workers_[first+j],arrival,1800.,room.seats[j].position,room.seats[j].yaw,true);
                first+=n;++slot;
            }
        }
        std::vector<std::vector<Reservation>> reserved(toilets_.size());
        for(auto& w:workers_){
            const uint64_t k=GhostAssets::Mix(w.key^uint64_t(cycle));
            const float sitting=std::clamp(.80f+.10f*GhostAssets::Normal(w.key+21)+.025f*GhostAssets::Normal(k+23),.40f,.98f);
            double remaining=(1.-sitting)*WorkDay;for(const auto& e:w.events)remaining-=2.*(e.arrive-e.start);
            const bool aberrant=GhostAssets::Rand(w.key+100)<.005f&&age>=86400.*(2.+std::floor(88.*GhostAssets::Rand(w.key+101)));
            const unsigned kind=unsigned(GhostAssets::Mix(w.key+102)%3u);
            int visits=std::max(0,int(std::lround(3.f+1.6f*GhostAssets::Normal(w.key+31)+.65f*GhostAssets::Normal(k+33))));
            if(GhostAssets::Rand(w.key+35)<.025f||(aberrant&&kind==2u))visits=0;
            if(aberrant&&kind==0u)visits=12;
            for(int i=0;i<visits&&!toilets_.empty();++i){
                const double duration=120.+180.*GhostAssets::Rand(k+1000u+unsigned(i));
                const double desired=(double(i+1)/(visits+1))*WorkDay+600.*(GhostAssets::Rand(k+2000u+unsigned(i))-.5);
                bool placed=false;
                for(double offset=0.;offset<WorkDay&&!placed;offset+=60.){
                    const double start=std::fmod(desired+offset,WorkDay);size_t best=toilets_.size();float dist=std::numeric_limits<float>::max();
                    for(size_t j=0;j<toilets_.size();++j){
                        const auto& wc=toilets_[j];const auto travel=Travel(w,wc.position);
                        if(start-travel<0.||start+duration+travel>WorkDay||!Free(w,start-travel,start+duration+travel))continue;
                        if(std::any_of(reserved[j].begin(),reserved[j].end(),[&](const auto& r){return start<r.end&&start+duration>r.begin;}))continue;
                        const float d=Distance(w.desk.home,wc.position);if(d<dist){best=j;dist=d;}
                    }
                    if(best!=toilets_.size()&&AddEvent(w,start,duration,toilets_[best].position,w.desk.yaw,false)){
                        reserved[best].push_back({start,start+duration});remaining-=duration+2.*Travel(w,toilets_[best].position);placed=true;
                    }
                }
            }
            if(aberrant&&kind==1u)remaining=std::max(remaining,14400.);
            if(aberrant&&kind==2u)remaining=0.;
            const double travel=Travel(w,w.desk.window);unsigned pause=0;
            while(remaining>2.*travel+60.){
                const double duration=std::min(remaining-2.*travel,aberrant&&kind==1u?10800.:240.+720.*GhostAssets::Rand(k+3000u+pause));
                const double desired=600.+(WorkDay-1200.)*GhostAssets::Rand(k+4000u+pause++);
                bool placed=false;
                for(double offset=0.;offset<WorkDay;offset+=60.){
                    const double a=std::fmod(desired+offset,WorkDay);
                    if(AddEvent(w,a,duration,w.desk.window,w.desk.windowYaw,false)){remaining-=duration+2.*travel;placed=true;break;}
                }
                if(!placed)break;
            }
            std::sort(w.events.begin(),w.events.end(),[](const auto& a,const auto& b){return a.start<b.start;});
        }
    }
    static double Evaluate(Worker& w,double t,double now){
        w.position=w.desk.home;w.yaw=w.desk.yaw;w.pose=1u;
        for(const auto& e:w.events){
            if(e.start<w.skipUntil)continue;
            if(t<e.start)return now+e.start-t;
            if(t>=e.end)continue;
            if(t<e.arrive){w.position=Lerp(w.desk.home,e.destination,(t-e.start)/(e.arrive-e.start));w.yaw=Facing(w.desk.home,e.destination,w.desk.yaw);w.pose=2u+unsigned(std::floor(t*2.5))%2u;return now;}
            if(t<e.leave){w.position=e.destination;w.yaw=e.yaw;w.pose=e.seated?1u:0u;return now+e.leave-t;}
            w.position=Lerp(e.destination,w.desk.home,(t-e.leave)/(e.end-e.leave));w.yaw=Facing(e.destination,w.desk.home,w.desk.yaw);w.pose=2u+unsigned(std::floor(t*2.5))%2u;return now;
        }
        return now+WorkDay-t;
    }
    static WorldObject Object(const Worker& w,const GhostAssets& a,bool proxy){
        const bool effect=w.bursting||w.reforming;
        const unsigned pose=w.bursting?w.burstPose:w.pose;
        WorldObject o{};o.current.p=w.bursting?w.burstOrigin:w.position;
        XMStoreFloat4(&o.current.q,XMQuaternionRotationRollPitchYaw(0.f,w.bursting?w.burstYaw:w.yaw,0.f));o.previous=o.current;
        const float shrink=proxy?std::max(.01f,1.f-float(w.fade)):1.f;
        o.scale={w.width*shrink,w.height*shrink,w.depth*shrink};
        o.mesh=proxy?a.proxy[pose]:(effect?a.burst[pose]:a.visible[pose]);o.material=a.material;
        o.flags=DynamicObject|NoCollision|BuildingObject|(proxy?OASIS_INSTANCE_GHOST_PROXY:(NoShadow|OASIS_INSTANCE_GHOST_VISIBLE));
        // The expanded raster cloud has no corresponding moving BLAS.
        // Only the existing simple proxy contributes to illumination.
        if(!proxy&&effect){o.flags|=NoRayTracing;o.ghostEffect=1.f+float(w.fade);}
        o.boundRadius=effect?4.f:3.f;o.enabled=w.fade<1.;o.tileLayer=900000+int(w.desk.level+2);return o;
    }
public:
    bool AffectsLight(XMFLOAT3 light,XMFLOAT3 extent,float yaw,float upper)const{
        if(!enabled_)return false;
        const float c=std::cos(yaw),s=std::sin(yaw);
        for(const auto& w:workers_){
            if(w.fade>=1.)continue;
            const auto d=Sub(w.bursting?w.burstOrigin:w.position,light);
            if(d.y>upper+.3f||d.y+1.8f*w.height<-extent.y-.3f)continue;
            if(std::abs(c*d.x-s*d.z)<=extent.x+.55f&&std::abs(s*d.x+c*d.z)<=extent.z+.55f)return true;
        }
        return false;
    }
    void Disable(WorldRegistry& world){
        if(!enabled_)return;
        std::vector<uint64_t> removed;
        for(auto& w:workers_)for(size_t i=0;i<2;++i)if(w.handles[i]){
            w.dormant[i]=world.IdentityForDormancy(w.handles[i]);removed.push_back(w.handles[i]);w.handles[i]=0;
        }
        if(!removed.empty())world.ApplyBatch({},removed,{}, {},{},true);
        enabled_=false;wake_={};lastNear_=false;cycle_=-1;
    }
    void SetAnchors(WorldRegistry& world,uint64_t building,std::vector<GhostDesk> desks,std::vector<GhostMeeting> meetings,std::vector<GhostToilet> toilets,std::vector<XMFLOAT3> basement){
        Disable(world);std::unordered_map<uint64_t,std::array<WorldRegistry::RouteIdentity,2>> dormant;
        for(const auto& w:workers_)dormant.emplace(w.desk.host,w.dormant);
        workers_.clear();meetings_=std::move(meetings);toilets_=std::move(toilets);
        std::sort(desks.begin(),desks.end(),[](const auto& a,const auto& b){return a.host<b.host;});
        std::sort(meetings_.begin(),meetings_.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(size_t i=0;i<desks.size();++i){
            Worker w{};w.desk=desks[i];w.key=GhostAssets::Mix(building)^GhostAssets::Mix(w.desk.host);
            const float h=std::clamp(1.73f+.10f*GhostAssets::Normal(w.key+1),1.40f,2.10f);
            const float bmi=std::clamp(26.f+5.f*GhostAssets::Normal(w.key+4),17.f,49.f);
            w.height=h/1.73f;w.width=std::sqrt(bmi/26.f)*std::clamp(1.f+.06f*GhostAssets::Normal(w.key+7),.84f,1.20f);
            w.depth=std::sqrt(bmi/26.f);w.speed=std::clamp(1.2f+.25f*GhostAssets::Normal(w.key+12),.5f,1.8f);
            w.basement=basement[i%basement.size()];
            if(i>=basement.size()){w.basement.x+=.40f*(GhostAssets::Rand(w.key+81)-.5f);w.basement.z+=.40f*(GhostAssets::Rand(w.key+82)-.5f);}
            if(const auto old=dormant.find(w.desk.host);old!=dormant.end())w.dormant=old->second;
            workers_.push_back(std::move(w));
        }
        cycle_=-1;
    }
    void Tick(WorldRegistry& world,const GhostAssets& assets,XMFLOAT3 head,bool nearBuilding,double now,double age,bool night){
        const int64_t cycle=int64_t(std::floor(now/WorkDay));const double t=std::fmod(now,WorkDay);
        const bool fresh=!enabled_,changed=enabled_&&night!=night_,newCycle=cycle!=cycle_;
        if(newCycle){BuildDay(cycle,age);for(auto& w:workers_)w.skipUntil=0.;}
        std::vector<size_t> due;
        if(fresh||changed||newCycle){
            wake_={};
            for(size_t i=0;i<workers_.size();++i){
                auto& w=workers_[i];
                if(fresh){
                    w.fade=0.;w.fadeTime=now;w.playerNearby=false;w.migrating=false;w.bursting=false;w.reforming=false;
                    if(night){w.position=w.basement;w.yaw=w.desk.yaw;w.pose=0u;}else Evaluate(w,t,now);
                }else if(changed){
                    w.migrationFrom=w.position;w.migrateStart=now+45.*GhostAssets::Rand(w.key+77);
                    w.migrateEnd=w.migrateStart+std::max(1.,double(Distance(w.position,night?w.basement:w.desk.home)/.65f));w.migrating=true;w.skipUntil=0.;
                }
                due.push_back(i);
            }
        }else{
            while(!wake_.empty()&&wake_.top().first<=now){const auto q=wake_.top();wake_.pop();if(workers_[q.second].nextWake==q.first)due.push_back(q.second);}
            if((nearBuilding||lastNear_)&&(nearBuilding!=lastNear_||Distance(head,lastHead_)>.06f)){
                for(size_t i=0;i<workers_.size();++i){const auto& w=workers_[i];const bool n=Distance(head,Add(w.position,{0,.8f,0}))<(w.playerNearby?2.25f:2.f);if(n!=w.playerNearby)due.push_back(i);}
                lastHead_=head;
            }
        }
        lastNear_=nearBuilding;night_=night;
        std::sort(due.begin(),due.end());due.erase(std::unique(due.begin(),due.end()),due.end());
        std::vector<WorldRegistry::Change> changes;std::vector<WorldObject> added;std::vector<WorldRegistry::RouteIdentity> revive;
        std::vector<std::pair<size_t,unsigned>> addMap;
        for(size_t i:due){
            auto& w=workers_[i];double next=now+WorkDay-t;
            if(w.migrating){
                const auto destination=night?w.basement:w.desk.home;
                if(now<w.migrateStart)next=w.migrateStart;
                else if(now<w.migrateEnd){w.position=Lerp(w.migrationFrom,destination,(now-w.migrateStart)/(w.migrateEnd-w.migrateStart));w.yaw=Facing(w.migrationFrom,destination,w.desk.yaw);w.pose=0u;next=now;}
                else{w.migrating=false;w.position=destination;w.yaw=w.desk.yaw;w.pose=night?0u:1u;if(!night)for(const auto& e:w.events)if(t>=e.start&&t<e.end)w.skipUntil=e.end;}
            }
            if(!w.migrating){if(night){w.position=w.basement;w.pose=0u;}else next=Evaluate(w,t,now);}
            const bool playerNearby=Distance(head,Add(w.position,{0,.8f,0}))<(w.playerNearby?2.25f:2.f);
            // Once armed, the three-second puff is independent of proximity.
            // Logical schedule keeps running; the visible cloud is anchored
            // to the exact pose/position that triggered the event.
            const bool wasBursting=w.bursting;
            if(w.bursting){
                w.fade=std::clamp(w.burstInitial+(1.-w.burstInitial)*(now-w.burstStart)/3.,0.,1.);
                if(w.fade>=1.)w.bursting=false;
            }else if(w.reforming){
                w.fade=std::clamp(1.-(now-w.reformStart)/1.5,0.,1.);
                if(w.fade<=0.)w.reforming=false;
            }
            if(!wasBursting&&!w.bursting&&playerNearby&&w.fade<1.){
                w.burstInitial=w.fade;w.burstStart=now;w.bursting=true;w.reforming=false;
                w.burstOrigin=w.position;w.burstYaw=w.yaw;w.burstPose=w.pose;
            }else if(!wasBursting&&!w.bursting&&!w.reforming&&!playerNearby&&w.fade>=1.){
                w.reforming=true;w.reformStart=now;
            }
            w.playerNearby=playerNearby;w.fadeTime=now;
            if(w.bursting||w.reforming||(wasBursting&&!w.bursting&&!playerNearby))next=now;
            for(unsigned r=0;r<2;++r){
                const auto object=Object(w,assets,r==1u);
                if(!w.handles[r]){added.push_back(object);revive.push_back(w.dormant[r]);addMap.emplace_back(i,r);}
                else if(!world.Matches(w.handles[r],object))changes.push_back({w.handles[r],object});
            }
            w.nextWake=next;wake_.emplace(next,i);
        }
        if(!changes.empty()||!added.empty()){
            const auto handles=world.ApplyBatch(changes,{},added,{},revive);
            for(size_t i=0;i<handles.size();++i){const auto [worker,route]=addMap[i];workers_[worker].handles[route]=handles[i];}
        }
        enabled_=true;
    }
};
}

#pragma once
#include "Workshop.h"
#include "ContactMesh.h"
#include "ContactAudio.h"
#include "SoilShovel.h"
#include "WorldRegistry.h"
#include "Assets.h"
#include "VrInputMapping.h"
#include <filesystem>
#include <xinput.h>

namespace OASIS::Interaction {
class WorkshopSession:public Workshop {
    enum Part { Screen=Count,Led,Plug,Pool,WaterDisk,Stream,Drop=Stream+3,Lamp,Bulb,Food,Meal,
                Coil,Earth,PowerCord,SignalCord,Core,Insulation,Nick,Gouge,Glint,Scar,FallSheet,HoseLine,Parts };
    struct Model {uint32_t mesh{},material{},flags{};};
    std::array<std::vector<Model>,Parts> models_;
    struct Fixture {WorldObject object;int glass;uint64_t id;};
    std::vector<Fixture> panes_;
    uint32_t snow_{},test_{};
    WorldRegistry& world_;
    BuildingCampus& campus_;
    const TreeClimbing& trees_;
    RenderContributions base_{};
    Frame site_;
    ContactMesh solid_;
    Shovel shovel_;
    Sound sound_;
    std::array<Strokes,2> strokes_;
    std::array<std::optional<V>,2> tip_;
    std::array<double,2> action_{},lost_{};
    std::map<GpuTileKey,std::vector<Trace>> marks_;
    std::array<uint32_t,2> bark_{};
    std::array<double,2> barkTime_{};
    double last_{-1},clock_{},nextSound_{},nextPad_{};
    uint64_t revision_{};
    static V point(XMFLOAT3 p){return {p.x,p.y,p.z};}
    static XMFLOAT3 vec(V p){return {float(p.x),float(p.y),float(p.z)};}
    static XMVECTOR axis(V p){return XMVectorSet(float(p.x),float(p.y),float(p.z),0);}
    Pose Place(Frame f)const{
        return FromMatrix(XMMATRIX(axis(site_.Dir(f.x)),axis(site_.Dir(f.y)),axis(site_.Dir(f.z)),XMVectorSet(0,0,0,1)));
    }
    void Import(SceneData& scene,const std::filesystem::path& path){
        const char* files[]={"pot","kettle","seau","plate","dinner","knife","pliers","pelle","fourche",
            "hache","tuyau","rock_cluster01","hot","cold"};
        const char* parts[]={"shard","CRT_SCREEN","POWER_LED","stopper","pool","liquid","stream0","stream1","stream2",
            "drop","lamp","bulb","pasta","cheese","coil","soil","power","rf","copper","rubber","nick","gouge","glint","scar","splash","hose_line"};
        static_assert(std::size(parts)==int(Parts)-int(Count)+1);
        std::vector<WorldObject> fixed;
        std::vector<std::pair<size_t,int>> glass;
        for(std::string file:{"cabanon","pelle","fourche","hache","tuyau","raccords","seau","kitchen","window",
                              "rock_cluster01","gas_range01","CRT14_Vista_Ivoire","fittings"}){
            auto src=LoadSceneGLTF((path/(file+".glb")).wstring(),true);
            Frame transform{};
            if(file=="cabanon")transform=Frame::Turn(shed,pi);
            if(file=="tuyau")transform.p=reel;
            if(file=="raccords")transform.p=reel+V{.2056,-.039,.1105};
            if(file=="window")transform.p={-.48,1.15,.42};
            if(file=="gas_range01")transform.p={-1.69,0,0};
            if(file=="CRT14_Vista_Ivoire")transform.p={2.39,.87,-.16};
            const auto offset=AppendRigidAsset(scene,src);
            for(size_t j=0;j<src.objects.size();++j){
                const auto& o=src.objects[j];
                const auto& node=src.meshNodeNames.at(j);
                const auto& name=src.materialNames.at(o.material);
                auto key=file=="fittings"||file=="CRT14_Vista_Ivoire"?node:file;
                int part=-1,pane=-1;
                if(node.starts_with("hinge_"))part=Door;
                if(file=="cabanon"&&name=="Verre")pane=2;
                if(file=="window"&&node.starts_with("verre_"))pane=node.ends_with(".001")?1:0;
                for(int i=0;i<int(std::size(files));++i)if(key==files[i])part=i;
                for(int i=0;i<int(std::size(parts));++i)if(key==parts[i])part=i?Count+i-1:Shard;
                Model model{offset.firstMesh+o.mesh,offset.firstMaterial+o.material};
                auto& m=scene.materials[model.material];
                if(pane>=0){m.alphaMode=2;m.alpha=.19f;m.doubleSided=1;}
                if(file=="fittings"&&name=="Inox poli"){
                    m.colorRoughness.w=.08f;
                    m.opticalPolicy.x=1.f;
                }
                if(m.alphaMode==2)model.flags=AlphaBlendObject;
                if(file=="tuyau"&&!node.starts_with("nozzle_"))part=-1;
                if(part==Screen){
                    const auto material=m;
                    for(unsigned program:{42u,43u}){
                        auto monitor=material;monitor.unlit=program;
                        (program==42?snow_:test_)=uint32_t(scene.materials.size());
                        scene.materials.push_back(monitor);scene.materialNames.emplace_back("CRT video");
                    }
                }
                if(part>=0){models_[part].push_back(model);continue;}
                WorldObject b{};b.mesh=model.mesh;b.material=model.material;b.flags=model.flags;
                b.current=b.previous=Place(transform);b.origin=site_.At(transform.p);b.tileLayer=94;
                const auto& range=scene.meshes.ranges[model.mesh];
                b.boundRadius=range.bounds.w+float(V{range.bounds.x,range.bounds.y,range.bounds.z}.Length());
                if(pane>=0)glass.emplace_back(fixed.size(),pane);
                const auto strength=pane>=0?Resistance{2.,0,5.,.7}:m.emissionMetallic.w>.55f?
                    Resistance{0,0,4.8,.35}:Resistance{0,0,2.,.26};
                const auto vertex=[&](unsigned k){return transform.At(point(scene.meshes.vertices[scene.meshes.indices[k]].position));};
                for(auto k=range.firstIndex;k<range.firstIndex+range.indexCount;k+=3)
                    solid_.Add(vertex(k),vertex(k+1),vertex(k+2),unsigned(fixed.size()+16),strength,pane);
                fixed.push_back(b);
            }
        }
        solid_.Build();
        const auto ids=world_.CreateBatch(fixed);
        for(auto [index,pane]:glass)panes_.push_back({fixed[index],pane,ids[index]});
        for(int i=0;i<Shard+1;++i)if(i!=Drain&&i!=Feed&&i!=Video&&i!=Burner&&models_[i].empty())
            Fail("Missing workshop hand asset");
        if(!snow_||!test_||panes_.size()<5)Fail("Missing workshop screen or glazing");
    }
    Hit Cast(V o,V d,double length)const{
        Hit h{length};
        solid_.Cast(o,d,broken,h);
        for(int i=0;i<2;++i)ContactMesh::Cable(cables[i],i,o,d,h);
        uint32_t plant{};V n{};
        if(trees_.Bark(campus_,site_.At(o),site_.Dir(d),h.range,n,plant)){
            h.normal=site_.LocalDir(n);h.surface=plant|0x80000000u;h.material={0,0,1.6,.46};h.pane=h.line=-1;
        }
        if(ActivePlanetSoil&&d.y<-.05){
            auto p=o+d*h.range;
            for(int j=0;j<2;++j){
                auto floor=ActivePlanetSoil->Floor(site_.At(p));if(!floor)break;
                const double t=(site_.Local(*floor).y-o.y)/d.y;
                if(t<0.||t>h.range)break;
                p=o+d*t;
                const bool paved=ActivePlanetSoil->ExposedAsphalt(site_.At(p));
                h={t,{0,1,0},3,paved?Resistance{0,0,3.,.26}:Resistance{}};
            }
        }
        return h;
    }
    void Event(Result result){
        if(result==Result::None||(result==Result::Score&&clock_<nextSound_))return;
        sound_.Event(result);nextSound_=clock_+.14;
    }
    void Use(int side,bool down,bool press,double dt,double speed){
        const auto& hand=hands[side];
        auto& stroke=strokes_[side];
        const auto save=[&](Trace t){marks_[GpuTileKey::At(t.a,4.)].push_back(t);};
        auto& last=tip_[side];
        if(hand.held<0||hand.travel<.99||hand.held>=Feed||bodies[hand.held].joint!=Constraint::Free){
            last.reset();stroke.Finish(save);return;
        }
        const auto& b=bodies[hand.held];
        const auto tip=b.pose.At(b.workingEnd);
        const auto axis=unit(tip-hand.target);
        const auto delta=last?tip-*last:V{};last=tip;
        const bool swing=delta.Length()<.28&&delta.Length()>.005&&speed>.85&&clock_>action_[side];
        const auto from=tip-axis*.085;
        auto h=Cast(from,axis,.11+(down?.46:0.));
        V at=from+axis*h.range;
        if(swing){
            const auto sweep=Cast(tip-delta,unit(delta),delta.Length());
            if(sweep.surface){h=sweep;at=tip-delta+unit(delta)*h.range;}
        }
        if(h.surface&0x80000000u){
            bark_[side]=h.surface&0x7fffffffu;barkTime_[side]=clock_+1.5;
        }
        auto edge=b.edge;
        if(hand.held<=Bucket)edge.mass+=vessels[hand.held].litres;
        const bool digging=h.surface==3&&(hand.held==Spade||hand.held==Fork||hand.held==Bucket);
        const auto r=Contact(edge,h.material,press?3.1:swing?std::min(speed,8.):std::min(speed,.5),down);
        if(digging&&press)stroke.Finish(save);
        if(r==Result::Score)stroke.Sample(h.surface,at,h.normal,save);else stroke.Finish(save);
        if(r==Result::Break&&h.pane>=0){
            BreakPane(h.pane,at);
            std::vector<WorldRegistry::Change> edits;
            for(auto& pane:panes_)if(pane.glass==h.pane){pane.object.enabled=false;edits.push_back({pane.id,pane.object});}
            world_.ApplyBatch(edits,{},{});
        }
        if(r==Result::Sever&&h.line>=0)cables[h.line].Sever(at);
        if(r==Result::Break||r==Result::Sever)action_[side]=clock_+.21;
        if(press&&ActivePlanetSoil&&(digging||!h.surface)){
            if(hand.held==Spade&&shovel_.Use(*ActivePlanetSoil,site_.At(hand.target),site_.Dir(axis),1.45))Event(Result::Dig);
            if(hand.held==Bucket&&h.surface==3){
                auto& v=vessels[Bucket];
                v.Fill(-1000.*ActivePlanetSoil->ExchangeWater(site_.At(at),-(v.capacity-v.litres)*.001),15.);
            }
            if(hand.held==Fork&&h.surface==3){
                if(auto region=ActivePlanetSoil->Acquire(site_.At(at))){
                    const auto k=region->patch.Key(region->Local(site_.At(at)));
                    if(!region->patch.IsAsphalt(k)){
                        auto target=region->patch.ResolveTool({k.x+1,k.y});
                        if(target.patch)target.patch->Deposit(target.key,region->patch.Extract(k,.017));
                    }
                }
            }
        }
        if(hand.held==Hose&&down&&ActivePlanetSoil){
            const auto nozzle=b.pose.At(b.workingEnd);
            V previous=nozzle;
            for(int i=1;i<=28;++i){
                const double t=.05*i;
                auto at=nozzle+axis*(4.*t)-V{0,4.905*t*t,0};
                const auto delta=at-previous;
                Hit hit{delta.Length()};
                solid_.Cast(previous,unit(delta),broken,hit);
                if(hit.surface)at=previous+unit(delta)*hit.range;
                const auto ground=ActivePlanetSoil->Floor(site_.At(at));
                const double level=ground?site_.Local(*ground).y:0.;
                const auto receiver=Catch(at);
                const bool caught=receiver>=0&&at.y<=bodies[receiver].pose.p.y+height[receiver]+.05;
                const bool basin=std::abs(at.x+.48)<.19&&std::abs(at.z)<.17&&at.y<=.865;
                at.y=std::max(at.y,level);
                jets.push_back({previous,at});previous=at;
                if(!caught&&!basin&&!hit.surface&&at.y>level&&i<28)continue;
                double amount=.25*dt;
                if(caught)amount=vessels[receiver].Fill(amount,12.);
                if(basin){amount=sink.Fill(amount,12.);overflow+=amount;}
                if(amount>0.)ActivePlanetSoil->ExchangeWater(site_.At(basin?spill:at),amount*.001);
                break;
            }
        }
        if(r!=Result::Score||delta.Length()>.0015)feedback[side]=r;
        Event(r);
    }
    WorldPoint Block(V before,V after)const{
        auto p=site_.Local(after);if(p.Length()>8.||p.y>3.||p.y<0.)return after;
        const auto old=site_.Local(before);
        auto box=[&](double x,double z,double w,double d){
            w+=.16;d+=.16;
            if(std::abs(p.x-x)>=w||std::abs(p.z-z)>=d)return;
            if(std::abs(old.x-x)-w>std::abs(old.z-z)-d)p.x=x+std::copysign(w,old.x-x);
            else p.z=z+std::copysign(d,old.z-z);
        };
        box(.42,.475,2.66,.05);box(.42,0,2.58,.36);
        for(double x:{-1.61,3.1})box(x,-1.82,.068,.068);
        for(double x:{-5.09,-2.67})box(x,.12,.05,1.54);
        box(-3.88,1.65,1.22,.05);
        for(double x:{-4.75,-3.01})box(x,-1.40,.38,.06);
        if(bodies[Door].setting<.54)box(-3.88,-1.4,.5,.06);
        return site_.At(p);
    }
    void Draw(RenderScene& scene,const FrameInput& in)const{
        const auto eye=site_.Local(point(in.head.p)+in.headResidual);
        const auto distance=eye.Length();
        const auto show=[&](int id,Frame frame,V size={1,1,1},uint32_t material=Invalid){
            const auto pose=Place(frame);
            for(auto& m:models_[id]){
                RenderObject obj{};obj.mesh=m.mesh;obj.material=material==Invalid?m.material:material;
                obj.current=obj.previous=pose;obj.scale=vec(size);obj.flags=m.flags|NoCollision;
                scene.AttachOrigin(scene.objects.size(),site_.At(frame.p));scene.objects.push_back(obj);
            }
        };
        const auto beam=[&](int part,V a,V b,double width){
            const auto u=unit(b-a);
            if((b-a).Length()<.0001)return;
            const auto v=unit(cross(std::abs(u.y)<.9?V{0,1,0}:V{0,0,1},u));
            show(part,{(a+b)*.5,u,v,cross(u,v)},{(b-a).Length()+width*.34,width,width});
        };
        for(int i=0;i<Count;++i){
            auto& b=bodies[i];
            if(!b.enabled||(b.pose.p-eye).Length()>85.)continue;
            show(i>=Shard?Shard:i,b.pose,i==Rock?V{.105,.134,.108}:V{1,1,1});
        }
        const auto mark=[&](const Trace& s){
            if((s.a-eye).Length()>12.)return;
            const auto n=s.normal;
            const bool wood=(s.surface&0x80000000u)!=0;
            const auto u=unit(s.b-s.a);
            if(dot(u,u)<.99)return;
            const auto w=unit(cross(u,n));
            const auto width=wood?.0045:.0032;
            show(wood?Nick:s.surface==3?Scar:Gouge,
                {(s.a+s.b)*.5+n*.00055,u,cross(w,u),w},
                {(s.b-s.a).Length()+.001,.001,width});
        };
        for(const auto& [page,lines]:marks_)if((page.Center(4.)-eye).Length()<16.)
            for(const auto& m:lines)mark(m);
        for(auto& s:strokes_)if(s.Current())mark(*s.Current());
        if(shovel_.Volume()>0.)show(Earth,{bodies[Spade].pose.At({0,.143,-.042})},{.19,.16,.16});
        if(distance<80.){
            const Frame tv{{2.39,.87,-.16}};
            show(Screen,tv,{1,1,1},Powered()?(cables[1].joined?test_:snow_):Invalid);
            if(Powered())show(Led,tv);
            show(Plug,{{0,bodies[Drain].setting*.068,0}});
            show(Powered()?Lamp:Bulb,{{.27,2.16,-.74}},{.075,.099,.075});
            if(Powered()){
                SceneLight l{};l.position=vec(site_.At({.27,2.075,-.74}));
                l.color={1,.79f,.52f};l.power=19.f;l.radius=5.f;l.id=0x19400001u;
                scene.lights.push_back(l);scene.lightCount=uint32_t(scene.lights.size());
            }
            if(Heat()>.08)show(Coil,{stove});
            beam(Insulation,{1.29,1.33,.325},{1.29,2.37,.325},.021);
            beam(Insulation,{1.29,2.37,.325},{.27,2.59,-.74},.018);
            for(int i=0;i<2;++i){
                const auto& cable=cables[i];
                const auto m=cable.Split();
                beam(Insulation,cable.b,i?V{2.51,.88,.14}:V{2.22,.88,.28},.014);
                for(double s:{-1.,1.}){
                    const auto end=cable.joined?m:m+V{s*.049,-.033,0};
                    beam(i?SignalCord:PowerCord,s<0?cable.a:cable.b,end,.016);
                    beam(cable.joined?Insulation:Core,end,end+V{(cable.joined?.026:-.038)*s,-.005,0},cable.joined?.021:.006);
                }
            }
        }
        if(distance<18.){
            if(sink.litres>.01){
                const auto f=sink.litres/sink.capacity;
                show(Pool,{{-.48,.708+.158*f,0}},{.18+.019*f,1,.16+.019*f});
            }
            if(overflow>0.){
                for(int i=-3;i<=3;++i){
                    const V p=spill+V{.011*i,0,0};
                    beam(FallSheet,{p.x,.867,-.175},p,.012);
                    beam(FallSheet,p,p+V{.003*std::sin(clock_*21+i),-.86,-.052},.011);
                }
            }
            const auto tail=bodies[Hose].pose.At(coupler),start=reel+coupler;
            const double span=(tail-start).Length();
            if(span>.012){
                auto previous=start;
                for(int j=1;j<=16;++j){
                    const double t=j/16.;
                    auto at=mix(start,tail,t);
                    at.y=std::max(.011,at.y-std::min(.85,span*.38)*4.*t*(1.-t));
                    beam(HoseLine,previous,at,.021);
                    previous=at;
                }
            }
            for(size_t j=0;j<jets.size();++j){
                const auto& jet=jets[j];
                const auto p=jet.from,q=jet.to;
                if((p-q).Length()<.001)continue;
                if(std::hypot(p.x-q.x,p.z-q.z)<.001)show(Stream+int(clock_*24.)%3,{p},{1,std::abs(p.y-q.y),1});
                else beam(FallSheet,p,q,.012);
                if(j+1<jets.size()&&(q-jets[j+1].from).Length()<.001)continue;
                for(int i=0;i<9;++i){
                    const double t=std::fmod(clock_*4.+i*.618,1.),a=i*2.4;
                    show(Drop,{q+V{.049*t*std::cos(a),.128*t*(1.-t),.049*t*std::sin(a)}},{.003,.005,.003});
                }
            }
        }
        for(int i=0;i<3;++i){
            const auto& v=vessels[i];const auto& b=bodies[i].pose;
            const double h=.014+(height[i]-.016)*v.litres/v.capacity;
            if(v.litres>.001&&i!=Kettle)show(WaterDisk,{b.At({0,h,0})},{radius[i],1,radius[i]});
            if(v.pasta)show(v.cooked>=1.?Meal:Food,{b.At({0,h,0})});
        }
        if(served)show(Meal,{bodies[Plate].pose.At({0,.019,0})});
        for(auto& hand:hands)if(hand.focus>=0&&hand.held<0){
            const auto p=hand.target,u=unit(eye-p);
            const auto at=p+u*.021;
            const double pulse=.5+.5*std::sin(clock_*7.);
            const auto right=unit(cross(u,V{0,1,0}))*(.009+.012*pulse);
            const auto up=cross(right,u);
            for(auto a:{right,up})beam(Glint,at-a,at+a,.0024);
            if(scene.microLights.size()<MicroLightCapacity){
                MicroLight light{};light.position=vec(site_.At(at+u*.024));light.range=.125f;
                light.power=float(.004+.016*pulse);scene.microLights.push_back(light);
            }
        }
        scene.count=uint32_t(scene.objects.size());
    }
public:
    WorkshopSession(SceneData& scene,WorldRegistry& world,BuildingCampus& campus,const TreeClimbing& trees,
                    const std::filesystem::path& folder):world_(world),campus_(campus),trees_(trees){
        const auto& w=KenogamiSurvey::Works();
        site_={campus.Territory().Body().center+KenogamiSurvey::LotPoint(0,0),w.along,unit(w.center),w.across};
        Import(scene,folder);
        campus_.SetFixtureContact([this](V a,V b){return Block(a,b);});
    }
    ~WorkshopSession(){campus_.SetFixtureContact({});}
    RenderContributions Bind(RenderContributions base){
        base_=base;
        base.context=this;
        base.appendContext=[](void* p,RenderScene& s,const FrameInput& in,double t){
            auto& self=*static_cast<WorkshopSession*>(p);
            if(self.base_.appendContext)self.base_.appendContext(self.base_.context,s,in,t);
            self.Draw(s,in);
        };
        if(base.lightContext)base.lightContext=[](void* p,SceneLight& l,double t){
            auto& self=*static_cast<WorkshopSession*>(p);self.base_.lightContext(self.base_.context,l,t);
        };
        if(base.residentTiles)base.residentTiles=[](void* p){
            auto& self=*static_cast<WorkshopSession*>(p);return self.base_.residentTiles(self.base_.context);
        };
        return base;
    }
    std::array<uint32_t,2> BarkTargets(std::array<uint32_t,2> ids)const{
        for(int i=0;i<2;++i)if(!ids[i]&&clock_<barkTime_[i])ids[i]=bark_[i];
        return ids;
    }
    std::array<Result,2> feedback{};
    unsigned grabbed{},released{};
    unsigned Tick(XRFrame& frame,bool live){
        feedback={};grabbed=released=0;
        auto& in=frame.input;
        const auto& a=StandardVrActions();
        const auto now=in.worldTime>=0?in.worldTime:in.time;
        const double elapsed=last_<0?0.:now-last_;last_=now;
        const bool reset=!live||in.pauseFrame||elapsed>.25||elapsed<0||revision_!=in.trackingRevision;
        revision_=in.trackingRevision;
        const double dt=in.pauseFrame?0.:std::clamp(elapsed,0.,.1);clock_+=dt;
        unsigned claims=0;
        Fixtures();
        Fall(dt,[&](V p){
            if(ActivePlanetSoil)if(auto ground=ActivePlanetSoil->Floor(site_.At(p)))return site_.Local(*ground).y;
            return 0.;
        });
        Water(dt,[&](V p,double litres){
            if(ActivePlanetSoil)ActivePlanetSoil->ExchangeWater(site_.At(p),litres*.001);
        });
        for(int i=0;i<2;++i){
            auto& hand=hands[i];
            const auto& raw=in.PoseState(a.handPose,i);
            const auto& aim=in.PoseState(a.aimPose,i);
            const auto low=raw.positionLow;
            const auto start=site_.Local(point(raw.pose.p)+V{low.x,low.y,low.z});
            const auto dir=site_.LocalDir(point(TransformDirection({0,0,1},Matrix(aim.pose))));
            const auto up=site_.LocalDir(point(TransformDirection({0,1,0},Matrix(aim.pose))));
            const double roll=dot(point(raw.angularVelocity),site_.Dir(dir))*dt;
            const bool tracked=!reset&&raw.tracked&&aim.tracked&&(!i||frame.rightTool==RightHandTool::Empty);
            const bool wasHolding=hand.held>=0&&hand.travel>=.99;
            if(!tracked&&!reset&&wasHolding&&(!raw.tracked||!aim.tracked)&&(lost_[i]+=dt)<.13){
                claims|=1u<<i;tip_[i].reset();continue;
            }
            lost_[i]=0.;
            hand.Step(bodies,i,{Frame::Aim(start,dir,up),in.Analog(a.grab,i),roll,tracked},dt);
            if(hand.focus>=0)claims|=1u<<i;
            if(hand.held>=0){
                if(frame.glovePoses[i]){
                    const auto delta=site_.At(hand.glove)-site_.At(start);
                    const auto p=point(frame.glovePoses[i]->p)+V{low.x,low.y,low.z}+delta;
                    const auto split=SplitPosition(p);
                    frame.glovePoses[i]->p={split.high.x,split.high.y,split.high.z};
                    frame.gloveLow[i]=split.low;
                }
                if(hand.travel>.98&&(hand.held==Feed||hand.held==Video)&&cables[hand.held-Feed].Twist(roll*1.6)){
                    Event(Result::Join);hand.Release(bodies);
                }
                if(hand.held==Box&&!bodies[Box].enabled)hand.Release(bodies);
            }
            const auto trigger=i?a.secondary:a.primary;
            const auto lever=hand.held>=0?bodies[hand.held].workingEnd-bodies[hand.held].handles[hand.slot]:V{};
            const double speed=point(raw.velocity).Length()+point(raw.angularVelocity).Length()*lever.Length();
            Use(i,in.Down(trigger,i),in.Pressed(trigger,i),dt,speed);
            const bool holding=hand.held>=0&&hand.travel>=.99;
            if(wasHolding&&!holding)released|=1u<<i;
            if(!wasHolding&&holding)grabbed|=1u<<i;
        }
        // A second person can work on the same open lead while the VR user cooks.
        if(!reset&&!cables[1].joined&&bodies[Video].owner<0&&clock_>=nextPad_){
            XINPUT_STATE pad{};
            if(XInputGetState(0,&pad)!=ERROR_SUCCESS)nextPad_=clock_+1.;
            else if(cables[1].Twist(dt*1.7*pad.Gamepad.bRightTrigger/255.))Event(Result::Join);
        }
        const auto eye=site_.Local(point(in.head.p)+in.headResidual);
        const auto gain=[&](V p){return reset?0.f:.18f/float(1.+dot(eye-p,eye-p)*.53);};
        sound_.Ambient(Powered()&&!cables[1].joined?gain({2.39,1.08,-.16}):0.f,
            gain(outlet)*float(flow*1.9)+(vessels[Pot].temperature>95?gain(stove):0.f));
        return claims;
    }
};
}

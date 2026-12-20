#pragma once
#include "BuildingCampus.h"
#include "PlanetReception.h"
#include "UrbanServices.h"
#include "UrbanBuildingTool.h"
#include <map>
#include <set>
#include <cfloat>
namespace OASIS {
// Native resident geometry, shared asset meshes, deterministic km-square recipe.
class ReceptionContent {
    using Grid=ReceptionGrid;
    struct Key {
        int axis{},sign{};int64_t u{},v{};
        bool operator<(const Key& b)const{
            if(axis!=b.axis)return axis<b.axis;if(sign!=b.sign)return sign<b.sign;
            if(u!=b.u)return u<b.u;return v<b.v;
        }
    };
    Planet body_;
    uint32_t box_{},materials_[3]{};
    std::vector<RenderObject> lamp_;
    struct StreetAsset { std::vector<RenderObject> parts; std::vector<float> radii; XMFLOAT3 center{}; float bottom{},top{}; };
    StreetAsset sidewalk_,corner_,shelter_,hydrant_,shed_,regard_,regardFrame_,bench_,mailbox_,bin_;
    StreetAsset pole_,transformer_,span_,cobra_,grate_;
    std::vector<SceneLight> sodium_;
    StreetAsset subscribers_[2],head_,wire_,conduit_;
    Drops::Network network_;
    std::vector<uint64_t> subscribersLive_,geometry_;
    std::vector<GpuTileKey> missingPages_;
    Key arrival_{};
    bool urbanFreeplay_{};
    bool IsArrival(Key k)const{return !(k<arrival_)&&!(arrival_<k);}
    static constexpr double LampInset=6./Grid::Spacing;
    std::optional<WorldPoint> LampPoint(Key k)const{return Point(k,LampInset,LampInset);}
    std::map<Key,std::vector<uint64_t>> live_;
    WorldPoint last_{};
    double lastReach_{-1.};
    RenderContributions base_{};
    static void Set(WorldPoint& p,int a,double v){if(a==0)p.x=v;else if(a==1)p.y=v;else p.z=v;}
    std::optional<WorldPoint> Point(Key k,double u,double v)const{
        WorldPoint p=body_.center;
        const int a=Grid::First(k.axis),b=Grid::Second(k.axis);
        Set(p,a,(double(k.u)+u)*Grid::Spacing);
        Set(p,b,(double(k.v)+v)*Grid::Spacing);
        auto d=p-body_.center;
        const double rest=Planet::Radius*Planet::Radius-d.x*d.x-d.y*d.y-d.z*d.z;
        if(rest<0.)return {};
        Set(p,k.axis,Grid::Coordinate(body_.center,k.axis)+k.sign*std::sqrt(rest));
        if(Grid::Axis(p-body_.center)!=k.axis)return {};
        return PlanetSurface{body_,TerritorialCatalog::Side*.5}.RadialContact(p);
    }
    static XMMATRIX Basis(WorldPoint up){
        const auto n=XMVectorSet(float(up.x),float(up.y),float(up.z),0.f);
        const auto axis=std::abs(up.z)<.9?XMVectorSet(0,0,1,0):XMVectorSet(1,0,0,0);
        const auto right=XMVector3Normalize(XMVector3Cross(n,axis));
        const auto forward=XMVector3Cross(right,n);
        return XMMATRIX(right,n,forward,XMVectorSet(0,0,0,1));
    }
    static StreetAsset LoadStreetAsset(SceneData& scene,const wchar_t* env,bool installed=false){
        const auto label=std::filesystem::path(env).string();
        try{
        std::wstring path;
        if(installed)path=AssetPath(env);
        else{
            const DWORD count=GetEnvironmentVariableW(env,nullptr,0);
            if(!count)throw std::runtime_error("missing staged asset path");
            path.resize(count);
            const DWORD length=GetEnvironmentVariableW(env,path.data(),count);
            if(!length||length>=count)throw std::runtime_error("invalid staged asset path");
            path.resize(length);
        }
        auto source=LoadSceneGLTF(path,false,false);
        if(source.objects.empty())throw std::runtime_error("no street geometry");
        if(installed)for(size_t i=0;i<source.materialNames.size();++i){
            auto& m=source.materials[i];
            if(source.materialNames[i]=="Fut fendille"){
                m.unlit=19u;m.heightUvScale={.008f,0.f};
            }else if(source.materialNames[i]=="SHP refracteur"){
                m.unlit=20u;m.emissionMetallic={5.f,2.05f,.40f,0.f};
            }
        }
        const bool warnings=source.assetDegraded;
        XMFLOAT3 lo{FLT_MAX,FLT_MAX,FLT_MAX},hi{-FLT_MAX,-FLT_MAX,-FLT_MAX};
        for(const auto& part:source.objects){
            if(part.flags&(DynamicObject|DeformedObject))throw std::runtime_error("street asset is not rigid");
            const auto& range=source.meshes.ranges.at(part.mesh);
            for(uint32_t i=range.firstVertex;i<range.firstVertex+range.vertexCount;++i){
                auto p=source.meshes.vertices[i].position;
                p=TransformPoint({p.x*part.scale.x,p.y*part.scale.y,p.z*part.scale.z},Matrix(part.current));
                lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
            }
        }
        StreetAsset result;
        result.center=Scale(Add(lo,hi),.5f);result.bottom=lo.y;result.top=hi.y;
        for(const auto& part:source.objects){const auto b=source.meshes.ranges.at(part.mesh).bounds;result.radii.push_back(std::max(.001f,b.w+Length({b.x,b.y,b.z})));}
        const auto offsets=AppendRigidAsset(scene,static_cast<const SceneData&>(source));
        result.parts=std::move(source.objects);
        for(auto& part:result.parts){part.mesh+=offsets.firstMesh;part.material+=offsets.firstMaterial;}
        char line[256];std::snprintf(line,sizeof(line),"urban_street_asset=%s status=installed parts=%zu asset_warnings=%u\r\n",label.c_str(),result.parts.size(),unsigned(warnings));DiagnosticLine(line);
        return result;
        }catch(const std::bad_alloc&){throw;}
        catch(const std::exception& error){
            const auto line=std::string("asset_unavailable source=urban_street asset=")+label+" reason="+error.what()+"\r\n";
            DiagnosticLine(line.c_str());return {};
        }
    }
    void PlaceStreet(const StreetAsset& asset,Key k,double x,double z,float yaw,bool centered,
                     std::vector<WorldObject>& objects,float stretch=1.f,bool flush=false)const{
        if(asset.parts.empty())return;
        const auto point=Point(k,x/Grid::Spacing,z/Grid::Spacing);if(!point)return;
        // Original curb origin is road level. For stand-alone props use the
        // actual mesh base, and for manholes align the visible lid to asphalt.
        // Publish this local neighbourhood with absolute metre poses, as the
        // original street kit did, rather than a second relative transform.
        const auto up=body_.Up(*point);
        auto contact=*point;
        if(k.axis==1&&k.sign>0){
            if(auto h=PlanetSurface{body_,TerritorialCatalog::Side*.5}.ContactHeight(contact))contact.y=*h;
        }
        const float lift=centered&&!flush?float(Grid::UrbanWalkLift(contact,body_)):0.f;
        const float offset=flush?-asset.top+.003f:centered?-asset.bottom-.008f:0.f;
        const auto local=XMMatrixTranslation(centered?-asset.center.x*stretch:0.f,offset+lift,
                                             centered?-asset.center.z:0.f);
        const auto basis=XMMatrixRotationY(yaw)*Basis(up);
        const auto root=local*basis*XMMatrixTranslation(float(contact.x),float(contact.y),float(contact.z));
        size_t index=0;
        for(const auto& part:asset.parts){
            auto pose=part.current;pose.p.x*=stretch;
            WorldObject o{};
            o.current=FromMatrix(Matrix(pose)*root);o.previous=o.current;
            o.scale={part.scale.x*stretch,part.scale.y,part.scale.z};
            o.mesh=part.mesh;o.material=part.material;o.flags=part.flags;
            o.boundRadius=asset.radii.at(index++);objects.push_back(o);
        }
    }
    // Assets share a survey datum, not their bounding-box center. In
    // particular the crossarm, tank, wire and mast must never be recentered.
    static void Instance(std::vector<WorldObject>& objects,const StreetAsset& asset,WorldPoint origin,
                         FXMMATRIX basis,XMFLOAT3 scale={1.f,1.f,1.f}){
        for(size_t i=0;i<asset.parts.size();++i){
            const auto& part=asset.parts[i];
            WorldObject o{};o.origin=origin;
            o.current=FromMatrix(Matrix(part.current)*basis);o.previous=o.current;
            o.scale={part.scale.x*scale.x,part.scale.y*scale.y,part.scale.z*scale.z};
            o.mesh=part.mesh;o.material=part.material;o.flags=part.flags;
            o.boundRadius=asset.radii[i];objects.push_back(o);
        }
    }
    void BuildServices(Key k,std::vector<WorldObject>& objects){
        using namespace UrbanServices;
        sodium_.clear();
        const PlanetSurface surface{body_,TerritorialCatalog::Side*.5};
        const auto contact=[&](double x,double z){
            WorldPoint p{double(k.u)*Block+x,body_.center.y+Planet::Radius,double(k.v)*Block+z};
            p.y=surface.ContactHeight(p).value_or(body_.TangentHeight(p.x,p.z));
            return p;
        };
        network_=Drops::Streets(contact);
        const auto place=[&](const StreetAsset& asset,WorldPoint origin,FXMMATRIX basis){
            Instance(objects,asset,origin,basis);
        };
        const size_t start=objects.size();
        for(const auto& site:Layout()){
            const auto x=site.x,z=site.z;
            const auto p=contact(x,z);
            const auto up=body_.Up(p);
            const auto basis=Basis(up);
            const auto yaw=site.alongX?XM_PIDIV2:XM_PI;
            switch(site.kind){
            case Kind::Pole:
                place(pole_,p,basis);
                if(site.transformer&&!pole_.parts.empty())place(transformer_,p,basis);
                break;
            case Kind::Span:{
                if(pole_.parts.empty())break;
                const auto a=contact(x,z-Pitch*.5),b=contact(x,z+Pitch*.5);
                // Chord pitch follows the two supports. The local sag is in the mesh.
                place(span_,(a+b)*.5,XMMatrixRotationX(float(-std::atan2(b.y-a.y,Pitch))));
                break;
            }
            case Kind::Lamp:{
                if(cobra_.parts.empty())break;
                const auto foot=p+up*Grid::UrbanWalkLift(p,body_);
                const auto pose=XMMatrixRotationY(yaw)*basis;
                place(cobra_,foot,pose);
                const auto d=TransformDirection({float(LensReach),float(LensHeight-.035),0.f},pose);
                SceneLight light{};
                light.position={float(foot.x+d.x),float(foot.y+d.y),float(foot.z+d.z)};
                light.direction={float(-up.x),float(-up.y),float(-up.z)};
                light.color={1.f,.41f,.08f};light.power=1450.f;light.radius=30.f;
                light.outerCos=.26f;light.innerCos=.50f;
                light.id=0x48000000u+uint32_t(sodium_.size());sodium_.push_back(light);
                break;
            }
            case Kind::Hydrant:
                // PATCH-002 includes a buried inlet. Origin at grade, +Z GLTF
                // becomes -Z locally. Turn the main outlet toward the lane.
                place(hydrant_,p,XMMatrixRotationY(site.alongX?XM_PI:-XM_PIDIV2)*basis);
                break;
            case Kind::Grate:
                place(grate_,p+up*.004,XMMatrixRotationY(yaw)*basis);
                break;
            }
        }
        char line[192];
        std::snprintf(line,sizeof(line),"urban_services area_m2=1000000 span_m=%.4f sodium=%zu parts=%zu\r\n",
            Pitch,sodium_.size(),objects.size()-start);
        DiagnosticLine(line);
    }
    void BuildBlock(Key k,std::vector<WorldObject>& objects){
        constexpr float half=float(Grid::Spacing*.5),curb=half-float(Grid::RoadHalf),r=2.15f;
        struct Side {float x,z,yaw,length;};
        const std::array<Side,4> sides{{{curb-r,curb,XM_PI,2*(curb-r)},
            {-curb,curb-r,XM_PIDIV2,2*(curb-r)},{-curb+r,-curb,0.f,2*(curb-r)},
            {curb,-curb+r,-XM_PIDIV2,2*(curb-r)}}};
        for(const auto& side:sides){
            const auto count=std::max(1u,unsigned(std::lround(side.length/1.2f)));
            const float step=side.length/count,dx=std::cos(side.yaw),dz=-std::sin(side.yaw);
            for(unsigned i=0;i<count;++i)
                PlaceStreet(sidewalk_,k,half+side.x+dx*step*i,half+side.z+dz*step*i,
                            side.yaw,false,objects,step/1.2f);
            PlaceStreet(corner_,k,half+side.x+dx*side.length,half+side.z+dz*side.length,
                        side.yaw,false,objects);
        }
        PlaceStreet(shelter_,k,8.5,34.,XM_PIDIV2,true,objects);
        BuildServices(k,objects);
        PlaceStreet(shed_,k,half,half,0.f,true,objects);
        PlaceStreet(bench_,k,7.4,45.,XM_PIDIV2,true,objects);
        PlaceStreet(bin_,k,7.4,49.,0.f,true,objects);
        PlaceStreet(mailbox_,k,8.,82.,XM_PIDIV2,true,objects);
        // PATCH-007 common frame and solid sewer lid share the same road contact.
        for(const double z:{17.,110.,250.}){
            PlaceStreet(regardFrame_,k,1.8,z,0.f,true,objects,1.f,true);
            PlaceStreet(regard_,k,1.8,z,0.f,true,objects,1.f,true);
        }
    }
    void Build(Key k,std::vector<WorldObject>& objects){
        if(ReceptionHasLamps()&&!urbanFreeplay_)if(auto point=LampPoint(k)){
            const auto basis=Basis(body_.Up(*point));
            for(const auto& part:lamp_){
                WorldObject o{};
                o.origin=*point;o.current=FromMatrix(Matrix(part.current)*basis);o.previous=o.current;
                o.scale=part.scale;o.mesh=part.mesh;o.material=part.material;o.flags=part.flags;
                o.boundRadius=15.f;objects.push_back(o);
            }
        }
        if(urbanFreeplay_&&IsArrival(k))BuildBlock(k,objects);
        const uint32_t salt=uint32_t(k.axis*2+(k.sign>0))*65537u;
        if(!urbanFreeplay_&&ReceptionHasOffices())for(unsigned j=0;j<2;++j){
            const double u=(j?.55:.08)+.37*Grid::Unit(k.u,k.v,salt+20u+j);
            const double v=.08+.84*Grid::Unit(k.u,k.v,salt+30u+j);
            auto point=Point(k,u,v);if(!point)continue;
            const auto up=body_.Up(*point);
            const float width=float(14.+26.*Grid::Unit(k.u,k.v,salt+40u+j));
            const float height=float(12.+60.*Grid::Unit(k.u,k.v,salt+50u+j));
            const float depth=float(14.+22.*Grid::Unit(k.u,k.v,salt+60u+j));
            const float yaw=float(XM_2PI*Grid::Unit(k.u,k.v,salt+70u+j));
            WorldObject o{};o.origin=*point+up*(height*.5-.15);
            o.current=FromMatrix(XMMatrixRotationY(yaw)*Basis(up));o.previous=o.current;
            o.mesh=box_;o.material=materials_[Grid::Hash(k.u,k.v,salt+80u+j)%3u];
            o.scale={width,height,depth};o.boundRadius=.8660254f;objects.push_back(o);
        }
    }
public:
    ReceptionContent(SceneData& scene,const BuildingCampus& campus):body_(campus.Territory().Body()){
        urbanFreeplay_=UrbanReception();
        if(urbanFreeplay_){
            const auto p=campus.ReceptionSpawn();const WorldPoint spawn{p.x,p.y,p.z};
            const auto up=body_.Up(spawn);const int axis=Grid::Axis(up);
            arrival_={axis,Grid::Coordinate(up,axis)>0.?1:-1,
                SectorIndex(Grid::Coordinate(spawn,Grid::First(axis))+.1,Grid::Spacing),
                SectorIndex(Grid::Coordinate(spawn,Grid::Second(axis)),Grid::Spacing)};
            sidewalk_=LoadStreetAsset(scene,L"OASIS_SIDEWALK_MODEL");
            corner_=LoadStreetAsset(scene,L"OASIS_SIDEWALK_CORNER");
            shelter_=LoadStreetAsset(scene,L"OASIS_SHELTER_MODEL");
            hydrant_=LoadStreetAsset(scene,L"OASIS_HYDRANT_MODEL");
            shed_=LoadStreetAsset(scene,L"OASIS_SHED_MODEL");
            regard_=LoadStreetAsset(scene,L"OASIS_REGARD_MODEL");
            regardFrame_=LoadStreetAsset(scene,L"OASIS_REGARD_FRAME");
            bench_=LoadStreetAsset(scene,L"OASIS_BENCH_MODEL");
            mailbox_=LoadStreetAsset(scene,L"OASIS_MAILBOX_MODEL");
            bin_=LoadStreetAsset(scene,L"OASIS_BIN_MODEL");
            pole_=LoadStreetAsset(scene,L"urban1994/hq-bois.glb",true);
            transformer_=LoadStreetAsset(scene,L"urban1994/hq-cuve.glb",true);
            span_=LoadStreetAsset(scene,L"urban1994/hq-portee.glb",true);
            cobra_=LoadStreetAsset(scene,L"urban1994/cobra-shp.glb",true);
            subscribers_[0]=LoadStreetAsset(scene,L"urban1994/abonne-1978.glb",true);
            subscribers_[1]=LoadStreetAsset(scene,L"urban1994/abonne-1991.glb",true);
            head_=LoadStreetAsset(scene,L"urban1994/tete-mat.glb",true);
            wire_=LoadStreetAsset(scene,L"urban1994/fil.glb",true);
            conduit_=LoadStreetAsset(scene,L"urban1994/conduit.glb",true);
            grate_=LoadStreetAsset(scene,L"urban1994/puisard.glb",true);
            DiagnosticLine("urban_reception block_count=1 street_spacing_m=402.336 sidewalk=PATCH008 shelter=PATCH010 hydrant=PATCH002 shed=PATCH016\r\n");
        }
        if(!urbanFreeplay_&&ReceptionHasOffices()){
        box_=AppendBuildingBox(scene);
        const XMFLOAT3 colors[]={{.28f,.31f,.34f},{.42f,.35f,.26f},{.18f,.23f,.26f}};
        for(unsigned i=0;i<3;++i){
            AssetMaterial m{};m.colorRoughness={colors[i].x,colors[i].y,colors[i].z,.78f};
            materials_[i]=uint32_t(scene.materials.size());scene.materials.push_back(m);
            scene.materialNames.emplace_back("Reception building");
        }
        }
        if(urbanFreeplay_||!ReceptionHasLamps())return;
        const DWORD count=GetEnvironmentVariableW(L"OASIS_LAMP_GLB",nullptr,0);
        if(!count)Fail("Reception lamp asset absent");
        std::wstring path(count,L'\0');
        const DWORD length=GetEnvironmentVariableW(L"OASIS_LAMP_GLB",path.data(),count);
        if(!length||length>=count)Fail("Reception lamp path");
        path.resize(length);
        auto asset=LoadSceneGLTF(path,false,false);
        if(asset.objects.empty())Fail("Reception lamp has no geometry");
        for(size_t i=0;i<asset.materialNames.size();++i)
            if(asset.materialNames[i]=="ampoule_ambre")asset.materials[i].emissionMetallic={7.f,2.6f,.38f,0.f};
        const auto offsets=AppendRigidAsset(scene,static_cast<const SceneData&>(asset));
        lamp_=std::move(asset.objects);
        for(auto& part:lamp_){part.mesh+=offsets.firstMesh;part.material+=offsets.firstMaterial;}
    }
    RenderContributions Bind(RenderContributions base){
        base_=base;
        base.context=this;
        base.appendContext=[](void* context,RenderScene& render,const FrameInput& input,double time){
            const auto& self=*static_cast<ReceptionContent*>(context);
            if(self.base_.appendContext)self.base_.appendContext(self.base_.context,render,input,time);
            if(!ReceptionHasLamps())return;
            const auto p=input.head.p;
            const auto eye=WorldPoint{p.x,p.y,p.z}+input.headResidual;
            if(self.urbanFreeplay_){
                const float on=StreetSodiumIntensity(input.skyTime);
                if(on<=0.f||!self.live_.contains(self.arrival_))return;
                for(auto light:self.sodium_){
                    const auto& p=light.position;
                    const auto delta=WorldPoint{p.x,p.y,p.z}-eye;
                    const double d2=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;
                    if(d2>=110.*110.)continue;
                    light.power*=on*float(std::min(1.,(110.-std::sqrt(d2))/30.));
                    render.lights.push_back(light);
                }
                render.lightCount=uint32_t(render.lights.size());
                return;
            }
            const auto up=self.body_.Up(eye);
            const int axis=Grid::Axis(up),sign=Grid::Coordinate(up,axis)>0.?1:-1;
            const auto u=SectorIndex(Grid::Coordinate(eye,Grid::First(axis)),Grid::Spacing);
            const auto v=SectorIndex(Grid::Coordinate(eye,Grid::Second(axis)),Grid::Spacing);
            // Match the original native lamp's optical support, not a population cap.
            for(int i=-1;i<=1;++i)for(int j=-1;j<=1;++j){
                const Key key{axis,sign,u+i,v+j};
                if(!self.live_.contains(key))continue;
                auto point=self.LampPoint(key);
                if(!point||(*point-eye).Length()>35.)continue;
                const auto normal=self.body_.Up(*point);
                const auto offset=TransformDirection({.886f,3.565f,0.f},Basis(normal));
                const auto pos=*point+WorldPoint{offset.x,offset.y,offset.z};
                SceneLight light{};
                light.position={float(pos.x),float(pos.y),float(pos.z)};
                light.direction={float(-normal.x),float(-normal.y),float(-normal.z)};
                light.color={1.f,.58f,.23f};light.power=620.f;light.radius=30.f;
                light.outerCos=.14f;light.innerCos=.42f;
                light.id=0x40000000u|(Grid::Hash(key.u,key.v,uint32_t(axis*2+(sign>0)))&0x0fffffffu);
                render.lights.push_back(light);
            }
            render.lightCount=uint32_t(render.lights.size());
        };
        if(base.lightContext)base.lightContext=[](void* p,SceneLight& light,double time){
            const auto& self=*static_cast<ReceptionContent*>(p);
            self.base_.lightContext(self.base_.context,light,time);
        };
        if(base.residentTiles)base.residentTiles=[](void* p){
            const auto& self=*static_cast<ReceptionContent*>(p);
            return self.base_.residentTiles(self.base_.context);
        };
        return base;
    }
    void Connections(WorldRegistry& world,const BuildingCampus& campus,const SceneData& scene,const UrbanTreeContact& contact){
        if(!urbanFreeplay_)return;
        if(!live_.contains(arrival_)){
            if(!subscribersLive_.empty())world.ApplyBatch({},subscribersLive_,{},{},{},true);
            subscribersLive_.clear();geometry_.clear();missingPages_.clear();return;
        }
        const auto& letters=campus.Letters();
        bool changed=letters.size()!=geometry_.size();
        for(size_t i=0;!changed&&i<letters.size();++i)changed=geometry_[i]!=letters[i]->GeometryRevision();
        if(!changed){
            if(missingPages_.empty())return;
            if(scene.forestPopulation&&std::none_of(missingPages_.begin(),missingPages_.end(),
                [&](const auto& key){return scene.forestPopulation->pages.contains(key);}))return;
        }
        missingPages_.clear();
        std::vector<Drops::Building> lots;
        geometry_.clear();
        for(const auto& letter:letters){
            const auto o=letter->PlacementOrigin();
            lots.push_back(Drops::Survey(letter->Definition(),letter->GroundSector(),{o.x,o.y,o.z},letter->PlacementYaw()));
            geometry_.push_back(letter->GeometryRevision());
        }
        std::vector<WorldObject> added;
        for(const auto& b:lots){
            std::vector<Drops::Crown> trees;
            const bool ready=contact.SurveyDrops(scene,b,trees,missingPages_);
            const bool complete=ready&&!pole_.parts.empty()&&!span_.parts.empty()&&!head_.parts.empty()&&
                                !wire_.parts.empty()&&!conduit_.parts.empty();
            const auto s=Drops::Connect(b,network_,lots,trees,complete);
            const auto variant=Drops::Variant(b.id);
            const auto& asset=subscribers_[variant];
            char line[360];
            std::snprintf(line,sizeof(line),
                "urban_drop id=%llu style=%u status=%s wall=%.3f,%.3f pole=%.3f,%.3f mast=%.3f span=%.3f sag=%.3f,%.3f,%.3f trees=%zu\r\n",
                static_cast<unsigned long long>(b.id),variant?1991u:1978u,
                asset.parts.empty()?"no_asset":!ready?"pending":!s.mounted?"no_wall":s.connected?"aerial":"capped",
                s.wall.foot.x,s.wall.foot.z,s.pole.x,s.pole.z,s.height,Drops::Flat(s.lines[0].a-s.lines[0].b),
                s.lines[0].sag,s.lines[1].sag,s.lines[2].sag,trees.size());
            DiagnosticLine(line);
            if(!s.mounted||asset.parts.empty())continue;
            const auto basis=XMMatrixRotationY(float(std::atan2(-s.wall.out.x,-s.wall.out.z)));
            Instance(added,asset,s.wall.foot,basis);
            if(s.connected)Instance(added,head_,s.wall.Point(Drops::InletX[0],s.height,Drops::InletZ[0]),basis);
            Drops::Geometry(s,[&](WorldPoint a,WorldPoint z,double radius,bool metal){
                const auto d=z-a;
                const double length=d.Length();
                if(length<.0001)return;
                Instance(added,metal?conduit_:wire_,(a+z)*.5,Basis(d*(1./length)),
                         {float(radius),float(length+.002),float(radius)});
            });
        }
        // One atomic replacement also reroutes older spans if a new lot blocks them.
        subscribersLive_=world.ApplyBatch({},subscribersLive_,added,{},{},true);
    }
    void Advance(WorldRegistry& world,WorldPoint viewer){
        const auto surface=body_.Surface(viewer);
        const double reach=ReceptionResidentRadius;
        // Content ownership is a surface stock, not the optical horizon.
        // A whole km-square may straddle the requested radius.
        if(lastReach_==reach&&(surface-last_).Length()<Grid::Spacing*.1)return;
        last_=surface;lastReach_=reach;
        const double span=reach+Grid::Spacing*std::sqrt(1.5);
        std::set<Key> desired;
        if(urbanFreeplay_){
            // One authored square owns the entire layout, including negative stations.
            const auto center=Point(arrival_,.5,.5);
            if(center&&(*center-surface).Length()<=reach+std::sqrt(2.)*500.+Grid::Spacing*.1)
                desired.insert(arrival_);
        }else for(int axis=0;axis<3;++axis)for(int sign:{-1,1}){
            const int a=Grid::First(axis),b=Grid::Second(axis);
            const auto lo=[&](int i){return SectorIndex(std::max(Grid::Coordinate(body_.center,i)-Planet::Radius,Grid::Coordinate(surface,i)-span),Grid::Spacing);};
            const auto hi=[&](int i){return SectorIndex(std::min(Grid::Coordinate(body_.center,i)+Planet::Radius,Grid::Coordinate(surface,i)+span),Grid::Spacing);};
            for(auto u=lo(a);u<=hi(a);++u)for(auto v=lo(b);v<=hi(b);++v){
                const Key k{axis,sign,u,v};
                auto point=Point(k,.5,.5);
                if(point&&(*point-surface).Length()<=span)desired.insert(k);
            }
        }
        std::vector<uint64_t> removed;
        for(auto it=live_.begin();it!=live_.end();){
            if(desired.contains(it->first)){++it;continue;}
            removed.insert(removed.end(),it->second.begin(),it->second.end());it=live_.erase(it);
        }
        std::vector<WorldObject> added;
        std::vector<std::pair<Key,size_t>> ranges;
        for(auto k:desired)if(!live_.contains(k)){
            const auto start=added.size();Build(k,added);ranges.emplace_back(k,added.size()-start);
        }
        if(removed.empty()&&added.empty())return;
        const auto routes=world.ApplyBatch({},removed,added,{},{},true);
        size_t start=0;
        for(const auto& [k,count]:ranges){
            live_[k]=std::vector<uint64_t>(routes.begin()+start,routes.begin()+start+count);start+=count;
        }
    }
};
}

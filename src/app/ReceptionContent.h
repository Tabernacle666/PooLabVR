#pragma once
#include "BuildingCampus.h"
#include "PlanetReception.h"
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
    struct StreetAsset { std::vector<RenderObject> parts; XMFLOAT3 center{}; float bottom{}; };
    StreetAsset sidewalk_,shelter_;
    Key arrival_{};
    bool urbanFreeplay_{};
    bool IsArrival(Key k)const{return !(k<arrival_)&&!(arrival_<k);}
    bool HasStop(Key k)const{
        return urbanFreeplay_&&(IsArrival(k)||Grid::Hash(k.u,k.v,uint32_t(k.axis*2+(k.sign>0))+0x53544f50u)%5u==0u);
    }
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
    static StreetAsset LoadStreetAsset(SceneData& scene,const wchar_t* env){
        const DWORD count=GetEnvironmentVariableW(env,nullptr,0);
        if(!count)Fail("Urban reception asset absent from launcher");
        std::wstring path(count,L'\0');
        const DWORD length=GetEnvironmentVariableW(env,path.data(),count);
        if(!length||length>=count)Fail("Urban reception asset path");
        path.resize(length);
        auto source=LoadSceneGLTF(path,false,false);
        if(source.objects.empty()||source.assetDegraded)Fail("Urban reception invalid street asset");
        XMFLOAT3 lo{FLT_MAX,FLT_MAX,FLT_MAX},hi{-FLT_MAX,-FLT_MAX,-FLT_MAX};
        for(const auto& part:source.objects){
            if(part.flags&(DynamicObject|DeformedObject))Fail("Urban reception expects rigid street assets");
            const auto& range=source.meshes.ranges.at(part.mesh);
            for(uint32_t i=range.firstVertex;i<range.firstVertex+range.vertexCount;++i){
                auto p=source.meshes.vertices[i].position;
                p=TransformPoint({p.x*part.scale.x,p.y*part.scale.y,p.z*part.scale.z},Matrix(part.current));
                lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
            }
        }
        StreetAsset result;
        result.center=Scale(Add(lo,hi),.5f);result.bottom=lo.y;
        const auto offsets=AppendRigidAsset(scene,static_cast<const SceneData&>(source));
        result.parts=std::move(source.objects);
        for(auto& part:result.parts){part.mesh+=offsets.firstMesh;part.material+=offsets.firstMaterial;}
        return result;
    }
    // PATCH-008 local +Z points away from the road after glTF import.
    // Derive the basis from the very same sector coordinates as native roads.
    std::optional<XMMATRIX> StreetBasis(Key k,double u,double v,WorldPoint point)const{
        const auto across=Point(k,u+.001,v);if(!across)return {};
        const auto up=body_.Up(point);
        const auto n=XMVectorSet(float(up.x),float(up.y),float(up.z),0.f);
        const auto d=*across-point;
        const auto raw=XMVectorSet(float(d.x),float(d.y),float(d.z),0.f);
        const auto f=XMVector3Normalize(XMVectorSubtract(raw,XMVectorMultiply(n,XMVector3Dot(raw,n))));
        const auto right=XMVector3Normalize(XMVector3Cross(n,f));
        return XMMATRIX(right,n,f,XMVectorSet(0,0,0,1));
    }
    void PlaceStreet(const StreetAsset& asset,Key k,double u,double v,bool centered,std::vector<WorldObject>& objects)const{
        const auto point=Point(k,u,v);if(!point)return;
        const auto basis=StreetBasis(k,u,v,*point);if(!basis)return;
        const auto local=XMMatrixTranslation(centered?-asset.center.x:0.f,-asset.bottom,centered?-asset.center.z:0.f);
        for(const auto& part:asset.parts){
            WorldObject o{};o.origin=*point;
            o.current=FromMatrix(Matrix(part.current)*local*(*basis));o.previous=o.current;
            o.scale=part.scale;o.mesh=part.mesh;o.material=part.material;o.flags=part.flags;
            o.boundRadius=15.f;objects.push_back(o);
        }
    }
    void BuildStop(Key k,std::vector<WorldObject>& objects)const{
        // 12 m of authentic concrete sidewalk, at the native road edge.
        // Shelter beyond the 1.65 m pedestrian strip. No duplicated asphalt.
        const double curb=Grid::RoadHalf/Grid::Spacing;
        for(unsigned i=0;i<10;++i)PlaceStreet(sidewalk_,k,curb,.040-double(i)*.0012,false,objects);
        PlaceStreet(shelter_,k,curb+.003,.034,true,objects);
    }
    void Build(Key k,std::vector<WorldObject>& objects)const{
        if(ReceptionHasLamps())if(auto point=Point(k,.006,.006)){
            const auto basis=Basis(body_.Up(*point));
            for(const auto& part:lamp_){
                WorldObject o{};
                o.origin=*point;o.current=FromMatrix(Matrix(part.current)*basis);o.previous=o.current;
                o.scale=part.scale;o.mesh=part.mesh;o.material=part.material;o.flags=part.flags;
                o.boundRadius=15.f;objects.push_back(o);
            }
        }
        if(HasStop(k))BuildStop(k,objects);
        const uint32_t salt=uint32_t(k.axis*2+(k.sign>0))*65537u;
        if(ReceptionHasOffices())for(unsigned j=0;j<2;++j){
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
        urbanFreeplay_=PlanetBenchmarkKm<=0.&&PlanetComposition==ReceptionComposition::Full;
        if(urbanFreeplay_){
            const auto p=campus.ReceptionSpawn();const WorldPoint spawn{p.x,p.y,p.z};
            const auto up=body_.Up(spawn);const int axis=Grid::Axis(up);
            arrival_={axis,Grid::Coordinate(up,axis)>0.?1:-1,
                SectorIndex(Grid::Coordinate(spawn,Grid::First(axis))+.1,Grid::Spacing),
                SectorIndex(Grid::Coordinate(spawn,Grid::Second(axis)),Grid::Spacing)};
            sidewalk_=LoadStreetAsset(scene,L"OASIS_SIDEWALK_MODEL");
            shelter_=LoadStreetAsset(scene,L"OASIS_SHELTER_MODEL");
            DiagnosticLine("urban_reception street_assets=authentic sidewalk_m=12 shelter=1 arrival=1 lots_hash=20pct\r\n");
        }
        if(ReceptionHasOffices()){
        box_=AppendBuildingBox(scene);
        const XMFLOAT3 colors[]={{.28f,.31f,.34f},{.42f,.35f,.26f},{.18f,.23f,.26f}};
        for(unsigned i=0;i<3;++i){
            AssetMaterial m{};m.colorRoughness={colors[i].x,colors[i].y,colors[i].z,.78f};
            materials_[i]=uint32_t(scene.materials.size());scene.materials.push_back(m);
            scene.materialNames.emplace_back("Reception building");
        }
        }
        if(!ReceptionHasLamps())return;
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
            const auto up=self.body_.Up(eye);
            const int axis=Grid::Axis(up),sign=Grid::Coordinate(up,axis)>0.?1:-1;
            const auto u=SectorIndex(Grid::Coordinate(eye,Grid::First(axis)),Grid::Spacing);
            const auto v=SectorIndex(Grid::Coordinate(eye,Grid::Second(axis)),Grid::Spacing);
            // Match the original native lamp's optical support, not a population cap.
            for(int i=-1;i<=1;++i)for(int j=-1;j<=1;++j){
                const Key key{axis,sign,u+i,v+j};
                if(!self.live_.contains(key))continue;
                auto point=self.Point(key,.006,.006);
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
    void Advance(WorldRegistry& world,WorldPoint viewer){
        const auto surface=body_.Surface(viewer);
        const double reach=ReceptionResidentRadius;
        // Content ownership is a surface stock, not the optical horizon.
        // A whole km-square may straddle the requested radius.
        if(lastReach_==reach&&(surface-last_).Length()<Grid::Spacing*.1)return;
        last_=surface;lastReach_=reach;
        const double span=reach+Grid::Spacing*std::sqrt(1.5);
        std::set<Key> desired;
        for(int axis=0;axis<3;++axis)for(int sign:{-1,1}){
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

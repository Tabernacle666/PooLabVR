#pragma once
#include "Assets.h"
#include "Graphics.h"
#include "WorldRegistry.h"
#include "TerritorialCatalog.h"
#include "SoilSurface.h"
#include "VehicleBigRedSoil.h"
#include <cstdio>
#include <map>
#include <set>
#include <vector>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;

// Local test site owned by PermanentTerrain. WorldRegistry remains the only
// route registry and Graphics owns all GPU mesh allocations. The published
// height snapshot changes with the route, not before its mesh is ready.
class NativeMudTerrain {
    using Key=Matter::SoilCellKey;
    static constexpr int Cells=20, ShortPages=5, LongPages=50, Halo=2;
    static constexpr double Cell=.1, PageM=Cells*Cell;
    static constexpr int Grid=Cells+1;
    // Illustrative wet organic soil; physical calibration remains open.
    static constexpr Matter::SoilMaterial Recipe{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13,20000.,1600.,.55,.12};
    int xPages_,zPages_;
    Matter::SoilPatch patch_;
    Matter::SoilSurface surface_{patch_,Cells};
    Matter::SoilMobility mobility_{patch_,Recipe};
    float x_,z_,y_;
    VehicleLab::AtcSoilDrive drive_;
    uint32_t flatMesh_{Invalid},mudMaterial_{Invalid},clodMesh_{Invalid};
    struct ClodRoute {uint64_t route;WorldObject object;};
    std::map<uint64_t,ClodRoute> clodRoutes_;
    struct Page {
        uint64_t route{};
        WorldObject object{};
        std::vector<float> published;
    };
    struct Pending {
        Key key;
        uint32_t mesh;
        float radius;
        std::vector<float> heights;
    };
    std::map<Key,Page> pages_;
    std::set<Key> dirty_,outside_;
    std::vector<Pending> pending_;
    bool reportedOutside_{},reportedPressure_{};

    // Shared solid clod mesh. Its nominal radius is one; each
    // instance scale follows the volume of the actual moving parcel.
    void InstallClods(SceneData& scene){
        auto& m=scene.meshes;MeshRange r{};
        r.firstVertex=uint32_t(m.vertices.size());r.firstIndex=uint32_t(m.indices.size());
        r.firstMeshlet=uint32_t(m.meshlets.size());
        const std::array<XMFLOAT3,6> points{{{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}}};
        const std::array<std::array<unsigned,3>,8> faces{{{2,4,0},{2,1,4},{2,5,1},{2,0,5},
            {3,0,4},{3,4,1},{3,1,5},{3,5,0}}};
        const auto unit=[](XMFLOAT3 p){return Unit(p);};
        const auto mid=[&](XMFLOAT3 a,XMFLOAT3 b){return unit(Add(a,b));};
        const auto emit=[&](XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c){
            for(auto v:{a,b,c}){
                const uint32_t i=uint32_t(m.vertices.size());
                m.vertices.push_back(Vertex{v,unit(v),{v.x*.5f+.5f,v.z*.5f+.5f}});
                m.indices.push_back(i);
            }
        };
        for(const auto f:faces){
            const auto a=points[f[0]],b=points[f[1]],c=points[f[2]];
            const auto ab=mid(a,b),bc=mid(b,c),ca=mid(c,a);
            emit(a,ab,ca);emit(ab,b,bc);emit(ca,bc,c);emit(ab,bc,ca);
        }
        FinishRange(m,r);clodMesh_=uint32_t(m.ranges.size());m.ranges.push_back(r);
        m.deformations.emplace_back();m.motions.emplace_back();m.skin.resize(m.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
    }
    void PublishClods(WorldRegistry& world){
        std::set<uint64_t> alive;
        std::vector<WorldRegistry::Change> changes;
        std::vector<uint64_t> removed,addedKeys;
        std::vector<WorldObject> added;
        for(const auto& p:mobility_.Parcels()){
            alive.insert(p.id);
            WorldObject o{};o.mesh=clodMesh_;o.material=mudMaterial_;o.boundRadius=1.f;
            o.current.p={float(x_+p.p.x),float(y_+p.height),float(z_+p.p.y)};
            // The visual radius follows the parcel volume.
            const float radius=float(p.Radius());
            o.scale={radius,radius,radius};o.previous=o.current;
            const auto it=clodRoutes_.find(p.id);
            if(it==clodRoutes_.end()){added.push_back(o);addedKeys.push_back(p.id);}
            else{
                o.previous=it->second.object.current;
                changes.push_back({it->second.route,o});it->second.object=o;
            }
        }
        for(auto it=clodRoutes_.begin();it!=clodRoutes_.end();){
            if(!alive.contains(it->first)){removed.push_back(it->second.route);it=clodRoutes_.erase(it);}
            else ++it;
        }
        if(changes.empty()&&removed.empty()&&added.empty())return;
        const auto ids=world.ApplyBatch(changes,removed,added,{},{},true);
        for(size_t i=0;i<ids.size();++i)clodRoutes_.emplace(addedKeys[i],ClodRoute{ids[i],added[i]});
    }

    bool Core(Key k)const{return k.x>=0&&k.y>=0&&k.x<xPages_&&k.y<zPages_;}
    static size_t Index(int x,int z){return size_t(z)*Grid+size_t(x);}
    Key PageAt(double x,double z)const{
        return {int64_t(std::floor((x-x_)/PageM)),int64_t(std::floor((z-z_)/PageM))};
    }
    std::vector<float> Snapshot(Key k)const{
        std::vector<float> h(Grid*Grid);
        for(int z=0;z<Grid;++z)for(int x=0;x<Grid;++x)
            h[Index(x,z)]=float(surface_.GridHeight({k.x*Cells+x,k.y*Cells+z}));
        return h;
    }
    static float Sample(const std::vector<float>& h,double x,double z){
        if(h.empty())return 0.f;
        x=std::clamp(x/Cell,0.,double(Cells));
        z=std::clamp(z/Cell,0.,double(Cells));
        const int ix=std::min(Cells-1,int(x)),iz=std::min(Cells-1,int(z));
        const double u=x-ix,v=z-iz;
        const double a=h[Index(ix,iz)],d=h[Index(ix+1,iz+1)];
        if(u<=v)return float((1.-v)*a+(v-u)*h[Index(ix,iz+1)]+u*d);
        return float((1.-u)*a+(u-v)*h[Index(ix+1,iz)]+v*d);
    }
    std::vector<Vertex> Geometry(Key k,const std::vector<float>& h,float& radius)const{
        std::vector<Vertex> vertices;vertices.reserve(6u*Cells*Cells);
        radius=0.f;
        std::vector<Vertex> grid;grid.reserve(Grid*Grid);
        const auto vertex=[&](int x,int z){
            const Key v{k.x*Cells+x,k.y*Cells+z};
            const float height=h[Index(x,z)];
            // Centred differences use the same neighbouring soil lattice,
            // including across the page border.
            const float dx=float((surface_.GridHeight({v.x+1,v.y})-surface_.GridHeight({v.x-1,v.y}))/(2.*Cell));
            const float dz=float((surface_.GridHeight({v.x,v.y+1})-surface_.GridHeight({v.x,v.y-1}))/(2.*Cell));
            const float inv=1.f/std::sqrt(1.f+dx*dx+dz*dz);
            const float px=float(x*Cell),pz=float(z*Cell);
            radius=std::max(radius,std::sqrt(px*px+pz*pz+height*height));
            return Vertex{{px,height,pz},{-dx*inv,inv,-dz*inv},
                          {float((v.x*Cell+x_)/2.1),float((v.y*Cell+z_)/2.1)}};
        };
        for(int z=0;z<Grid;++z)for(int x=0;x<Grid;++x)grid.push_back(vertex(x,z));
        for(int z=0;z<Cells;++z)for(int x=0;x<Cells;++x){
            const auto& a=grid[Index(x,z)];const auto& b=grid[Index(x+1,z)];
            const auto& c=grid[Index(x,z+1)];const auto& d=grid[Index(x+1,z+1)];
            vertices.insert(vertices.end(),{a,c,d,a,d,b});
        }
        return vertices;
    }
public:
    // Explicit test coverage plus one ordinary-ground page around its edges.
    // This is not the size of the material map, which has no such boundary.
    static constexpr uint32_t GeometryPages=(ShortPages+2*Halo)*(LongPages+2*Halo);
    NativeMudTerrain(float centerX,float centerZ,float datum,bool longX)
        :xPages_(longX?LongPages:ShortPages),zPages_(longX?ShortPages:LongPages),
         patch_(Cell,xPages_*Cells,2.,zPages_*Cells),
         x_(centerX-float(xPages_*PageM*.5)),z_(centerZ-float(zPages_*PageM*.5)),y_(datum),
         drive_(patch_,Recipe,x_,z_,y_){drive_.BindMobility(mobility_);}
    NativeMudTerrain(const NativeMudTerrain&)=delete;
    NativeMudTerrain& operator=(const NativeMudTerrain&)=delete;
    BuildingFootprint Bounds()const{
        return {{x_-float(Halo*PageM),y_,z_-float(Halo*PageM)},
                float((xPages_+2*Halo)*PageM),float((zPages_+2*Halo)*PageM),0.f};
    }
    bool Intersects(XMFLOAT3 p,float radius)const noexcept{
        const auto b=Bounds();
        const float x=std::clamp(p.x,b.origin.x,b.origin.x+b.width);
        const float z=std::clamp(p.z,b.origin.z,b.origin.z+b.depth);
        return std::hypot(p.x-x,p.z-z)<=radius;
    }
    float Height(XMFLOAT3 p)const noexcept{
        const auto key=PageAt(p.x,p.z);
        const auto it=pages_.find(key);
        if(it==pages_.end())return y_;
        return y_+Sample(it->second.published,double(p.x)-x_-key.x*PageM,double(p.z)-z_-key.y*PageM);
    }
    VehicleLab::AtcSoilDrive& Drive(){return drive_;}

    void Install(SceneData& scene,WorldRegistry& world,uint32_t firmMaterial){
        if(!pages_.empty())Fail("CAPACITES mud installed twice");
        // Flat pages share one native quad, without an underlying duplicate.
        AssetMaterial mud{};
        mud.colorRoughness={.145f,.085f,.045f,.48f};
        mudMaterial_=uint32_t(scene.materials.size());
        scene.materials.push_back(mud);scene.materialNames.emplace_back("CAPACITES wet earth");
        auto& m=scene.meshes;
        MeshRange range{};range.firstVertex=uint32_t(m.vertices.size());
        range.firstIndex=uint32_t(m.indices.size());range.firstMeshlet=uint32_t(m.meshlets.size());
        const auto i=range.firstVertex;const float side=float(PageM),uv=side/2.1f;
        m.vertices.insert(m.vertices.end(),{Vertex{{0,0,0},{0,1,0},{0,0}},
            Vertex{{0,0,side},{0,1,0},{0,uv}},Vertex{{side,0,side},{0,1,0},{uv,uv}},
            Vertex{{side,0,0},{0,1,0},{uv,0}}});
        m.indices.insert(m.indices.end(),{i,i+1,i+2,i,i+2,i+3});
        FinishRange(m,range);
        flatMesh_=uint32_t(m.ranges.size());m.ranges.push_back(range);
        m.deformations.emplace_back();m.motions.emplace_back();m.skin.resize(m.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
        std::vector<WorldObject> objects;objects.reserve(GeometryPages);
        std::vector<Key> keys;keys.reserve(GeometryPages);
        for(int z=-Halo;z<zPages_+Halo;++z)for(int x=-Halo;x<xPages_+Halo;++x){
            const Key key{x,z};
            WorldObject o{};o.mesh=flatMesh_;o.material=Core(key)?mudMaterial_:firmMaterial;
            o.current.p={x_+float(x*PageM),y_,z_+float(z*PageM)};o.previous=o.current;
            o.boundRadius=float(PageM*std::sqrt(2.));o.tileLayer=TerrainTileLayer;
            objects.push_back(o);keys.push_back(key);
        }
        InstallClods(scene);
        const auto ids=world.CreateBatch(objects);
        for(size_t i=0;i<ids.size();++i)pages_.emplace(keys[i],Page{ids[i],objects[i],{}});
        char line[220];std::snprintf(line,sizeof(line),
            "capacites_mud size_m=10x100 origin=%.3f,%.3f,%.3f pages=%u matter_columns=%zu\r\n",
            x_,y_,z_,GeometryPages,patch_.Edits().size());DiagnosticLine(line);
    }

    void Tick(Graphics& graphics,WorldRegistry& world,double dt){
        if(pages_.empty())return;
        mobility_.Step(dt);
        PublishClods(world);
        for(const auto k:surface_.AffectedPages(patch_.TakeSurfaceChanges())){
            if(pages_.contains(k))dirty_.insert(k);
            else outside_.insert(k);
        }
        if(!outside_.empty()&&!reportedOutside_){
            DiagnosticLine("capacites_mud publication needs terrain extension beyond test site; matter retained\r\n");
            reportedOutside_=true;
        }
        // Publish a ready group atomically; old routes remain valid until then.
        if(!pending_.empty()){
            bool ready=true;
            for(const auto& p:pending_)if(!graphics.RuntimeMeshReady(p.mesh))ready=false;
            if(!ready)return;
            std::vector<WorldRegistry::Change> changes;changes.reserve(pending_.size());
            std::vector<uint32_t> retired;
            for(const auto& p:pending_){
                const auto& page=pages_.at(p.key);
                auto o=page.object;
                if(o.mesh!=flatMesh_)retired.push_back(o.mesh);
                o.mesh=p.mesh;o.boundRadius=p.radius;
                changes.push_back({page.route,o});
            }
            world.ApplyBatch(changes,{},{});
            for(size_t i=0;i<pending_.size();++i){
                auto& p=pending_[i];auto& page=pages_.at(p.key);
                page.object=changes[i].object;page.published=std::move(p.heights);
            }
            for(auto mesh:retired)graphics.ReleaseRuntimeMesh(mesh);
            pending_.clear();
        }
        // Do not discard edits when pages are busy. The queue coalesces
        // multiple mutations of the same page; no artificial per-frame quota.
        for(auto it=dirty_.begin();it!=dirty_.end();){
            const auto k=*it;auto h=Snapshot(k);float radius=0.f;
            auto vertices=Geometry(k,h,radius);
            const auto mesh=graphics.CreateRuntimeMesh(vertices);
            if(!mesh){
                if(!reportedPressure_){DiagnosticLine("capacites_mud runtime mesh admission pending\r\n");reportedPressure_=true;}
                break;
            }
            reportedPressure_=false;
            pending_.push_back({k,*mesh,radius,std::move(h)});
            it=dirty_.erase(it);
        }
    }
};

} // namespace OASIS

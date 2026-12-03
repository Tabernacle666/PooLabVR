#pragma once
#include "Assets.h"
#include "BuildingCampus.h"
#include "Graphics.h"
#include "WorldRegistry.h"
#include "FiniteCut.h"
#include "LaserSweep.h"
#include <deque>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <unordered_set>
#include <vector>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
namespace LampCut=oasis::cut;

// One BETA specimen, not a library of pre-cut shapes. Source and generated
// solids use the same local-space finite subtraction. Render routes are
// replaced only after every replacement mesh is ready.
class BetaStreetLamp {
    static constexpr int32_t TileLayer=71;
    static constexpr float NominalMassKg=35.f;
    static constexpr unsigned PageTriangles=4096;
    using Vec=LampCut::Vec;
    using Mesh=LampCut::Mesh;
    using Bounds=LampCut::Bounds;
    struct Part {uint32_t mesh{},material{},flags{};float radius{};bool runtime{};};
    struct Upload {uint32_t material{},flags{};float radius{};std::vector<Vertex> vertices;};
    struct Solid {
        std::shared_ptr<const Mesh> geometry;
        Bounds bounds;
        double volume{};
        std::vector<Part> parts;
        std::vector<Upload> uploads;
        bool splitAnchor{};
    };
    struct Body {
        uint64_t identity{};
        std::vector<Solid> solids;
        std::vector<uint64_t> routes;
        Bounds bounds;
        Pose pose{};
        XMFLOAT3 centerOfMass{},inertiaKgM2{},linearVelocity{},angularVelocity{};
        float massKg{};
        bool anchored{},sleeping{};
    };
    struct Candidate {
        uint64_t identity{};
        std::vector<Body> children;
        std::vector<uint32_t> allocated;
        double readyTime{};
    };
    WorldRegistry* world_{};
    const BuildingCampus* campus_{};
    RenderContributions base_{};
    Pose root_{};
    std::vector<Body> bodies_;
    uint32_t matrixMaterial_{},lightId_{},bulbOff_{Invalid};
    std::vector<uint32_t> bulbMaterials_;
    bool lightDisconnected_{};
    double bottomY_{},lastTick_{};
    uint64_t strokeOwner_{};
    LaserRay strokeRay_{};
    struct Stroke {uint64_t owner{};LaserRay previous,current;};
    std::deque<Stroke> strokes_;
    std::future<std::optional<Candidate>> worker_;
    std::optional<Candidate> pending_;

    static Vec V(XMFLOAT3 p){return {p.x,p.y,p.z};}
    static XMFLOAT3 F(Vec p){return {float(p.x),float(p.y),float(p.z)};}
    static LampCut::Vertex ToCut(const Vertex& v){
        return {V(v.position),V(v.normal),v.uv.x,v.uv.y,v.uv1.x,v.uv1.y};
    }
    static Vertex FromCut(const LampCut::Vertex& v){
        return {F(v.p),F(v.n),{float(v.u),float(v.v)},{float(v.u1),float(v.v1)}};
    }
    static void Extend(Bounds& a,const Bounds& b){a.add(b.lo);a.add(b.hi);}
    static double DistanceSquared(const Bounds& a,const Bounds& b){
        const auto gap=[](double alo,double ahi,double blo,double bhi){return std::max({0.,blo-ahi,alo-bhi});};
        const auto x=gap(a.lo.x,a.hi.x,b.lo.x,b.hi.x),y=gap(a.lo.y,a.hi.y,b.lo.y,b.hi.y),z=gap(a.lo.z,a.hi.z,b.lo.z,b.hi.z);
        return x*x+y*y+z*z;
    }
    static double Matter(const Body& b){
        double v=0.;for(const auto& s:b.solids)v+=s.volume;
        return v;
    }
    static void Mass(Body& b,float mass){
        b.massKg=std::max(.001f,mass);b.centerOfMass=F(b.bounds.center());
        const auto d=F(b.bounds.size());const auto m=b.massKg/12.f;
        b.inertiaKgM2={m*(d.y*d.y+d.z*d.z),m*(d.x*d.x+d.z*d.z),m*(d.x*d.x+d.y*d.y)};
    }
    static float Radius(const Bounds& b){
        return std::max(.001f,float(LampCut::norm(b.center())+.5*LampCut::norm(b.size())));
    }
    static std::vector<WorldObject> Visuals(const Body& body){
        std::vector<WorldObject> out;
        for(const auto& s:body.solids)for(const auto& p:s.parts){
            WorldObject o{};o.current=o.previous=body.pose;o.mesh=p.mesh;o.material=p.material;
            o.flags=p.flags;o.boundRadius=p.radius;o.tileLayer=TileLayer;out.push_back(o);
        }
        return out;
    }
    static void Publish(Body& body,std::vector<uint64_t> routes){
        body.routes=std::move(routes);body.identity=body.routes.front();
    }
    static std::optional<double> BoxHit(Vec a,Vec b,const Bounds& box){
        const auto d=b-a;double lo=0.,hi=1.;
        const double av[]={a.x,a.y,a.z},dv[]={d.x,d.y,d.z},mn[]={box.lo.x,box.lo.y,box.lo.z},mx[]={box.hi.x,box.hi.y,box.hi.z};
        for(unsigned i=0;i<3;++i){
            if(std::abs(dv[i])<1.e-10){if(av[i]<mn[i]||av[i]>mx[i])return {};continue;}
            double x=(mn[i]-av[i])/dv[i],y=(mx[i]-av[i])/dv[i];if(x>y)std::swap(x,y);
            lo=std::max(lo,x);hi=std::min(hi,y);if(lo>hi)return {};
        }return lo;
    }
    static std::optional<double> Hit(const Body& body,XMFLOAT3 a,XMFLOAT3 b){
        const auto inv=XMMatrixInverse(nullptr,Matrix(body.pose));
        const auto x=V(TransformPoint(a,inv)),y=V(TransformPoint(b,inv)),d=y-x;
        if(!BoxHit(x,y,body.bounds))return {};
        double best=2.;
        for(const auto& solid:body.solids){
            const auto broad=BoxHit(x,y,solid.bounds);if(!broad||*broad>=best)continue;
            for(const auto& poly:*solid.geometry)for(size_t i=1;i+1<poly.vertices.size();++i){
                const auto p=poly.vertices[0].p,e1=poly.vertices[i].p-p,e2=poly.vertices[i+1].p-p;
                const auto h=LampCut::cross(d,e2);const double det=LampCut::dot(e1,h);
                if(std::abs(det)<1.e-12)continue;
                const auto s=x-p;const double u=LampCut::dot(s,h)/det;if(u<0.||u>1.)continue;
                const auto q=LampCut::cross(s,e1);const double v=LampCut::dot(d,q)/det;if(v<0.||u+v>1.)continue;
                const double f=LampCut::dot(e2,q)/det;if(f>=0.&&f<=1.&&f<best)best=f;
            }
        }return best<=1.?std::optional<double>(best):std::nullopt;
    }
    // Generate native triangle soup in material runs, keeping Matrix a
    // regular native material. Large results span several existing pages.
    static void BuildUploads(Solid& solid){
        std::map<std::pair<uint32_t,uint32_t>,std::vector<Vertex>> groups;
        for(const auto& poly:*solid.geometry){
            auto& v=groups[{poly.material,poly.flags}];
            for(size_t i=1;i+1<poly.vertices.size();++i){
                const auto& a=poly.vertices[0];const auto& b=poly.vertices[i];const auto& c=poly.vertices[i+1];
                if(LampCut::norm(LampCut::cross(b.p-a.p,c.p-a.p))<=LampCut::eps*LampCut::eps)continue;
                v.insert(v.end(),{FromCut(a),FromCut(b),FromCut(c)});
            }
        }
        for(auto& [key,vertices]:groups){
            for(size_t i=0;i<vertices.size();i+=3u*PageTriangles){
                const auto n=std::min(vertices.size()-i,size_t(3u*PageTriangles));
                Upload u{};u.material=key.first;u.flags=key.second;u.radius=Radius(solid.bounds);
                u.vertices.assign(vertices.begin()+i,vertices.begin()+i+n);
                solid.uploads.push_back(std::move(u));
            }
        }
        if(solid.uploads.empty())throw std::runtime_error("empty cut surface");
    }
    // Geometry work runs off the XR thread. Only intersected source solids
    // are rebuilt; untouched attachments keep their original native meshes.
    // Reuse the historical swept-beam convex hull and its kerf. Convert
    // its supporting planes to closed BSP polygons in body-local metres.
    static Mesh Brush(const Stroke& stroke,uint32_t material){
        const auto sweep=MakeLaserSweep(stroke.previous,stroke.current,1.f);
        if(sweep.count<4)return {};
        struct Plane {Vec n;double w;};
        std::vector<Plane> planes;
        for(uint32_t i=0;i<sweep.count;++i){
            const auto& p=sweep.planes[i];const Vec n{p.x,p.y,p.z};
            const auto length=LampCut::norm(n);
            if(length>1.e-8)planes.push_back({n*(1./length),double(p.w)/length});
        }
        // The hull coordinates are relative to sweep.center. All input
        // rays are shortened by the historical kerf corner allowance.
        constexpr double tol=2.e-6;
        std::vector<Vec> corners;
        for(size_t i=0;i<planes.size();++i)for(size_t j=i+1;j<planes.size();++j)
            for(size_t k=j+1;k<planes.size();++k){
                const auto& a=planes[i];const auto& b=planes[j];const auto& c=planes[k];
                const auto bc=LampCut::cross(b.n,c.n);
                const double det=LampCut::dot(a.n,bc);if(std::abs(det)<1.e-9)continue;
                const auto v=(bc*a.w+LampCut::cross(c.n,a.n)*b.w+LampCut::cross(a.n,b.n)*c.w)*(1./det);
                if(std::any_of(planes.begin(),planes.end(),[&](const Plane& p){return LampCut::dot(p.n,v)>p.w+tol;}))continue;
                if(std::none_of(corners.begin(),corners.end(),[&](Vec q){return LampCut::norm(q-v)<tol;}))corners.push_back(v);
            }
        Mesh brush;
        for(const auto& p:planes){
            std::vector<Vec> face;Vec center{};
            for(auto v:corners)if(std::abs(LampCut::dot(p.n,v)-p.w)<tol*2.){face.push_back(v);center=center+v;}
            if(face.size()<3)continue;
            center=center*(1./face.size());
            const auto u=LampCut::unit(LampCut::cross(std::abs(p.n.y)<.8?Vec{0,1,0}:Vec{1,0,0},p.n));
            const auto v=LampCut::cross(p.n,u);
            std::sort(face.begin(),face.end(),[&](Vec a,Vec b){
                a=a-center;b=b-center;
                return std::atan2(LampCut::dot(a,v),LampCut::dot(a,u))<std::atan2(LampCut::dot(b,v),LampCut::dot(b,u));
            });
            std::vector<LampCut::Vertex> poly;
            for(auto q:face){q=q+V(sweep.center);poly.push_back({q,p.n,LampCut::dot(q,u),LampCut::dot(q,v)});}
            try{brush.emplace_back(std::move(poly),material);}catch(const std::invalid_argument&){}
        }
        if(brush.size()<4||LampCut::volume(brush)<=1.e-10)return {};
        return brush;
    }
    static std::optional<Candidate> CutBody(Body source,std::vector<Stroke> strokes,uint32_t matrix){
        struct Tool {Mesh mesh;Bounds bounds;};
        std::vector<Tool> tools;
        for(const auto& stroke:strokes){
            auto brush=Brush(stroke,matrix);
            if(!brush.empty()){auto bounds=LampCut::bounds(brush);tools.push_back({std::move(brush),bounds});}
        }
        if(tools.empty())return {};
        std::vector<Solid> pieces;
        bool changed=false,split=false;
        for(auto& solid:source.solids){
            solid.splitAnchor=false;
            if(std::none_of(tools.begin(),tools.end(),[&](const Tool& t){return solid.bounds.overlaps(t.bounds);})){
                pieces.push_back(std::move(solid));continue;
            }
            const auto oldVolume=solid.volume;
            // Open or non-solid surfaces cannot safely produce a closed cap.
            if(oldVolume<=1.e-10){pieces.push_back(std::move(solid));continue;}
            Mesh result=*solid.geometry;
            for(const auto& tool:tools){
                if(result.empty())break;
                if(solid.bounds.overlaps(tool.bounds))result=LampCut::subtract(result,tool.mesh,matrix);
            }
            const auto newVolume=LampCut::volume(result);
            const double tolerance=std::max(1.e-10,oldVolume*1.e-8);
            if(newVolume< -tolerance)throw std::runtime_error("invalid negative cut volume");
            if(oldVolume-newVolume<=tolerance){pieces.push_back(std::move(solid));continue;}
            changed=true;
            if(result.empty())continue;
            auto components=LampCut::components(result);
            const bool positive=std::all_of(components.begin(),components.end(),[](const Mesh& m){return LampCut::volume(m)>1.e-10;});
            if(!positive){components.clear();components.push_back(std::move(result));}
            // The authored solid may already contain disconnected shells.
            // A new body split must be caused by this operation, not by those
            // pre-existing shells (bolts, glass etc.).
            const bool separated=components.size()>1&&components.size()>LampCut::components(*solid.geometry).size();
            if(!separated&&components.size()>1){components.clear();components.push_back(std::move(result));}
            split|=separated;
            for(auto& m:components){
                Solid piece{};piece.bounds=LampCut::bounds(m);piece.volume=LampCut::volume(m);piece.splitAnchor=separated;
                piece.geometry=std::make_shared<const Mesh>(std::move(m));
                BuildUploads(piece);pieces.push_back(std::move(piece));
            }
        }
        if(!changed)return {};
        Candidate out{};out.identity=source.identity;
        if(pieces.empty())return out;
        // Preserve existing assembly attachments. A positive-length surface
        // connection inside one solid is exact; connections between authored
        // primitives are a conservative local AABB contact approximation.
        std::vector<size_t> parent(pieces.size());std::iota(parent.begin(),parent.end(),0);
        const auto root=[&](size_t i){while(parent[i]!=i){parent[i]=parent[parent[i]];i=parent[i];}return i;};
        if(split)for(size_t i=0;i<pieces.size();++i)for(size_t j=i+1;j<pieces.size();++j)
            if(!pieces[i].splitAnchor&&!pieces[j].splitAnchor&&pieces[i].bounds.overlaps(pieces[j].bounds,.0015))parent[root(j)]=root(i);
        if(!split)for(size_t i=1;i<pieces.size();++i)parent[i]=0;
        // A detached screw or bulb that was not itself sectioned remains
        // attached to the nearest resulting cut component.
        std::vector<size_t> anchors;
        for(size_t i=0;i<pieces.size();++i)if(pieces[i].splitAnchor)anchors.push_back(i);
        if(split&&!anchors.empty()){
            std::vector<bool> attached(pieces.size());
            for(auto i:anchors)attached[root(i)]=true;
            for(size_t i=0;i<pieces.size();++i){
                const auto r=root(i);if(attached[r])continue;
                double nearest=1e100;size_t target=anchors.front();
                for(size_t j=0;j<pieces.size();++j)if(root(j)==r)for(auto a:anchors){
                    const double d=DistanceSquared(pieces[j].bounds,pieces[a].bounds);
                    if(d<nearest){nearest=d;target=a;}
                }
                parent[r]=root(target);
            }
        }
        std::map<size_t,size_t> groups;
        for(size_t i=0;i<pieces.size();++i){
            const auto r=root(i);auto [it,added]=groups.emplace(r,out.children.size());
            if(added)out.children.emplace_back();
            auto& child=out.children[it->second];Extend(child.bounds,pieces[i].bounds);
            pieces[i].splitAnchor=false;child.solids.push_back(std::move(pieces[i]));
        }
        return out;
    }
    Body* Find(uint64_t id){
        const auto it=std::find_if(bodies_.begin(),bodies_.end(),[&](const Body& b){return b.identity==id;});
        return it==bodies_.end()?nullptr:&*it;
    }
    void Abort(Graphics& graphics){
        if(pending_)for(auto mesh:pending_->allocated)graphics.ReleaseRuntimeMesh(mesh);
        pending_.reset();
        DiagnosticLine("lamp_cut=publication_capacity_preserved_source\r\n");
    }
    void Finish(Graphics& graphics){
        auto& candidate=*pending_;auto* old=Find(candidate.identity);
        if(!old){Abort(graphics);return;}
        const auto parentPose=old->pose;
        const bool separated=candidate.children.size()!=1;
        double total=0.;for(const auto& c:candidate.children)total+=Matter(c);
        const double originalMatter=std::max(1.e-12,Matter(*old));
        const float retainedMass=old->massKg*float(std::clamp(total/originalMatter,0.,1.));
        std::vector<WorldObject> objects;std::vector<size_t> counts;
        std::unordered_set<uint32_t> used;
        bool anyAnchor=false;
        for(auto& child:candidate.children){
            child.pose=parentPose;
            child.anchored=old->anchored&&child.bounds.lo.y<=bottomY_+.015;
            anyAnchor|=child.anchored;
            Mass(child,retainedMass*float(Matter(child)/std::max(1.e-12,total)));
            child.linearVelocity=old->linearVelocity;child.angularVelocity=old->angularVelocity;
            const auto offset=V(Sub(Transform(child.centerOfMass,parentPose),Transform(old->centerOfMass,parentPose)));
            child.linearVelocity=Add(child.linearVelocity,F(LampCut::cross(V(child.angularVelocity),offset)));
            if(child.anchored){child.sleeping=true;child.linearVelocity={};child.angularVelocity={};}
            else if(old->anchored){
                // A newly unsupported piece begins to tip, then gravity
                // takes over around its own COM, not around the old pole.
                child.angularVelocity={0.f,0.f,1.8f};child.linearVelocity={-.12f,0.f,0.f};
            }
            for(auto& solid:child.solids)for(auto& p:solid.parts)if(p.runtime)used.insert(p.mesh);
        }
        if(old->anchored&&(separated||!anyAnchor))lightDisconnected_=true;
        for(auto& child:candidate.children){
            if(lightDisconnected_&&bulbOff_!=Invalid)for(auto& solid:child.solids)for(auto& p:solid.parts)
                if(std::find(bulbMaterials_.begin(),bulbMaterials_.end(),p.material)!=bulbMaterials_.end())p.material=bulbOff_;
            auto visual=Visuals(child);counts.push_back(visual.size());objects.insert(objects.end(),visual.begin(),visual.end());
        }
        std::vector<uint32_t> retired;
        for(const auto& s:old->solids)for(const auto& p:s.parts)
            if(p.runtime&&!used.contains(p.mesh))retired.push_back(p.mesh);
        // Both eyes see a coherent old or new snapshot. No route is
        // published until its BLAS and meshlet data are GPU-complete.
        const auto ids=world_->ApplyBatch({},old->routes,objects,{},{},true);
        size_t first=0;
        for(size_t i=0;i<candidate.children.size();++i){
            Publish(candidate.children[i],std::vector<uint64_t>(ids.begin()+first,ids.begin()+first+counts[i]));
            first+=counts[i];
        }
        const auto identity=candidate.identity;
        // The local stroke remains continuous across a partial edit of the
        // same body, but a separation invalidates its previous ownership.
        if(strokeOwner_==identity)strokeOwner_=separated?0:candidate.children.front().identity;
        if(separated)std::erase_if(strokes_,[&](const Stroke& stroke){return stroke.owner==identity;});
        else for(auto& stroke:strokes_)if(stroke.owner==identity)stroke.owner=candidate.children.front().identity;
        std::erase_if(bodies_,[&](const Body& b){return b.identity==identity;});
        for(auto& child:candidate.children)bodies_.push_back(std::move(child));
        for(auto mesh:retired)graphics.ReleaseRuntimeMesh(mesh);
        pending_.reset();
        DiagnosticLine(separated?"lamp_cut=separated\r\n":"lamp_cut=partial\r\n");
    }
    void AdvancePublication(Graphics& graphics,double time){
        if(worker_.valid()&&worker_.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{pending_=worker_.get();if(pending_)pending_->readyTime=time;}
            catch(const std::exception&){DiagnosticLine("lamp_cut=geometry_rejected_preserved_source\r\n");}
        }
        if(!pending_)return;
        // At most one new native page per XR tick. Capacity pressure keeps
        // the previous visible body intact; no partially published cut.
        for(auto& b:pending_->children)for(auto& s:b.solids)for(auto& u:s.uploads){
            if(u.vertices.empty())continue;
            const auto mesh=graphics.CreateRuntimeMesh(u.vertices);
            if(!mesh){
                if(time-pending_->readyTime>3.)Abort(graphics);
                return;
            }
            s.parts.push_back({*mesh,u.material,u.flags,u.radius,true});
            pending_->allocated.push_back(*mesh);u.vertices.clear();pending_->readyTime=time;
            return;
        }
        for(auto mesh:pending_->allocated)if(!graphics.RuntimeMeshReady(mesh))return;
        for(auto& b:pending_->children)for(auto& s:b.solids)s.uploads.clear();
        Finish(graphics);
    }
    void Physics(double time){
        const float dt=lastTick_?float(std::clamp(time-lastTick_,0.,.10)):0.f;
        lastTick_=time;if(dt<=0.f)return;
        std::vector<WorldRegistry::Change> changes;
        for(auto& b:bodies_){
            if(b.anchored||b.sleeping)continue;
            const auto previous=b.pose;
            const unsigned steps=std::max(1u,unsigned(std::ceil(dt*120.f)));const float h=dt/float(steps);
            for(unsigned k=0;k<steps&&!b.sleeping;++k){
                auto com=Transform(b.centerOfMass,b.pose);
                b.linearVelocity.y-=9.81f*h;com=Add(com,Scale(b.linearVelocity,h));
                const float spin=Length(b.angularVelocity);
                if(spin>1.e-5f){
                    const auto axis=Unit(b.angularVelocity);
                    const auto delta=XMQuaternionRotationAxis(XMLoadFloat3(&axis),spin*h);
                    XMStoreFloat4(&b.pose.q,XMQuaternionNormalize(XMQuaternionMultiply(XMLoadFloat4(&b.pose.q),delta)));
                }
                Pose rotation{};rotation.q=b.pose.q;
                b.pose.p=Sub(com,Transform(b.centerOfMass,rotation));
                float penetration=-1.e6f;
                for(unsigned i=0;i<8;++i){
                    const auto p=Transform(F({i&1?b.bounds.hi.x:b.bounds.lo.x,i&2?b.bounds.hi.y:b.bounds.lo.y,i&4?b.bounds.hi.z:b.bounds.lo.z}),b.pose);
                    if(const auto g=campus_->GroundHeight(p))penetration=std::max(penetration,*g+.002f-p.y);
                }
                if(penetration>=0.f){
                    b.pose.p.y+=penetration;
                    if(b.linearVelocity.y<0.f)b.linearVelocity.y=-.12f*b.linearVelocity.y;
                    const float drag=std::exp(-6.f*h);
                    b.linearVelocity.x*=drag;b.linearVelocity.z*=drag;
                    b.angularVelocity=Scale(b.angularVelocity,std::exp(-3.f*h));
                    if(Length(b.linearVelocity)<.12f&&Length(b.angularVelocity)<.12f){
                        b.sleeping=true;b.linearVelocity={};b.angularVelocity={};
                    }
                }
            }
            const auto objects=Visuals(b);
            for(size_t i=0;i<objects.size();++i){auto o=objects[i];if(!b.sleeping)o.previous=previous;changes.push_back({b.routes[i],o});}
        }
        if(!changes.empty())world_->ApplyBatch(changes,{},{});
    }
public:
    BetaStreetLamp(SceneData& scene,WorldRegistry& world,const BuildingCampus& campus):world_(&world),campus_(&campus){
        const DWORD count=GetEnvironmentVariableW(L"OASIS_LAMP_GLB",nullptr,0);
        if(!count)Fail("BETA street lamp asset absent from launcher");
        std::wstring path(count,L'\0');const DWORD len=GetEnvironmentVariableW(L"OASIS_LAMP_GLB",path.data(),count);
        if(!len||len>=count)Fail("BETA street lamp path");path.resize(len);
        auto lamp=LoadSceneGLTF(path,false,false);
        if(lamp.objects.empty())Fail("BETA street lamp has no visible parts");
        for(size_t i=0;i<lamp.materialNames.size();++i)
            if(lamp.materialNames[i]=="ampoule_ambre")lamp.materials[i].emissionMetallic={7.f,2.6f,.38f,0.f};
        auto site=campus.MasterLampSite();const auto support=campus.GroundHeight(site);
        if(!support)Fail("BETA street lamp has no ground support");site.y=*support;
        root_=FromMatrix(XMMatrixRotationY(campus.MasterSpawn().PlacementYaw())*XMMatrixTranslation(site.x,site.y,site.z));
        const auto registered=scene.mg2ForestParts.size();
        const auto offsets=AppendRigidAsset(scene,static_cast<const SceneData&>(lamp));
        scene.mg2ForestParts.resize(registered);
        for(uint32_t i=0;i<lamp.materialNames.size();++i)if(lamp.materialNames[i]=="ampoule_ambre"){
            bulbMaterials_.push_back(offsets.firstMaterial+i);
            if(bulbOff_==Invalid){
                auto off=scene.materials[offsets.firstMaterial+i];off.emissionMetallic={0.f,0.f,0.f,0.f};
                off.emissive=Invalid;bulbOff_=uint32_t(scene.materials.size());
                scene.materials.push_back(off);scene.materialNames.emplace_back("lamp_bulb_disconnected");
            }
        }
        AssetMaterial core{};core.colorRoughness={0.f,0.f,0.f,1.f};core.unlit=16u;
        core.doubleSided=1u;core.opticalPolicy={0.f,.04f,1.f,0.f};
        matrixMaterial_=uint32_t(scene.materials.size());scene.materials.push_back(core);scene.materialNames.emplace_back("MATRIX_CORE");
        Body intact{};intact.pose=root_;intact.anchored=intact.sleeping=true;
        for(const auto& object:lamp.objects){
            if(object.flags&(DynamicObject|DeformedObject))Fail("Lamp must be rigid");
            const auto& r=lamp.meshes.ranges[object.mesh];const auto material=offsets.firstMaterial+object.material;
            Mesh source;source.reserve(r.indexCount/3u);
            for(uint32_t i=0;i<r.indexCount;i+=3){
                std::vector<LampCut::Vertex> v;v.reserve(3);
                for(unsigned j=0;j<3;++j)v.push_back(ToCut(lamp.meshes.vertices[lamp.meshes.indices[r.firstIndex+i+j]]));
                if(LampCut::norm(LampCut::cross(v[1].p-v[0].p,v[2].p-v[0].p))>LampCut::eps*LampCut::eps)
                    source.emplace_back(std::move(v),material,object.flags);
            }
            if(source.empty())continue;
            if(LampCut::volume(source)<0.)for(auto& p:source)p.flip();
            Solid solid{};solid.bounds=LampCut::bounds(source);solid.volume=std::abs(LampCut::volume(source));
            solid.geometry=std::make_shared<const Mesh>(std::move(source));
            solid.parts.push_back({offsets.firstMesh+object.mesh,material,object.flags,Radius(solid.bounds),false});
            Extend(intact.bounds,solid.bounds);intact.solids.push_back(std::move(solid));
        }
        if(intact.solids.empty())Fail("Lamp has no usable source triangles");
        bottomY_=intact.bounds.lo.y;Mass(intact,NominalMassKg);
        Publish(intact,world.CreateBatch(Visuals(intact)));bodies_.push_back(std::move(intact));
        SceneLight light{};light.position=Transform({.886f,3.565f,0.f},root_);
        light.direction={0.f,-1.f,0.f};light.color={1.f,.58f,.23f};light.power=620.f;light.radius=30.f;
        light.outerCos=.14f;light.innerCos=.42f;light.flags=0u;
        lightId_=0x80010000u+uint32_t(scene.lights.size());scene.lights.push_back(light);
    }
    RenderContributions Bind(RenderContributions base){
        base_=base;base.context=this;
        base.appendContext=[](void* p,RenderScene& r,const FrameInput& f,double time){
            auto& self=*static_cast<BetaStreetLamp*>(p);if(self.base_.appendContext)self.base_.appendContext(self.base_.context,r,f,time);
        };
        base.lightContext=[](void* p,SceneLight& light,double time){
            auto& self=*static_cast<BetaStreetLamp*>(p);if(self.base_.lightContext)self.base_.lightContext(self.base_.context,light,time);
            if(self.lightDisconnected_&&light.id==self.lightId_)light.power=0.f;
        };
        if(base.residentTiles)base.residentTiles=[](void* p)->const GpuSceneCache*{
            auto& self=*static_cast<BetaStreetLamp*>(p);return self.base_.residentTiles(self.base_.context);
        };
        return base;
    }
    size_t BodyCount()const noexcept{return bodies_.size();}
    void EndLaser(){strokeOwner_=0;}
    void StartWork(){
        if(worker_.valid()||pending_||strokes_.empty())return;
        const auto owner=strokes_.front().owner;
        auto* target=Find(owner);
        if(!target){strokes_.pop_front();return;}
        std::vector<Stroke> batch;
        while(!strokes_.empty()&&strokes_.front().owner==owner&&batch.size()<8u){
            batch.push_back(strokes_.front());strokes_.pop_front();
        }
        Body snapshot=*target;
        worker_=std::async(std::launch::async,[snapshot=std::move(snapshot),batch=std::move(batch),material=matrixMaterial_]()mutable{
            return CutBody(std::move(snapshot),std::move(batch),material);
        });
    }
    bool Laser(LaserRay& ray,BuildingCampus& campus,double solarTime,double time){
        const auto planet=solarTime>=0.?SolarBodyToCosmos(0,SolarBody(0,solarTime)):XMMatrixIdentity();
        const auto inv=XMMatrixInverse(nullptr,planet);
        const auto a=TransformPoint(ray.origin,inv),b=TransformPoint(ray.end,inv);
        Body* target=nullptr;double nearest=2.;
        for(auto& body:bodies_)if(auto f=Hit(body,a,b);f&&*f<nearest){nearest=*f;target=&body;}
        if(!target||campus.LaserOccluded(a,b,float(nearest))){EndLaser();return false;}
        const auto hit=Add(a,Scale(Sub(b,a),float(nearest)));ray.end=TransformPoint(hit,planet);
        const auto local=XMMatrixInverse(nullptr,Matrix(target->pose));
        const auto origin=TransformPoint(a,local),end=TransformPoint(b,local);
        const auto delta=Sub(end,origin);
        const float reach=std::min(5.f,Length(delta));
        if(reach<=.03f)return true;
        const auto direction=Unit(delta);
        // The cut extends through the first body, not just 35 mm into
        // its surface. The 28.3 mm diagonal kerf margin keeps the complete
        // sweep inside the five metre reach. No other body is modified.
        const LaserRay current{origin,Add(origin,Scale(direction,reach-.03f))};
        const bool continuous=strokeOwner_==target->identity;
        if(continuous){
            const auto oldDirection=Unit(Sub(strokeRay_.end,strokeRay_.origin));
            const auto motion=Add(Sub(current.origin,strokeRay_.origin),Scale(Sub(direction,oldDirection),float(nearest)*reach));
            if(Length(motion)<.004f&&Length(Sub(current.origin,strokeRay_.origin))<.004f)return true;
        }
        const LaserRay previous=continuous?strokeRay_:current;
        // Capture every meaningful gesture even during GPU publication.
        // Bound backlog without drawing a fictitious line across missed input.
        if(strokes_.size()<256u){
            strokes_.push_back({target->identity,previous,current});
            strokeOwner_=target->identity;strokeRay_=current;
        }else{
            EndLaser();DiagnosticLine("lamp_cut=stroke_backlog_full\r\n");
        }
        StartWork();
        return true;
    }
    void Tick(Graphics& graphics,double time){Physics(time);AdvancePublication(graphics,time);StartWork();}
};
}

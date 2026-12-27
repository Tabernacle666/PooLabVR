#pragma once
#include "LamarGround.h"
#include "BisonMg2.h"
#include "Assets.h"
#include "RenderContributions.h"
#include <cstdio>
#include <chrono>

namespace OASIS::Lamar {
// Static mesh/BLAS library, shared across every member. The resident dynamic
// stream contains poses, never an individual skeleton, collider or hair buffer.
class Herd {
    static constexpr unsigned frames=72,groupFrames=16;
    // MT2 keeps the moving root continuous. Only the terrain basis and gait
    // selection are sampled. An offscreen group has no missed ticks to play.
    struct Batch{
        double due=-1.,sample=-1.;
        WorldPoint at{},velocity{};
        XMFLOAT4 rotation{};
        unsigned step{};
    };
    std::vector<Batch> motion;
    static constexpr unsigned herdId=0x59000000u;
    Part coat,legs[frames];
    Formation groups[patterns][groupFrames];
    unsigned skin{},dust{},dustMat{},leaf{};
    RenderContributions base{};
    Ground ground;
    Tracks tracks;
    Clock clock;
    double focal=1200.,pixelError=1.1,report=-10.,nextPulse{};
    double nearest=1.e8;
    unsigned impacts{};
    EarthApproach view{};
    // Include both asymmetric eyes and leave a guard for late head rotation.
    bool Visible(WorldPoint delta,double radius)const{
        if(!view.Valid())return true;
        const double z=EarthGeo::Dot(view.forward,delta);
        if(z< -radius)return false;
        const double x=EarthGeo::Dot(view.right,delta),y=EarthGeo::Dot(view.up,delta);
        const double slack=radius*2.7+.24*std::max(0.,z);
        return x>=view.left*z-slack&&x<=view.rightEdge*z+slack&&
               y>=view.bottom*z-slack&&y<=view.top*z+slack;
    }
    static WorldPoint Normal(WorldPoint v){return v*(1./v.Length());}
    static WorldPoint Cross(WorldPoint a,WorldPoint b){
        return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    }
    static XMFLOAT4 Rotation(WorldPoint x,WorldPoint z){
        auto y=Normal(Cross(z,x));x=Normal(x);z=Cross(x,y);
        XMFLOAT4 result{};
        XMStoreFloat4(&result,XMQuaternionRotationMatrix(XMMatrixSet(
            float(x.x),float(x.y),float(x.z),0,float(y.x),float(y.y),float(y.z),0,
            float(z.x),float(z.y),float(z.z),0,0,0,0,1)));
        return result;
    }
    static unsigned Bake(SceneData& scene,const Model& m){
        auto& mesh=scene.meshes;
        MeshRange r{};
        r.firstIndex=unsigned(mesh.indices.size());r.firstVertex=unsigned(mesh.vertices.size());
        r.firstMeshlet=unsigned(mesh.meshlets.size());
        for(const auto& v:m.vertices){
            const auto p=v.p,n=v.n;
            mesh.vertices.push_back({{float(p.x),float(p.y),float(p.z)},{float(n.x),float(n.y),float(n.z)},
                {(float(v.color)+.5f)/16.f,.5f}});
        }
        for(auto k:m.indices)mesh.indices.push_back(r.firstVertex+k);
        FinishRange(mesh,r);
        auto id=unsigned(mesh.ranges.size());mesh.ranges.push_back(r);
        mesh.deformations.emplace_back();mesh.motions.emplace_back();
        return id;
    }
    static unsigned Palette(SceneData& scene){
        constexpr unsigned colors[]{0x573520,0x39231a,0x291c17,0x573626,0x885f3b,0x372e2a,0x110e0c,0xb69c73,
                                   0x211c19,0x73482e,0x46302a,0xd4b687,0xbd9868,0x94833b,0x231a18,0x514333};
        TextureData t{};t.width=16;t.height=1;t.mips=1;t.format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;t.offsets={0};
        for(auto c:colors)for(unsigned value:{c>>16,(c>>8)&255u,c&255u,255u})t.bytes.push_back(std::byte(value));
        AssetMaterial a{};a.doubleSided=1;a.colorRoughness={1,1,1,.87f};
        a.albedo=unsigned(scene.textures.size());scene.textures.push_back(std::move(t));
        const auto id=unsigned(scene.materials.size());
        scene.materials.push_back(a);scene.materialNames.push_back("Lamar / bison");
        return id;
    }
    void Emit(RenderScene& scene,WorldPoint anchor,XMFLOAT4 rotation,unsigned mesh,
              unsigned id,float scale,bool cloud=false)const{
        RenderObject o{};
        o.id=id;o.mesh=mesh;o.current.q=rotation;o.previous=o.current;
        o.material=cloud?dustMat:skin;o.scale={scale,scale,scale};
        o.flags=DynamicObject|NoCollision;
        if(cloud)o.flags|=AlphaBlendObject|NoRayTracing|NoShadow;
        scene.AttachOrigin(scene.objects.size(),anchor);
        scene.objects.push_back(o);
    }
    void Draw(RenderScene& scene,const FrameInput& input){
        if(!input.lamarActive)return;
        const auto& v=ground.v;
        const auto p=input.head.p;
        const auto eye=WorldPoint{p.x,p.y,p.z}+input.headResidual;
        const auto local=v.Local(eye-ground.surface.body.center);
        const double maxExtent=focal*86./pixelError+60.;
        const auto startCpu=std::chrono::steady_clock::now();
        unsigned grouped=0,submitted=0;
        unsigned long long triangles=0;
        const auto first=scene.objects.size();
        double time=clock.seconds;
        unsigned refreshed=0;
        if(std::abs(local.y)<30000.)Blocks(population,time,[&](unsigned id,double x,double z,unsigned pattern,double seed,unsigned count){
            const auto dx=x-3.5*spacing-local.x,dz=z+4*breadth-local.z;
            const auto d2=dx*dx+dz*dz;
            // A whole group is rejected only when its complete projected extent is subpixel.
            if(d2>maxExtent*maxExtent)return;
            // Before accessing a distant terrain tile, use a conservative
            // elevation slab enclosing this section of the continental atlas.
            if(d2>16000000.&&!Visible(v.along*dx+v.across*dz+v.up*(2350.-local.y),2450.))return;
            // Match the strip-major traversal so consecutive groups share cache lines.
            auto& cache=motion[(id%lanes)/block*(population/(block*lanes)+1)+id/(block*lanes)];
            if(cache.sample>=0.&&time<cache.due&&count==block*block&&(!clock.paused||cache.sample==time)){
                const auto center=cache.at+cache.velocity*(time-cache.sample);
                const auto d=center-eye;
                const auto& batch=groups[pattern][cache.step];
                if(batch.Fits(d.Length(),focal,pixelError)){
                    if(!Visible(d,batch.radius))return;
                    Emit(scene,center,cache.rotation,batch.mesh,herdId+id*2,1);
                    triangles+=batch.triangles;grouped+=count;submitted+=count;
                    return;
                }
            }
            const auto tile=ground.SampleAt(x-3.5*spacing,unsigned(z/(8*breadth)+.5));
            const auto mid=x-3.5*spacing;
            const auto bend=PrairieWave(float(mid));
            const auto tangent=tile.x+tile.z*PrairieSlope(float(mid));
            const auto delta=tile.center+tile.z*bend-eye;
            const auto dist=delta.Length();
            if(!Visible(delta,46.))return; // wide stereo + late pose guard
            const auto q=Rotation(tangent,tile.z);
            const double cycle=time*speed/stride+seed;
            const auto origin=tile.center-tile.z*(4*breadth)+tile.x*(3.5*spacing);
            // Rotate the shared distant formation around its centre, not a corner.
            const auto center=origin+tile.z*(bend+3.5*spacing*PrairieSlope(float(mid)))+
                tile.x*(4.*breadth*PrairieSlope(float(mid)));
            const unsigned batchStep=unsigned(Frac(cycle)*groupFrames+.5)%groupFrames;
            const auto& batch=groups[pattern][batchStep];
            if(count==block*block&&batch.Fits((center-eye).Length(),focal,pixelError)){
                const double cadence=Rate(dist,focal,pixelError);
                // Stagger strips on the same clock. Scheduling from the previous
                // render frame would re-synchronize all 31k groups after a hitch.
                const double offset=Unit(id%lanes+792u);
                const double due=(std::floor(time*cadence+offset)+1.-offset)/cadence;
                cache={due,time,center,tangent*speed,q,batchStep};
                ++refreshed;
                Emit(scene,center,q,batch.mesh,herdId+id*2,1);
                triangles+=batch.triangles;grouped+=count;submitted+=count;
            }else for(unsigned i=0;i<count;++i){
                const auto m=Member(pattern,i);
                const double bx=x+m.x,bz=Across(bx,z+m.z,seed+m.phase);
                auto at=origin+tile.x*m.x+tile.z*(bz-z);
                const auto d=(at-eye).Length();
                if(!Visible(at-eye,3.3))continue;
                ++submitted;
                if(d<17.){
                    at=ground.Floor(bx,bz);
                    if(d<14.&&ActivePlanetSoil)
                        if(auto foot=ActivePlanetSoil->Floor(at))at=*foot;
                }
                const auto key=herdId+2*(id+i/block*lanes+i%block);
                const double phase=Frac(cycle+m.phase);
                const auto step=unsigned(phase*frames+.5)%frames;
                const auto facing=Rotation(tile.x+tile.z*Slope(bx,seed+m.phase),tile.z);
                const auto body=at+v.up*(Bounce(phase)*m.scale);
                const auto& c=coat.Select((body-eye).Length(),m.scale,focal,pixelError);
                const auto& gait=legs[step].Select((at-eye).Length(),m.scale,focal,pixelError);
                Emit(scene,body,facing,c.mesh,key,float(m.scale));
                Emit(scene,at,facing,gait.mesh,key+1,float(m.scale));
                triangles+=c.triangles+gait.triangles;
            }
            if(dist>1200.)return;
            const double dry=Dry(x,z);
            const unsigned key=0x5a000000u+id*4;
            auto up=ground.surface.body.Up(center);
            if(dry>.56){
                const unsigned n=dist<130.?3:1;
                for(unsigned j=0;j<n;++j){
                    const double age=Frac(time*.43+Unit(id+373*j));
                    const auto pos=center-tile.x*(4.+j*13.+age*7.)+tile.z*(Unit(id+j)*22.+3.*age);
                    const float r=float((1.1+age*4.3)*dry*std::sin(age*tau*.5));
                    if(r>.04f)Emit(scene,pos+up*(.32+age*2.2),q,dust,key+j,r,true);
                }
            }
            if((z==0.&&std::abs(x)>112.)||z>width-26.){
                const auto edge=z==0.?-14.:39.;
                for(unsigned j=0;j<14;++j){
                    const double age=Frac(time*.54+Unit(id+471*j));
                    auto pos=center+tile.z*(edge+3.*std::sin(age*tau+j))-tile.x*(Unit(id+j)*41.+age*13.);
                    const auto a=age*11.+j;
                    const auto spin=Rotation(tile.x*std::cos(a)+up*std::sin(a),tile.z);
                    Emit(scene,pos+up*(.18+3.*std::sin(age*tau*.5)),spin,leaf,0x5b000000u+id*16+j,1);
                }
            }
        });
        scene.count=unsigned(scene.objects.size());
        if(input.time-report>2.){
            const auto cpu=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-startCpu).count();
            char line[380];
            std::snprintf(line,sizeof(line),"lamar population=%u submitted=%u poses=%zu mg2_grouped=%u triangles=%llu focal=%.1f target_px=%.2f time=%.3f paused=%d impacts=%u nearest=%.2f draw_cpu_ms=%.3f mt2_refreshed=%u\r\n",
                population,submitted,scene.objects.size()-first,grouped,triangles,
                focal,pixelError,time,int(clock.paused),impacts,nearest,cpu,refreshed);
            DiagnosticLine(line);report=input.time;
        }
    }
public:
    Herd(SceneData& scene,const Planet& planet):ground{PlanetSurface{planet,TerritorialCatalog::Side*.5}}{
        motion.resize((population/(block*lanes)+1)*(lanes/block));
        // Fill terrain samples before the first XR image rather than stall on a head turn.
        Blocks(population,0.,[&](unsigned,double x,double z,unsigned,double,unsigned){
            const auto strip=unsigned(z/(block*breadth)+.5);
            for(double d=-32.;d<=80.;d+=16.)ground.SampleAt(x+d,strip);
        });
        skin=Palette(scene);
        const auto firstIndex=scene.meshes.indices.size();
        const auto firstVertex=scene.meshes.vertices.size();
        auto bake=[&](const Model& m){return Bake(scene,m);};
        Model body,terminal,feet[frames];
        body.Body();body.Coat(12400);
        coat=CompilePart(body,terminal,bake);
        size_t gaitCuts=0;
        for(unsigned j=0;j<frames;++j){
            Model gait;gait.Legs(double(j)/frames);
            legs[j]=CompilePart(gait,feet[j],bake);
            gaitCuts+=legs[j].cuts.size();
        }
        // Amortize instance submission only when every member can use its
        // terminal MG2 cut. Bound the full source, including the body bounce.
        for(unsigned p=0;p<patterns;++p)for(unsigned j=0;j<groupFrames;++j){
            Model m;
            auto& batch=groups[p][j];
            for(unsigned k=0;k<block*block;++k){
                const auto a=Member(p,k);
                const double phase=Frac(double(j)/groupFrames+a.phase);
                const unsigned step=unsigned(phase*frames+.5)%frames;
                const Vec base{a.x,0,a.z},torso{a.x,Bounce(phase)*a.scale,a.z};
                AppendPart(m,terminal,torso,a.scale);
                AppendPart(m,feet[step],base,a.scale);
                batch.radius=std::max({batch.radius,Radius(torso)+coat.radius*a.scale,
                    Radius(base)+legs[step].radius*a.scale});
                batch.error=std::max(batch.error,a.scale*std::max(coat.cuts.front().error,
                    legs[step].cuts.front().error));
            }
            batch.mesh=bake(m);batch.triangles=unsigned(m.indices.size()/3);
        }
        char line[256];
        std::snprintf(line,sizeof(line),"lamar_mg2 source_triangles=%u body_cuts=%zu gait_poses=%u gait_cuts=%zu batch_triangles=%u catalog_triangles=%zu catalog_vertices=%zu\r\n",
            coat.cuts.back().triangles+legs[0].cuts.back().triangles,coat.cuts.size(),frames,gaitCuts,groups[0][0].triangles,
            (scene.meshes.indices.size()-firstIndex)/3,scene.meshes.vertices.size()-firstVertex);
        DiagnosticLine(line);
        Model cloud;
        for(unsigned j=0;j<13;++j){
            auto k=j*713;
            cloud.Oval({(Unit(k)-.5)*2.8,Unit(k+1)*.44,(Unit(k+2)-.5)*1.7},
                       {.35+.7*Unit(k+3),.27+.38*Unit(k+4),.62},6,Dust);
        }
        dust=Bake(scene,cloud);
        AssetMaterial a{};a.colorRoughness={.46f,.295f,.153f,.93f};a.alphaMode=2;a.alpha=.049f;a.doubleSided=1;
        dustMat=unsigned(scene.materials.size());scene.materials.push_back(a);scene.materialNames.push_back("Lamar / loess");
        Model blade;blade.Oval({},{.132,.013,.051},5,Leaf);leaf=Bake(scene,blade);
        auto& mesh=scene.meshes;mesh.skin.resize(mesh.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(mesh.indices.size()/3,Invalid);
    }
    RenderContributions Bind(RenderContributions old){
        base=old;auto out=old;out.context=this;
        out.appendContext=[](void* context,RenderScene& r,const FrameInput& f,double t){
            auto& self=*static_cast<Herd*>(context);
            if(self.base.appendContext)self.base.appendContext(self.base.context,r,f,t);
            self.Draw(r,f);
        };
        if(old.lightContext)out.lightContext=[](void* context,SceneLight& l,double t){
            auto& b=static_cast<Herd*>(context)->base;b.lightContext(b.context,l,t);
        };
        if(old.residentTiles)out.residentTiles=[](void* context){
            auto& b=static_cast<Herd*>(context)->base;return b.residentTiles(b.context);
        };
        return out;
    }
    float Tick(FrameInput& frame,WorldPoint eye,double pixels,bool live,bool toggle,const EarthApproach& eyes,double error=1.1){
        // A Sweni session reserves both catalogues. Start Lamar's clock only
        // when the observer actually reaches the valley, even hours later.
        const auto relative=eye-ground.surface.body.center;
        frame.lamarActive=!Sweni::visit||(!frame.faunaStation&&(relative-ground.v.up*Planet::Radius).Length()<60000.);
        if(!frame.lamarActive){clock.last=-1.;return 0.f;}
        view=eyes;focal=pixels;pixelError=error;
        clock.Advance(frame.time,live,toggle);
        const double time=clock.seconds;
        frame.herdTime=time;frame.herdPaused=clock.paused;
        if(ActivePlanetSoil)ActivePlanetSoil->Migration(time,population);
        const auto viewer=ground.v.Local(eye-ground.surface.body.center);
        nearest=1.e8;
        tracks.Begin();
        double jolt=0.;
        if(std::abs(viewer.y)<12000.)LocalBlocks(population,time,viewer.x,viewer.z,[&](unsigned id,double x,double z,unsigned pattern,double seed,unsigned n){
            if(std::abs(viewer.x-x)>95.||std::abs(viewer.z-z)>82.)return;
            for(unsigned i=0;i<n;++i){
                const auto m=Member(pattern,i);
                const double bx=x+m.x,bz=Across(bx,z+m.z,seed+m.phase);
                const double dx=bx-viewer.x,dz=bz-viewer.z;
                const double radius=std::sqrt(dx*dx+dz*dz);
                if(radius<nearest){
                    const auto h=ActiveEarthAtlas->At(ground.v.Relative(bx,bz)).height;
                    nearest=std::hypot(radius,h+1.-viewer.y);
                }
                if(radius>25.||!ActivePlanetSoil||!live)continue;
                tracks.Visit(ground,*ActivePlanetSoil,viewer,time,id+(i/block)*lanes+i%block,
                    x+m.x,z+m.z,m,seed+m.phase,[&](WorldPoint p,double load){
                        jolt=std::max(jolt,load/20000./(1.+.35*(eye-p).Length()));
                    });
            }
        });
        if(live&&ActivePlanetSoil&&std::abs(viewer.y)<12000.)
            tracks.Wake(ground,*ActivePlanetSoil,viewer,time,population);
        tracks.previous=time;impacts+=tracks.applied;
        if(!live||clock.paused||frame.time<nextPulse||nearest>38.)return 0.f;
        nextPulse=frame.time+.071;
        return float(std::clamp(.53*(1.-nearest/38.)*(.68+.28*std::sin(time*39.))+jolt,.02,.94));
    }
};
}

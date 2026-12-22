#pragma once
#include "SavannaModels.h"
#include "SweniLife.h"
#include "SweniSupport.h"
#include "EarthSoilAdmission.h"
#include "RenderContributions.h"
#include "Assets.h"
#include "Lamar.h"
#include "Mg2Error.h"
#include "SolarSystem.h"
#include <cstdio>

namespace OASIS::Sweni {
// Mesh topology belongs to the species. All cuts of one animal reference
// the same skeleton. Only the cut requested by MG2 is deformed and traced.
class Wildlife {
    struct Output {std::array<unsigned,3> mesh{};unsigned first{},binding{};double due=-1.;};
    struct State {
        WorldPoint anchor{};
        P terrainPosition{};
        double elevation{};
        bool located{};
        std::array<bool,4> stance{};
        bool primed{};
    };
    PlanetSurface terrain;
    Population population;
    Lamar::Clock clock;
    RenderContributions base{};
    std::array<Output,Population::count> slots{};
    EarthApproach view{};
    double pixelError=1.1;
    unsigned submitted{},updated{},triangles{};
    std::array<std::array<unsigned,3>,5> costs{};
    double report=-10.;
    std::vector<SceneNode>& poses;
    std::array<State,Population::count> state{};
    unsigned material{};
    P viewer{},observed{};
    double altitude{},pixels{1200.};
    bool active{};double observedAltitude{};
    // Continuous two-channel pigment ramp. Adjacent texels also mix smoothly
    // over shoulders and the muzzle. No per-individual textures.
    static unsigned Ramp(SceneData& scene){
        TextureData tex{};
        tex.width=tex.height=256;tex.mips=1;tex.offsets={0};
        tex.format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        for(unsigned blue=0;blue<256;++blue)for(unsigned red=0;red<256;++red){
            for(auto c:{red,(red+blue)/2,blue,255u})tex.bytes.push_back(std::byte(c));
        }
        AssetMaterial mat{};mat.doubleSided=1;mat.colorRoughness={1,1,1,.83f};
        mat.albedo=unsigned(scene.textures.size());scene.textures.push_back(std::move(tex));
        unsigned id=unsigned(scene.materials.size());scene.materials.push_back(mat);
        scene.materialNames.emplace_back("Sweni / faune");return id;
    }
    static unsigned Bake(SceneData& scene,const Skin& m,const Output& out){
        auto& mesh=scene.meshes;
        MeshRange r{};r.firstVertex=unsigned(mesh.vertices.size());
        r.firstMeshlet=unsigned(mesh.meshlets.size());r.firstIndex=unsigned(mesh.indices.size());
        for(const auto& v:m.vertices){
            const auto p=v.p,n=v.n;
            mesh.vertices.push_back({{float(p.x),float(p.y),float(p.z)},{float(n.x),float(n.y),float(n.z)},
                {(float(v.rgb>>16)+.5f)/256.f,(float(v.rgb&255u)+.5f)/256.f}});
            mesh.skin.push_back({{v.bone,v.other,v.third,v.fourth},{},
                {float(1.-v.blend-v.w3-v.w4),float(v.blend),float(v.w3),float(v.w4)},{}});
        }
        for(auto k:m.indices)mesh.indices.push_back(k+r.firstVertex);
        FinishRange(mesh,r);
        const auto id=unsigned(mesh.ranges.size());mesh.ranges.push_back(r);
        mesh.deformations.emplace_back();
        mesh.motions.push_back({out.first,out.binding,JointCount});return id;
    }
    static void BindBones(SceneData& scene,Output& out){
        out.first=unsigned(scene.nodes.size());out.binding=unsigned(scene.bones.size());
        XMFLOAT4X4 identity{};XMStoreFloat4x4(&identity,XMMatrixIdentity());
        for(unsigned j=0;j<JointCount;++j){
            SceneNode n{};n.matrixOnly=1;n.matrix=identity;
            scene.nodes.push_back(n);scene.nodeOrder.push_back(out.first+j);
            scene.bones.push_back({out.first+j,identity});
        }
    }
    WorldPoint ground(P p)const{
        if(ActivePlanetSoil)if(const auto* index=ActivePlanetSoil->SweniGround())
            return index->ground(terrain,p);
        const auto q=terrain.body.center+SweniFrame().at(p);
        if(auto contact=terrain.RadialContact(q))return *contact;
        return terrain.Warp(q);
    }
    void pose(Animal& a,Output& slot,double distance,bool projected){
        const auto& f=SweniFrame();auto& cache=state[a.id];
        const auto form=a.form();
        const double now=clock.seconds;
        // Observer-relative motion is continuous. Sample only the residual
        // joint motion, stagger evaluation, and never replay a missed pose.
        const double motion=a.velocity+form.height*a.scale*(.18+a.look+.45*a.sip);
        const double rate=projected?std::max(24.,pixels*motion/(pixelError*std::max(.01,distance))):24.;
        const bool update=now>=slot.due||(!clock.paused&&slot.due-now>1./rate);
        auto action=a.action(observed,observedAltitude-cache.elevation);
        const double level=cache.elevation+action.breath*(stage-cache.elevation-a.scale*Form::hippoWaterline);
        action.water=(stage-level)/a.scale;
        cache.anchor=terrain.body.center+f.at(a.p)*(1.+level/Planet::Radius);
        if(!update)return;
        // The leg solver can correct up to 23 cm per unit of body scale.
        // Sample the four supports when that correction can be seen.
        if(projected&&a.sink<.01&&Mg2Refine(.23*a.scale,distance,pixels,pixelError)){
            for(unsigned i=0;i<4;++i){
                auto p=form.limb(i)[3];
                auto q=a.p+(a.heading*p.x+a.heading.side()*p.z)*a.scale;
                auto hit=ground(q);
                if(ActivePlanetSoil)if(auto h=ActivePlanetSoil->Floor(hit))hit=*h;
                action.floors[i]=std::clamp((terrain.body.Altitude(hit)-level)/a.scale,-.23,.23);
            }
        }
        Skeleton rig;rig.pose(form,action);
        for(unsigned j=0;j<JointCount;++j){
            const auto& b=rig.bone[j];auto& node=poses[slot.first+j];
            XMStoreFloat4x4(&node.matrix,XMMatrixSet(
                float(b.x.x),float(b.x.y),-float(b.x.z),0,
                float(b.y.x),float(b.y.y),-float(b.y.z),0,
                -float(b.z.x),-float(b.z.y),float(b.z.z),0,
                float(b.p.x),float(b.p.y),-float(b.p.z),1));
        }
        ++updated;
        const double offset=unit(a.id+175);
        slot.due=(std::floor(now*rate+offset)+1.-offset)/rate;
        if(cache.primed&&distance<28.&&a.velocity>.1&&!clock.paused&&ActivePlanetSoil)
            for(unsigned i=0;i<4;++i)if(!cache.stance[i]&&rig.down[i]){
                const auto p=rig.soles[i];const auto axis=a.heading,lat=a.heading.side();
                const auto q=a.p+(axis*p.x+lat*p.z)*a.scale;
                const double weight=(i<2?.56:.44)*a.mass*9.80665*(1.+.34*action.run);
                const auto hit=ground(q);
                a.sole(i<2,[&](P off,double width,double fraction){
                    const auto point=hit+f.direction(axis*off.x+lat*off.z);
                    ActivePlanetSoil->Paw(point,f.direction(axis),f.direction(lat),weight*fraction,width);
                });
            }
        cache.stance=rig.down;cache.primed=true;
    }
    bool inView(WorldPoint d,double radius)const{
        if(!view.Valid())return true;
        const double z=EarthGeo::Dot(view.forward,d);
        if(z< -radius)return false;
        const double x=EarthGeo::Dot(view.right,d),y=EarthGeo::Dot(view.up,d);
        const double margin=radius*2.6+.18*std::max(0.,z)+.12;
        return x>=view.left*z-margin&&x<=view.rightEdge*z+margin&&
               y>=view.bottom*z-margin&&y<=view.top*z+margin;
    }
    void draw(RenderScene& scene,const FrameInput& input){
        if(!active)return;
        const auto& f=SweniFrame();
        auto sun=BetaSunPosition({},input.skyTime>=0.?input.skyTime:input.solarTime);
        const auto light=(f.east*sun.x+f.up*sun.y+f.north*sun.z)*(sun.y<0.?-1./BetaSunDistance:1./BetaSunDistance);
        submitted=updated=triangles=0;
        for(auto& a:population.herd){
            const auto form=a.form();
            const auto delta=f.direction(a.p-viewer)+f.up*(stage-altitude);
            const double radius=(form.length*.72+form.height*.45)*a.scale;
            const double distance=delta.Length();
            // Conservative stereo and light tests. Keep the caster even
            // behind the head when its shadow can enter either eye.
            auto& cache=state[a.id];
            if(!cache.located||cache.terrainPosition.x!=a.p.x||cache.terrainPosition.z!=a.p.z){
                cache.elevation=terrain.body.Altitude(ground(a.p));
                cache.terrainPosition=a.p;cache.located=true;
            }
            const double extent=radius+std::abs(cache.elevation-stage);
            const bool direct=inView(delta,extent);
            const double reach=extent/std::max(.001,std::abs(EarthGeo::Dot(light,f.up)));
            const bool shadow=!direct&&inView(delta-light*reach,extent+reach);
            auto& out=slots[a.id];
            if(!direct&&!shadow&&distance>28.){out.due=-1.;state[a.id].primed=false;continue;}
            const double depth=std::max(0.,distance-extent);
            pose(a,out,depth,direct||shadow);
            if(!direct&&!shadow)continue;
            // Independent geometric error for each projected envelope.
            // No per-species quota or sorting by distance to other animals.
            const double span=form.height*a.scale;
            if(!Mg2Refine(radius*2.,depth,pixels,pixelError))continue;
            unsigned cut=0;
            for(double residual:{.016,.042}){
                if(Mg2Refine(residual*span,depth,pixels,pixelError))break;
                ++cut;
            }
            ++submitted;triangles+=costs[unsigned(a.species)][cut];
            const auto x=f.direction(a.heading),z=f.direction(a.heading.side()),y=f.up;
            RenderObject o{};o.mesh=out.mesh[cut];o.id=0x59100000u+a.id;
            XMStoreFloat4(&o.current.q,XMQuaternionRotationMatrix(XMMatrixSet(
                float(x.x),float(x.y),float(x.z),0,float(y.x),float(y.y),float(y.z),0,
                float(z.x),float(z.y),float(z.z),0,0,0,0,1)));
            o.previous=o.current;o.scale={float(a.scale),float(a.scale),float(a.scale)};
            o.material=material;o.flags=DynamicObject|DeformedObject|NoCollision;
            scene.AttachOrigin(scene.objects.size(),state[a.id].anchor);scene.objects.push_back(o);
        }
        scene.count=unsigned(scene.objects.size());
        if(input.time-report>=2.){
            char line[180];
            std::snprintf(line,sizeof(line),"sweni population=%u submitted=%u poses=%u triangles=%u target_px=%.2f\r\n",
                Population::count,submitted,updated,triangles,pixelError);
            DiagnosticLine(line);report=input.time;
        }
    }
public:
    Wildlife(SceneData& scene,const Planet& body,std::vector<SceneNode>& shared)
        :terrain{body,TerritorialCatalog::Side*.5},poses(shared){
        material=Ramp(scene);scene.meshes.skin.resize(scene.meshes.vertices.size());
        // Keep each animal's three cuts contiguous so a sleeping animal
        // skips its own transforms without duplicating species geometry.
        std::array<std::array<unsigned,3>,5> sources;
        for(auto& cuts:sources)cuts.fill(Invalid);
        auto& mesh=scene.meshes;
        for(const auto& a:population.herd){
            const auto i=unsigned(a.species);
            auto& out=slots[a.id];
            const auto firstOrder=uint32_t(scene.nodeOrder.size());
            BindBones(scene,out);
            for(unsigned t=0;t<3;++t){
                auto& source=sources[i][t];
                if(source==Invalid){
                    const Skin skin=Sculpt{a.form(),t}.build();
                    costs[i][t]=unsigned(skin.indices.size()/3);
                    source=out.mesh[t]=Bake(scene,skin,out);
                }else{
                    out.mesh[t]=unsigned(mesh.ranges.size());
                    const auto range=mesh.ranges[source];
                    mesh.ranges.push_back(range);
                    mesh.deformations.emplace_back().sourcePlusOne=source+1u;
                    mesh.motions.push_back({out.first,out.binding,JointCount});
                }
            }
            scene.residentRigs.push_back({out.mesh[0],uint32_t(mesh.ranges.size()),
                out.first,firstOrder,out.binding,JointCount,true});
        }
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(mesh.indices.size()/3,Invalid);
        poses.insert(poses.end(),scene.nodes.begin()+poses.size(),scene.nodes.end());
        scene.liveNodePoses=&poses;
    }
    void Tick(FrameInput& frame,WorldPoint eye,double focal,bool live,bool toggle,
              const EarthApproach& eyes,double error){
        view=eyes;pixelError=error;
        const auto& f=SweniFrame();
        active=f.contains(eye-terrain.body.center,820.);
        if(!active){clock.last=-1.;return;}
        clock.Advance(frame.time,live,toggle);pixels=focal;
        frame.herdPaused=clock.paused;frame.herdTime=clock.seconds;
        viewer=f.local(eye-terrain.body.center);
        altitude=terrain.body.Altitude(eye);
        if(!clock.paused){observed=viewer;observedAltitude=altitude;}
        // Integrate locally. No catch-up loop when flying back from orbit.
        if(clock.seconds-population.seconds>.2)population.seconds=clock.seconds;
        while(clock.seconds-population.seconds>=1./48.)population.step(1./48.,viewer,altitude-stage);
    }
    RenderContributions Bind(RenderContributions old){
        base=old;auto out=old;out.context=this;
        out.appendContext=[](void* context,RenderScene& scene,const FrameInput& frame,double t){
            auto& self=*static_cast<Wildlife*>(context);
            if(self.base.appendContext)self.base.appendContext(self.base.context,scene,frame,t);
            self.draw(scene,frame);
        };
        if(old.lightContext)out.lightContext=[](void* context,SceneLight& l,double t){
            auto& b=static_cast<Wildlife*>(context)->base;b.lightContext(b.context,l,t);
        };
        if(old.residentTiles)out.residentTiles=[](void* context){
            auto& b=static_cast<Wildlife*>(context)->base;return b.residentTiles(b.context);
        };
        return out;
    }
};
}

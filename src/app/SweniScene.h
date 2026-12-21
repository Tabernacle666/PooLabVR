#pragma once
#include "SavannaModels.h"
#include "SweniLife.h"
#include "SweniSupport.h"
#include "EarthSoilAdmission.h"
#include "RenderContributions.h"
#include "Assets.h"
#include "Lamar.h"

namespace OASIS::Sweni {
// The current DXR deformation pass writes one vertex span per distinct pose.
// Bake a source only once per morphology and resolution. Reassign the output
// spans by apparent size so the calf uses the same topology as the parent.
class Wildlife {
    struct Output {unsigned mesh{},first{},owner=Invalid;double due=-1.;};
    struct State {
        WorldPoint anchor{};
        double elevation{},groundAt=-1.;
        std::array<bool,4> stance{};
        bool primed{};
    };
    PlanetSurface terrain;
    Support support;
    Population population;
    Lamar::Clock clock;
    RenderContributions base{};
    std::array<std::vector<Output>,5> slots;
    std::vector<SceneNode> poses;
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
    static Output Bake(SceneData& scene,const Skin& m){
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
        const auto start=unsigned(scene.nodes.size()),binding=unsigned(scene.bones.size());
        XMFLOAT4X4 identity{};XMStoreFloat4x4(&identity,XMMatrixIdentity());
        for(unsigned j=0;j<JointCount;++j){
            SceneNode n{};n.matrixOnly=1;n.matrix=identity;
            scene.nodes.push_back(n);scene.nodeOrder.push_back(start+j);
            scene.bones.push_back({start+j,identity});
        }
        mesh.deformations.emplace_back();
        mesh.motions.push_back({start,binding,JointCount});return {id,start};
    }
    WorldPoint ground(P p)const{
        return support.ground(terrain,p);
    }
    void pose(Animal& a,Output& slot,double distance){
        const auto& f=SweniFrame();auto& cache=state[a.id];
        const auto form=a.form();
        const double now=clock.seconds;
        const double rate=std::clamp(pixels*a.scale*form.height*.24/std::max(1.,distance),24.,90.);
        const bool update=slot.owner!=a.id||now>=slot.due;
        if(update||cache.groundAt<0.){
            const auto hit=ground(a.p);
            cache.elevation=terrain.body.Altitude(hit);
            cache.groundAt=now;
        }
        auto action=a.action(observed,observedAltitude-cache.elevation);
        const double level=cache.elevation+action.breath*(stage-cache.elevation-a.scale*Form::hippoWaterline);
        action.water=(stage-level)/a.scale;
        cache.anchor=terrain.body.center+f.at(a.p)*(1.+level/Planet::Radius);
        if(!update)return;
        if(distance<17.&&a.sink<.01)for(unsigned i=0;i<4;++i){
            auto p=form.limb(i)[3];
            auto q=a.p+(a.heading*p.x+a.heading.side()*p.z)*a.scale;
            auto hit=ground(q);
            if(ActivePlanetSoil)if(auto h=ActivePlanetSoil->Floor(hit))hit=*h;
            action.floors[i]=std::clamp((terrain.body.Altitude(hit)-level)/a.scale,-.23,.23);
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
        slot.owner=a.id;slot.due=now+1./rate;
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
    void draw(RenderScene& scene){
        if(!active)return;
        const auto& f=SweniFrame();
        for(unsigned i=0;i<5;++i){
            std::array<std::pair<double,unsigned>,Population::count> priority{};
            unsigned n=0;
            for(const auto& a:population.herd)if(unsigned(a.species)==i){
                double d=std::hypot((a.p-viewer).norm(),altitude-stage);
                priority[n++]={d/a.scale,a.id};
            }
            std::sort(priority.begin(),priority.begin()+n);
            for(unsigned rank=0;rank<n;++rank){
                auto& a=population.herd[priority[rank].second];
                auto& out=slots[i][rank];pose(a,out,priority[rank].first*a.scale);
                const auto x=f.direction(a.heading),z=f.direction(a.heading.side()),y=f.up;
                RenderObject o{};o.mesh=out.mesh;o.id=0x59100000u+a.id;
                XMStoreFloat4(&o.current.q,XMQuaternionRotationMatrix(XMMatrixSet(
                    float(x.x),float(x.y),float(x.z),0,float(y.x),float(y.y),float(y.z),0,
                    float(z.x),float(z.y),float(z.z),0,0,0,0,1)));
                o.previous=o.current;o.scale={float(a.scale),float(a.scale),float(a.scale)};
                o.material=material;o.flags=DynamicObject|DeformedObject|NoCollision;
                scene.AttachOrigin(scene.objects.size(),state[a.id].anchor);scene.objects.push_back(o);
            }
        }
        scene.count=unsigned(scene.objects.size());
    }
public:
    Wildlife(SceneData& scene,const Planet& body):terrain{body,TerritorialCatalog::Side*.5},support(terrain){
        material=Ramp(scene);scene.meshes.skin.resize(scene.meshes.vertices.size());
        for(unsigned i=0;i<5;++i){
            unsigned count=0;
            for(auto& a:population.herd)count+=unsigned(a.species)==i;
            const auto form=Form::For(Species(i));
            for(unsigned t=0;t<3&&slots[i].size()<count;++t){
                const unsigned end=std::min(count,t==0?(form.bull()?3u:2u):t==1?8u:count);
                const Skin skin=Sculpt{form,t}.build();
                while(slots[i].size()<end)slots[i].push_back(Bake(scene,skin));
            }
        }
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3,Invalid);
        poses=scene.nodes;scene.liveNodePoses=&poses;
    }
    void Tick(FrameInput& frame,WorldPoint eye,double focal,bool live,bool toggle){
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
            self.draw(scene);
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

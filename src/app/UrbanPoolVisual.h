#pragma once
#include "EarthSoilAdmission.h"
#include "../core/Assets.h"

namespace OASIS {
// Above-ground galvanized pool. A single curved bay is shared by all 24
// uprights. A failure replaces just the struck bay with a peeled steel flap.
class UrbanPoolVisual {
    using B=Matter::PoolBasin;
    using V=XMFLOAT3;
    uint32_t steel_{},vinyl_{},rail_{},blue_{},water_{};
    uint32_t wall_{},lining_{},cap_{},stripe_{},flap_{},disk_{},stairs_{};
    std::array<uint32_t,18> wet_{};
    static V Polar(double a,double radius,double y){
        return {float(std::sin(a)*radius),float(y),float(std::cos(a)*radius)};
    }
    struct Builder {
        MeshData& m;
        void Tri(V a,V b,V c,float water=0.f){
            const auto u=Sub(b,a),v=Sub(c,a);
            const auto n=Unit(V{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x});
            for(auto p:{a,b,c}){
                m.indices.push_back(uint32_t(m.vertices.size()));
                m.vertices.push_back(Vertex{p,n,{p.x/2.1f,p.z/2.1f},{water?10.f:0.f,water}});
            }
        }
        void Quad(V a,V b,V c,V d,float water=0.f){Tri(a,b,c,water);Tri(a,c,d,water);}
        void Box(float x,float y,float z,float w,float h,float d){
            V p[8];
            for(unsigned i=0;i<8;++i)p[i]={x+(i&1?w:-w)*.5f,y+(i&2?h:-h)*.5f,z+(i&4?d:-d)*.5f};
            auto face=[&](int a,int b,int c,int e){Quad(p[a],p[b],p[c],p[e]);};
            face(0,2,3,1);face(4,5,7,6);face(0,4,6,2);
            face(1,3,7,5);face(2,6,7,3);face(0,1,5,4);
        }
    };
public:
    void Install(SceneData& scene){
        const auto mat=[&](const char* name,XMFLOAT4 color,float metal){
            const auto index=uint32_t(scene.materials.size());
            AssetMaterial m{};m.doubleSided=1;m.colorRoughness=color;m.emissionMetallic.w=metal;
            scene.materials.push_back(m);scene.materialNames.emplace_back(name);return index;
        };
        steel_=mat("Pool enamel",{.62f,.67f,.64f,.48f},.22f);
        vinyl_=mat("Pool liner",{.032f,.24f,.50f,.34f},0.f);
        rail_=mat("Pool ivory rail",{.82f,.77f,.61f,.49f},.09f);
        blue_=mat("Pool stripe",{.012f,.109f,.20f,.38f},.14f);
        water_=mat("Pool free surface",{1,1,1,.15f},0.f);
        scene.materials[water_].unlit=19u; // Earth hydro shader with pool UV class
        scene.materials[water_].doubleSided=0;
        auto mesh=[&](auto generate){
            auto& m=scene.meshes;
            MeshRange range{};range.firstIndex=uint32_t(m.indices.size());
            range.firstVertex=uint32_t(m.vertices.size());range.firstMeshlet=uint32_t(m.meshlets.size());
            Builder g{m};generate(g);FinishRange(m,range);
            const auto id=uint32_t(m.ranges.size());
            m.ranges.push_back(range);m.motions.emplace_back();m.deformations.emplace_back();
            return id;
        };
        // Angles increase clockwise from the positive longitudinal axis.
        auto arc=[](int i){return B::Pitch*(double(i)/32.-.5);};
        wall_=mesh([&](Builder& g){
            for(int i=0;i<32;++i){
                const double a=arc(i),b=arc(i+1);
                const double r=i%2?4.019:4.026,s=i%2?4.026:4.019;
                g.Quad(Polar(a,r,-.035),Polar(b,s,-.035),Polar(b,s,.97),Polar(a,r,.97));
            }
        });
        lining_=mesh([&](Builder& g){
            for(int i=0;i<32;++i){
                const double a=arc(i),b=arc(i+1);
                g.Quad(Polar(a,4.,-.60),Polar(a,4.,.97),Polar(b,4.,.97),Polar(b,4.,-.60));
            }
        });
        stripe_=mesh([&](Builder& g){
            for(int i=0;i<32;++i)for(double y:{.74,.84}){
                const double a=arc(i),b=arc(i+1),h=y==.74?.073:.018;
                g.Quad(Polar(a,4.027,y),Polar(b,4.027,y),Polar(b,4.027,y+h),Polar(a,4.027,y+h));
            }
        });
        cap_=mesh([&](Builder& g){
            for(int i=0;i<32;i+=4){
                const double a=arc(i),b=arc(i+4);
                g.Quad(Polar(a,3.94,1),Polar(a,4.10,1),Polar(b,4.10,1),Polar(b,3.94,1));
                for(double r:{3.94,4.10})g.Quad(Polar(a,r,.945),Polar(b,r,.945),Polar(b,r,1),Polar(a,r,1));
            }
            const auto post=Polar(arc(0),4.047,.48);
            g.Box(post.x,.48f,post.z,.074f,.96f,.078f);
            g.Box(post.x,.038f,post.z,.13f,.076f,.14f);
            g.Box(post.x,.966f,post.z,.118f,.068f,.19f);
        });
        flap_=mesh([&](Builder& g){
            for(int i=0;i<32;++i){
                auto fold=[&](int j){
                    const double t=double(j)/32.;
                    return Polar(arc(j),4.08+.88*std::sin(t*std::numbers::pi),.06+.35*std::pow(t,7.)+.025*(j%2));
                };
                g.Quad(Polar(arc(i),4.,0.),Polar(arc(i+1),4.,0.),fold(i+1),fold(i));
            }
        });
        stairs_=mesh([](Builder& g){
            for(float x:{-.255f,.255f}){
                for(float z:{3.76f,4.30f})g.Box(x,.71f,z,.038f,1.42f,.038f);
                g.Box(x,1.42f,4.03f,.044f,.044f,.58f);
            }
            for(float z:{3.76f,4.30f})for(int j=1;j<4;++j)g.Box(0,j*.25f,z,.52f,.038f,.13f);
            g.Box(0,1.03f,4.03f,.55f,.057f,.58f);
        });
        disk_=mesh([](Builder& g){
            constexpr int n=B::Panels*8;
            for(int i=0;i<n;++i)g.Tri({},Polar(B::Pitch*i/8.,4.,0),Polar(B::Pitch*(i+1)/8.,4.,0),33.f);
        });
        for(size_t j=0;j<wet_.size();++j)wet_[j]=mesh([&](Builder& g){
            for(int i=0;i<32;i+=4){
                const double a=arc(i),b=arc(i+4),outer=4.+.25*(j+1);
                g.Quad(Polar(a,4.,0),Polar(a,outer,0),Polar(b,outer,0),Polar(b,4.,0),34.f);
            }
        });
        scene.meshes.skin.resize(scene.meshes.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3,Invalid);
    }
    void Append(RenderScene& render,WorldPoint eye)const{
        const auto* site=ActivePlanetSoil?ActivePlanetSoil->PoolSite():nullptr;
        if(!site)return;
        const auto& b=*site->patch.Basin();
        const auto origin=site->Position({b.x,b.z},b.base);
        if((eye-origin).Length()>1200.)return;
        auto axis=[](WorldPoint v){return XMVectorSet(float(v.x),float(v.y),float(v.z),0);};
        const XMMATRIX basis(axis(site->east),axis(site->up),axis(site->north),XMVectorSet(0,0,0,1));
        auto part=[&](uint32_t mesh,uint32_t mat,unsigned id,int panel,double height=0.){
            RenderObject obj{};
            obj.current=FromMatrix(XMMatrixRotationY(float(panel*B::Pitch))*XMMatrixTranslation(0,float(height),0)*basis);
            obj.previous=obj.current;obj.id=0x66000000u+id;obj.flags=DynamicObject;
            obj.mesh=mesh;obj.material=mat;
            render.AttachOrigin(render.objects.size(),origin);render.objects.push_back(obj);
        };
        for(int i=0;i<B::Panels;++i){
            const auto& o=b.outlets[i];
            const unsigned id=unsigned(i)*8;
            if(o.torn)part(flap_,steel_,id+4,i);
            else{
                part(wall_,steel_,id,i);part(lining_,vinyl_,id+1,i);
                part(cap_,rail_,id+2,i);part(stripe_,blue_,id+3,i);
            }
            if(o.Reach()>.05)part(wet_[std::min(size_t(o.Reach()*4.),wet_.size()-1)],water_,id+5,i,B::Film(o));
        }
        part(stairs_,rail_,240,18);
        if(b.Volume()>0.)part(disk_,water_,241,0,b.Level()<=.001?b.Level()-.002:b.Level());
        render.count=uint32_t(render.objects.size());
    }
};
}

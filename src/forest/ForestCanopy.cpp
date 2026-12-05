// Reuse the organic canopy recipes, transported wood frames and atlas from
// main (OrganicForest.cpp, ea688df). This module has no render API dependency.
#include "ForestCanopy.h"
#include "BotanicalVariation.h"
#include <utility>

namespace OASIS::Forest {
namespace {
constexpr float Pi=3.14159265358979323846f;
constexpr float Tau=2.f*Pi;
XMFLOAT3 Cross(XMFLOAT3 a,XMFLOAT3 b){
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
XMFLOAT3 Lerp(XMFLOAT3 a,XMFLOAT3 b,float t){
    return Add(a,Scale(Sub(b,a),t));
}
float Variation(uint32_t seed,int a,int b=0,int c=0){
    return BotanicalVariation::Random(seed^uint32_t(a+1)*0x9e3779b9u^uint32_t(b+19)*0x85ebca6bu^uint32_t(c+31)*0xc2b2ae35u);
}
// Parallel-transported ring frames keep contiguous woody segments welded
// geometrically, including at LOD changes. No extra render objects.
struct WoodFrame {
    XMFLOAT3 axis0{},axis1{},side0{},side1{};
    float distance0{},distance1{};
};
XMFLOAT3 Perpendicular(XMFLOAT3 axis){
    return Unit(Cross(axis,std::abs(axis.y)>.92f?XMFLOAT3{1,0,0}:XMFLOAT3{0,1,0}));
}
XMFLOAT3 Transport(XMFLOAT3 side,XMFLOAT3 axis){
    const auto p=Sub(side,Scale(axis,Dot(side,axis)));
    return Dot(p,p)>1.e-8f?Unit(p):Perpendicular(axis);
}
std::vector<WoodFrame> WoodFrames(const CanopyLibrary& library,const CanopyAssembly& assembly){
    const auto& p=assembly.placements;
    std::vector<WoodFrame> frames(p.size());
    std::vector<uint32_t> next(p.size(),Invalid);
    const auto wood=[&](size_t i){return library.parts.at(p[i].part).sides!=0;};
    for(uint32_t i=0;i<p.size();++i){
        const auto parent=p[i].parent;
        if(!wood(i)||parent==Invalid||!wood(parent)||next[parent]!=Invalid)continue;
        if(library.parts[p[i].part].kind!=library.parts[p[parent].part].kind)continue;
        const auto gap=Sub(p[i].root,p[parent].tip);
        if(Dot(gap,gap)<1.e-10f&&std::abs(p[i].radius0-p[parent].radius1)<1.e-5f)next[parent]=i;
    }
    for(uint32_t i=0;i<p.size();++i){
        if(!wood(i))continue;
        auto& f=frames[i];
        const auto delta=Sub(p[i].tip,p[i].root);
        const auto axis=Unit(delta);
        const auto parent=p[i].parent;
        if(parent!=Invalid&&next[parent]==i){
            f.axis0=frames[parent].axis1;f.side0=frames[parent].side1;
            f.distance0=frames[parent].distance1;
        }else{
            f.axis0=axis;f.side0=Perpendicular(axis);
        }
        f.axis1=axis;
        if(next[i]!=Invalid){
            const auto child=Unit(Sub(p[next[i]].tip,p[next[i]].root));
            const auto average=Add(axis,child);
            if(Dot(average,average)>1.e-8f)f.axis1=Unit(average);
        }
        f.side1=Transport(f.side0,f.axis1);
        f.distance1=f.distance0+Length(delta);
    }
    return frames;
}
struct MeshBuilder : Triangles {
    void Tube(XMFLOAT3 a,XMFLOAT3 b,float radius0,float radius1,const CanopyPart& part,const WoodFrame& f){
        const auto base=uint32_t(vertices.size());
        const auto stride=part.sides+1u;
        for(unsigned end=0;end<2;++end){
            const auto center=end?b:a;
            const auto axis=end?f.axis1:f.axis0;
            const auto tangent=end?f.side1:f.side0;
            const auto bitangent=Cross(axis,tangent);
            const float radius=end?radius1:radius0;
            const float v=end?f.distance1:f.distance0;
            for(unsigned i=0;i<stride;++i){
                const auto p=part.ring[i];
                const auto n=Unit(Add(Scale(tangent,p.x),Scale(bitangent,p.y)));
                XMFLOAT2 uv{float(i)/float(part.sides),v};
                {
                    // Two continuous cylindrical half-charts with opposite
                    // orientation: no fractional winding mismatch at the
                    // closing seam as the radius changes. Local metres, then
                    // instance scale at render/ray vertices. An even ring
                    // has exactly unit arc-length density on both halves;
                    // odd-sided small branches use the nearest fold vertex.
                    const unsigned fold=part.sides/2u;
                    const float arc=i<=fold?float(i)/float(fold):
                        float(part.sides-i)/float(part.sides-fold);
                    const float radiusMeters=radius;
                    uv.x=Pi*radiusMeters*arc;
                    // Continuous axial shear decorrelates the two charts.
                    // Both copies of the closing ring vertex have the same UV.
                    uv.y=v+.35f*radiusMeters*(i==part.sides?0.f:p.y);
                }
                const auto p3=Add(center,Scale(n,radius));
                vertices.push_back({{p3.x,p3.y,p3.z},{n.x,n.y,n.z},{uv.x,uv.y}});
            }
        }
        for(unsigned i=0;i<part.sides;++i){
            const auto aa=base+i,ab=aa+1,ba=aa+stride,bb=ba+1;
            indices.insert(indices.end(),{aa,ab,bb,aa,bb,ba});
        }
    }
    // A physical, fixed-orientation sprig. No camera-facing geometry.
    void Sprig(XMFLOAT3 root,XMFLOAT3 tip,XMFLOAT3 transverse,float width){
        const auto axis=Unit(Sub(tip,root));
        const auto side=Unit(Sub(transverse,Scale(axis,Dot(axis,transverse))));
        const auto n=Unit(Cross(side,axis));
        const auto base=uint32_t(vertices.size());
        auto append=[&](XMFLOAT3 point,float u,float v){
            vertices.push_back({{point.x,point.y,point.z},{n.x,n.y,n.z},{u,v}});
        };
        append(Add(root,Scale(side,-width)),0,0);
        append(Add(root,Scale(side,width)),1,0);
        append(Add(tip,Scale(side,width)),1,1);
        append(Add(tip,Scale(side,-width)),0,1);
        indices.insert(indices.end(),{base,base+1,base+2,base,base+2,base+3});
    }
};
uint32_t InternPart(CanopyLibrary& library,CanopyPartKind kind,unsigned sides){
    for(uint32_t i=0;i<library.parts.size();++i){
        const auto& part=library.parts[i];
        if(part.kind==kind&&part.sides==sides)return i;
    }
    CanopyPart part{};
    part.kind=kind;part.sides=sides;
    if(sides){
        part.ring.reserve(sides+1u);
        for(unsigned i=0;i<=sides;++i){
            const float angle=Tau*float(i)/float(sides);
            part.ring.push_back({std::cos(angle),std::sin(angle)});
        }
    }
    const auto id=uint32_t(library.parts.size());
    library.parts.push_back(std::move(part));
    return id;
}
struct AssemblyBuilder {
    CanopyLibrary& library;
    CanopyAssembly assembly;
    uint32_t Tube(CanopyPartKind kind,XMFLOAT3 root,XMFLOAT3 tip,float radius0,float radius1,unsigned sides,
                  uint32_t parent=Invalid){
        const auto id=uint32_t(assembly.placements.size());
        assembly.placements.push_back({InternPart(library,kind,sides),root,tip,{},radius0,radius1,parent});
        return id;
    }
    void Sprig(CanopyPartKind kind,XMFLOAT3 root,XMFLOAT3 tip,XMFLOAT3 transverse,float width,uint32_t parent){
        assembly.placements.push_back({InternPart(library,kind,0),root,tip,transverse,width,0.f,parent});
    }
};
// Species-authored growth curves, deterministic per specimen. All growth is
// performed only on an ARB-1 recipe miss; placements remain assembly-local.
struct AxisSample {XMFLOAT3 position,direction;float radius;uint32_t parent;};
struct GrowthAxis {
    std::vector<XMFLOAT3> points;
    std::vector<float> radii;
    std::vector<uint32_t> segments;
    AxisSample At(float t)const{
        const float u=std::clamp(t,0.f,1.f)*float(segments.size());
        const auto i=std::min(size_t(u),segments.size()-1u);
        const float f=u-float(i);
        return {Lerp(points[i],points[i+1],f),Unit(Sub(points[i+1],points[i])),
            radii[i]+(radii[i+1]-radii[i])*f,segments[i]};
    }
};
GrowthAxis Grow(AssemblyBuilder& tree,CanopyPartKind kind,XMFLOAT3 start,XMFLOAT3 control,
                XMFLOAT3 end,float r0,float r1,unsigned sides,unsigned steps,uint32_t parent,float taper=1.f){
    GrowthAxis path;
    path.points.reserve(steps+1u);path.radii.reserve(steps+1u);path.segments.reserve(steps);
    path.points.push_back(start);path.radii.push_back(r0);
    for(unsigned i=1;i<=steps;++i){
        const float t=float(i)/float(steps);
        const auto p=Lerp(Lerp(start,control,t),Lerp(control,end,t),t);
        const float r=r1+(r0-r1)*std::pow(1.f-t,taper);
        parent=tree.Tube(kind,path.points.back(),p,path.radii.back(),r,sides,parent);
        path.segments.push_back(parent);path.points.push_back(p);path.radii.push_back(r);
    }
    return path;
}
XMFLOAT3 Radial(float a){return {std::cos(a),0,std::sin(a)};}
float Range(uint32_t seed,int a,int b,int c,float lo,float hi){
    return lo+(hi-lo)*Variation(seed,a,b,c);
}
GrowthAxis GrowTrunk(AssemblyBuilder& tree,uint32_t seed,float height,float radius,bool broadleaf){
    const float a=Tau*Variation(seed,90,0),b=a+Range(seed,90,1,0,1.2f,3.8f);
    const auto bend=Scale(Radial(a),height*Range(seed,90,2,0,.006f,broadleaf?.18f:.085f));
    const auto tip=Scale(Radial(b),height*Range(seed,90,3,0,.008f,broadleaf?.16f:.085f));
    return Grow(tree,CanopyPartKind::Trunk,{0,0,0},Add(bend,{0,height*.49f,0}),
        Add(tip,{0,height,0}),radius,broadleaf?.045f:.012f, broadleaf?20u:18u,12u,Invalid,1.55f);
}
void GrowRoots(AssemblyBuilder& tree,const GrowthAxis& trunk,uint32_t seed,float radius,bool broadleaf){
    const unsigned count=5u+unsigned(Variation(seed,91,0)*4.f);
    const float phase=Tau*Variation(seed,91,1);
    for(unsigned i=0;i<count;++i){
        const float a=phase+Tau*float(i)/float(count)+Range(seed,91,i,2,-.25f,.25f);
        const auto radial=Radial(a),side=Radial(a+Pi*.5f);
        const auto base=trunk.At(Range(seed,91,i,3,.006f,.022f));
        const float length=radius*Range(seed,91,i,4,1.2f,broadleaf?5.2f:4.5f);
        const auto end=Add(Scale(radial,length),{0,-.035f,0});
        const auto control=Add(Add(base.position,Scale(radial,length*.55f)),
            Add(Scale(side,length*Range(seed,91,i,5,-.20f,.20f)),{0,-base.position.y*.65f,0}));
        Grow(tree,CanopyPartKind::Root,base.position,control,end,radius*Range(seed,91,i,6,.22f,.65f),
            .012f,9u,3u,base.parent,1.4f);
    }
}
void NeedleSprigs(AssemblyBuilder& tree,const GrowthAxis& twig,uint32_t seed,int branch,int index,float size,bool spruce){
    // One actual woody twig, with two differently oriented needle-bearing
    // sprays attached to its terminal growth, plus a continuation spray.
    const auto at=twig.At(.48f),tip=twig.At(.88f);
    const auto transverse=Perpendicular(at.direction);
    const auto other=Cross(at.direction,transverse);
    const float angle=Range(seed,branch,index,70,-.55f,.55f);
    const auto side=Unit(Add(Scale(transverse,std::cos(angle)),Scale(other,std::sin(angle))));
    const auto side2=Unit(Cross(at.direction,side));
    const auto end=Add(tip.position,Scale(tip.direction,size*.65f));
    tree.Sprig(CanopyPartKind::Needles,at.position,end,side,size*(spruce?.53f:.62f),at.parent);
    tree.Sprig(CanopyPartKind::Needles,at.position,end,side2,size*(spruce?.42f:.36f),at.parent);
}
// Authored life-stage morphology, not a uniform scale of a finished adult.
struct GrowthForm {
    float height,radius,crown,firstConifer,firstBroadleaf,branchCount,asymmetry,loss;
};
constexpr std::array<GrowthForm,4> GrowthForms{{
    {1.f,1.f,1.f,.30f,.38f,1.f,.20f,0.f},       // established adult
    {.58f,.40f,.62f,.19f,.28f,.74f,.12f,0.f},   // young, narrow, vigorous
    {1.06f,1.24f,1.08f,.40f,.44f,.90f,.27f,0.f}, // mature, clear bole
    {.91f,1.09f,.94f,.34f,.40f,.95f,.40f,.20f}  // exposed, damaged crown
}};
CanopyAssembly MakeConifer(CanopyLibrary& library,unsigned seed,bool spruce,const GrowthForm& form){
    AssemblyBuilder tree{library,{}};
    const float height=(spruce?12.6f:11.8f)*form.height*Range(seed,80,0,0,.91f,1.09f);
    const float radius=(spruce?.35f:.40f)*form.radius*Range(seed,80,1,0,.72f,1.30f);
    const float crown=(spruce?3.25f:3.05f)*form.crown*Range(seed,80,2,0,.72f,1.30f);
    const auto trunk=GrowTrunk(tree,seed,height,radius,false);
    GrowRoots(tree,trunk,seed,radius,false);
    const unsigned whorls=unsigned(float((spruce?22u:19u)+unsigned(Variation(seed,80,3)*4.f))*form.branchCount);
    const float first=form.firstConifer+Range(seed,80,4,0,-.035f,.035f);
    const float exposed=Tau*Variation(seed,80,5);
    float phase=Tau*Variation(seed,80,6);
    for(unsigned w=0;w<whorls;++w){
        const float h=std::clamp(first+(.955f-first)*(float(w)+Range(seed,w,80,0,.12f,.88f))/float(whorls),first,.97f);
        phase+=Range(seed,w,80,1,1.05f,2.1f);
        const unsigned arms=4u+unsigned(Variation(seed,w,80,2)*3.f);
        for(unsigned arm=0;arm<arms;++arm){
            const int id=int(w*8u+arm);
            const float a=phase+Tau*float(arm)/float(arms)+Range(seed,id,81,0,-.27f,.27f);
            const auto radial=Radial(a),side=Radial(a+Pi*.5f);
            const auto base=trunk.At(std::clamp(h+Range(seed,id,81,1,-.008f,.008f),.05f,.98f));
            const float envelope=std::pow(std::max(.025f,1.f-h),spruce?.88f:1.12f);
            const float exposure=std::cos(a-exposed);
            if(exposure<-.25f&&Variation(seed,id,81,9)<form.loss)continue;
            const float asymmetry=1.f+form.asymmetry*exposure;
            const float length=crown*envelope*asymmetry*Range(seed,id,81,2,.70f,1.23f);
            const float rise=length*(spruce?Range(seed,id,81,3,-.09f,.16f):Range(seed,id,81,3,.03f,.23f));
            const auto end=Add(Add(base.position,Scale(radial,length)),Add(Scale(side,length*Range(seed,id,81,4,-.13f,.13f)),{0,rise,0}));
            const auto mid=Add(Add(base.position,Scale(radial,length*.54f)),{0,length*(spruce?-.23f:-.06f),0});
            const float r=std::min(base.radius*.38f,.025f+length*.021f);
            const auto branch=Grow(tree,CanopyPartKind::Branch,base.position,mid,end,r,.004f,8u,3u,base.parent,1.15f);
            const unsigned twigs=5u+unsigned(Variation(seed,id,81,5)*3.f);
            for(unsigned j=0;j<twigs;++j){
                const float t=.20f+.72f*(float(j)+Range(seed,id,j,82,.18f,.82f))/float(twigs);
                const auto at=branch.At(t);
                const float sign=(j&1u)?1.f:-1.f;
                const float spread=std::min(.69f,length*(.31f-.14f*t))*Range(seed,id,j,83,.75f,1.15f);
                const auto delta=Add(Scale(at.direction,spread*.8f),Add(Scale(side,sign*spread),{0,spread*(spruce?-.17f:.12f),0}));
                const auto twigEnd=Add(at.position,delta);
                const auto twig=Grow(tree,CanopyPartKind::Twig,at.position,
                    Add(at.position,Add(Scale(delta,.5f),{0,-spread*.13f,0})),twigEnd,
                    std::min(at.radius*.55f,.013f),.002f,5u,1u,at.parent);
                NeedleSprigs(tree,twig,seed,id,j,std::max(.065f,spread*.65f),spruce);
            }
            const auto last=branch.At(.92f);
            const float spray=std::max(.07f,std::min(.36f,length*.22f));
            const auto tip=Add(last.position,Scale(last.direction,spray));
            tree.Sprig(CanopyPartKind::Needles,last.position,tip,side,spray*.48f,last.parent);
            tree.Sprig(CanopyPartKind::Needles,last.position,tip,Perpendicular(last.direction),spray*.43f,last.parent);
        }
    }
    // Living leader at the crown apex, not a bare pointed pole.
    for(unsigned i=0;i<5u;++i){
        const auto at=trunk.At(.94f+.011f*float(i));
        const auto radial=Radial(phase+2.3999632f*float(i));
        const auto tip=Add(at.position,Add(Scale(radial,.22f*(1.f-.12f*i)),{0,.19f,0}));
        tree.Sprig(CanopyPartKind::Needles,at.position,tip,Perpendicular(Unit(Sub(tip,at.position))),.085f,at.parent);
    }
    return std::move(tree.assembly);
}
CanopyAssembly MakeBroadleaf(CanopyLibrary& library,unsigned seed,const GrowthForm& form,bool bushy=false){
    AssemblyBuilder tree{library,{}};
    const float height=10.7f*form.height*Range(seed,85,0,0,.82f,1.20f);
    const float radius=.46f*form.radius*Range(seed,85,1,0,.70f,1.35f);
    const float crown=3.45f*form.crown*Range(seed,85,2,0,.72f,1.30f);
    const auto trunk=GrowTrunk(tree,seed,height,radius,true);
    GrowRoots(tree,trunk,seed,radius,true);
    const float phase=Tau*Variation(seed,85,3);
    const unsigned primaries=unsigned(float(9u+unsigned(Variation(seed,85,4)*4.f))*form.branchCount);
    const float first=form.firstBroadleaf+Range(seed,85,5,0,-.04f,.04f);
    const float exposed=Tau*Variation(seed,85,6);
    for(unsigned i=0;i<primaries;++i){
        const int id=int(i);
        const float h=first+(.88f-first)*(float(i)+Range(seed,id,86,0,.10f,.9f))/float(primaries);
        const auto base=trunk.At(h);
        const float angle=phase+2.3999632f*float(i)+Range(seed,id,86,1,-.40f,.40f);
        const auto radial=Radial(angle),side=Radial(angle+Pi*.5f);
        const float exposure=std::cos(angle-exposed);
        if(exposure<-.25f&&Variation(seed,id,86,9)<form.loss)continue;
        const float length=crown*std::pow(std::sin(Pi*(.12f+.82f*h)),.72f)*
            (1.f+form.asymmetry*exposure)*Range(seed,id,86,2,.72f,1.16f);
        const float rise=std::min(height*(1.015f-h),length*Range(seed,id,86,3,.56f,1.1f));
        const auto end=Add(Add(base.position,Scale(radial,length)),Add(Scale(side,length*Range(seed,id,86,4,-.19f,.19f)),{0,rise,0}));
        const auto control=Add(base.position,Add(Scale(radial,length*.38f),{0,rise*.21f,0}));
        const auto branch=Grow(tree,CanopyPartKind::Branch,base.position,control,end,
            std::min(base.radius*.72f,.10f+length*.025f),.014f,12u,4u,base.parent,1.25f);
        const unsigned forks=4u+unsigned(Variation(seed,id,86,5)*2.f);
        for(unsigned j=0;j<forks;++j){
            const float t=.25f+.71f*(float(j)+Range(seed,id,j,87,.12f,.92f))/float(forks);
            const auto at=branch.At(t);
            const float turn=angle+((j&1u)?1.f:-1.f)*Range(seed,id,j,88,.6f,1.4f);
            const auto out=Radial(turn);
            const float len=length*(.54f-.22f*t)*Range(seed,id,j,89,.75f,1.15f);
            const auto delta=Add(Scale(out,len),{0,len*Range(seed,id,j,90,.52f,1.05f),0});
            const auto fork=Grow(tree,CanopyPartKind::Branch,at.position,
                Add(at.position,Add(Scale(at.direction,len*.35f),Scale(delta,.27f))),
                Add(at.position,delta),std::min(at.radius*.65f,.075f),.005f,8u,3u,at.parent,1.1f);
            const unsigned shoots=3u+unsigned(Variation(seed,id,j,91)*2.f)+(bushy?1u:0u);
            for(unsigned k=0;k<shoots;++k){
                const int key=int(j*8u+k);
                const float u=.29f+.68f*(float(k)+Range(seed,id,key,92,.15f,.9f))/float(shoots);
                const auto origin=fork.At(u);
                const float a=turn+((k&1u)?1.f:-1.f)*Range(seed,id,key,93,.55f,1.25f);
                const float shoot=Range(seed,id,key,94,.37f,.74f)*(.65f+.35f*len);
                const auto d=Add(Scale(Radial(a),shoot),{0,shoot*Range(seed,id,key,95,.22f,.65f),0});
                const auto twig=Grow(tree,CanopyPartKind::Twig,origin.position,
                    Add(origin.position,Scale(d,.40f)),Add(origin.position,d),
                    std::min(origin.radius*.67f,.017f),.0025f,6u,2u,origin.parent,1.15f);
                const unsigned sprigs=bushy?6u:4u;
                for(unsigned m=0;m<sprigs;++m){
                    const auto stalk=twig.At(.22f+.70f*(float(m)+Variation(seed,id,key,100+m))/float(sprigs));
                    const float az=a+((m&1u)?1.f:-1.f)*Range(seed,id,key,110+m,.55f,1.45f);
                    const float sprig=Range(seed,id,key,120+m,.32f,.51f);
                    const auto tip=Add(stalk.position,Add(Scale(Radial(az),sprig),{0,sprig*Range(seed,id,key,130+m,-.16f,.48f),0}));
                    const auto axis=Unit(Sub(tip,stalk.position));
                    const auto across=Perpendicular(axis),up=Cross(axis,across);
                    const float roll=Range(seed,id,key,140+m,-.82f,.82f);
                    const auto transverse=Unit(Add(Scale(across,std::cos(roll)),Scale(up,std::sin(roll))));
                    tree.Sprig(CanopyPartKind::Leaves,stalk.position,tip,transverse,sprig*Range(seed,id,key,150+m,.34f,.46f),stalk.parent);
                }
            }
        }
    }
    // A small asymmetric terminal crown prevents an exposed straight leader.
    for(unsigned i=0;i<8u;++i){
        const auto at=trunk.At(.87f+.105f*float(i)/8.f);
        const auto radial=Radial(phase+2.3999632f*float(i));
        const auto delta=Add(Scale(radial,Range(seed,87,i,0,.27f,.63f)),{0,.17f,0});
        const auto twig=Grow(tree,CanopyPartKind::Twig,at.position,Add(at.position,Scale(delta,.42f)),
            Add(at.position,delta),std::min(at.radius*.5f,.015f),.002f,6u,2u,at.parent);
        for(unsigned j=0;j<3u;++j){
            const auto p=twig.At(.35f+.27f*j);
            const auto d=Add(Scale(Radial(phase+2.3999632f*i+(j&1u?1.f:-1.f)),.37f),{0,.10f,0});
            tree.Sprig(CanopyPartKind::Leaves,p.position,Add(p.position,d),Perpendicular(Unit(d)),.15f,p.parent);
        }
    }
    return std::move(tree.assembly);
}
uint32_t Seed(Cell cell,uint32_t salt){
    uint32_t n=uint32_t(cell.x)*0x9e3779b9u^uint32_t(cell.z)*0x85ebca6bu^salt;
    n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;
    return n;
}
float Interior(int cell,uint32_t seed){
    const float lo=cell*CellMeters-TerritoryHalf,hi=lo+CellMeters;
    const double t=(double(seed&0x00ffffffu)+.5)/16777216.;
    return std::min(float(lo+CellMeters*t),std::nextafter(hi,lo));
}
}
CanopyLibrary BuildCanopy(){
    CanopyLibrary library;
    library.assemblies[0]=MakeConifer(library,0x46495231u,false,GrowthForms[0]);
    library.assemblies[1]=MakeConifer(library,0x53505243u,true,GrowthForms[0]);
    library.assemblies[2]=MakeBroadleaf(library,0x4d41504cu,GrowthForms[0]);
    auto bushy=GrowthForms[0];bushy.firstBroadleaf*=.5f;bushy.branchCount*=1.5f;
    library.assemblies[3]=MakeBroadleaf(library,0x4d41504cu,bushy,true);
    for(auto& assembly:library.assemblies){
        const auto frames=WoodFrames(library,assembly);
        std::array<std::optional<XMFLOAT3>,128> contacts{};
        std::array<uint32_t,128> ranks;ranks.fill(Invalid);
        for(uint32_t i=0;i<assembly.placements.size();++i){
            const auto& p=assembly.placements[i];
            const auto& part=library.parts[p.part];
            assembly.bound=std::max({assembly.bound,Length(p.root)+p.radius0,Length(p.tip)+std::max(p.radius0,p.radius1)});
            if(!part.sides)continue;
            const auto& f=frames[i];
            const uint32_t sides=2u*part.sides;
            assembly.wood.push_back({i,sides,f.axis0,f.axis1,f.side0,f.side1,f.distance0,f.distance1});
            for(unsigned j=0;j<sides;++j){
                const float angle=Tau*float(j)/float(sides);
                const auto radial=Add(Scale(f.side0,std::cos(angle)),Scale(Cross(f.axis0,f.side0),std::sin(angle)));
                const auto point=Add(p.root,Scale(Unit(radial),p.radius0));
                if(point.y<.03f||point.y>=8.f)continue;
                const unsigned h=std::min(15u,unsigned(point.y*2.f));
                const unsigned a=std::min(7u,unsigned((std::atan2(point.z,point.x)+Pi)*(8.f/Tau)));
                const unsigned bin=h*8u+a;
                const uint32_t rank=Seed({int(i),int(j)},0x666c6965u);
                if(rank<ranks[bin]){ranks[bin]=rank;contacts[bin]=point;}
            }
        }
        for(const auto& p:contacts)if(p)assembly.fireflyContacts.push_back(*p);
    }
    return library;
}
TreeGeometry CookAssembly(const CanopyLibrary& library,const CanopyAssembly& assembly){
    MeshBuilder bark,foliage;
    std::vector<CanopyPart> rings(library.parts.size());
    for(size_t part=0;part<rings.size();++part){
        auto& ring=rings[part];ring.sides=2u*library.parts[part].sides;
        if(!ring.sides)continue;
        for(uint32_t i=0;i<=ring.sides;++i){
            const float angle=Tau*float(i)/float(ring.sides);
            ring.ring.push_back({std::cos(angle),std::sin(angle)});
        }
    }
    for(const auto& section:assembly.wood){
        const auto& p=assembly.placements[section.placement];
        const WoodFrame f{section.axis0,section.axis1,section.side0,section.side1,section.distance0,section.distance1};
        bark.Tube(p.root,p.tip,p.radius0,p.radius1,rings[p.part],f);
    }
    for(const auto& p:assembly.placements)if(!library.parts[p.part].sides)
        foliage.Sprig(p.root,p.tip,p.transverse,p.radius0);
    return {std::move(bark),std::move(foliage)};
}
std::optional<Cell> Locate(float x,float z){
    if(!(x>=-TerritoryHalf&&x<TerritoryHalf&&z>=-TerritoryHalf&&z<TerritoryHalf))return {};
    return Cell{int((double(x)+TerritoryHalf)/CellMeters),int((double(z)+TerritoryHalf)/CellMeters)};
}
std::optional<Instance> TreeAt(Cell cell){
    if(cell.x<0||cell.z<0||cell.x>=CellsPerSide||cell.z>=CellsPerSide)return {};
    const float x=Interior(cell.x,Seed(cell,0x54455252u^0x11u));
    const float z=Interior(cell.z,Seed(cell,0x54455252u^0x22u));
    const uint32_t seed=Seed(cell,0x03u);
    const float scale=BotanicalVariation::Tree(BotanicalVariation::Random(seed));
    if(!Campus::AllowsTree(x,z,8.f*scale))return {};
    auto species=BotanicalVariation::TreeSpecies(BotanicalVariation::Random(seed^0x53504543u));
    if(species==2u&&BotanicalVariation::TreeForm(seed,4u,scale)==2u)species=3u;
    return Instance{x,z,scale,Tau*BotanicalVariation::Random(seed^0x816u),species,uint32_t(cell.z*CellsPerSide+cell.x+1)};
}
namespace {
// The mineral, moss and leaf-litter pigments from main, sampled at atlas scale.
float FloorNoise(float u,float v,unsigned frequency,uint32_t seed){
    const float x=u*frequency,y=v*frequency;
    const int ix=int(std::floor(x)),iy=int(std::floor(y));
    float a=x-ix,b=y-iy;a=a*a*(3.f-2.f*a);b=b*b*(3.f-2.f*b);
    const auto sample=[&](int p,int q){return BotanicalVariation::Random(seed^(uint32_t(p)&(frequency-1u))*0x9e3779b9u^(uint32_t(q)&(frequency-1u))*0x85ebca6bu);};
    return std::lerp(std::lerp(sample(ix,iy),sample(ix+1,iy),a),std::lerp(sample(ix,iy+1),sample(ix+1,iy+1),a),b);
}
struct GroundLeaf {float x,y,c,s,length,pigment;bool present;};
using GroundLeaves=std::array<GroundLeaf,32u*32u>;
GroundLeaves MakeGroundLeaves(){
    GroundLeaves leaves{};
    for(unsigned y=0;y<32u;++y)for(unsigned x=0;x<32u;++x){
        const auto seed=x*0x9e3779b9u^y*0x85ebca6bu;
        const float a=Tau*BotanicalVariation::Random(seed^0x18u);
        leaves[y*32u+x]={BotanicalVariation::Random(seed^0x24u),BotanicalVariation::Random(seed^0x32u),std::cos(a),std::sin(a),
            .30f+.16f*BotanicalVariation::Random(seed^0x11u),BotanicalVariation::Random(seed^0x64u),BotanicalVariation::Random(seed^0x51u)>=.23f};
    }
    return leaves;
}
XMFLOAT3 GroundPigment(float u,float v,const GroundLeaves& leaves){
    const float broad=FloorNoise(u,v,4u,12u),fine=FloorNoise(u,v,128u,31u);
    const float soil=FloorNoise(u,v,32u,19u);
    const float grit=FloorNoise(u,v,64u,71u);
    const float dust=FloorNoise(u,v,128u,89u);
    XMFLOAT3 color=Lerp({.055f,.031f,.016f},{.18f,.115f,.057f},.20f+.57f*soil+.23f*fine);
    color=Scale(color,.89f+.15f*grit+.07f*dust);
    const float moss=std::clamp((broad+FloorNoise(u,v,16u,51u)*.48f-.47f)*2.8f,0.f,1.f);
    color=Lerp(color,Scale(Lerp({.055f,.105f,.026f},{.18f,.27f,.071f},fine),.9f+.2f*grit),moss*.90f);
    // Scattered fine mineral grains and embedded woody fibres, baked only.
    const float pebble=std::clamp((grit-.75f)*4.f,0.f,1.f)*(1.f-moss);
    color=Lerp(color,{.21f,.19f,.15f},pebble*.30f);
    const float root=std::clamp((.075f-std::abs(FloorNoise(u,v,64u,123u)-.5f))*13.f,0.f,1.f);
    const float wood=root*root*std::clamp((broad-.50f)*3.f,0.f,1.f)*(1.f-moss);
    color=Lerp(color,{.14f,.075f,.034f},wood*.40f);
    // The leaf layout is identical to the legacy atlas. Cache its seeded
    // descriptors, then add veins and ragged edges at the new texel scale.
    const float x=u*32.f,y=v*32.f;
    const int ix=int(std::floor(x)),iy=int(std::floor(y));
    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
        const int gx=ix+i,gy=iy+j;
        const auto& leaf=leaves[(uint32_t(gy)&31u)*32u+(uint32_t(gx)&31u)];
        if(!leaf.present)continue;
        const float dx=x-float(gx)-leaf.x,dy=y-float(gy)-leaf.y;
        if(std::abs(dx)>.50f||std::abs(dy)>.50f)continue;
        const float longitudinal=dx*leaf.c+dy*leaf.s;
        const float across=-dx*leaf.s+dy*leaf.c;
        const float t=std::abs(longitudinal)/leaf.length;
        if(t>=1.f)continue;
        const float width=.14f*std::sin(Pi*(t*.90f+.08f))*(.97f+.06f*grit);
        const float cover=std::clamp((width-std::abs(across))*8.f,0.f,1.f);
        if(cover<=0.f)continue;
        const float vein=std::exp(-std::abs(across)*65.f);
        const float phase=longitudinal/leaf.length*8.f-std::abs(across)*20.f;
        const float lateral=std::max(0.f,1.f-std::abs(phase-std::round(phase))*8.f)*(1.f-vein);
        const auto pigment=Lerp(Lerp({.11f,.055f,.018f},{.29f,.16f,.055f},leaf.pigment),
                   {.31f,.20f,.079f},vein*.45f+lateral*.12f);
        color=Lerp(color,Scale(pigment,.93f+.14f*dust),cover);
    }
    return color;
}
}
std::vector<uint8_t> FoliageAtlas(uint32_t species){
    constexpr unsigned N=256;
    // Art calibration in linear RGB. Fir stays olive, spruce cooler, and
    // maple has a brighter yellow-green response, with a separate mature form.
    constexpr std::array<XMFLOAT3,4> crowns{{
        {.058f,.158f,.045f},{.048f,.127f,.072f},{.108f,.231f,.055f},{.090f,.193f,.041f}
    }};
    const bool conifer=species<2u,spruce=species==1u;
    const auto crown=crowns[std::min(species,3u)];
    std::vector<uint8_t> pixels(size_t(N)*N*4);
    auto leaf=[&](float u,float v,float x,float y,float tx,float ty,float width){
        const float dx=tx-x,dy=ty-y,l2=dx*dx+dy*dy;
        const float f=((u-x)*dx+(v-y)*dy)/l2;
        if(f<0.f||f>1.f)return 0.f;
        const float d=std::abs((u-x)*dy-(v-y)*dx)/std::sqrt(l2);
        const float w=width*std::pow(std::max(0.f,std::sin(Pi*f)),conifer?.32f:.75f);
        return std::clamp((w-d)*float(N)+.5f,0.f,1.f);
    };
    for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x){
        const float u=(x+.5f)/N,v=(y+.5f)/N;
        float alpha=0.f,vein=0.f;
        const unsigned count=conifer?(spruce?13u:12u):7u;
        for(unsigned k=0;k<count;++k){
            const float f=(k+.55f)/float(count);
            const float sign=(k&1u)?1.f:-1.f;
            const float base=.04f+f*(conifer?.79f:.69f);
            constexpr float origin=.5f;
            const float a=origin+sign*(conifer?.43f:.40f);
            const float b=std::min(.98f,f*(conifer?.78f:.70f)+(conifer?.16f:.26f));
            const float coverage=leaf(u,v,origin,base,a,b,conifer?.018f:.105f);
            alpha=std::max(alpha,coverage); // unchanged OMM coverage
            if(coverage>0.f){
                const float dx=a-origin,dy=b-base,l2=dx*dx+dy*dy;
                const float along=((u-origin)*dx+(v-base)*dy)/l2;
                const float across=std::abs((u-origin)*dy-(v-base)*dx)/std::sqrt(l2);
                const float midrib=std::max(0.f,1.f-across/(conifer?.009f:.013f));
                const float ribs=conifer?0.f:.15f*std::max(0.f,1.f-std::abs(std::sin(36.f*along-48.f*across))*5.f);
                vein=std::max(vein,coverage*(.14f*midrib+ribs));
            }
        }
        const float grain=Variation(conifer?0x4e454544u:0x4c454146u,x,y);
        const float shade=std::clamp(.76f+.12f*grain+.07f*(1.f-std::abs(u-.5f)*2.f)+vein,.55f,1.f);
        // Project the tapering axial twig into the same fixed 3D sprig planes.
        const float stemEnd=conifer?.79f:.72f;
        const float stemWidth=(conifer?.052f:.021f)*std::max(0.f,1.f-v/stemEnd)+.004f;
        const float stem=v<=stemEnd?std::clamp((stemWidth-std::abs(u-.5f))*N+.5f,0.f,1.f):0.f;
        const float barkWeight=stem/std::max(.0001f,alpha+stem);
        alpha=std::max(alpha,stem);
        auto srgb=[](float c){return c<=.0031308f?12.92f*c:1.055f*std::pow(c,1.f/2.4f)-.055f;};
        const float light=shade<=.04045f?shade/12.92f:std::pow((shade+.055f)/1.055f,2.4f);
        const float pigment=FloorNoise(u,v,8u,0x43524f57u);
        const auto blade=Lerp(crown,{crown.x*1.2f,crown.y*1.1f,crown.z*.93f},pigment);
        const auto color=Lerp(Scale(blade,light),XMFLOAT3{.19f,.135f,.085f},barkWeight);
        const size_t at=(size_t(y)*N+x)*4;
        pixels[at]=uint8_t(std::clamp(srgb(color.x),0.f,1.f)*255.f+.5f);
        pixels[at+1]=uint8_t(std::clamp(srgb(color.y),0.f,1.f)*255.f+.5f);
        pixels[at+2]=uint8_t(std::clamp(srgb(color.z),0.f,1.f)*255.f+.5f);
        pixels[at+3]=uint8_t(alpha*255.f+.5f);
    }
    return pixels;
}
std::vector<uint8_t> GroundAtlas(uint32_t size){
    const auto leaves=MakeGroundLeaves();
    std::vector<uint8_t> pixels(size_t(size)*size*4,255);
    auto srgb=[](float c){
        c=std::clamp(c,0.f,1.f);
        return uint8_t((c<=.0031308f?12.92f*c:1.055f*std::pow(c,1.f/2.4f)-.055f)*255.f+.5f);
    };
    for(uint32_t y=0;y<size;++y)for(uint32_t x=0;x<size;++x){
        const auto color=GroundPigment((x+.5f)/size,(y+.5f)/size,leaves);
        const size_t index=(size_t(y)*size+x)*4;
        pixels[index]=srgb(color.x);
        pixels[index+1]=srgb(color.y);
        pixels[index+2]=srgb(color.z);
    }
    return pixels;
}
}

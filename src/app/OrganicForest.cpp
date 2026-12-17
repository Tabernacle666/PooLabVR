#include "PhysicalMaterials.h"
#include "OasisMetric.h"
#include "OrganicForest.h"
#include "PlanetReception.h"
#include "BotanicalVariation.h"
#include "../forest/GrassTufts.h"
#include "ForestFloor.h"
#include "BotanicalBake.h"
#include "AppSession.h"
#include <cstdio>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <utility>
#include <limits>
#include <cstddef>
#include <fstream>

namespace OASIS {
namespace {
constexpr float Pi=3.14159265358979323846f;
constexpr float Tau=2.f*Pi;
// The old photographic broadleaf atlas remains the authoritative contour.
constexpr unsigned BroadleafCount=7u,LeafSections=12u;
constexpr unsigned LeafSprigTriangles=2u+BroadleafCount*(4u*LeafSections-4u);
// A curved willow blade: two interior cross-sections, midrib and pointed ends.
constexpr unsigned WillowLeafSections=3u;
constexpr unsigned WillowSprigTriangles=2u+BroadleafCount*(4u*WillowLeafSections-4u);
float BroadleafHalfWidth(float t){
    return .105f*std::pow(std::max(0.f,std::sin(Pi*t)),.75f);
}
XMFLOAT3 Cross(XMFLOAT3 a,XMFLOAT3 b){
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
XMFLOAT3 Lerp(XMFLOAT3 a,XMFLOAT3 b,float t){
    return Add(a,Scale(Sub(b,a),t));
}
float Random(uint32_t key){
    key^=key>>16;key*=0x7feb352du;key^=key>>15;
    key*=0x846ca68bu;key^=key>>16;
    return float(key&0x00ffffffu)/16777215.f;
}
float Variation(uint32_t seed,int a,int b=0,int c=0){
    return Random(seed^uint32_t(a+1)*0x9e3779b9u^uint32_t(b+19)*0x85ebca6bu^uint32_t(c+31)*0xc2b2ae35u);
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
struct Triangles {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    void Tube(XMFLOAT3 a,XMFLOAT3 b,float radius0,float radius1,const CanopyPart& part,const WoodFrame& f,
              bool metricBark=true){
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
                if(metricBark){
                    // Two continuous cylindrical half-charts with opposite
                    // orientation: no fractional winding mismatch at the
                    // closing seam as the radius changes. Local metres, then
                    // instance scale at render/ray vertices. An even ring
                    // has exactly unit arc-length density on both halves;
                    // odd-sided small branches use the nearest fold vertex.
                    const unsigned fold=part.sides/2u;
                    const float arc=i<=fold?float(i)/float(fold):
                        float(part.sides-i)/float(part.sides-fold);
                    const float radiusMeters=OasisSceneToMeters(radius);
                    uv.x=Pi*radiusMeters*arc;
                    // Continuous axial shear decorrelates the two charts.
                    // Both copies of the closing ring vertex have the same UV.
                    uv.y=OasisSceneToMeters(v)+.35f*radiusMeters*(i==part.sides?0.f:p.y);
                }
                vertices.push_back({Add(center,Scale(n,radius)),n,uv,{}});
            }
        }
        for(unsigned i=0;i<part.sides;++i){
            const auto aa=base+i,ab=aa+1,ba=aa+stride,bb=ba+1;
            indices.insert(indices.end(),{aa,ab,bb,aa,bb,ba});
        }
    }
    // Lift each of the original seven atlas contours into its own curved
    // surface. The UV contour and photographic atlas stay authoritative;
    // no replacement diamond, material, or change to woody attachments.
    void LeafSprig(XMFLOAT3 root,XMFLOAT3 tip,XMFLOAT3 transverse,float width,unsigned sections=LeafSections){
        const auto axis=Unit(Sub(tip,root));
        const float length=Length(Sub(tip,root));
        const auto side=Transport(transverse,axis);
        const auto n=Unit(Cross(side,axis));
        const auto point=[&](float u,float v){return Add(Lerp(root,tip,v),Scale(side,(u-.5f)*2.f*width));};
        const uint32_t stem=uint32_t(vertices.size());
        for(const auto uv:{XMFLOAT2{.474f,0.f},XMFLOAT2{.526f,0.f},
                            XMFLOAT2{.506f,.72f},XMFLOAT2{.494f,.72f}})
            vertices.push_back({point(uv.x,uv.y),n,uv,{}});
        indices.insert(indices.end(),{stem,stem+1,stem+2,stem,stem+2,stem+3});
        for(unsigned k=0;k<BroadleafCount;++k){
            const float f=(k+.55f)/float(BroadleafCount),sign=k&1u?1.f:-1.f;
            const float v0=.04f+.69f*f,u1=.5f+sign*.40f,v1=std::min(.98f,.70f*f+.26f);
            const float du=u1-.5f,dv=v1-v0,uvLen=std::hypot(du,dv);
            const XMFLOAT2 acrossUV{-dv/uvLen,du/uvLen};
            const auto base=point(.5f,v0),original=Sub(point(u1,v1),base);
            const float len=Length(original);
            const auto originalAxis=Unit(original);
            // Convert the atlas perpendicular into the original metric
            // sprig coordinates before applying any three-dimensional pose.
            const auto across=Add(Scale(side,acrossUV.x*2.f*width),Scale(axis,acrossUV.y*length));
            const float alongOffset=Dot(across,originalAxis);
            const float crossScale=Length(Sub(across,Scale(originalAxis,alongOffset)));
            const uint32_t seed=uint32_t(std::abs(root.x)*8192.f)^
                uint32_t(std::abs(root.y)*16384.f)^uint32_t(std::abs(root.z)*32768.f)^
                (k+1u)*0x9e3779b9u;
            const auto direction=Unit(Add(original,{0,len*(-.24f+.48f*Random(seed)),0}));
            const auto flat=Transport(across,direction);
            const auto lift=Cross(direction,flat);
            const float roll=(Random(seed^0x7823u)-.5f)*1.25f;
            const auto bladeSide=Unit(Add(Scale(flat,std::cos(roll)),Scale(lift,std::sin(roll))));
            const auto bladeNormal=Unit(Cross(bladeSide,direction));
            const float droop=.10f+.20f*Random(seed^0x5381u);
            const auto centerAt=[&](float t){return Add(Add(base,Scale(direction,len*t)),{0,-len*droop*t*t,0});};
            const auto normalAt=[&](float t){
                const auto tangent=Unit(Add(direction,{0,-2.f*droop*t,0}));
                return Unit(Cross(Transport(bladeSide,tangent),tangent));
            };
            const uint32_t first=uint32_t(vertices.size());
            vertices.push_back({base,bladeNormal,{.5f,v0},{}});
            for(unsigned row=1;row<sections;++row){
                const float t=float(row)/float(sections);
                const float w=BroadleafHalfWidth(t)+.002f; // atlas edge coverage, not a new silhouette
                const auto center=centerAt(t),normal=normalAt(t);
                const auto tangent=Unit(Add(direction,{0,-2.f*droop*t,0}));
                const auto lateral=Transport(bladeSide,tangent);
                const float twist=(Random(seed^0x5817u)-.5f)*.45f*t;
                const auto acrossPose=Unit(Add(Scale(lateral,std::cos(twist)),Scale(normal,std::sin(twist))));
                const auto rowNormal=Unit(Cross(acrossPose,tangent));
                for(int col=-1;col<=1;++col){
                    const float delta=float(col)*w;
                    const auto offset=Add(Scale(acrossPose,crossScale*delta),Scale(tangent,alongOffset*delta));
                    const float rib=col==0?crossScale*w*.16f:0.f;
                    const auto pos=Add(Add(center,offset),Scale(rowNormal,rib));
                    const auto vn=Unit(Add(rowNormal,Scale(acrossPose,float(col)*.16f)));
                    const XMFLOAT2 uv{.5f+du*t+acrossUV.x*delta,v0+dv*t+acrossUV.y*delta};
                    vertices.push_back({pos,vn,uv,{}});
                }
            }
            const uint32_t last=uint32_t(vertices.size());
            vertices.push_back({centerAt(1.f),normalAt(1.f),{u1,v1},{}});
            indices.insert(indices.end(),{first,first+2u,first+1u,first,first+3u,first+2u});
            for(unsigned row=1;row+1u<sections;++row){
                const uint32_t a=first+1u+(row-1u)*3u,b=a+3u;
                for(unsigned col=0;col<2u;++col)
                    indices.insert(indices.end(),{a+col,a+col+1u,b+col+1u,a+col,b+col+1u,b+col});
            }
            indices.insert(indices.end(),{last-3u,last-2u,last,last-2u,last-1u,last});
        }
    }
    // A physical, fixed-orientation sprig. No camera-facing geometry.
    void Sprig(XMFLOAT3 root,XMFLOAT3 tip,XMFLOAT3 transverse,float width){
        const auto axis=Unit(Sub(tip,root));
        const auto side=Unit(Sub(transverse,Scale(axis,Dot(axis,transverse))));
        const auto n=Unit(Cross(side,axis));
        const auto base=uint32_t(vertices.size());
        vertices.push_back({Add(root,Scale(side,-width)),n,{0,0},{}});
        vertices.push_back({Add(root,Scale(side,width)),n,{1,0},{}});
        vertices.push_back({Add(tip,Scale(side,width)),n,{1,1},{}});
        vertices.push_back({Add(tip,Scale(side,-width)),n,{0,1},{}});
        indices.insert(indices.end(),{base,base+1,base+2,base,base+2,base+3});
    }
};
struct TreeGeometry {Triangles bark,foliage;};
// A09: sample the actual circular wood surface more finely, rather than
// subdividing its existing flat triangles. Preserve the recipe, axes,
// radii, attachments, foliage and instance population. Two samples per old
// angular interval are the first controlled source-quality experiment, not
// a runtime LOD limit. Uniform sides per part keep adjacent rings compatible.
unsigned SourceWoodSides(const CanopyPart& part){return 2u*part.sides;}
CanopyLibrary DetailedWoodSource(const CanopyLibrary& library,unsigned refinement=2u){
    CanopyLibrary result;
    result.parts=library.parts;
    for(auto& part:result.parts){
        if(!part.sides)continue;
        part.sides*=refinement;
        part.ring.clear();
        part.ring.reserve(part.sides+1u);
        for(unsigned i=0;i<=part.sides;++i){
            const float angle=Tau*float(i)/float(part.sides);
            part.ring.push_back({std::cos(angle),std::sin(angle)});
        }
    }
    return result;
}
float RingSagitta(float radius,unsigned sides){
    return radius*(1.f-std::cos(Pi/float(sides)));
}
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
TreeGeometry CookAssembly(const CanopyLibrary& library,const CanopyAssembly& assembly,bool metricBark=true){
    TreeGeometry geometry;
    const auto frames=WoodFrames(library,assembly);
    for(size_t i=0;i<assembly.placements.size();++i){
        const auto& placement=assembly.placements[i];
        const auto& part=library.parts.at(placement.part);
        if(part.kind==CanopyPartKind::Leaves)
            geometry.foliage.LeafSprig(placement.root,placement.tip,placement.transverse,placement.radius0,
                IsWillowVariant(assembly.variation)?WillowLeafSections:LeafSections);
        else if(part.kind==CanopyPartKind::Needles)
            geometry.foliage.Sprig(placement.root,placement.tip,placement.transverse,placement.radius0);
        else
            geometry.bark.Tube(placement.root,placement.tip,placement.radius0,placement.radius1,part,frames[i],metricBark);
    }
    return geometry;
}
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
        Add(tip,{0,height,0}),radius,std::min(radius*.12f,broadleaf?.045f:.012f), broadleaf?20u:18u,12u,Invalid,1.55f);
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
    float leafComplexity=1.f;
    bool juvenile=false;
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
    if(!form.juvenile)GrowRoots(tree,trunk,seed,radius,false);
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
    if(!form.juvenile)GrowRoots(tree,trunk,seed,radius,true);
    const float phase=Tau*Variation(seed,85,3);
    const unsigned legacyPrimaries=unsigned(float(9u+unsigned(Variation(seed,85,4)*4.f))*form.branchCount);
    const float exposed=Tau*Variation(seed,85,6);
    const auto forksAt=[&](unsigned i){
        return std::max(2u,unsigned(float(4u+unsigned(Variation(seed,int(i),86,5)*2.f))*form.leafComplexity));
    };
    // Author the new crown from the living baseline: +50% actual woody shoots,
    // +150% actual leaves, independent of leaf size and mesh tessellation.
    unsigned legacyShoots=0u;
    for(unsigned i=0;i<legacyPrimaries;++i){
        const int id=int(i);
        const float az=phase+2.3999632f*float(i)+Range(seed,id,86,1,-.40f,.40f);
        if(std::cos(az-exposed)<-.25f&&Variation(seed,id,86,9)<form.loss)continue;
        for(unsigned j=0;j<forksAt(i);++j)
            legacyShoots+=std::max(2u,unsigned(float(3u+unsigned(Variation(seed,id,j,91)*2.f)+(bushy?1u:0u))*std::sqrt(form.leafComplexity)));
    }
    const auto apportioned=[](unsigned total,unsigned count,unsigned i){
        return (total*(i+1u))/count-(total*i)/count;
    };
    const unsigned primaries=(legacyPrimaries*13u+5u)/10u;
    const unsigned shootsTarget=(legacyShoots*3u+1u)/2u;
    const unsigned legacySprigs=form.juvenile?3u:bushy?6u:4u;
    const unsigned sprigsTarget=(legacyShoots*legacySprigs*5u+1u)/2u;
    unsigned forksTotal=0u;
    for(unsigned i=0;i<primaries;++i)forksTotal+=forksAt(i);
    unsigned forkOrdinal=0u,shootOrdinal=0u;
    const float first=std::max(.10f,(form.firstBroadleaf+Range(seed,85,5,0,-.04f,.04f))*.70f);
    for(unsigned i=0;i<primaries;++i){
        const int id=int(i);
        const float h=first+(.88f-first)*(float(i)+Range(seed,id,86,0,.10f,.9f))/float(primaries);
        const auto base=trunk.At(h);
        const float angle=phase+2.3999632f*float(i)+Range(seed,id,86,1,-.40f,.40f);
        const auto radial=Radial(angle),side=Radial(angle+Pi*.5f);
        const float exposure=std::cos(angle-exposed);
        // Retain natural asymmetry, not missing sectors. Lower scaffold limbs
        // spread laterally; upper limbs remain more ascending towards light.
        const float length=crown*std::pow(std::sin(Pi*(.16f+.76f*h)),.72f)*
            (1.f+std::min(form.asymmetry,.25f)*exposure)*Range(seed,id,86,2,.72f,1.16f);
        const float ascent=std::clamp((h-first)/(.88f-first),0.f,1.f);
        const float rise=std::min(height*(1.015f-h),length*Range(seed,id,86,3,.42f,.95f)*(.62f+.38f*ascent));
        const auto end=Add(Add(base.position,Scale(radial,length)),Add(Scale(side,length*Range(seed,id,86,4,-.19f,.19f)),{0,rise,0}));
        const auto control=Add(base.position,Add(Scale(radial,length*.38f),{0,rise*.21f,0}));
        const auto branch=Grow(tree,CanopyPartKind::Branch,base.position,control,end,
            std::min(base.radius*.72f,.10f+length*.025f),.014f,12u,4u,base.parent,1.25f);
        const unsigned forks=forksAt(i);
        for(unsigned j=0;j<forks;++j){
            const float t=.16f+.80f*(float(j)+Range(seed,id,j,87,.12f,.92f))/float(forks);
            const auto at=branch.At(t);
            const float turn=angle+((j&1u)?1.f:-1.f)*Range(seed,id,j,88,.6f,1.4f);
            const auto out=Radial(turn);
            const float len=length*(.54f-.22f*t)*Range(seed,id,j,89,.75f,1.15f);
            const auto delta=Add(Scale(out,len),{0,len*Range(seed,id,j,90,.22f,.83f),0});
            const auto fork=Grow(tree,CanopyPartKind::Branch,at.position,
                Add(at.position,Add(Scale(at.direction,len*.35f),Scale(delta,.27f))),
                Add(at.position,delta),std::min(at.radius*.65f,.075f),.005f,8u,3u,at.parent,1.1f);
            const unsigned shoots=apportioned(shootsTarget,forksTotal,forkOrdinal++);
            for(unsigned k=0;k<shoots;++k){
                const int key=int(j*32u+k);
                const float u=.19f+.78f*(float(k)+Range(seed,id,key,92,.15f,.9f))/float(shoots);
                const auto origin=fork.At(u);
                const float a=turn+((k&1u)?1.f:-1.f)*Range(seed,id,key,93,.55f,1.25f);
                const float shoot=Range(seed,id,key,94,.37f,.74f)*(.65f+.35f*len);
                const auto d=Add(Scale(Radial(a),shoot),{0,shoot*Range(seed,id,key,95,.22f,.65f),0});
                const auto twig=Grow(tree,CanopyPartKind::Twig,origin.position,
                    Add(origin.position,Scale(d,.40f)),Add(origin.position,d),
                    std::min(origin.radius*.67f,.017f),.0025f,6u,2u,origin.parent,1.15f);
                const unsigned sprigs=apportioned(sprigsTarget,shootsTarget,shootOrdinal++);
                for(unsigned m=0;m<sprigs;++m){
                    const auto stalk=twig.At(.12f+.85f*(float(m)+Variation(seed,id,key,100+m))/float(sprigs));
                    const float az=a+((m&1u)?1.f:-1.f)*Range(seed,id,key,110+m,.45f,1.65f);
                    const float sprig=Range(seed,id,key,120+m,.29f,.43f); // leaf dimensions independent of tree height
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
    // Supplement only the empty lower storeys. The existing crown above is
    // identical in 100 and clever; every added leaf has a woody parent.
    if(BotanicalBake::CleverLowBranches()){
        const unsigned limbs=form.juvenile?5u:7u;
        for(unsigned i=0;i<limbs;++i){
            const int id=300+int(i);
            const float low=form.juvenile?.20f:1.15f;
            const float high=form.juvenile?.60f:std::min(4.2f,height*.23f);
            const float h=std::clamp((low+(std::max(low,high)-low)*(float(i)+.5f)/float(limbs))/height,.025f,.24f);
            const auto base=trunk.At(h);
            const float az=phase+2.3999632f*float(i)+Range(seed,id,180,0,-.25f,.25f);
            const float len=crown*Range(seed,id,180,1,.48f,.78f);
            const float rise=len*Range(seed,id,180,2,-.08f,.15f);
            const auto d=Add(Scale(Radial(az),len),{0,rise,0});
            const auto limb=Grow(tree,CanopyPartKind::Branch,base.position,
                Add(base.position,Add(Scale(d,.48f),{0,-len*.06f,0})),Add(base.position,d),
                std::min(base.radius*.35f,.035f+len*.026f),.008f,10u,4u,base.parent,1.3f);
            const unsigned forks=form.juvenile?3u:5u;
            for(unsigned j=0;j<forks;++j){
                const auto at=limb.At(.20f+.73f*(float(j)+Range(seed,id,j,181,.15f,.85f))/float(forks));
                const float a=az+((j&1u)?1.f:-1.f)*Range(seed,id,j,182,.65f,1.45f);
                const float span=len*Range(seed,id,j,183,.24f,.43f);
                const auto fd=Add(Scale(Radial(a),span),{0,span*Range(seed,id,j,184,-.17f,.35f),0});
                const auto fork=Grow(tree,CanopyPartKind::Branch,at.position,
                    Add(at.position,Scale(fd,.48f)),Add(at.position,fd),
                    std::min(at.radius*.62f,.045f),.004f,8u,3u,at.parent);
                for(unsigned k=0;k<4u;++k){
                    const int key=int(j*32u+k);
                    const auto origin=fork.At(.15f+.8f*(float(k)+.5f)/4.f);
                    const float turn=a+((k&1u)?1.f:-1.f)*Range(seed,id,key,185,.55f,1.55f);
                    const float shoot=Range(seed,id,key,186,.27f,.52f);
                    const auto td=Add(Scale(Radial(turn),shoot),{0,shoot*Range(seed,id,key,187,-.18f,.28f),0});
                    const auto twig=Grow(tree,CanopyPartKind::Twig,origin.position,
                        Add(origin.position,Scale(td,.45f)),Add(origin.position,td),
                        std::min(origin.radius*.65f,.012f),.0025f,6u,2u,origin.parent);
                    for(unsigned m=0;m<6u;++m){
                        const auto stalk=twig.At(.12f+.85f*(float(m)+.5f)/6.f);
                        const float angle=turn+((m&1u)?1.f:-1.f)*Range(seed,id,key,190+m,.55f,1.55f);
                        const float sprig=Range(seed,id,key,200+m,.29f,.43f);
                        const auto tip=Add(stalk.position,Add(Scale(Radial(angle),sprig),{0,sprig*Range(seed,id,key,210+m,-.28f,.28f),0}));
                        const auto axis=Unit(Sub(tip,stalk.position));
                        const auto across=Perpendicular(axis),up=Cross(axis,across);
                        const float roll=Range(seed,id,key,220+m,-1.f,1.f);
                        const auto transverse=Unit(Add(Scale(across,std::cos(roll)),Scale(up,std::sin(roll))));
                        tree.Sprig(CanopyPartKind::Leaves,stalk.position,tip,transverse,sprig*Range(seed,id,key,230+m,.34f,.46f),stalk.parent);
                    }
                }
            }
        }
    }
    // A small asymmetric terminal crown prevents an exposed straight leader.
    const unsigned terminal=form.juvenile?6u:12u;
    for(unsigned i=0;i<terminal;++i){
        const auto at=trunk.At(.87f+.105f*float(i)/float(terminal));
        const auto radial=Radial(phase+2.3999632f*float(i));
        const auto delta=Add(Scale(radial,Range(seed,87,i,0,.27f,.63f)),{0,.17f,0});
        const auto twig=Grow(tree,CanopyPartKind::Twig,at.position,Add(at.position,Scale(delta,.42f)),
            Add(at.position,delta),std::min(at.radius*.5f,.015f),.002f,6u,2u,at.parent);
        for(unsigned j=0;j<5u;++j){
            const auto p=twig.At(.16f+.19f*j);
            const auto d=Add(Scale(Radial(phase+2.3999632f*i+(j&1u?1.f:-1.f)*Range(seed,87,i,20+j,.55f,1.45f)),.37f),{0,.10f,0});
            tree.Sprig(CanopyPartKind::Leaves,p.position,Add(p.position,d),Perpendicular(Unit(d)),.15f,p.parent);
        }
    }
    return std::move(tree.assembly);
}
// Three independent crown architectures, with physical leaves rather than
// an artificially subdivided blade. The source plateau is a maximum, not
// a minimum: spend triangles on additional leaf-bearing sites.
struct WillowStudy {
    float height,spread,rise,inner,asymmetry,lowCurtain,leafWidth,budSpacing;
};
constexpr std::array<WillowStudy,WillowStudyCount> WillowStudies{{
    {19.0f,7.6f,1.15f,.38f,.17f,.48f,.145f,.17f}, // Fontaine: broad arch and outer veil
    {20.5f,7.4f,1.32f,.60f,.25f,.56f,.165f,.15f}, // Rideaux: overlapping inner/outer curtains
    {19.8f,8.0f,1.18f,.48f,.40f,.72f,.155f,.16f}, // Cascade: asymmetric long curtains
}};
CanopyAssembly MakeWillow(CanopyLibrary& library,uint32_t seed,unsigned study){
    const auto& f=WillowStudies.at(study);
    AssemblyBuilder tree{library,{}};
    const auto trunk=GrowTrunk(tree,seed,f.height,.92f,true);
    GrowRoots(tree,trunk,seed,.92f,true);
    constexpr unsigned primaries=12u,forks=32u,shoots=15u;
    struct Curtain {GrowthAxis axis;unsigned branch;int key;float bend;unsigned sites;};
    std::vector<Curtain> curtains;
    curtains.reserve(primaries*forks*shoots);
    uint64_t candidateSites=0;
    const float dominant=Range(seed,200,0,0,0.f,Tau);
    for(unsigned i=0;i<primaries;++i){
        const float h=.18f+.59f*(float(i)+Range(seed,i,201,0,.2f,.8f))/primaries;
        const auto base=trunk.At(h);
        const float a=dominant+2.3999632f*i+Range(seed,i,201,1,-.3f,.3f);
        const auto out=Radial(a);
        const float lobe=1.f+f.asymmetry*(.65f*std::cos(a-dominant)+.35f*std::cos(3.f*a+1.f));
        const float envelope=std::sin(Pi*(.14f+.78f*h));
        const float span=f.spread*envelope*lobe*Range(seed,i,201,2,.78f,1.20f);
        const float rise=std::min(f.height-base.position.y,span*f.rise*Range(seed,i,201,3,.82f,1.18f));
        const auto end=Add(base.position,Add(Scale(out,span),{0,rise,0}));
        const auto control=Add(base.position,Add(Scale(out,span*.28f),{0,rise*1.15f,0}));
        const auto main=Grow(tree,CanopyPartKind::Branch,base.position,control,end,
            std::min(base.radius*.72f,.44f),.023f,16u,9u,base.parent,1.45f);
        for(unsigned j=0;j<forks;++j){
            const float u=(float(j)+Range(seed,i,j,202,.12f,.88f))/forks;
            const bool inner=Range(seed,i,j,203,0.f,1.f)<f.inner;
            const float attach=inner?.13f+.72f*u:.35f+.63f*u;
            const auto at=main.At(attach);
            const float az=a+((j&1u)?1.f:-1.f)*Range(seed,i,j,204,.55f,inner?2.65f:1.40f);
            const auto side=Radial(az);
            const float len=Range(seed,i,j,205,inner?.65f:1.3f,inner?2.1f:3.0f)*(1.f-.28f*attach);
            const float forkRise=len*Range(seed,i,j,206,-.12f,.65f);
            const auto tip=Add(at.position,Add(Scale(side,len),{0,forkRise,0}));
            const auto fork=Grow(tree,CanopyPartKind::Branch,at.position,
                Add(at.position,Add(Scale(side,len*.35f),{0,forkRise+.35f,0})),tip,
                std::min(at.radius*.38f,.055f),.005f,8u,4u,at.parent);
            for(unsigned k=0;k<shoots;++k){
                const int key=int(j*shoots+k);
                const float u2=(float(k)+Range(seed,i,key,207,.12f,.88f))/shoots;
                const auto root=fork.At(.08f+.90f*u2);
                const float radial=std::atan2(root.position.z,root.position.x);
                // Inner curtains run obliquely through the crown instead of
                // sharing its outer shell. Outer curtains sweep outward first.
                const float bend=radial+(inner?Pi*.85f:0.f)+Range(seed,i,key,208,-1.25f,1.25f);
                const auto d=Radial(bend);
                const float lowChance=f.lowCurtain*(.72f+.28f*std::cos(radial-dominant));
                const bool low=Range(seed,i,key,209,0.f,1.f)<lowChance;
                const float ground=low?Range(seed,i,key,210,.42f,1.35f):Range(seed,i,key,210,1.9f,5.4f);
                const float shortDrop=Range(seed,i,key,211,.40f,.88f);
                const float drop=std::max(.55f,std::min(root.position.y-.30f,
                    (root.position.y-ground)*(low?1.f:shortDrop)));
                const float drift=Range(seed,i,key,212,.35f,inner?1.45f:2.0f);
                const auto target=Add(root.position,Add(Scale(d,drift),{0,-drop,0}));
                auto shoot=Grow(tree,CanopyPartKind::Twig,root.position,
                    Add(root.position,Add(Scale(d,drift*.85f),{0,-drop*.16f,0})),target,
                    std::min(root.radius*.68f,.012f),.0012f,5u,8u,root.parent);
                float arc=0.f;
                for(size_t k2=1;k2<shoot.points.size();++k2)arc+=Length(Sub(shoot.points[k2],shoot.points[k2-1]));
                // Allocate leaf sites by actual length, not a constant number
                // per branch. Short shoots cannot consume the long curtain's budget.
                const unsigned sites=std::max(1u,unsigned(arc/f.budSpacing));
                candidateSites+=sites;
                curtains.push_back({std::move(shoot),i,key,bend,sites});
            }
        }
    }
    uint64_t woodTriangles=0;
    for(const auto& part:tree.assembly.placements)
        woodTriangles+=2ull*SourceWoodSides(library.parts.at(part.part));
    const uint64_t capacity=woodTriangles<WillowTrianglePlateau?(WillowTrianglePlateau-woodTriangles)/WillowSprigTriangles:0u;
    const uint64_t selected=std::min(candidateSites,capacity);
    uint64_t prefix=0,issued=0;
    for(const auto& curtain:curtains){
        prefix+=curtain.sites;
        const auto next=prefix*selected/candidateSites;
        const unsigned sites=unsigned(next-issued);issued=next;
        const auto i=curtain.branch;
        const auto bend=curtain.bend;
        for(unsigned m=0;m<sites;++m){
            const int leafKey=curtain.key*256+int(m);
            const auto leaf=curtain.axis.At(.025f+.95f*(float(m)+Range(seed,i,leafKey,213,.12f,.88f))/sites);
            const float la=bend+2.3999632f*m+Range(seed,i,leafKey,214,-.7f,.7f);
            const float length=Range(seed,i,leafKey,215,.36f,.57f);
            const float inclination=Range(seed,i,leafKey,216,.18f,.92f);
            const auto delta=Scale(Add(Scale(Radial(la),std::sqrt(1.f-inclination*inclination)),{0,-inclination,0}),length);
            const auto axis=Unit(delta),flat=Perpendicular(axis);
            const float roll=Range(seed,i,leafKey,217,-Pi*.48f,Pi*.48f);
            const auto trans=Unit(Add(Scale(flat,std::cos(roll)),Scale(Cross(axis,flat),std::sin(roll))));
            tree.Sprig(CanopyPartKind::Leaves,leaf.position,Add(leaf.position,delta),trans,
                length*f.leafWidth*Range(seed,i,leafKey,218,.85f,1.15f),leaf.parent);
        }
    }
    return std::move(tree.assembly);
}
CanopyAssembly MakeVariant(CanopyLibrary& library,uint32_t species,uint32_t variation){
    constexpr std::array<uint32_t,3> baseSeeds{0x46495231u,0x53505243u,0x4d41504cu};
    const bool young=variation==YoungTreeVariant;
    const bool veteran=variation==VeteranBroadleafVariant;
    const bool bushy=species==2u&&(variation==BushyBroadleafVariant||veteran);
    const auto seed=baseSeeds.at(species)^(variation==BushyBroadleafVariant?0u:variation*0x9e3779b9u);
    auto form=GrowthForms[variation%GrowthForms.size()];
    // Allometry: independent height, radius, crown and leaf-bearing architecture.
    if(species==2u&&variation==0u)form={.78f,.31f,.78f,.30f,.26f,1.f,.20f,0.f,1.f,false};
    if(variation==BushyBroadleafVariant)form={1.65f,.73f,1.65f,.30f,.36f,1.65f,.22f,0.f,1.35f,false};
    if(veteran)form={2.65f,1.20f,2.50f,.30f,.40f,2.15f,.25f,.04f,1.9f,false};
    if(young)form={.24f,.065f,.27f,.12f,.17f,.62f,.10f,0.f,.58f,true};
    auto assembly=IsWillowVariant(variation)?MakeWillow(library,0x57494c4cu,variation-WillowVariantFirst):species<2u?MakeConifer(library,seed,species==1u,form):MakeBroadleaf(library,seed,form,bushy);
    assembly.species=species;assembly.variation=variation;assembly.seed=seed;
    assembly.rigidity=(young?.45f:veteran?1.35f:variation%GrowthForms.size()==1u?.60f:variation%GrowthForms.size()==2u?1.25f:1.f)*
        (.90f+.20f*Variation(seed,16));
    return assembly;
}
// Author the actual alpha/color texture consumed by raster and the OMM baker.
// Source and hierarchy UV triangles are cooked together in GraphicsFoliageOmm.
// Palette values authored in sRGB, converted to linear before shading.
// The stable blade/length coordinate distributes the four pigment families
// over each seven-leaf sprig; weights are targets, not extra alpha coverage.
XMFLOAT3 BushyPigment(unsigned blade,float along){
    const auto linear=[](float c){return c<=.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f);};
    const auto rgb=[&](unsigned r,unsigned g,unsigned b){return XMFLOAT3{linear(r/255.f),linear(g/255.f),linear(b/255.f)};};
    const XMFLOAT3 colors[]{rgb(47,74,34),rgb(79,111,52),rgb(94,106,53),rgb(111,148,66)};
    // Permute neighbouring blades so colour does not form horizontal strata.
    const float u=(float((blade*3u)%7u)+std::clamp(along,0.f,1.f))/7.f;
    const auto transition=[](float x,float edge){return std::clamp((x-edge+.025f)/.05f,0.f,1.f);};
    auto color=Lerp(colors[0],colors[1],transition(u,.25f));
    color=Lerp(color,colors[2],transition(u,.70f));
    return Lerp(color,colors[3],transition(u,.90f));
}
TextureData ForestPhoto(const wchar_t* name,TextureUse use){
    auto image=LoadPhotographicTexture(AssetPath(L"forest-materials/")+name,use);
    if(!image.width||!image.height||!image.mips)Fail("Forest photographic texture unavailable");
    return image;
}
using PhotoMaps=std::array<uint32_t,3>;
PhotoMaps AppendForestPhoto(SceneData& scene,const wchar_t* stem){
    PhotoMaps ids{};
    const std::wstring base(stem);
    for(unsigned i=0;i<3u;++i){
        const wchar_t* suffix=i==0u?L"-color.img":i==1u?L"-normal.img":L"-rough.img";
        const auto file=base+suffix;
        ids[i]=uint32_t(scene.textures.size());
        scene.textures.push_back(ForestPhoto(file.c_str(),i==0u?TextureUse::Color:i==1u?TextureUse::Normal:TextureUse::Linear));
    }
    return ids;
}
// Ground037 only: pre-cooked DX10 DDS, native 8K and complete mip chain.
 // Validate the exact BC payload before publishing through the existing texture path.
TextureData LoadGround037(const wchar_t* name,unsigned role){
    const auto path=AssetPath(L"forest-materials/")+name;
    std::ifstream in(std::filesystem::path(path),std::ios::binary|std::ios::ate);
    constexpr uint32_t Resolution=8192u,Levels=14u;
    constexpr size_t Header=148u,Payload=89478512u;
    const auto format=role==0u?DXGI_FORMAT_BC7_UNORM_SRGB:role==1u?DXGI_FORMAT_BC5_UNORM:DXGI_FORMAT_BC7_UNORM;
    if(!in||in.tellg()!=std::streamoff(Header+Payload))Fail("Ground037 DDS size");
    in.seekg(0);
    std::array<uint8_t,Header> header{};
    if(!in.read(reinterpret_cast<char*>(header.data()),std::streamsize(header.size())))Fail("Ground037 DDS header");
    const auto word=[&](size_t at){
        return uint32_t(header[at])|(uint32_t(header[at+1])<<8u)|
            (uint32_t(header[at+2])<<16u)|(uint32_t(header[at+3])<<24u);
    };
    if(word(0)!=0x20534444u||word(4)!=124u||word(12)!=Resolution||word(16)!=Resolution||
        word(28)!=Levels||word(76)!=32u||word(84)!=0x30315844u||word(128)!=uint32_t(format)||
        word(132)!=3u||word(136)!=0u||word(140)!=1u)Fail("Ground037 DDS contract");
    TextureData result{};
    result.width=result.height=Resolution;result.mips=Levels;result.format=format;result.normal=role==1u;
    size_t offset=0;
    for(unsigned n=Resolution;;n=std::max(1u,n/2u)){
        result.offsets.push_back(offset);
        const size_t blocks=(size_t(n)+3u)/4u;
        offset+=blocks*blocks*16u;
        if(n==1u)break;
    }
    if(offset!=Payload||result.offsets.size()!=Levels)Fail("Ground037 DDS mip layout");
    result.bytes.resize(offset);
    if(!in.read(reinterpret_cast<char*>(result.bytes.data()),std::streamsize(offset)))Fail("Ground037 DDS payload");
    return result;
}
void BindForestPhoto(AssetMaterial& m,const PhotoMaps& maps,uint32_t sampler){
    m.albedo=maps[0];m.normal=maps[1];m.roughnessOverride=maps[2];
    m.colorRoughness.x=m.colorRoughness.y=m.colorRoughness.z=1.f;
    m.normalScale=1.f;m.samplers[0]=m.samplers[1]=sampler;
    m.mapping[0]=m.mapping[1]=TextureMapping{};
}
// Transfer measured leaf pigment into the accepted silhouette, not a larger
// leaf or an arbitrary cluster. Select an interior region with the alpha mask.
struct LeafScan {
    TextureData color;
    uint32_t x{},y{},size{};
    XMFLOAT3 mean{};
    static float Linear(float v){return v<=.04045f?v/12.92f:std::pow((v+.055f)/1.055f,2.4f);}
    XMFLOAT3 Pixel(uint32_t px,uint32_t py)const{
        const size_t at=color.offsets[0]+(size_t(py)*color.width+px)*4u;
        const auto component=[&](unsigned k){return Linear(float(std::to_integer<unsigned char>(color.bytes[at+k]))/255.f);};
        return {component(0),component(1),component(2)};
    }
    LeafScan(){
        color=ForestPhoto(L"leaf-color.img",TextureUse::Color);
        const auto mask=ForestPhoto(L"leaf-mask.img",TextureUse::Linear);
        if(mask.width!=color.width||mask.height!=color.height||
           mask.format!=DXGI_FORMAT_R8G8B8A8_UNORM||
           color.format!=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)
            Fail("Forest leaf scan color/mask mismatch");
        std::vector<uint32_t> row(size_t(mask.width)+1u);
        uint32_t best=0,bx=0,by=0;
        for(uint32_t py=0;py<mask.height;++py){
            uint32_t diagonal=0;
            for(uint32_t px=0;px<mask.width;++px){
                const uint32_t above=row[px+1u];
                const size_t at=mask.offsets[0]+(size_t(py)*mask.width+px)*4u;
                const bool interior=std::to_integer<unsigned char>(mask.bytes[at])>=240u;
                row[px+1u]=interior?1u+std::min({above,row[px],diagonal}):0u;
                if(row[px+1u]>best){best=row[px+1u];bx=px+1u-best;by=py+1u-best;}
                diagonal=above;
            }
        }
        if(best<16u)Fail("Forest leaf scan has no opaque leaf interior");
        const uint32_t inset=best/12u;
        x=bx+inset;y=by+inset;size=best-2u*inset;
        for(uint32_t py=0;py<size;++py)for(uint32_t px=0;px<size;++px)
            mean=Add(mean,Pixel(x+px,y+py));
        mean=Scale(mean,1.f/float(uint64_t(size)*size));
    }
    XMFLOAT3 Detail(float u,float v)const{
        const float fx=std::clamp(u,0.f,1.f)*float(size-1u),fy=std::clamp(v,0.f,1.f)*float(size-1u);
        const uint32_t ix=uint32_t(fx),iy=uint32_t(fy);
        const uint32_t nx=std::min(ix+1u,size-1u),ny=std::min(iy+1u,size-1u);
        const auto a=Lerp(Pixel(x+ix,y+iy),Pixel(x+nx,y+iy),fx-float(ix));
        const auto b=Lerp(Pixel(x+ix,y+ny),Pixel(x+nx,y+ny),fx-float(ix));
        const auto p=Lerp(a,b,fy-float(iy));
        return {std::clamp(p.x/std::max(mean.x,.001f),.35f,1.8f),
                std::clamp(p.y/std::max(mean.y,.001f),.35f,1.8f),
                std::clamp(p.z/std::max(mean.z,.001f),.35f,1.8f)};
    }
};
const LeafScan& ForestLeafScan(){static const LeafScan scan;return scan;}
TextureData FoliageAtlas(bool conifer,bool spruce,XMFLOAT3 crown,float bladeScale=1.f,bool single=false,bool fern=false,bool bushy=false,bool photo=false){
    const unsigned N=photo?1024u:256u;
    const LeafScan* scan=photo?&ForestLeafScan():nullptr;
    TextureData t{};t.width=N;t.height=N;t.format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    std::vector<uint8_t> pixels(size_t(N)*N*4);
    auto leaf=[&](float u,float v,float x,float y,float tx,float ty,float width){
        const float dx=tx-x,dy=ty-y,l2=dx*dx+dy*dy;
        const float f=((u-x)*dx+(v-y)*dy)/l2;
        if(f<0.f||f>1.f)return 0.f;
        const float d=std::abs((u-x)*dy-(v-y)*dx)/std::sqrt(l2);
        const float w=!conifer&&width==.105f?BroadleafHalfWidth(f):
            width*std::pow(std::max(0.f,std::sin(Pi*f)),conifer?.32f:.75f);
        return std::clamp((w-d)*float(N)+.5f,0.f,1.f);
    };
    for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x){
        const float u=(x+.5f)/N,v=(y+.5f)/N;
        float alpha=0.f,vein=0.f;
        float pigmentCoverage=0.f,photoCoverage=0.f;
        XMFLOAT3 pigment=crown,detail{1,1,1};
        const unsigned count=(single||fern)?0u:conifer?(spruce?13u:12u):7u;
        if(single)alpha=leaf(u,v,.5f,.02f,.5f,.98f,.46f);
        if(fern){
            // A pinnate fern frond: paired tapering pinnae along the rachis,
            // widest in the lower-middle third, narrowing to its terminal tip.
            for(unsigned k=0;k<11u;++k){
                const float t=float(k)/11.f,base=.10f+.80f*t;
                const float span=.42f*std::pow(std::sin(Pi*(.18f+.80f*t)),.8f);
                for(float side:{-1.f,1.f})
                    alpha=std::max(alpha,leaf(u,v,.5f,base,.5f+side*span,std::min(.98f,base+.11f-.035f*t),.045f*(1.f-.55f*t)));
            }
            alpha=std::max(alpha,leaf(u,v,.5f,.80f,.5f,.99f,.05f));
        }
        for(unsigned k=0;k<count;++k){
            const float f=(k+.55f)/float(count);
            const float sign=(k&1u)?1.f:-1.f;
            float base=.04f+f*(conifer?.79f:.69f);
            // Larger blades extend inward across the axial stem rather than
            // enlarging the physical card. Keep endpoints in the same atlas.
            const float origin=.5f-sign*.36f*std::max(0.f,bladeScale-1.f);
            const float a=origin+sign*(conifer?.43f:.40f)*bladeScale;
            const float originalB=std::min(.98f,f*(conifer?.78f:.70f)+(conifer?.16f:.26f));
            float b=bladeScale==1.f?originalB:base+(originalB-base)*bladeScale;
            if(bladeScale>1.f&&b>.98f){base-=b-.98f;b=.98f;}
            const float coverage=leaf(u,v,origin,base,a,b,(conifer?.018f:.105f)*bladeScale);
            alpha=std::max(alpha,coverage); // unchanged OMM coverage
            if(coverage>0.f){
                const float dx=a-origin,dy=b-base,l2=dx*dx+dy*dy;
                const float along=((u-origin)*dx+(v-base)*dy)/l2;
                if(bushy&&coverage>pigmentCoverage){
                    pigment=BushyPigment(k,along);
                    pigmentCoverage=coverage;
                }
                const float signedAcross=((u-origin)*dy-(v-base)*dx)/std::sqrt(l2);
                const float across=std::abs(signedAcross);
                if(scan&&coverage>photoCoverage){
                    const float width=std::max(.008f,.105f*std::pow(std::max(0.f,std::sin(Pi*std::clamp(along,0.f,1.f))),.75f)*bladeScale);
                    detail=scan->Detail(.5f+.5f*signedAcross/width,along);
                    photoCoverage=coverage;
                }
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
        const float stem=!single&&v<=stemEnd?std::clamp((stemWidth-std::abs(u-.5f))*N+.5f,0.f,1.f):0.f;
        const float barkWeight=fern?0.f:stem/std::max(.0001f,alpha+stem);
        alpha=std::max(alpha,stem);
        auto srgb=[](float c){return c<=.0031308f?12.92f*c:1.055f*std::pow(c,1.f/2.4f)-.055f;};
        const float light=shade<=.04045f?shade/12.92f:std::pow((shade+.055f)/1.055f,2.4f);
        const auto living=scan?XMFLOAT3{pigment.x*detail.x,pigment.y*detail.y,pigment.z*detail.z}:Scale(pigment,light);
        const auto color=Lerp(living,XMFLOAT3{.19f,.135f,.085f},barkWeight);
        const size_t at=(size_t(y)*N+x)*4;
        pixels[at]=uint8_t(std::clamp(srgb(color.x),0.f,1.f)*255.f+.5f);
        pixels[at+1]=uint8_t(std::clamp(srgb(color.y),0.f,1.f)*255.f+.5f);
        pixels[at+2]=uint8_t(std::clamp(srgb(color.z),0.f,1.f)*255.f+.5f);
        pixels[at+3]=uint8_t(alpha*255.f+.5f);
    }
    const auto coverage=[](const std::vector<uint8_t>& p,float scale){
        size_t n=0;for(size_t i=3;i<p.size();i+=4)n+=float(p[i])*scale>=127.5f;
        return double(n)/double(p.size()/4);
    };
    const double target=coverage(pixels,1.f);
    for(unsigned size=N;;size/=2){
        // Match Vulkan ForestBake::StoreTexture: compensate the stored mip
        // independently, never feed the compensated alpha into the next mip.
        auto stored=pixels;
        if(size<N){
            float lo=0.f,hi=8.f;
            for(int i=0;i<14;++i){const float m=(lo+hi)*.5f;
                if(coverage(pixels,m)<target)lo=m;else hi=m;}
            const float k=(lo+hi)*.5f;
            for(size_t i=3;i<stored.size();i+=4)
                stored[i]=uint8_t(std::clamp(pixels[i]*k,0.f,255.f));
        }
        t.offsets.push_back(t.bytes.size());++t.mips;
        const auto* bytes=reinterpret_cast<const std::byte*>(stored.data());
        t.bytes.insert(t.bytes.end(),bytes,bytes+stored.size());
        if(size==1)break;
        const unsigned nextSize=size/2;
        std::vector<uint8_t> next(size_t(nextSize)*nextSize*4);
        for(unsigned y=0;y<nextSize;++y)for(unsigned x=0;x<nextSize;++x){
            float sum[4]{},weight=0.f;
            for(unsigned j=0;j<2;++j)for(unsigned i=0;i<2;++i){
                const size_t at=(size_t(y*2+j)*size+x*2+i)*4;
                const float a=pixels[at+3]/255.f;weight+=a;
                for(unsigned c=0;c<3;++c)sum[c]+=std::pow(pixels[at+c]/255.f,2.2f)*a;
                sum[3]+=pixels[at+3];
            }
            const size_t at=(size_t(y)*nextSize+x)*4;
            for(unsigned c=0;c<3;++c)next[at+c]=uint8_t(std::clamp(
                std::pow(sum[c]/std::max(weight,1e-6f),1.f/2.2f)*255.f,0.f,255.f));
            next[at+3]=uint8_t(sum[3]*.25f+.5f);
        }
        pixels=std::move(next);
    }
    return t;
}
// Repeatable bark pigment and relief authored once per species. U wraps
// around each transported woody ring; V follows its continuous axial length.
// These maps do not alter topology, alpha coverage, LOD or acceleration data.
// Tileable anisotropic value noise: all frequencies are powers of two.
float BarkNoise(float u,float v,unsigned nu,unsigned nv,uint32_t seed){
    const float x=u*nu,y=v*nv;
    const int ix=int(std::floor(x)),iy=int(std::floor(y));
    float a=x-ix,b=y-iy;
    a=a*a*(3.f-2.f*a);b=b*b*(3.f-2.f*b);
    const auto sample=[&](int i,int j){
        return Random(seed^((uint32_t(i)&(nu-1u))*0x9e3779b9u)^
            ((uint32_t(j)&(nv-1u))*0x85ebca6bu));
    };
    return std::lerp(std::lerp(sample(ix,iy),sample(ix+1,iy),a),
        std::lerp(sample(ix,iy+1),sample(ix+1,iy+1),a),b);
}
struct BarkSample {float height,grain,lichen;};
BarkSample BarkSurface(unsigned species,float u,float v){
    const uint32_t seed=0xa6153d9bu^species*0x85ebca6bu;
    const float x=Tau*u,y=Tau*v;
    const float warp=.39f*std::sin(3.f*x+2.f*y)+.22f*std::sin(7.f*x-y);
    const float phase=(species==2u?11.f:species==1u?19.f:15.f)*x+warp+
        .48f*std::sin(2.f*y+3.f*x);
    const float plate=.5f+.5f*std::sin(phase);
    const float ridge=1.f-std::pow(plate,species==1u?7.f:5.f);
    const float fissures=.12f*std::sin(37.f*x+3.f*y+warp)*
        std::sin(9.f*y+2.f*x);
    const float scales=.08f*std::sin(13.f*x-5.f*y)*std::sin(17.f*y+5.f*x);
    // Irregular fine longitudinal fibres, broken plate edges and small pits.
    // Keep their amplitude small relative to the original structural ridges.
    const float fibre=BarkNoise(u+.004f*warp,v,256u,32u,seed^0x91u);
    const float plates=BarkNoise(u,v,species==2u?32u:64u,64u,seed^0x53u);
    const float grain=BarkNoise(u,v,512u,256u,seed^0x39u);
    const float cracks=1.f-std::abs(2.f*BarkNoise(u+.006f*warp,v,128u,64u,seed^0x21u)-1.f);
    const float patch=BarkNoise(u,v,16u,16u,seed^0x81u);
    const float speckle=BarkNoise(u,v,128u,128u,seed^0x45u);
    const float lichen=std::clamp((patch+.28f*speckle-.98f)*2.2f,0.f,.40f);
    const float height=.68f*ridge+fissures+scales+.09f*std::sin(5.f*x+2.f*y)
        +.026f*(fibre-.5f)+.045f*(plates-.5f)+.009f*(grain-.5f)
        -.017f*std::pow(cracks,6.f)+.018f*lichen;
    return {height,grain,lichen};
}
TextureData BarkAtlas(unsigned species,bool normal,bool young=false){
    constexpr unsigned N=BotanicalBake::BarkResolution;
    TextureData t{};t.width=N;t.height=N;t.normal=normal;
    t.format=normal?DXGI_FORMAT_R8G8B8A8_UNORM:DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    std::vector<uint8_t> pixels(size_t(N)*N*4);
    const std::array<XMFLOAT3,3> pigments{{
        {.115f,.082f,.054f},{.135f,.088f,.055f},{.125f,.103f,.077f}
    }};
    const auto byte=[](float c){return uint8_t(std::clamp(c,0.f,1.f)*255.f+.5f);};
    const auto srgb=[](float c){return c<=.0031308f?12.92f*c:1.055f*std::pow(c,1.f/2.4f)-.055f;};
    const auto linear=[](float c){return c<=.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f);};
    // Bake the height field once, then differentiate with wrapped neighbours.
    // N/256 compensates the smaller texel step, retaining the original relief
    // strength instead of flattening the bark at higher resolution.
    if(normal){
        std::vector<float> height(size_t(N)*N);
        for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x)
            height[size_t(y)*N+x]=BarkSurface(species,(x+.5f)/N,(y+.5f)/N).height;
        const float slope=(young?.13f:2.7f)*float(N)/256.f;
        const auto h=[&](unsigned x,unsigned y){return height[size_t(y&(N-1u))*N+(x&(N-1u))];};
        for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x){
            const float dx=h(x+1u,y)-h(x-1u,y),dy=h(x,y+1u)-h(x,y-1u);
            const auto n=Unit(XMFLOAT3{-dx*slope,-dy*slope,1.f});
            const size_t at=(size_t(y)*N+x)*4;
            pixels[at]=byte(n.x*.5f+.5f);pixels[at+1]=byte(n.y*.5f+.5f);
            pixels[at+2]=byte(n.z*.5f+.5f);pixels[at+3]=255u;
        }
    }else{
        for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x){
            const float u=(x+.5f)/N,v=(y+.5f)/N;
            const auto s=BarkSurface(species,u,v);
            const float coarseLichen=std::max(0.f,std::sin(Tau*(3.f*u+2.f*v))*
                std::sin(Tau*(5.f*u-3.f*v))-.62f)*.55f;
            const float shade=.53f+.72f*std::clamp(s.height,0.f,1.f)+.10f*(s.grain-.5f);
            const auto color=young?Scale(XMFLOAT3{.23f,.27f,.22f},.85f+.22f*s.grain+.05f*s.height):
                Lerp(Scale(pigments[species],shade),XMFLOAT3{.16f,.18f,.11f},std::clamp(coarseLichen+s.lichen,0.f,.55f));
            const size_t at=(size_t(y)*N+x)*4;
            pixels[at]=byte(srgb(color.x));pixels[at+1]=byte(srgb(color.y));
            pixels[at+2]=byte(srgb(color.z));pixels[at+3]=255u;
        }
    }
    for(unsigned size=N;;size/=2u){
        t.offsets.push_back(t.bytes.size());++t.mips;
        const auto* bytes=reinterpret_cast<const std::byte*>(pixels.data());
        t.bytes.insert(t.bytes.end(),bytes,bytes+pixels.size());
        if(size==1u)break;
        const unsigned nextSize=size/2u;
        std::vector<uint8_t> next(size_t(nextSize)*nextSize*4);
        for(unsigned y=0;y<nextSize;++y)for(unsigned x=0;x<nextSize;++x){
            const size_t at=(size_t(y)*nextSize+x)*4;
            for(unsigned c=0;c<3;++c){
                float sum=0.f;
                for(unsigned j=0;j<2;++j)for(unsigned i=0;i<2;++i){
                    const float sample=pixels[(size_t(y*2+j)*size+x*2+i)*4+c]/255.f;
                    sum+=normal?sample:linear(sample);
                }
                next[at+c]=byte(normal?sum*.25f:srgb(sum*.25f));
            }
            next[at+3]=255u;
        }
        pixels=std::move(next);
    }
    return t;
}
uint32_t AppendMaterial(SceneData& scene,const char* name,const char* materialId,XMFLOAT3 color,float roughness){
    AssetMaterial material{};
    material.colorRoughness={color.x,color.y,color.z,roughness};
    material.emissionMetallic={0,0,0,0};
    material.alphaMode=0;
    material.doubleSided=0;
    ApplyPhysicalMaterial(material,materialId);
    const auto index=uint32_t(scene.materials.size());
    scene.materials.push_back(material);
    scene.materialNames.emplace_back(name);
    return index;
}
// Cook each unique mesh in its own address space. The same FinishRange
// implementation is used as before; global offsets are assigned only on import.
MeshData CookMesh(Triangles&& soup){
    MeshData mesh{};
    mesh.vertices=std::move(soup.vertices);mesh.indices=std::move(soup.indices);
    MeshRange range{};FinishRange(mesh,range);mesh.ranges.push_back(range);
    return mesh;
}
BotanicalBake::Geometry CookGeometry(const CanopyLibrary& library,CanopyAssembly& assembly){
    const auto detailed=DetailedWoodSource(library);
    auto geometry=CookAssembly(detailed,assembly);
    BotanicalBake::Geometry result;
    // Canonical bark and foliage are cooked in their local mesh domains.
    assembly.meshes={0u,1u};
    result.parts[0]=CookMesh(std::move(geometry.bark));
    result.parts[1]=CookMesh(std::move(geometry.foliage));
    return result;
}
WorldObject AppendGeometry(SceneData& scene,const MeshData& cooked,uint32_t material){
    auto& mesh=scene.meshes;
    const auto fits=[](size_t a,size_t b){return a<=UINT32_MAX&&b<=UINT32_MAX-a;};
    if(!fits(mesh.vertices.size(),cooked.vertices.size())||!fits(mesh.indices.size(),cooked.indices.size())||
       !fits(mesh.meshlets.size(),cooked.meshlets.size())||!fits(mesh.remap.size(),cooked.remap.size())||
       !fits(mesh.triangles.size(),cooked.triangles.size())||mesh.ranges.size()>=Invalid)
        Fail("Botanical mesh address space exhausted");
    auto range=cooked.ranges.front();
    range.firstVertex=uint32_t(mesh.vertices.size());range.firstIndex=uint32_t(mesh.indices.size());
    range.firstMeshlet=uint32_t(mesh.meshlets.size());
    const auto remapBase=uint32_t(mesh.remap.size()),triangleBase=uint32_t(mesh.triangles.size());
    mesh.vertices.insert(mesh.vertices.end(),cooked.vertices.begin(),cooked.vertices.end());
    for(auto index:cooked.indices)mesh.indices.push_back(range.firstVertex+index);
    for(auto index:cooked.remap)mesh.remap.push_back(range.firstVertex+index);
    mesh.triangles.insert(mesh.triangles.end(),cooked.triangles.begin(),cooked.triangles.end());
    for(auto m:cooked.meshlets){
        m.vertexOffset+=remapBase;m.triangleOffset+=triangleBase;mesh.meshlets.push_back(m);
    }
    const auto sourceIndex=uint32_t(mesh.ranges.size());
    mesh.ranges.push_back(range);
    mesh.deformations.emplace_back();
    mesh.motions.emplace_back();
    // Botanical provenance: retained as source metadata, never an architectural page route.
    scene.mg2ForestParts.push_back({sourceIndex,material,true});
    WorldObject part{};
    part.mesh=sourceIndex;
    part.material=material;
    part.flags=BuildingObject|NoCollision|OASIS_INSTANCE_FOREST;
    part.boundRadius=std::max(.001f,Length({range.bounds.x,range.bounds.y,range.bounds.z})+range.bounds.w);
    return part;
}

// Review only: use the exact locally exported Blender mesh, not a new recipe.
// ForestCatalog requires one woody and one foliar source per assembly.
OrganicTreeEnvelope fontaineReviewEnvelope{};
OrganicTreeSource ImportFontaineReview(SceneData& scene){
    const DWORD length=GetEnvironmentVariableW(L"OASIS_FONTAINE_GLB",nullptr,0);
    if(!length)Fail("FONTAINE: local Blender GLB path missing");
    std::wstring path(length,L'\0');
    const DWORD actual=GetEnvironmentVariableW(L"OASIS_FONTAINE_GLB",path.data(),length);
    if(!actual||actual>=length)Fail("FONTAINE: invalid GLB path");
    path.resize(actual);
    auto input=LoadSceneGLTF(path,false,false);
    std::array<Triangles,2> parts;
    OrganicTreeEnvelope envelope{};
    uint64_t triangleCount=0;
    for(const auto& object:input.objects){
        const auto& name=input.materialNames.at(object.material);
        const bool leaves=name.find("feuille")!=std::string::npos;
        if(!leaves&&name.find("ecorce")==std::string::npos&&name.find("rameaux")==std::string::npos)
            Fail("FONTAINE: unexpected material in Blender export");
        auto& dst=parts[leaves?1u:0u];
        const auto& range=input.meshes.ranges.at(object.mesh);
        if(range.indexCount%3u||!range.vertexCount||!range.indexCount)
            Fail("FONTAINE: invalid primitive");
        triangleCount+=range.indexCount/3u;
        if(triangleCount>WillowTrianglePlateau)Fail("FONTAINE: exceeds artistic triangle plateau");
        const auto base=uint32_t(dst.vertices.size());
        for(uint32_t i=0;i<range.vertexCount;++i){
            auto vertex=input.meshes.vertices.at(range.firstVertex+i);
            // This static GLB already has its node transforms baked by LoadSceneGLTF.
            // No geometry changes, duplication or rescaling.
            vertex.uv1={};
            const auto p=vertex.position;
            envelope.radius=std::max(envelope.radius,std::hypot(p.x,p.z));
            envelope.low=std::min(envelope.low,p.y);
            envelope.high=std::max(envelope.high,p.y);
            dst.vertices.push_back(vertex);
        }
        for(uint32_t i=0;i<range.indexCount;++i){
            const auto index=input.meshes.indices.at(range.firstIndex+i);
            if(index<range.firstVertex||index-range.firstVertex>=range.vertexCount)
                Fail("FONTAINE: primitive index outside its range");
            dst.indices.push_back(base+index-range.firstVertex);
        }
    }
    if(parts[0].indices.empty()||parts[1].indices.empty()||envelope.high<1.f)
        Fail("FONTAINE: incomplete botanical export");
    // Release importer scratch before cooking the two MG2 ranges.
    input=SceneData{};
    const auto bark=AppendMaterial(scene,"FONTAINE wood","plant.bark",{.185f,.125f,.080f},.89f);
    const auto foliage=AppendMaterial(scene,"FONTAINE opaque foliage","plant.leaf_living",{.22f,.36f,.075f},.68f);
    scene.materials[foliage].alphaMode=0u;
    scene.materials[foliage].doubleSided=1u;
    OrganicTreeSource source;
    source.triangles=triangleCount;
    source.parts.push_back(AppendGeometry(scene,CookMesh(std::move(parts[0])),bark));
    source.parts.push_back(AppendGeometry(scene,CookMesh(std::move(parts[1])),foliage));
    scene.canopy=CanopyLibrary{};
    CanopyAssembly assembly{};
    assembly.species=2u;
    assembly.variation=WillowVariantFirst;
    assembly.meshes={source.parts[0].mesh,source.parts[1].mesh};
    assembly.materials={bark,foliage};
    scene.canopy.species[2].assemblies.push_back(0u);
    scene.canopy.assemblies.push_back(std::move(assembly));
    scene.meshes.skin.resize(scene.meshes.vertices.size());
    if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3u,Invalid);
    fontaineReviewEnvelope={envelope.radius+.25f,envelope.low-.10f,envelope.high+.15f};
    char line[256];
    std::snprintf(line,sizeof(line),
        "fontaine_review source=blender_glb instances=1 source_triangles=%llu bark_triangles=%u foliage_triangles=%u alpha_mask=0\r\n",
        static_cast<unsigned long long>(triangleCount),
        scene.meshes.ranges.at(source.parts[0].mesh).indexCount/3u,
        scene.meshes.ranges.at(source.parts[1].mesh).indexCount/3u);
    DiagnosticLine(line);
    MarkDiagnosticStartupProgress();
    return source;
}

BotanicalBake::Recipe LoadRecipe(unsigned species,unsigned variant,BotanicalBake::Stats& stats){
    const auto key=BotanicalBake::RecipeKey(species,variant);
    BotanicalBake::Recipe recipe;
    if(!BotanicalBake::Load(key,recipe,stats,[&](const auto& r){return BotanicalBake::Valid(r,species,variant);})){
        CanopyLibrary local;
        recipe.assembly=MakeVariant(local,species,variant);
        recipe.parts=std::move(local.parts);
        BotanicalBake::Save(key,recipe,stats);
    }
    return recipe;
}
CanopyAssembly ImportRecipe(CanopyLibrary& library,BotanicalBake::Recipe&& recipe){
    std::vector<uint32_t> remap;
    remap.reserve(recipe.parts.size());
    for(auto& source:recipe.parts){
        uint32_t id=0;
        for(;id<library.parts.size();++id){
            const auto& p=library.parts[id];
            if(p.kind!=source.kind||p.sides!=source.sides||p.ring.size()!=source.ring.size())continue;
            if(std::equal(p.ring.begin(),p.ring.end(),source.ring.begin(),
                          [](auto a,auto b){return a.x==b.x&&a.y==b.y;}))break;
        }
        if(id==library.parts.size())library.parts.push_back(std::move(source));
        remap.push_back(id);
    }
    for(auto& placement:recipe.assembly.placements)placement.part=remap.at(placement.part);
    return std::move(recipe.assembly);
}
}
std::vector<ClimbWoodSection> BuildClimbWoodSections(const CanopyLibrary& library,const CanopyAssembly& assembly){
    const auto frames=WoodFrames(library,assembly);
    std::vector<ClimbWoodSection> result;
    for(uint32_t i=0;i<assembly.placements.size();++i){
        const auto& part=library.parts.at(assembly.placements[i].part);
        if(part.kind!=CanopyPartKind::Trunk&&part.kind!=CanopyPartKind::Branch)continue;
        const auto& f=frames[i];
        result.push_back({i,SourceWoodSides(part),f.axis0,f.axis1,f.side0,f.side1});
    }
    return result;
}
FernCoverSources BuildFernCoverSources(SceneData& scene){
    FernCoverSources result{};
    const XMFLOAT3 color{.12f,.29f,.065f};
    const auto material=AppendMaterial(scene,"Forest floor CANOPY fern OMM","plant.leaf_living",color,.85f);
    auto& m=scene.materials[material];
    m.alphaMode=1u;m.doubleSided=1u;m.alpha=1.f;m.cutoff=.5f;
    m.colorRoughness.x=m.colorRoughness.y=m.colorRoughness.z=1.f;
    m.albedo=uint32_t(scene.textures.size());
    SamplerData sampler{};sampler.wrapS=sampler.wrapT=33071u;
    m.samplers[0]=uint32_t(scene.samplers.size());scene.samplers.push_back(sampler);
    scene.textures.push_back(FoliageAtlas(false,false,color,1.f,false,true));
    constexpr unsigned side=unsigned(TerritorialTileMeters);
    constexpr unsigned pageCells=ExpansionCanopyPageCells;
    static_assert(side==10u&&pageCells==4u);
    const auto patch=[&](Triangles& g,float x,float z,unsigned variant,unsigned density){
        // 4x4 stratified positions, nested deterministic density selection.
        // Each rosette has four real tilted fronds, each two triangles.
        for(unsigned k=0;k<4u*density;++k){
            const unsigned slot=(k*5u+variant*3u)%16u;
            const uint32_t seed=0x4645524eu^uint32_t(variant*977u+slot*311u);
            const float px=x+(float(slot%4u)+.5f+.6f*(Variation(seed,1)-.5f))*2.5f-5.f;
            const float pz=z+(float(slot/4u)+.5f+.6f*(Variation(seed,2)-.5f))*2.5f-5.f;
            const float a0=Tau*Variation(seed,3);
            const float length=.85f+.55f*Variation(seed,4);
            const float width=.30f+.15f*Variation(seed,5);
            for(unsigned j=0;j<4u;++j){
                const float a=a0+float(j)*Pi*.5f+.20f*(Variation(seed,6,int(j))-.5f);
                const XMFLOAT3 root{px,.065f,pz};
                const auto tip=Add(root,Add(Scale(Radial(a),length),{0.f,.42f+.38f*Variation(seed,7,int(j)),0.f}));
                g.Sprig(root,tip,Radial(a+Pi*.5f),width);
            }
        }
    };
    for(unsigned v=0;v<4u;++v)for(unsigned d=0;d<4u;++d){
        Triangles small,whole;
        patch(small,0.f,0.f,v,d+1u);
        for(unsigned z=0;z<pageCells;++z)for(unsigned x=0;x<pageCells;++x)
            patch(whole,(float(x)-1.5f)*10.f,(float(z)-1.5f)*10.f,(v+x+3u*z)%4u,d+1u);
        result.cell[v][d]=AppendGeometry(scene,CookMesh(std::move(small)),material);
        result.page[v][d]=AppendGeometry(scene,CookMesh(std::move(whole)),material);
        result.cell[v][d].tileLayer=result.page[v][d].tileLayer=ExpansionCanopyTileLayer;
    }
    scene.meshes.skin.resize(scene.meshes.vertices.size());
    if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3u,Invalid);
    DiagnosticLine("canopy03 fern_sources=32 page_max_triangles=2048 cell_max_triangles=128 alpha_omm=1\r\n");
    return result;
}
std::vector<OrganicTreeEnvelope> BuildOrganicTreeEnvelopes(unsigned variantsPerSpecies,bool /*legacyPalette*/,bool includeBushy){
    const bool willow=VegetationPark&&includeBushy;
    if(willow){
        if(fontaineReviewEnvelope.radius<=0.f)Fail("FONTAINE: geometry must precede envelope");
        return {fontaineReviewEnvelope};
    }
    std::vector<OrganicTreeEnvelope> result(willow?WillowReviewCount:size_t(variantsPerSpecies)*3u+(includeBushy?ContinentalExtraRecipes.size():0u));
    BotanicalBake::Stats stats;
    auto prepare=[&](unsigned s,unsigned v,size_t index){
        const auto recipe=LoadRecipe(s,v,stats);
        auto& out=result[index];
        for(const auto& part:recipe.assembly.placements){
            // Tubes and sprigs lie inside the convex hull of these endpoint
            // spheres. The extra margin covers structural LOD/wind motion.
            const float r=std::max(part.radius0,part.radius1);
            for(const auto& p:{part.root,part.tip}){
                out.radius=std::max(out.radius,std::hypot(p.x,p.z)+r);
                out.low=std::min(out.low,p.y-r);
                out.high=std::max(out.high,p.y+r);
            }
        }
        out.radius+=.25f;out.low-=.10f;out.high+=.15f;
    };
    if(willow){
        for(unsigned i=0;i<WillowReviewCount;++i)prepare(2u,WillowVariantFirst+WillowReviewFirst+i,i);
    }else{
        for(unsigned v=0;v<variantsPerSpecies;++v)for(unsigned s=0;s<3u;++s)prepare(s,v,size_t(v)*3u+s);
        if(includeBushy)for(size_t i=0;i<ContinentalExtraRecipes.size();++i){
            const auto& recipe=ContinentalExtraRecipes[i];prepare(recipe[0],recipe[1],size_t(variantsPerSpecies)*3u+i);
        }
    }
    return result;
}
std::vector<OrganicTreeSource> BuildOrganicTreeSources(SceneData& scene,unsigned variantsPerSpecies,bool /*legacyPalette*/,bool includeBushy){
    if(!variantsPerSpecies||variantsPerSpecies>UINT32_MAX/3u||(includeBushy&&variantsPerSpecies!=1u))Fail("Invalid botanical variant count");
    const bool willow=VegetationPark&&includeBushy;
    if(willow){
        std::vector<OrganicTreeSource> review;
        review.push_back(ImportFontaineReview(scene));
        return review;
    }
    const auto count=willow?size_t(WillowReviewCount):size_t(variantsPerSpecies)*3u+(includeBushy?ContinentalExtraRecipes.size():0u);
    std::vector<OrganicTreeSource> result(count);
    auto& library=scene.canopy;
    library=CanopyLibrary{};
    library.assemblies.reserve(count);
    const auto started=GetTickCount64();
    BotanicalBake::Stats recipes,meshes,atlases;
    if(willow){
        for(unsigned i=0;i<WillowReviewCount;++i){
            library.species[2].assemblies.push_back(uint32_t(library.assemblies.size()));
            library.assemblies.push_back(ImportRecipe(library,LoadRecipe(2u,WillowVariantFirst+WillowReviewFirst+i,recipes)));
        }
    }else{
        for(uint32_t variation=0;variation<variantsPerSpecies;++variation)
            for(uint32_t species=0;species<3u;++species){
                library.species[species].assemblies.push_back(uint32_t(library.assemblies.size()));
                library.assemblies.push_back(ImportRecipe(library,LoadRecipe(species,variation,recipes)));
            }
        if(includeBushy)for(const auto& recipe:ContinentalExtraRecipes){
            library.species[recipe[0]].assemblies.push_back(uint32_t(library.assemblies.size()));
            library.assemblies.push_back(ImportRecipe(library,LoadRecipe(recipe[0],recipe[1],recipes)));
        }
    }
    const std::array<XMFLOAT3,3> crowns{{
        {.085f,.205f,.075f},{.075f,.170f,.093f},{.18f,.31f,.095f}
    }};
    SamplerData sampling{};sampling.wrapS=sampling.wrapT=33071u;
    const auto sampler=uint32_t(scene.samplers.size());scene.samplers.push_back(sampling);
    SamplerData barkSampling{};barkSampling.minFilter=SamplerData::Anisotropic4;
    const auto barkSampler=uint32_t(scene.samplers.size());scene.samplers.push_back(barkSampling);
    PhotoMaps maturePhoto{},coniferPhoto{},juvenilePhoto{};
    if(includeBushy){
        maturePhoto=AppendForestPhoto(scene,L"mature");
        coniferPhoto=AppendForestPhoto(scene,L"conifer");
        juvenilePhoto=AppendForestPhoto(scene,L"juvenile");
        // Preserve the original diffuse, normal and roughness textures. The
        // displacement product is linear R16 and is bound only by SPOM.
        const PhotoMaps photos[]{maturePhoto,coniferPhoto,juvenilePhoto};
        const wchar_t* heightNames[]{L"mature-height.img",L"conifer-height.img",L"juvenile-height.img"};
        for(unsigned i=0;i<3u;++i){
            auto height=LoadTexture(AssetPath(L"forest-materials/")+heightNames[i],TextureUse::Height);
            if(!height.width||!height.height||!height.mips||height.format!=DXGI_FORMAT_R16_UNORM)
                Fail("Forest SPOM displacement texture contract");
            scene.forestSpomNormal[i]=photos[i][1];
            scene.forestSpomHeight[i]=uint32_t(scene.textures.size());
            scene.textures.push_back(std::move(height));
        }
    }
    for(size_t i=0;i<library.assemblies.size();++i){
        auto& assembly=library.assemblies[i];
        const auto species=assembly.species;
        // The recipe is authoritative. Check the actual payload against the
        // current source contract, not merely its revision/path and checksum.
        uint64_t legacyBark=0,expectedBark=0,expectedFoliage=0;
        float legacySagitta=0.f,sourceSagitta=0.f;
        for(const auto& placement:assembly.placements){
            const auto& part=library.parts.at(placement.part);
            if(!part.sides){expectedFoliage+=part.kind==CanopyPartKind::Leaves?(IsWillowVariant(assembly.variation)?WillowSprigTriangles:LeafSprigTriangles):2u;continue;}
            legacyBark+=2ull*part.sides;
            expectedBark+=2ull*SourceWoodSides(part);
            const float radius=std::max(placement.radius0,placement.radius1);
            legacySagitta=std::max(legacySagitta,RingSagitta(radius,part.sides));
            sourceSagitta=std::max(sourceSagitta,RingSagitta(radius,SourceWoodSides(part)));
        }
        const auto sourceValid=[&](const BotanicalBake::Geometry& g){
            return BotanicalBake::Valid(g)&&
                g.parts[0].indices.size()/3u==expectedBark&&
                g.parts[1].indices.size()/3u==expectedFoliage;
        };
        const auto geometryKey=BotanicalBake::GeometryKey(species,assembly.variation);
        BotanicalBake::Geometry geometry;
        const bool geometryHit=BotanicalBake::Load(geometryKey,geometry,meshes,[&](const auto& g){
            if(sourceValid(g))return true;
            char line[320];
            std::snprintf(line,sizeof(line),
                "mg2_a09_cache_rejected species=%u variant=%u cached_bark_triangles=%zu "
                "expected_bark_triangles=%llu cached_foliage_triangles=%zu expected_foliage_triangles=%llu\r\n",
                species,assembly.variation,g.parts[0].indices.size()/3u,
                static_cast<unsigned long long>(expectedBark),g.parts[1].indices.size()/3u,
                static_cast<unsigned long long>(expectedFoliage));
            DiagnosticLine(line);
            return false;
        });
        if(!geometryHit){
            geometry=CookGeometry(library,assembly);
            // Never write or publish a fresh bake that violates A09.
            if(!sourceValid(geometry)){
                char line[320];
                std::snprintf(line,sizeof(line),
                    "mg2_a09_bake_failed species=%u variant=%u bark_triangles=%zu expected_bark_triangles=%llu "
                    "foliage_triangles=%zu expected_foliage_triangles=%llu\r\n",
                    species,assembly.variation,geometry.parts[0].indices.size()/3u,
                    static_cast<unsigned long long>(expectedBark),geometry.parts[1].indices.size()/3u,
                    static_cast<unsigned long long>(expectedFoliage));
                DiagnosticLine(line);
                Fail("MG2 A09 botanical source contract");
            }
            BotanicalBake::Save(geometryKey,geometry,meshes);
        }
        uint32_t bark{},foliage{};
        if(!assembly.variation||(willow&&i==0u)){
            bark=AppendMaterial(scene,"OrganicForest bark","plant.bark",{1.f,1.f,1.f},.94f);
            // Independent texture products; existing geometry/recipe revisions
            // remain valid. All variants share the species' two bark maps.
            if(includeBushy){
                BindForestPhoto(scene.materials[bark],species<2u?coniferPhoto:maturePhoto,barkSampler);
                scene.materials[bark].normalScale=1.65f;
            }
            else for(unsigned channel=0;channel<2u;++channel){
                const bool normal=channel==1u;
                const auto key=BotanicalBake::BarkKey(species,normal);
                const auto format=normal?DXGI_FORMAT_R8G8B8A8_UNORM:DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
                TextureData map;
                if(!BotanicalBake::Load(key,map,atlases,[&](const auto& t){return BotanicalBake::Valid(t,format)&&t.normal==normal&&
                    t.width==BotanicalBake::BarkResolution&&t.height==BotanicalBake::BarkResolution&&t.mips==12u;})){
                    map=BarkAtlas(species,normal);
                    BotanicalBake::Save(key,map,atlases);
                }
                auto& wood=scene.materials[bark];
                (normal?wood.normal:wood.albedo)=uint32_t(scene.textures.size());
                wood.samplers[channel]=barkSampler;
                scene.textures.push_back(std::move(map));
            }
            foliage=AppendMaterial(scene,"OrganicForest OMM foliage",species<2u?"plant.needle_living":"plant.leaf_living",crowns[species],.84f);
            auto& surface=scene.materials[foliage];
            surface.alphaMode=1u;surface.doubleSided=1u;surface.alpha=1.f;surface.cutoff=.5f;
            surface.albedo=uint32_t(scene.textures.size());surface.samplers[0]=sampler;
            surface.colorRoughness.x=surface.colorRoughness.y=surface.colorRoughness.z=1.f;
            const bool photo=includeBushy&&species==2u;
            const auto atlasKey=photo?BotanicalBake::Key(L"botanical-atlases","leaf-scan-v1-canonical"):BotanicalBake::AtlasKey(species);
            TextureData atlas;
            if(!BotanicalBake::Load(atlasKey,atlas,atlases,[](const auto& t){return BotanicalBake::Valid(t);})){
                atlas=FoliageAtlas(species<2u,species==1u,crowns[species],1.f,false,false,false,photo);
                BotanicalBake::Save(atlasKey,atlas,atlases);
            }
            scene.textures.push_back(std::move(atlas));
        }else{
            // Same alpha atlas, UV convention and material. Geometry and
            // acceleration keys still distinguish incompatible shapes.
            const auto& canonical=library.assemblies[willow?0u:species];
            bark=canonical.materials[0];foliage=canonical.materials[1];
            if(assembly.variation==YoungTreeVariant){
                auto material=scene.materials.at(bark);
                bark=uint32_t(scene.materials.size());scene.materials.push_back(material);
                scene.materialNames.emplace_back("OrganicForest juvenile bark");
                if(includeBushy){
                    BindForestPhoto(scene.materials[bark],juvenilePhoto,barkSampler);
                    scene.materials[bark].normalScale=1.65f;
                }
                else for(unsigned channel=0;channel<2u;++channel){
                    const bool normal=channel==1u;
                    const auto key=BotanicalBake::Key(L"botanical-atlases","juvenile-bark-v1/"+std::to_string(species)+(normal?"/normal":"/albedo"));
                    const auto format=normal?DXGI_FORMAT_R8G8B8A8_UNORM:DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
                    TextureData map;
                    if(!BotanicalBake::Load(key,map,atlases,[&](const auto& t){return BotanicalBake::Valid(t,format)&&t.normal==normal&&
                        t.width==BotanicalBake::BarkResolution&&t.height==BotanicalBake::BarkResolution&&t.mips==12u;})){
                        map=BarkAtlas(species,normal,true);BotanicalBake::Save(key,map,atlases);
                    }
                    auto& wood=scene.materials[bark];
                    (normal?wood.normal:wood.albedo)=uint32_t(scene.textures.size());
                    scene.textures.push_back(std::move(map));
                }
            }
            if(species==2u&&(assembly.variation==YoungTreeVariant||assembly.variation==VeteranBroadleafVariant))
                foliage=library.assemblies.at(3u).materials[1];
            if(assembly.variation==BushyBroadleafVariant){
                // Separate atlas for the donor's fourth model; no changes
                // to the existing three models, alpha masks or UV topology.
                auto surface=scene.materials.at(foliage);
                foliage=uint32_t(scene.materials.size());
                surface.albedo=uint32_t(scene.textures.size());
                scene.materials.push_back(surface);
                scene.materialNames.emplace_back("OrganicForest bushy foliage");
                const auto atlasKey=BotanicalBake::Key(L"botanical-atlases",includeBushy?"leaf-scan-v1-bushy":"botanical-bushy-palette-v1");
                TextureData atlas;
                if(!BotanicalBake::Load(atlasKey,atlas,atlases,[](const auto& a){return BotanicalBake::Valid(a);})){
                    atlas=FoliageAtlas(false,false,crowns[2],1.f,false,false,true,includeBushy);
                    BotanicalBake::Save(atlasKey,atlas,atlases);
                }
                scene.textures.push_back(std::move(atlas));
            }
        }
        auto& source=result[i];
        source.parts.push_back(AppendGeometry(scene,geometry.parts[0],bark));
        source.parts.back().flags|=OASIS_INSTANCE_METRIC_BARK;
        source.parts.push_back(AppendGeometry(scene,geometry.parts[1],foliage));
        source.triangles=(geometry.parts[0].indices.size()+geometry.parts[1].indices.size())/3u;
        if(IsWillowVariant(assembly.variation)){
            if(source.triangles>WillowTrianglePlateau)Fail("Willow source exceeds artistic triangle plateau");
            char willowLine[256];
            std::snprintf(willowLine,sizeof(willowLine),"willow_review name=%s leaves=%llu wood_triangles=%llu source_triangles=%llu\r\n",
                WillowNames.at(assembly.variation-WillowVariantFirst),
                static_cast<unsigned long long>(expectedFoliage/WillowSprigTriangles*BroadleafCount),
                static_cast<unsigned long long>(expectedBark),static_cast<unsigned long long>(source.triangles));
            DiagnosticLine(willowLine);
        }
        const auto actualBark=geometry.parts[0].indices.size()/3u;
        const auto actualFoliage=geometry.parts[1].indices.size()/3u;
        char sourceLine[640];
        std::snprintf(sourceLine,sizeof(sourceLine),
            "mg2_a09_source species=%u variant=%u bark_mesh=%u foliage_mesh=%u "
            "legacy_bark_triangles=%llu source_bark_triangles=%zu expected_bark_triangles=%llu "
            "source_foliage_triangles=%zu expected_foliage_triangles=%llu "
            "legacy_ring_sagitta_scene=%.9g source_ring_sagitta_scene=%.9g cache_hit=%u validated=%u\r\n",
            species,assembly.variation,source.parts[0].mesh,source.parts[1].mesh,
            static_cast<unsigned long long>(legacyBark),actualBark,
            static_cast<unsigned long long>(expectedBark),actualFoliage,
            static_cast<unsigned long long>(expectedFoliage),
            double(legacySagitta),double(sourceSagitta),unsigned(geometryHit),
            unsigned(actualBark==expectedBark&&actualFoliage==expectedFoliage));
        DiagnosticLine(sourceLine);
        assembly.meshes={source.parts[0].mesh,source.parts[1].mesh};
        assembly.materials={bark,foliage};
        MarkDiagnosticStartupProgress();
    }
    char line[512];
    std::snprintf(line,sizeof(line),
        "arb1_botanical recipes_hits=%llu recipes_misses=%llu recipes_writes=%llu "
        "geometry_hits=%llu geometry_misses=%llu geometry_writes=%llu "
        "atlas_hits=%llu atlas_misses=%llu atlas_writes=%llu read_bytes=%llu written_bytes=%llu total_ms=%llu\r\n",
        (unsigned long long)recipes.hits,(unsigned long long)recipes.misses,(unsigned long long)recipes.writes,
        (unsigned long long)meshes.hits,(unsigned long long)meshes.misses,(unsigned long long)meshes.writes,
        (unsigned long long)atlases.hits,(unsigned long long)atlases.misses,(unsigned long long)atlases.writes,
        (unsigned long long)(recipes.readBytes+meshes.readBytes+atlases.readBytes),
        (unsigned long long)(recipes.writtenBytes+meshes.writtenBytes+atlases.writtenBytes),
        (unsigned long long)(GetTickCount64()-started));
    DiagnosticLine(line);
    // Forest primitives have no skeletons and no cut source. Keep the general
    // scene buffer bookkeeping coherent for later meshlet and DXR setup.
    scene.meshes.skin.resize(scene.meshes.vertices.size());
    // This scene normally has no solid-ID table. Do not create one for
    // non-collidable forest geometry: BuildingCampus::Install appends rigid
    // building meshes later, and the optional table must remain absent.
    if(!scene.triangleSolids.empty())
        scene.triangleSolids.resize(scene.meshes.indices.size()/3u,Invalid);
    return result;
}

namespace {
// Folded, genuinely three-dimensional leaves and blades: no crossed
// billboards, camera-facing geometry or transparent rectangles.
void FloorTriangle(Triangles& g,XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c){
    const auto n=Unit(Cross(Sub(b,a),Sub(c,a)));
    const auto i=uint32_t(g.vertices.size());
    g.vertices.push_back({a,n,{0,0},{}});
    g.vertices.push_back({b,n,{1,0},{}});
    g.vertices.push_back({c,n,{.5f,1},{}});
    g.indices.insert(g.indices.end(),{i,i+1u,i+2u});
}
// Deterministic truncated normal, centred on 40% of the previous grass width.
float BotanicalGrassWidth(uint32_t seed,unsigned blade){
    for(unsigned attempt=0;attempt<8u;++attempt){
        const float u=std::max(1.e-6f,Variation(seed,blade,210u+2u*attempt));
        const float v=Variation(seed,blade,211u+2u*attempt);
        const float w=.40f+.07f*std::sqrt(-2.f*std::log(u))*std::cos(Tau*v);
        if(w>=.20f&&w<=.60f)return w;
    }
    return .40f;
}
// Accumulate area-weighted smooth normals on an indexed, genuinely closed mesh.
void BotanicalVolumeFace(Triangles& g,uint32_t a,uint32_t b,uint32_t c){
    const auto n=Cross(Sub(g.vertices[b].position,g.vertices[a].position),
                       Sub(g.vertices[c].position,g.vertices[a].position));
    g.indices.insert(g.indices.end(),{a,b,c});
    for(const auto i:{a,b,c})g.vertices[i].normal=Add(g.vertices[i].normal,n);
}
// Two triangular sections and a pointed tip: ten triangles, no billboard.
// The ridge has metric thickness rather than a second crossed flat card.
void BotanicalGrassVolume(Triangles& g,XMFLOAT3 base,XMFLOAT3 mid,XMFLOAT3 tip,
                          XMFLOAT3 sideBase,XMFLOAT3 sideMid,float widthBase,float widthMid,
                          float thickness,XMFLOAT2 uv){
    const auto tangent0=Unit(Sub(mid,base)),tangent1=Unit(Sub(tip,base));
    sideBase=Transport(sideBase,tangent0);sideMid=Transport(sideMid,tangent1);
    const auto up0=Unit(Cross(sideBase,tangent0)),up1=Unit(Cross(sideMid,tangent1));
    const uint32_t first=uint32_t(g.vertices.size());
    const auto section=[&](XMFLOAT3 center,XMFLOAT3 side,XMFLOAT3 up,float width,float depth){
        g.vertices.push_back({Add(center,Scale(side,-width)),{},uv,{}});
        g.vertices.push_back({Add(center,Scale(side,width)),{},uv,{}});
        g.vertices.push_back({Add(center,Scale(up,depth)),{},uv,{}});
    };
    section(base,sideBase,up0,widthBase,thickness);
    section(mid,sideMid,up1,widthMid,thickness*.68f);
    g.vertices.push_back({tip,{},uv,{}});
    const bool reverse=Dot(Cross(Sub(g.vertices[first+1u].position,g.vertices[first].position),
                                 Sub(g.vertices[first+2u].position,g.vertices[first].position)),tangent0)<0.f;
    const auto face=[&](uint32_t a,uint32_t b,uint32_t c){
        if(reverse)BotanicalVolumeFace(g,first+a,first+c,first+b);
        else BotanicalVolumeFace(g,first+a,first+b,first+c);
    };
    face(0u,2u,1u);
    for(unsigned k=0;k<3u;++k){
        const unsigned j=(k+1u)%3u;
        face(k,j,j+3u);face(k,j+3u,k+3u);face(k+3u,j+3u,6u);
    }
    for(unsigned k=0;k<7u;++k)g.vertices[first+k].normal=Unit(g.vertices[first+k].normal);
}
void FloorLeaf(Triangles& g,XMFLOAT3 root,XMFLOAT3 tip,XMFLOAT3 side,float width,float fold){
    const auto delta=Sub(tip,root);const float len=Length(delta);
    if(len<1.e-5f)return;
    const auto axis=Unit(delta);side=Transport(side,axis);
    const uint32_t seed=uint32_t(g.vertices.size())*0x9e3779b9u;
    const auto up=Unit(Cross(side,axis));
    const float roll=(Variation(seed,91)-.5f)*1.1f;
    const auto tilted=Add(Scale(side,std::cos(roll)),Scale(up,std::sin(roll)));
    const auto end=Add(tip,{0,-len*(.04f+.12f*Variation(seed,92)),0});
    const auto mid=Lerp(root,end,.46f);
    BotanicalGrassVolume(g,root,mid,end,side,tilted,
                          std::max(.0002f,width*.08f),width,
                          std::max(.0004f,fold*.55f),{.5f,.5f});
}
void FloorGrass(Triangles& g,XMFLOAT3 root,uint32_t seed,bool moss){
    const unsigned blades=moss?13u:11u;
    for(unsigned i=0;i<blades;++i){
        const float a=Tau*(float(i)/float(blades)+Variation(seed,i)*.22f);
        const XMFLOAT3 radial{std::cos(a),0,std::sin(a)},side{-radial.z,0,radial.x};
        const float h=moss?.035f+.045f*Variation(seed,i,1):.14f+.29f*Variation(seed,i,1);
        const float lean=moss?.11f+.10f*Variation(seed,i,2):.12f+.23f*Variation(seed,i,2);
        const auto tip=Add(Add(root,Scale(radial,lean)),{0,h*.73f,0});
        const auto bend=Add(Add(root,Scale(radial,lean*.30f)),{0,h*.80f,0});
        const float w=moss?.023f:(.014f+.014f*Variation(seed,i,3))*BotanicalGrassWidth(seed,i);
        const float roll=(Variation(seed,i,18)-.5f)*.85f;
        const auto axis=Unit(Sub(tip,root));
        const auto twisted=Add(Scale(side,std::cos(roll)),Scale(Cross(axis,side),std::sin(roll)));
        BotanicalGrassVolume(g,root,bend,tip,side,twisted,w*.45f,w,
                              moss?.001f:std::min(.0025f,w*.40f),{.5f,.5f});
    }
}
void FloorFern(Triangles& g,XMFLOAT3 root,uint32_t seed){
    const float size=.30f+.22f*Variation(seed,1);
    for(unsigned i=0;i<8u;++i){
        const float a=Tau*(float(i)/8.f+Variation(seed,i,9)*.11f);
        const XMFLOAT3 radial{std::cos(a),0,std::sin(a)},side{-radial.z,0,radial.x};
        const auto stem=[&](float t){return Add(Add(root,Scale(radial,size*t)),{0,size*(.85f*std::sin(t*Pi*.77f)+.16f*t),0});};
        for(unsigned k=0;k<8u;++k){
            const float t=.13f+.105f*float(k);
            const auto origin=stem(t);
            const float reach=size*.43f*std::sin(Pi*t);
            for(float sign:{-1.f,1.f}){
                const auto end=Add(Add(origin,Scale(side,sign*reach)),Scale(radial,reach*.55f));
                FloorLeaf(g,origin,end,radial,reach*.32f,.007f);
            }
            const auto next=stem(t+.105f);
            BotanicalGrassVolume(g,origin,Lerp(origin,next,.5f),next,side,side,
                                  .004f,.003f,.002f,{.5f,.5f});
        }
        FloorLeaf(g,stem(.84f),stem(1.f),side,.018f,.004f);
    }
}
void FloorShrub(Triangles& g,XMFLOAT3 root,uint32_t seed){
    const float h=.28f+.27f*Variation(seed,1);
    for(unsigned i=0;i<5u;++i){
        const float a=Tau*(float(i)/5.f+Variation(seed,i,4)*.19f);
        const XMFLOAT3 radial{std::cos(a),0,std::sin(a)},side{-radial.z,0,radial.x};
        const auto tip=Add(Add(root,Scale(radial,h*.55f)),{0,h,0});
        BotanicalGrassVolume(g,root,Lerp(root,tip,.5f),tip,side,side,
                              .008f,.004f,.004f,{.5f,.5f});
        for(unsigned k=0;k<4u;++k){
            const auto base=Lerp(root,tip,.29f+.18f*k);
            const float sign=k%2u?1.f:-1.f;
            const float length=.085f+.065f*Variation(seed,i,k);
            const auto end=Add(Add(base,Scale(side,sign*length)),Add(Scale(radial,.045f),{0,.035f,0}));
            FloorLeaf(g,base,end,radial,length*.33f,.014f);
        }
        FloorLeaf(g,tip,Add(tip,Add(Scale(radial,.075f),{0,.045f,0})),side,.03f,.01f);
    }
}
Triangles MakeFloorPatch(unsigned model){
    Triangles g;
    if(model==8u){
        CanopyLibrary lib;AssemblyBuilder wood{lib,{}};
        const auto parent=wood.Tube(CanopyPartKind::Trunk,{-.94f,.15f,0},{-.17f,.19f,.04f},.15f,.13f,12u);
        const auto next=wood.Tube(CanopyPartKind::Trunk,{-.17f,.19f,.04f},{.94f,.16f,.12f},.13f,.085f,12u,parent);
        wood.Tube(CanopyPartKind::Branch,{.12f,.19f,.06f},{.32f,.37f,.35f},.049f,.018f,7u,next);
        wood.Tube(CanopyPartKind::Branch,{-.49f,.18f,.02f},{-.34f,.09f,-.38f},.055f,.018f,7u,parent);
        auto geometry=CookAssembly(lib,wood.assembly,false);g=std::move(geometry.bark);
        for(unsigned end=0;end<2u;++end){
            const XMFLOAT3 center=end?XMFLOAT3{.94f,.16f,.12f}:XMFLOAT3{-.94f,.15f,0};
            const float radius=end?.085f:.15f;
            for(unsigned i=0;i<12u;++i){
                const float a=Tau*float(i)/12.f,b=Tau*float(i+1u)/12.f;
                const auto p=Add(center,{0,radius*std::cos(a),radius*std::sin(a)});
                const auto q=Add(center,{0,radius*std::cos(b),radius*std::sin(b)});
                FloorTriangle(g,center,end?p:q,end?q:p);
            }
        }
        return g;
    }
    const auto family=model/2u;
    const uint32_t seed=0x41524235u^model*0x9e3779b9u;
    // Ten individual rooted plants, distributed across a shared patch.
    // A fixed seed changes morphology only, not the world population.
    for(unsigned i=0;i<10u;++i){
        const float a=2.39996323f*float(i)+Variation(seed,i)*.30f;
        const float radius=.96f*std::sqrt((float(i)+.5f)/10.f);
        const XMFLOAT3 root{radius*std::cos(a),0,radius*std::sin(a)};
        const uint32_t individual=seed^((i+1u)*0x85ebca6bu);
        const auto begin=g.vertices.size();
        if(family==0u)FloorGrass(g,root,individual,false);
        else if(family==1u)FloorFern(g,root,individual);
        else if(family==2u)FloorShrub(g,root,individual);
        else FloorGrass(g,root,individual,true);
        // Preserve root spacing; vary individual silhouettes in the shared mesh.
        const float height=.70f+.60f*Variation(individual,115);
        const float width=.75f+.40f*Variation(individual,116);
        for(size_t k=begin;k<g.vertices.size();++k){
            auto& v=g.vertices[k];
            v.position={root.x+(v.position.x-root.x)*width,v.position.y*height,
                        root.z+(v.position.z-root.z)*width};
            v.normal=Unit({v.normal.x/width,v.normal.y/height,v.normal.z/width});
        }
    }
    return g;
}
float FloorNoise(float u,float v,unsigned frequency,uint32_t seed){
    const float x=u*frequency,y=v*frequency;
    const int ix=int(std::floor(x)),iy=int(std::floor(y));
    float a=x-ix,b=y-iy;a=a*a*(3.f-2.f*a);b=b*b*(3.f-2.f*b);
    const auto sample=[&](int p,int q){return Random(seed^(uint32_t(p)&(frequency-1u))*0x9e3779b9u^(uint32_t(q)&(frequency-1u))*0x85ebca6bu);};
    return std::lerp(std::lerp(sample(ix,iy),sample(ix+1,iy),a),std::lerp(sample(ix,iy+1),sample(ix+1,iy+1),a),b);
}
constexpr unsigned GroundResolution=4096u;
constexpr unsigned GroundRevision=3u;
struct GroundSample {float height;XMFLOAT3 color;};
struct GroundLeaf {float x,y,c,s,length,pigment;bool present;};
using GroundLeaves=std::array<GroundLeaf,32u*32u>;
GroundLeaves MakeGroundLeaves(){
    GroundLeaves leaves{};
    for(unsigned y=0;y<32u;++y)for(unsigned x=0;x<32u;++x){
        const auto seed=x*0x9e3779b9u^y*0x85ebca6bu;
        const float a=Tau*Random(seed^0x18u);
        leaves[y*32u+x]={Random(seed^0x24u),Random(seed^0x32u),std::cos(a),std::sin(a),
            .30f+.16f*Random(seed^0x11u),Random(seed^0x64u),Random(seed^0x51u)>=.23f};
    }
    return leaves;
}
GroundSample GroundPigment(float u,float v,const GroundLeaves& leaves){
    const float broad=FloorNoise(u,v,4u,12u),fine=FloorNoise(u,v,128u,31u);
    const float soil=FloorNoise(u,v,32u,19u);
    const float grit=FloorNoise(u,v,512u,71u);
    const float dust=FloorNoise(u,v,1024u,89u);
    XMFLOAT3 color=Lerp({.055f,.031f,.016f},{.18f,.115f,.057f},.20f+.57f*soil+.23f*fine);
    color=Scale(color,.89f+.15f*grit+.07f*dust);
    float height=.36f*soil+.13f*fine+.012f*(grit-.5f)+.004f*(dust-.5f);
    const float moss=std::clamp((broad+FloorNoise(u,v,16u,51u)*.48f-.47f)*2.8f,0.f,1.f);
    color=Lerp(color,Scale(Lerp({.055f,.105f,.026f},{.18f,.27f,.071f},fine),.9f+.2f*grit),moss*.90f);
    height+=moss*(.16f+.008f*(grit-.5f));
    // Scattered fine mineral grains and embedded woody fibres, baked only.
    const float pebble=std::clamp((grit-.75f)*4.f,0.f,1.f)*(1.f-moss);
    color=Lerp(color,{.21f,.19f,.15f},pebble*.30f);
    height+=.018f*pebble;
    const float root=std::clamp((.075f-std::abs(FloorNoise(u,v,64u,123u)-.5f))*13.f,0.f,1.f);
    const float wood=root*root*std::clamp((broad-.50f)*3.f,0.f,1.f)*(1.f-moss);
    color=Lerp(color,{.14f,.075f,.034f},wood*.40f);
    height+=.025f*wood;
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
        const float cover=std::clamp((width-std::abs(across))*256.f,0.f,1.f);
        if(cover<=0.f)continue;
        const float vein=std::exp(-std::abs(across)*65.f);
        const float phase=longitudinal/leaf.length*8.f-std::abs(across)*20.f;
        const float lateral=std::max(0.f,1.f-std::abs(phase-std::round(phase))*8.f)*(1.f-vein);
        const auto pigment=Lerp(Lerp({.11f,.055f,.018f},{.29f,.16f,.055f},leaf.pigment),
                   {.31f,.20f,.079f},vein*.45f+lateral*.12f);
        color=Lerp(color,Scale(pigment,.93f+.14f*dust),cover);
        height+=cover*(.15f+.045f*vein+.008f*lateral+.003f*(dust-.5f));
    }
    return {height,color};
}
// BETA floor: texture bombing at bake time, not per eye or per pixel in
// the renderer. Stamp tapered, paired fern leaflets into the existing
// pigment and height fields; all coordinates are metres on the 4 m atlas.
void StampGroundFerns(std::vector<uint8_t>& color,std::vector<float>& height){
    constexpr int N=int(GroundResolution);
    constexpr float metres=4.f,ppm=float(N)/metres;
    const auto srgb=[](float c){return c<=.0031308f?12.92f*c:1.055f*std::pow(c,1.f/2.4f)-.055f;};
    const auto linear=[](float c){return c<=.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f);};
    std::array<float,256> decode{};
    for(unsigned i=0;i<decode.size();++i)decode[i]=linear(float(i)/255.f);
    const auto stamp=[&](float cx,float cy,float angle,float length,float width,
                         XMFLOAT3 pigment,float relief,bool shadow){
        const float cs=std::cos(angle),sn=std::sin(angle);
        const float extent=length+width;
        const int x0=int(std::floor((cx-extent)*ppm)),x1=int(std::ceil((cx+extent)*ppm));
        const int y0=int(std::floor((cy-extent)*ppm)),y1=int(std::ceil((cy+extent)*ppm));
        for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
            const float dx=(float(x)+.5f)/ppm-cx,dy=(float(y)+.5f)/ppm-cy;
            const float t=(dx*cs+dy*sn)/length;
            if(std::abs(t)>=1.f)continue;
            const float w=width*std::pow(std::max(0.f,1.f-t*t),.72f);
            const float lateral=std::abs(-dx*sn+dy*cs);
            const float cover=std::clamp((w-lateral)*ppm*.8f,0.f,1.f);
            if(cover<=0.f)continue;
            const size_t at=size_t(uint32_t(y)&uint32_t(N-1))*N+(uint32_t(x)&uint32_t(N-1));
            auto* dst=color.data()+at*4u;
            if(shadow){
                for(unsigned k=0;k<3;++k)
                    dst[k]=uint8_t(std::clamp(srgb(decode[dst[k]]*(1.f-.20f*cover)),0.f,1.f)*255.f+.5f);
                continue;
            }
            const float ridge=std::max(0.f,1.f-lateral/std::max(w,1.e-6f));
            const float crown=std::max(0.f,1.f-t*t);
            const float rib=std::max(0.f,1.f-lateral*ppm*.7f);
            const float gain=.80f+.20f*ridge+.12f*rib;
            const float channels[3]={pigment.x,pigment.y,pigment.z};
            for(unsigned k=0;k<3;++k)
                dst[k]=uint8_t(std::clamp(srgb(std::lerp(decode[dst[k]],channels[k]*gain,cover)),0.f,1.f)*255.f+.5f);
            height[at]+=cover*relief*crown*(.30f+.70f*ridge);
        }
    };
    struct Frond {float x,y,angle,length,bend;XMFLOAT3 pigment;};
    std::vector<Frond> fronds;
    constexpr unsigned grid=6u;
    for(unsigned z=0;z<grid;++z)for(unsigned x=0;x<grid;++x){
        const uint32_t seed=0x4645524eu^x*0x9e3779b9u^z*0x85ebca6bu;
        if(Random(seed^0x10u)>.68f)continue;
        const float cx=(float(x)+.12f+.76f*Random(seed^0x21u))*metres/grid;
        const float cy=(float(z)+.12f+.76f*Random(seed^0x32u))*metres/grid;
        const float size=.19f+.17f*Random(seed^0x43u);
        const float spin=Tau*Random(seed^0x54u);
        const unsigned count=4u+std::min(2u,unsigned(Random(seed^0x65u)*3.f));
        const auto green=Lerp({.045f,.115f,.024f},{.14f,.29f,.063f},Random(seed^0x76u));
        for(unsigned i=0;i<count;++i){
            const auto s=seed^((i+1u)*0x27d4eb2du);
            fronds.push_back({cx,cy,spin+Tau*(float(i)+.35f*(Random(s)-.5f))/count,
                size*(.70f+.45f*Random(s^0x87u)),(Random(s^0x98u)-.5f)*.75f,green});
        }
    }
    // Two offline passes: short contact shadows first, then foliage. This
    // never shadows another frond that was already composited.
    for(unsigned pass=0;pass<2;++pass)for(const auto& f:fronds){
        const bool shadow=pass==0;
        const auto point=[&](float t){
            return XMFLOAT2{f.x+f.length*t*std::cos(f.angle)+f.length*f.bend*t*t*-std::sin(f.angle),
                            f.y+f.length*t*std::sin(f.angle)+f.length*f.bend*t*t*std::cos(f.angle)};
        };
        const auto tangent=[&](float t){return f.angle+std::atan(2.f*f.bend*t);};
        const float offset=shadow?.003f:0.f;
        for(unsigned j=0;j<9u;++j){
            const float t0=float(j)/9.f,t1=float(j+1u)/9.f;
            const auto a=point(t0),b=point(t1);
            stamp((a.x+b.x)*.5f+offset,(a.y+b.y)*.5f+offset,
                std::atan2(b.y-a.y,b.x-a.x),
                std::hypot(b.x-a.x,b.y-a.y)*.57f,
                f.length*(.009f-.004f*t0)+(shadow?.0015f:0.f),
                Scale(f.pigment,1.12f),.022f,shadow);
        }
        for(unsigned j=0;j<9u;++j){
            const float t=.13f+.085f*float(j);
            for(int side:{-1,1}){
                const float tt=t+(side>0?.018f:0.f);
                const auto p=point(tt);
                const float len=f.length*(.052f+.16f*std::sin(Pi*std::pow(tt,.63f)))*(1.f-.30f*tt);
                const float angle=tangent(tt)+float(side)*(1.14f-.47f*tt);
                const float half=len*.54f;
                stamp(p.x+half*.82f*std::cos(angle)+offset,p.y+half*.82f*std::sin(angle)+offset,
                    angle,half+(shadow?.0015f:0.f),len*.25f+(shadow?.0015f:0.f),
                    f.pigment,.065f,shadow);
            }
        }
        const auto tip=point(.93f);
        stamp(tip.x+offset,tip.y+offset,tangent(.93f),f.length*.074f,
            f.length*.017f+(shadow?.0015f:0.f),f.pigment,.035f,shadow);
    }
}
std::array<TextureData,2> GroundAtlases(bool fernFloor){
    constexpr unsigned N=GroundResolution;
    const size_t count=size_t(N)*N;
    std::array<TextureData,2> result{};
    std::array<std::vector<uint8_t>,2> pixels{std::vector<uint8_t>(count*4u),std::vector<uint8_t>(count*4u)};
    const auto byte=[](float c){return uint8_t(std::clamp(c,0.f,1.f)*255.f+.5f);};
    const auto srgb=[](float c){return c<=.0031308f?12.92f*c:1.055f*std::pow(c,1.f/2.4f)-.055f;};
    const auto linear=[](float c){return c<=.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f);};
    // Evaluate the expensive pigment/height producer once per texel.
    // The temporary height field is released before building mip chains.
    {
        const auto leaves=MakeGroundLeaves();
        std::vector<float> height(count);
        for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x){
            const size_t at=size_t(y)*N+x;
            const auto s=GroundPigment((x+.5f)/N,(y+.5f)/N,leaves);
            height[at]=s.height;
            auto* dst=pixels[0].data()+at*4u;
            dst[0]=byte(srgb(s.color.x));dst[1]=byte(srgb(s.color.y));dst[2]=byte(srgb(s.color.z));dst[3]=255u;
        }
        if(fernFloor)StampGroundFerns(pixels[0],height);
        constexpr float slope=1.7f*float(N)/512.f;
        const auto h=[&](unsigned x,unsigned y){return height[size_t(y&(N-1u))*N+(x&(N-1u))];};
        for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x){
            const auto n=Unit(XMFLOAT3{-(h(x+1u,y)-h(x-1u,y))*slope,
                -(h(x,y+1u)-h(x,y-1u))*slope,1.f});
            auto* dst=pixels[1].data()+(size_t(y)*N+x)*4u;
            dst[0]=byte(n.x*.5f+.5f);dst[1]=byte(n.y*.5f+.5f);dst[2]=byte(n.z*.5f+.5f);dst[3]=255u;
        }
    }
    std::array<float,256> linearLut{};
    for(unsigned i=0;i<linearLut.size();++i)linearLut[i]=linear(float(i)/255.f);
    for(unsigned channel=0;channel<2u;++channel){
        const bool normal=channel==1u;
        auto& t=result[channel];auto& level=pixels[channel];
        t.width=N;t.height=N;t.normal=normal;
        t.format=normal?DXGI_FORMAT_R8G8B8A8_UNORM:DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        t.bytes.reserve((count*4u*4u)/3u);
        for(unsigned size=N;;size/=2u){
            t.offsets.push_back(t.bytes.size());++t.mips;
            const auto* data=reinterpret_cast<const std::byte*>(level.data());
            t.bytes.insert(t.bytes.end(),data,data+level.size());
            if(size==1u)break;
            const unsigned nextSize=size/2u;
            std::vector<uint8_t> next(size_t(nextSize)*nextSize*4u);
            for(unsigned y=0;y<nextSize;++y)for(unsigned x=0;x<nextSize;++x){
                const size_t at=(size_t(y)*nextSize+x)*4u;
                for(unsigned c=0;c<3u;++c){
                    float sum=0.f;
                    for(unsigned j=0;j<2u;++j)for(unsigned i=0;i<2u;++i){
                        const auto sample=level[(size_t(y*2+j)*size+x*2+i)*4u+c];
                        sum+=normal?float(sample)/255.f:linearLut[sample];
                    }
                    next[at+c]=byte(normal?sum*.25f:srgb(sum*.25f));
                }
                next[at+3]=255u;
            }
            level=std::move(next);
        }
    }
    return result;
}
void InstallGroundPigment(SceneData& scene,BotanicalBake::Stats& stats,bool fernFloor=false){
    std::vector<uint32_t> soilMaterials;
    for(uint32_t i=0;i<scene.materialNames.size()&&i<scene.materials.size();++i)
        if(scene.materialNames[i]=="Island soil"&&scene.materials[i].albedo==Invalid)soilMaterials.push_back(i);
    if(soilMaterials.empty()){
        if(fernFloor)DiagnosticLine("beta_ground=Ground037 skipped: no untextured Island soil; inspect authored/profile override\r\n");
        return; // respect explicitly authored/profile texture
    }
    const auto sampler=uint32_t(scene.samplers.size());
    SamplerData soilSampling{};soilSampling.minFilter=SamplerData::Anisotropic8;
    scene.samplers.push_back(soilSampling);
    if(fernFloor){
        PhotoMaps scanned{};
        constexpr const wchar_t* names[]{L"ground037-color.dds",L"ground037-normal.dds",L"ground037-rough.dds"};
        for(unsigned i=0;i<scanned.size();++i){
            scanned[i]=uint32_t(scene.textures.size());
            scene.textures.push_back(LoadGround037(names[i],i));
        }
        for(auto index:soilMaterials)BindForestPhoto(scene.materials[index],scanned,sampler);
        DiagnosticLine("beta_ground=Ground037 bound: 8192x8192 BC7/BC5/BC7 mips=14\r\n");
        return; // permanent continent already supplies metric world UVs
    }
    std::array<uint32_t,2> maps{};
    std::array<TextureData,2> atlases{};
    std::array<std::filesystem::path,2> keys{};
    std::array<bool,2> hits{};
    for(unsigned channel=0;channel<2u;++channel){
        const bool normal=channel==1u;
        keys[channel]=BotanicalBake::Key(L"botanical-floor-atlases","soil-v"+std::to_string(fernFloor?4u:GroundRevision)+(normal?"/normal":"/albedo"));
        const auto format=normal?DXGI_FORMAT_R8G8B8A8_UNORM:DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        hits[channel]=BotanicalBake::Load(keys[channel],atlases[channel],stats,[&](const auto& m){
            return BotanicalBake::Valid(m,format)&&m.normal==normal&&
                m.width==GroundResolution&&m.height==GroundResolution&&m.mips==13u;
        });
    }
    if(!hits[0]||!hits[1]){
        auto baked=GroundAtlases(fernFloor);
        for(unsigned channel=0;channel<2u;++channel)if(!hits[channel]){
            atlases[channel]=std::move(baked[channel]);
            BotanicalBake::Save(keys[channel],atlases[channel],stats);
        }
    }
    for(unsigned channel=0;channel<2u;++channel){
        maps[channel]=uint32_t(scene.textures.size());scene.textures.push_back(std::move(atlases[channel]));
    }
    for(auto index:soilMaterials){
        auto& m=scene.materials[index];m.albedo=maps[0];m.samplers[0]=sampler;
        m.mapping[0]=TextureMapping{};
        m.colorRoughness.x=m.colorRoughness.y=m.colorRoughness.z=1.f;
        if(m.normal==Invalid){m.normal=maps[1];m.normalScale=.75f;m.samplers[1]=sampler;m.mapping[1]=TextureMapping{};}
    }
    // UVs are on the existing soil vertices and feed raster and ray paths.
    // This happens after the campus cache restore, without rewriting it.
    constexpr float repeat=4.f*OasisSceneUnitsPerMeter;
    for(const auto& o:scene.objects){
        if(std::find(soilMaterials.begin(),soilMaterials.end(),o.material)==soilMaterials.end())continue;
        const auto& r=scene.meshes.ranges.at(o.mesh);
        for(uint32_t i=r.firstVertex;i<r.firstVertex+r.vertexCount;++i){
            auto& v=scene.meshes.vertices[i];
            const auto p=Transform({v.position.x*o.scale.x,v.position.y*o.scale.y,v.position.z*o.scale.z},o.current);
            v.uv={p.x/repeat,p.z/repeat};
        }
    }
}
}
// BETA uses the native Ground037 scan; other floor recipes keep their existing atlases.
void InstallForestGroundMaterial(SceneData& scene){
    BotanicalBake::Stats atlases;
    InstallGroundPigment(scene,atlases,true);
    MarkDiagnosticStartupProgress();
}
std::array<WorldObject,9> BuildForestFloorSources(SceneData& scene){
    std::array<WorldObject,9> models{};
    BotanicalBake::Stats meshes,atlases;
    InstallGroundPigment(scene,atlases);
    const std::array<XMFLOAT3,9> colors{{
        {.18f,.33f,.082f},{.12f,.27f,.062f},{.12f,.32f,.095f},{.20f,.38f,.105f},
        {.12f,.27f,.075f},{.19f,.34f,.10f},{.12f,.23f,.045f},{.18f,.30f,.065f},{.15f,.095f,.053f}
    }};
    const std::array<const char*,5> names{{"Forest floor grasses","Forest floor ferns","Forest floor shrubs","Forest floor moss","Forest floor deadwood"}};
    const std::array<const char*,5> ids{{"plant.grass","plant.leaf_living","plant.leaf_living","plant.moss","plant.deadwood"}};
    for(unsigned model=0;model<models.size();++model){
        const auto key=BotanicalBake::Key(L"botanical-floor-geometry",std::string(model==8u?"floor-v1/":"floor-volume-v4/")+std::to_string(model)+"/"+
            std::to_string(BotanicalBake::MeshRevision)+"/"+std::to_string(sizeof(Vertex))+"/"+std::to_string(sizeof(MeshRange))+"/"+std::to_string(sizeof(Meshlet)));
        MeshData mesh;
        bool hit=false;
        if(!key.empty()){
            DiskBake::Reader io(key);
            hit=BotanicalBake::MeshFields(io,mesh)&&io.Finish()&&mesh.ranges.size()==1u&&
                !mesh.vertices.empty()&&!mesh.indices.empty()&&!mesh.meshlets.empty()&&
                mesh.ranges.front().vertexCount==mesh.vertices.size()&&mesh.ranges.front().indexCount==mesh.indices.size();
        }
        if(hit){++meshes.hits;meshes.readBytes+=BotanicalBake::Size(key);}
        else{
            ++meshes.misses;mesh=CookMesh(MakeFloorPatch(model));
            if(!key.empty()){
                DiskBake::Writer io(key);
                if(BotanicalBake::MeshFields(io,mesh)&&io.Finish()){++meshes.writes;meshes.writtenBytes+=BotanicalBake::Size(key);}
            }
        }
        const auto family=model/2u;
        const auto material=AppendMaterial(scene,names[family],ids[family],colors[model],.85f);
        auto& surface=scene.materials[material];surface.doubleSided=model!=8u;
        models[model]=AppendGeometry(scene,mesh,material);
        // Use an origin-conservative radius for resident patch bounds.
        const auto& b=scene.meshes.ranges[models[model].mesh].bounds;
        models[model].boundRadius=Length({b.x,b.y,b.z})+b.w;
        MarkDiagnosticStartupProgress();
    }
    scene.meshes.skin.resize(scene.meshes.vertices.size());
    if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3u,Invalid);
    char line[320];std::snprintf(line,sizeof(line),
        "arb5_floor_cache mesh_hits=%llu mesh_writes=%llu atlas_hits=%llu atlas_writes=%llu read_bytes=%llu written_bytes=%llu\r\n",
        (unsigned long long)meshes.hits,(unsigned long long)meshes.writes,(unsigned long long)atlases.hits,(unsigned long long)atlases.writes,
        (unsigned long long)(meshes.readBytes+atlases.readBytes),(unsigned long long)(meshes.writtenBytes+atlases.writtenBytes));
    DiagnosticLine(line);
    return models;
}
#include "UnderstoryGeometry.inl"
} // namespace OASIS

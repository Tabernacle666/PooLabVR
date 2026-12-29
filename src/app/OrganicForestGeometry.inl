constexpr float Pi=3.14159265358979323846f;
constexpr float Tau=2.f*Pi;
// The old photographic broadleaf atlas remains the authoritative contour.
constexpr unsigned BroadleafCount=7u,LeafSections=12u;
constexpr unsigned LeafSprigTriangles=2u+BroadleafCount*(4u*LeafSections-4u);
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
    void LeafSprig(XMFLOAT3 root,XMFLOAT3 tip,XMFLOAT3 transverse,float width){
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
            for(unsigned row=1;row<LeafSections;++row){
                const float t=float(row)/float(LeafSections);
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
            for(unsigned row=1;row+1u<LeafSections;++row){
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
            geometry.foliage.LeafSprig(placement.root,placement.tip,placement.transverse,placement.radius0);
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
        const unsigned forks=std::max(2u,unsigned(float(4u+unsigned(Variation(seed,id,86,5)*2.f))*form.leafComplexity));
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
            const unsigned shoots=std::max(2u,unsigned(float(3u+unsigned(Variation(seed,id,j,91)*2.f)+(bushy?1u:0u))*std::sqrt(form.leafComplexity)));
            for(unsigned k=0;k<shoots;++k){
                const int key=int(j*32u+k);
                const float u=.29f+.68f*(float(k)+Range(seed,id,key,92,.15f,.9f))/float(shoots);
                const auto origin=fork.At(u);
                const float a=turn+((k&1u)?1.f:-1.f)*Range(seed,id,key,93,.55f,1.25f);
                const float shoot=Range(seed,id,key,94,.37f,.74f)*(.65f+.35f*len);
                const auto d=Add(Scale(Radial(a),shoot),{0,shoot*Range(seed,id,key,95,.22f,.65f),0});
                const auto twig=Grow(tree,CanopyPartKind::Twig,origin.position,
                    Add(origin.position,Scale(d,.40f)),Add(origin.position,d),
                    std::min(origin.radius*.67f,.017f),.0025f,6u,2u,origin.parent,1.15f);
                const unsigned sprigs=form.juvenile?3u:bushy?6u:4u;
                for(unsigned m=0;m<sprigs;++m){
                    const auto stalk=twig.At(.22f+.70f*(float(m)+Variation(seed,id,key,100+m))/float(sprigs));
                    const float az=a+((m&1u)?1.f:-1.f)*Range(seed,id,key,110+m,.55f,1.45f);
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
    // A small asymmetric terminal crown prevents an exposed straight leader.
    const unsigned terminal=form.juvenile?4u:8u;
    for(unsigned i=0;i<terminal;++i){
        const auto at=trunk.At(.87f+.105f*float(i)/float(terminal));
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
    auto assembly=species<2u?MakeConifer(library,seed,species==1u,form):MakeBroadleaf(library,seed,form,bushy);
    assembly.species=species;assembly.variation=variation;assembly.seed=seed;
    assembly.rigidity=(young?.45f:veteran?1.35f:variation%GrowthForms.size()==1u?.60f:variation%GrowthForms.size()==2u?1.25f:1.f)*
        (.90f+.20f*Variation(seed,16));
    return assembly;
}

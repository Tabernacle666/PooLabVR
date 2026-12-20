// Included inside namespace OASIS, after the existing botanical cook helpers.
// ARB-5.2: independent species-local mesh products; no campus bake dependency.
namespace {
using UFamily=Understory::Family;
using ULeafShape=Understory::Leaf;
using UAccent=Understory::Accent;
XMFLOAT2 UColor(unsigned color){
    return {(float(color%4u)+.5f)/4.f,(float(color/4u)+.5f)/4.f};
}
void UFace(Triangles& g,XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c,unsigned color){
    if(Length(Cross(Sub(b,a),Sub(c,a)))<1.e-9f)return;
    const auto first=g.vertices.size();
    FloorTriangle(g,a,b,c);
    for(size_t i=first;i<g.vertices.size();++i)g.vertices[i].uv=UColor(color);
}
void UBlade(Triangles& g,XMFLOAT3 base,XMFLOAT3 tip,XMFLOAT3 side,float width,
            float fold,ULeafShape shape,unsigned color,bool photo=false,bool volumetric=true){
    const auto delta=Sub(tip,base);
    if(Length(delta)<1.e-5f||width<1.e-5f)return;
    const auto axis=Unit(delta);
    side=Transport(side,axis);
    auto up=Unit(Cross(side,axis));
    if(up.y<0.f)up=Scale(up,-1.f);
    const auto mid=Add(Lerp(base,tip,.48f),Scale(up,fold));
    const auto point=[&](float t,float w){return Add(Lerp(base,tip,t),Scale(side,width*w));};
    std::array<XMFLOAT3,12> outline{};
    size_t n=0;
    outline[n++]=base;
    if(shape==ULeafShape::Lobed){
        outline[n++]=point(.18f,-.8f);outline[n++]=point(.32f,-.48f);
        outline[n++]=point(.49f,-1.f);outline[n++]=point(.66f,-.43f);
        outline[n++]=point(.80f,-.63f);outline[n++]=tip;
        outline[n++]=point(.80f,.63f);outline[n++]=point(.66f,.43f);
        outline[n++]=point(.49f,1.f);outline[n++]=point(.32f,.48f);outline[n++]=point(.18f,.8f);
    }else if(shape==ULeafShape::Heart){
        outline[n++]=point(.10f,-.70f);outline[n++]=point(.28f,-1.f);
        outline[n++]=point(.60f,-.69f);outline[n++]=tip;
        outline[n++]=point(.60f,.69f);outline[n++]=point(.28f,1.f);outline[n++]=point(.10f,.70f);
    }else if(shape==ULeafShape::Oval){
        outline[n++]=point(.24f,-.72f);outline[n++]=point(.53f,-1.f);
        outline[n++]=point(.80f,-.58f);outline[n++]=tip;
        outline[n++]=point(.80f,.58f);outline[n++]=point(.53f,1.f);outline[n++]=point(.24f,.72f);
    }else if(shape==ULeafShape::Needle){
        outline[n++]=point(.38f,-1.f);outline[n++]=tip;outline[n++]=point(.38f,1.f);
    }else{
        outline[n++]=point(.32f,-.86f);outline[n++]=point(.58f,-1.f);
        outline[n++]=tip;outline[n++]=point(.58f,1.f);outline[n++]=point(.32f,.86f);
    }
    // Indexed leaf surface with a raised midrib; no alpha cards. The smooth
    // face normals interpolate across the physical folded silhouette.
    const auto first=uint32_t(g.vertices.size());
    const auto uv=UColor(color);
    const auto mapped=[&](XMFLOAT3 p){
        if(!photo)return uv;
        const auto offset=Sub(p,base);
        const float u=std::clamp(.5f+.5f*Dot(offset,side)/width,0.f,1.f);
        const float v=std::clamp(Dot(offset,axis)/Length(delta),0.f,1.f);
        return XMFLOAT2{(float(color%4u)+.08f+.84f*u)/4.f,
                        (float(color/4u)+.08f+.84f*v)/4.f};
    };
    if(volumetric){
        // Each leaf gets its own roll, twist and droop, as in the broadleaf
        // sprig. Preserve its botanical outline and original atlas coordinates.
        const uint32_t seed=uint32_t(std::abs(base.x)*8192.f)^
            uint32_t(std::abs(base.y)*16384.f)^uint32_t(std::abs(base.z)*32768.f)^
            (first+1u)*0x9e3779b9u;
        const float len=Length(delta),roll=(Variation(seed,81)-.5f)*1.25f;
        const float twist=(Variation(seed,82)-.5f)*.85f;
        const float droop=len*(.04f+.14f*Variation(seed,83));
        const float pitch=len*(Variation(seed,84)-.5f)*.25f;
        const float thickness=std::clamp(width*.12f,.0003f,.0025f);
        const auto frameUp=[&](float t){
            const float a=roll+twist*t;
            return Add(Scale(up,std::cos(a)),Scale(side,-std::sin(a)));
        };
        const auto pose=[&](XMFLOAT3 p,float depth){
            const auto offset=Sub(p,base);
            const float t=std::clamp(Dot(offset,axis)/len,0.f,1.f);
            const float a=roll+twist*t;
            const auto lateral=Add(Scale(side,std::cos(a)),Scale(up,std::sin(a)));
            const auto normal=frameUp(t);
            return Add(Add(Lerp(base,tip,t),{0,pitch*t-droop*t*t,0}),
                       Add(Scale(lateral,Dot(offset,side)),Scale(normal,Dot(offset,up)+depth)));
        };
        // Shared perimeter, distinct upper/lower midribs: a closed tapered
        // shell with real depth. No disconnected back face or alpha card.
        g.vertices.push_back({pose(mid,thickness*.5f),{},mapped(mid),{}});
        for(size_t i=0;i<n;++i)
            g.vertices.push_back({pose(outline[i],0.f),{},mapped(outline[i]),{}});
        const uint32_t lower=uint32_t(g.vertices.size());
        g.vertices.push_back({pose(mid,-thickness*.5f),{},mapped(mid),{}});
        const bool flip=Dot(Cross(Sub(g.vertices[first+1u].position,g.vertices[first].position),
                                  Sub(g.vertices[first+2u].position,g.vertices[first].position)),frameUp(.48f))<0.f;
        for(uint32_t i=0;i<uint32_t(n);++i){
            const uint32_t a=first+1u+i,b=first+1u+(i+1u)%uint32_t(n);
            if(flip){BotanicalVolumeFace(g,first,b,a);BotanicalVolumeFace(g,lower,a,b);}
            else{BotanicalVolumeFace(g,first,a,b);BotanicalVolumeFace(g,lower,b,a);}
        }
        for(uint32_t i=first;i<=lower;++i){
            const auto normal=g.vertices[i].normal;
            g.vertices[i].normal=Length(normal)>1.e-12f?Unit(normal):frameUp(.48f);
        }
        return;
    }
    g.vertices.push_back({mid,up,mapped(mid),{}});
    for(size_t i=0;i<n;++i){
        const auto edge=outline[i];
        const auto normal=Unit(Add(up,Scale(Unit(Sub(mid,edge)),.18f)));
        g.vertices.push_back({edge,normal,mapped(edge),{}});
    }
    const bool flip=Dot(Cross(Sub(outline[0],mid),Sub(outline[1],mid)),up)<0.f;
    for(uint32_t i=0;i<uint32_t(n);++i){
        const uint32_t a=first+1u+i,b=first+1u+(i+1u)%uint32_t(n);
        if(flip)g.indices.insert(g.indices.end(),{first,b,a});
        else g.indices.insert(g.indices.end(),{first,a,b});
    }
}
void UStem(Triangles& g,XMFLOAT3 a,XMFLOAT3 b,float r0,float r1,unsigned color=7u){
    const auto d=Sub(b,a);if(Length(d)<1.e-5f)return;
    const auto axis=Unit(d),side=Perpendicular(axis),other=Cross(axis,side);
    constexpr unsigned sides=4u;
    const auto first=uint32_t(g.vertices.size());
    const auto uv=UColor(color);
    for(unsigned end=0;end<2u;++end)for(unsigned i=0;i<sides;++i){
        const float angle=Tau*float(i)/float(sides);
        const auto n=Add(Scale(side,std::cos(angle)),Scale(other,std::sin(angle)));
        g.vertices.push_back({Add(end?b:a,Scale(n,end?r1:r0)),n,uv,{}});
    }
    for(unsigned i=0;i<sides;++i){
        const unsigned j=(i+1u)%sides;
        g.indices.insert(g.indices.end(),{first+i,first+j,first+sides+j,first+i,first+sides+j,first+sides+i});
    }
}
void ULeaf(Triangles& g,const Understory::Species& s,XMFLOAT3 base,XMFLOAT3 tip,
           XMFLOAT3 side,float width,unsigned shade,bool photo=false){
    if(s.leaf!=ULeafShape::Compound){
        // The creator excluded blueberry (both Vaccinium shrub species).
        const bool blueberry=s.family==UFamily::Shrub&&s.accent==UAccent::BlueFruit;
        UBlade(g,base,tip,side,width,width*.20f,s.leaf,shade,photo,!blueberry);return;
    }
    const auto axis=Unit(Sub(tip,base));side=Transport(side,axis);
    const float len=Length(Sub(tip,base));
    UStem(g,base,tip,.0025f,.001f,shade);
    for(unsigned k=0;k<2u;++k){
        const auto p=Lerp(base,tip,.25f+.27f*k);
        for(float sign:{-1.f,1.f}){
            const auto q=Add(Add(p,Scale(side,sign*len*(.40f-.09f*k))),Scale(axis,len*.23f));
            UBlade(g,p,q,axis,width*.75f,width*.12f,ULeafShape::Oval,shade,photo);
        }
    }
    UBlade(g,Lerp(base,tip,.68f),tip,side,width*.70f,width*.12f,ULeafShape::Oval,shade,photo);
}
unsigned UAccentColor(UAccent a){
    switch(a){
    case UAccent::Yellow:return 8;case UAccent::White:return 9;
    case UAccent::Pink:return 10;case UAccent::RedFruit:return 11;
    case UAccent::BlueFruit:return 12;case UAccent::Purple:return 13;
    case UAccent::Orange:return 14;case UAccent::Copper:case UAccent::Seed:return 15;
    default:return 7;
    }
}
void UBerry(Triangles& g,XMFLOAT3 p,float r,unsigned color){
    const XMFLOAT3 top=Add(p,{0,r,0}),bottom=Add(p,{0,-r,0});
    for(unsigned i=0;i<6u;++i){
        const float a=Tau*i/6.f,b=Tau*(i+1u)/6.f;
        const auto q=Add(p,{r*std::cos(a),0,r*std::sin(a)});
        const auto w=Add(p,{r*std::cos(b),0,r*std::sin(b)});
        UFace(g,top,w,q,color);UFace(g,bottom,q,w,color);
    }
}
void UFlower(Triangles& g,XMFLOAT3 p,float r,unsigned shade){
    for(unsigned i=0;i<5u;++i){
        const float a=Tau*i/5.f;
        const XMFLOAT3 radial{std::cos(a),0,std::sin(a)},side{-radial.z,0,radial.x};
        const auto tip=Add(Add(p,Scale(radial,r)),{0,r*.22f,0});
        UBlade(g,p,tip,side,r*.40f,r*.12f,ULeafShape::Oval,shade);
    }
    UBerry(g,Add(p,{0,r*.12f,0}),r*.18f,8);
}
void UBlossom(Triangles& g,const Understory::Species& s,XMFLOAT3 p,float h,uint32_t seed){
    if(s.accent==UAccent::None)return;
    const auto color=UAccentColor(s.accent);
    if(s.accent==UAccent::RedFruit||s.accent==UAccent::BlueFruit){
        for(unsigned k=0;k<3u;++k){
            const float a=Tau*(float(k)/3.f+Variation(seed,k)*.1f);
            const auto q=Add(p,{.018f*std::cos(a),-.018f-.012f*k,.018f*std::sin(a)});
            UStem(g,p,q,.0015f,.001f);UBerry(g,q,s.accent==UAccent::BlueFruit?.007f:.012f,color);
        }
    }else if(s.accent==UAccent::Seed||s.accent==UAccent::Copper){
        const float l=h*(s.accent==UAccent::Copper?.21f:.13f);
        for(unsigned k=0;k<7u;++k){
            const float a=2.399963f*k;
            const auto q=Add(p,{0,l*k/7.f,0});
            UBlade(g,q,Add(q,{.024f*std::cos(a),.035f,.024f*std::sin(a)}),
                {-std::sin(a),0,std::cos(a)},.009f,.002f,ULeafShape::Lance,color);
        }
    }else{
        const float radius=s.accent==UAccent::White?.014f:s.accent==UAccent::Yellow?.017f:.027f;
        const unsigned flowers=s.accent==UAccent::Orange?1u:3u;
        for(unsigned k=0;k<flowers;++k){
            const float a=Tau*k/float(flowers);
            const auto q=Add(p,{.033f*std::cos(a),.014f*k,.033f*std::sin(a)});
            UStem(g,p,q,.002f,.001f);UFlower(g,q,radius,color);
        }
    }
}
void UWoodPlant(Triangles& g,const Understory::Species& s,XMFLOAT3 root,float h,uint32_t seed,bool sapling){
    const unsigned branches=s.branches+(sapling?1u:3u)+unsigned(Variation(seed,102)*3.f);
    const float spread=h*s.spread*.78f;
    const float rotation=Tau*Variation(seed,99);
    const bool cane=s.accent==UAccent::RedFruit;
    const auto center=Add(root,{(Variation(seed,91)-.5f)*h*.09f,h*.36f,0});
    const auto top=Add(center,{(Variation(seed,92)-.5f)*h*.12f,h*.52f,(Variation(seed,93)-.5f)*h*.11f});
    if(sapling){
        UStem(g,root,center,h*.026f,h*.018f);UStem(g,center,top,h*.018f,h*.004f);
    }
    for(unsigned b=0;b<branches;++b){
        const float a=rotation+2.399963f*b+.35f*Variation(seed,b,1);
        const XMFLOAT3 radial{std::cos(a),0,std::sin(a)},side{-radial.z,0,radial.x};
        const float bh=h*(.45f+.48f*Variation(seed,b,2));
        const auto start=sapling?Lerp(center,top,.08f+.70f*float(b)/float(branches)):root;
        const auto bend=sapling?Add(start,Add(Scale(radial,spread*.40f),{0,h*.055f,0})):
            Add(root,Add(Scale(radial,spread*.43f),{0,bh*.47f,0}));
        const auto end=sapling?Add(bend,Add(Scale(radial,spread*.47f),{0,h*.08f,0})):
            Add(root,Add(Scale(radial,spread*(.70f+.30f*Variation(seed,b,3))),{0,bh*(cane?.83f:1.f),0}));
        UStem(g,start,bend,h*.013f,h*.007f);UStem(g,bend,end,h*.007f,h*.002f);
        for(unsigned k=0;k<s.leafPairs;++k){
            const float t=.27f+.68f*(k+.5f)/float(s.leafPairs);
            const auto p=t<.5f?Lerp(start,bend,t*2.f):Lerp(bend,end,(t-.5f)*2.f);
            const float leafLength=s.leafLength*(.87f+.40f*Variation(seed,b,k));
            for(float sign:{-1.f,1.f}){
                if(cane&&((k%2u==0u)!=(sign>0)))continue;
                const auto q=Add(Add(p,Scale(side,sign*leafLength*.72f)),
                    Add(Scale(radial,leafLength*.58f),{0,leafLength*.19f,0}));
                ULeaf(g,s,p,q,radial,s.leafWidth*(1.04f+.28f*Variation(seed,k,b,8)),s.green);
                if(!sapling&&k>0u&&Variation(seed,b,k,31)>.28f){
                    const auto twig=Add(p,Add(Scale(radial,leafLength*.36f),Scale(side,sign*leafLength*.33f)));
                    UStem(g,p,twig,.002f,.001f);
                    const auto leafTip=Add(twig,Add(Scale(radial,leafLength*.44f),{0,leafLength*.45f,0}));
                    ULeaf(g,s,twig,leafTip,side,s.leafWidth*.82f,s.green);
                }
            }
        }
        if(!sapling&&Variation(seed,b,19)>.42f)UBlossom(g,s,end,h,seed^b);
    }
    if(sapling)ULeaf(g,s,top,Add(top,{.035f,.04f,0}),{0,0,1},s.leafWidth*.75f,s.green);
}
void UFern(Triangles& g,const Understory::Species& s,XMFLOAT3 root,float h,uint32_t seed){
    const float spread=h*s.spread*.88f;
    const unsigned fronds=s.branches+2u+unsigned(Variation(seed,65)*3.f);
    for(unsigned b=0;b<fronds;++b){
        const float a=Tau*(float(b)/fronds+.10f*Variation(seed,b,2));
        const XMFLOAT3 radial{std::cos(a),0,std::sin(a)},side{-radial.z,0,radial.x};
        const float height=h*(.73f+.23f*Variation(seed,b,3));
        const bool vase=s.branches>=8u;
        const auto frond=[&](float t){
            return Add(Add(root,Scale(radial,spread*(vase?t*t:t))),
                {0,height*(vase?(.96f*t+.12f*std::sin(Pi*t)):(.87f*std::sin(Pi*.78f*t)+.15f*t)),0});
        };
        auto prev=root;
        for(unsigned k=0;k<s.leafPairs;++k){
            const float t=.12f+.82f*float(k)/float(s.leafPairs);
            const auto p=frond(t);
            UStem(g,prev,p,.003f*(1.f-t)+.001f,.002f*(1.f-t)+.0007f,s.green);
            prev=p;
            const float reach=s.leafLength*(.78f+.40f*h)*std::pow(std::sin(Pi*t),.65f);
            for(float sign:{-1.f,1.f}){
                const auto q=Add(Add(p,Scale(side,sign*reach)),Add(Scale(radial,reach*.36f),{0,-reach*.13f,0}));
                const auto shape=s.leaf==ULeafShape::Compound?ULeafShape::Lobed:ULeafShape::Lance;
                const float width=std::max(.008f,s.leafWidth*1.38f*std::sin(Pi*t));
                if(s.leaf==ULeafShape::Compound){
                    // A real bipinnate pinna: secondary leaflets follow a curved axis.
                    UStem(g,p,q,.0018f,.0007f,s.green);
                    for(unsigned n=0;n<3u;++n){
                        const float f=.18f+.24f*n;
                        const auto at=Lerp(p,q,f);
                        const float w=width*(1.f-.18f*n);
                        for(float d:{-1.f,1.f}){
                            const auto tip=Add(Add(at,Scale(radial,d*w)),Scale(Unit(Sub(q,p)),w*.65f));
                            UBlade(g,at,tip,side,w*.41f,w*.10f,ULeafShape::Lance,s.green);
                        }
                    }
                    UBlade(g,Lerp(p,q,.76f),q,radial,width*.45f,width*.08f,ULeafShape::Lance,s.green);
                }else UBlade(g,p,q,radial,width,.007f,shape,s.green);
            }
        }
        const auto end=frond(1.f);
        UStem(g,prev,end,.002f,.0008f,s.green);
        UBlade(g,prev,end,side,.012f,.003f,ULeafShape::Lance,s.green);
    }
    if(s.accent==UAccent::Copper){
        const auto p=Add(root,{.02f,h*.72f,0});
        UStem(g,root,p,.008f,.004f);UBlossom(g,s,p,h,seed);
    }
}
void UHerb(Triangles& g,const Understory::Species& s,XMFLOAT3 root,float h,uint32_t seed){
    for(unsigned b=0;b<s.branches;++b){
        const float a=Tau*(float(b)/float(s.branches)+Variation(seed,b,2)*.19f);
        const XMFLOAT3 radial{std::cos(a),0,std::sin(a)},side{-radial.z,0,radial.x};
        const float bh=h*(.72f+.25f*Variation(seed,b,3));
        const float spread=bh*s.spread*.48f;
        const auto stem=[&](float t){
            const float arc=s.name[0]=='P'?std::sin(t*Pi*.65f):t*t;
            return Add(root,Add(Scale(radial,spread*arc),{0,bh*t,0}));
        };
        auto prev=root;
        for(unsigned k=0;k<s.leafPairs;++k){
            const float t=.16f+.68f*(k+.5f)/float(s.leafPairs);
            const auto p=stem(t);
            UStem(g,prev,p,.005f*(1.f-t)+.002f,.003f*(1.f-t)+.001f);
            prev=p;
            const float len=s.leafLength*(.95f+.35f*Variation(seed,b,k))*(1.f-.22f*t);
            const float sign=(k&1u)?-1.f:1.f;
            const auto q=Add(Add(p,Scale(side,sign*len*.70f)),Add(Scale(radial,len*.65f),{0,len*.22f,0}));
            ULeaf(g,s,p,q,radial,s.leafWidth*(1.18f-.18f*t),s.green);
            if(s.name[0]=='P'&&k%2u==0u&&Variation(seed,b,k,21)>.35f)
                UBlossom(g,s,Add(p,{0,-.026f,0}),h,seed^k);
        }
        const auto end=stem(1.f);UStem(g,prev,end,.002f,.001f);
        if(Variation(seed,b,19)>.22f)UBlossom(g,s,end,h,seed^b);
    }
}
void UGrass(Triangles& g,const Understory::Species& s,XMFLOAT3 root,float h,uint32_t seed){
    const unsigned blades=s.branches+7u;
    for(unsigned b=0;b<blades;++b){
        const float a=Tau*(float(b)/blades+Variation(seed,b)*.10f);
        const XMFLOAT3 radial{std::cos(a),0,std::sin(a)},side{-radial.z,0,radial.x};
        const float bh=h*(.58f+.29f*Variation(seed,b,2));
        const float spread=h*s.spread*(.27f+.27f*Variation(seed,b,3));
        const auto p=Add(root,Add(Scale(radial,spread*.25f),{0,bh*.64f,0}));
        const auto q=Add(root,Add(Scale(radial,spread),{0,bh*.72f,0}));
        const float width=s.leafWidth*BotanicalGrassWidth(seed,b);
        const float twist=(Variation(seed,b,89)-.5f)*.9f;
        const auto axis=Unit(Sub(q,root));
        const auto twisted=Add(Scale(side,std::cos(twist)),Scale(Cross(axis,side),std::sin(twist)));
        BotanicalGrassVolume(g,root,p,q,side,twisted,width,width*.85f,
                              std::min(.0025f,width*.40f),UColor(s.green));
        if(b%3u==0u){
            const auto end=Add(p,{.04f,h*.22f,0});
            UStem(g,p,end,.003f,.001f);UBlossom(g,s,end,h,seed^b);
        }
    }
}
void UConifer(Triangles& g,const Understory::Species& s,XMFLOAT3 root,float h,uint32_t seed){
    const bool spruce=s.name[0]=='P';
    const auto bend=Add(root,{(Variation(seed,8)-.5f)*h*.06f,h*.54f,0});
    const auto top=Add(bend,{.015f,h*.46f,0});
    UStem(g,root,bend,h*.017f,h*.010f);UStem(g,bend,top,h*.010f,.001f);
    for(unsigned tier=0;tier<s.leafPairs;++tier){
        const float t=.16f+.75f*float(tier)/float(s.leafPairs);
        const auto base=t<.54f?Lerp(root,bend,t/.54f):Lerp(bend,top,(t-.54f)/.46f);
        for(unsigned b=0;b<s.branches;++b){
            const float a=Tau*b/float(s.branches)+tier*1.6f+.25f*Variation(seed,b,tier);
            const XMFLOAT3 radial{std::cos(a),0,std::sin(a)},side{-radial.z,0,radial.x};
            const float length=h*s.spread*.58f*(1.f-t)*(.75f+.24f*Variation(seed,tier,b));
            const auto tip=Add(Add(base,Scale(radial,length)),{0,spruce?-.025f:.025f,0});
            UStem(g,base,tip,.005f*(1.f-t)+.001f,.001f);
            for(unsigned k=0;k<5u;++k){
                const auto p=Lerp(base,tip,.22f+.16f*k);
                for(float sign:{-1.f,1.f}){
                    const float len=s.leafLength*(.60f+.36f*Variation(seed,b,k,tier));
                    const auto q=Add(Add(p,Scale(side,sign*len)),Add(Scale(radial,len*.45f),{0,spruce?len*.36f:len*.13f,0}));
                    UBlade(g,p,q,radial,s.leafWidth,.001f,ULeafShape::Needle,s.green);
                }
            }
        }
    }
}
Triangles UMakePatch(unsigned model,bool singlePlant){
    const unsigned species=model/Understory::Variants,variant=model%Understory::Variants;
    const auto& s=Understory::SpeciesList[species];
    const uint32_t seed=0x55355242u^(model+1u)*0x9e3779b9u;
    Triangles g;
    const auto count=singlePlant?1u:Understory::Individuals(species);
    constexpr std::array<float,Understory::Variants> maturity{.10f,.24f,.38f,.52f,.65f,.77f,.88f,.98f};
    for(unsigned i=0;i<count;++i){
        const uint32_t individual=seed^(i+1u)*0x85ebca6bu;
        const float angle=2.399963f*float(i)+.65f*Variation(individual,3);
        const float radius=.74f*std::sqrt((float(i)+.5f)/float(count))*(.84f+.22f*Variation(individual,4));
        const XMFLOAT3 root=singlePlant?XMFLOAT3{0.f,0.f,0.f}:XMFLOAT3{radius*std::cos(angle),0.f,radius*std::sin(angle)};
        const float h=std::lerp(s.minHeight,s.maxHeight,std::clamp(maturity[variant]+(Variation(individual,5)-.5f)*.38f,0.f,1.f));
        auto shape=s;
        shape.spread*=.72f+.56f*Variation(individual,117);
        shape.leafLength*=.70f+.60f*Variation(individual,118);
        shape.leafWidth*=.70f+.60f*Variation(individual,119);
        const auto begin=g.vertices.size();
        switch(s.family){
        case UFamily::Shrub: UWoodPlant(g,shape,root,h,individual,false);break;
        case UFamily::Fern: UFern(g,shape,root,h,individual);break;
        case UFamily::Herb: UHerb(g,shape,root,h,individual);break;
        case UFamily::Grass: UGrass(g,shape,root,h,individual);break;
        case UFamily::Sapling:
            if(s.leaf==ULeafShape::Needle)UConifer(g,shape,root,h,individual);
            else UWoodPlant(g,shape,root,h,individual,true);
            break;
        }
        float highest=0.f;
        for(size_t k=begin;k<g.vertices.size();++k)highest=std::max(highest,g.vertices[k].position.y);
        const float vertical=h/std::max(.01f,highest);
        for(size_t k=begin;k<g.vertices.size();++k){
            auto& v=g.vertices[k];
            v.position.y*=vertical;
            v.normal=Unit({v.normal.x,v.normal.y/vertical,v.normal.z});
        }
    }
    return g;
}
TextureData UPalette(){
    constexpr unsigned N=64;
    constexpr std::array<XMFLOAT3,16> colors{{
        {.13f,.34f,.071f},{.22f,.43f,.095f},{.085f,.25f,.053f},{.11f,.30f,.10f},
        {.25f,.40f,.083f},{.15f,.36f,.13f},{.31f,.43f,.11f},{.13f,.081f,.037f},
        {.78f,.52f,.028f},{.82f,.80f,.65f},{.57f,.11f,.30f},{.57f,.035f,.022f},
        {.055f,.095f,.27f},{.30f,.13f,.50f},{.81f,.25f,.037f},{.36f,.21f,.072f}
    }};
    TextureData t{};t.width=N;t.height=N;t.mips=1u;t.offsets.push_back(0);
    t.format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    t.bytes.resize(N*N*4u);
    const auto byte=[](float c){
        const float s=c<=.0031308f?12.92f*c:1.055f*std::pow(c,1.f/2.4f)-.055f;
        return std::byte(uint8_t(std::clamp(s,0.f,1.f)*255.f+.5f));
    };
    for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x){
        const auto c=colors[(y/(N/4u))*4u+x/(N/4u)];
        const size_t at=(size_t(y)*N+x)*4u;
        t.bytes[at]=byte(c.x);t.bytes[at+1]=byte(c.y);t.bytes[at+2]=byte(c.z);t.bytes[at+3]=std::byte{255};
    }
    return t;
}
}
std::array<WorldObject,Understory::ModelCount> BuildUnderstorySources(SceneData& scene,
        const std::array<bool,Understory::ModelCount>& used,bool singlePlant){
    std::array<WorldObject,Understory::ModelCount> result{};
    BotanicalBake::Stats stats,atlasStats;
    const auto start=GetTickCount64();
    const auto paletteKey=BotanicalBake::Key(L"botanical-understory-atlases","palette-v2");
    TextureData palette;
    if(!BotanicalBake::Load(paletteKey,palette,atlasStats,[](const auto& t){
        return BotanicalBake::Valid(t)&&t.width==64u&&t.height==64u&&t.mips==1u;
    })){
        palette=UPalette();BotanicalBake::Save(paletteKey,palette,atlasStats);
    }
    const auto map=uint32_t(scene.textures.size());scene.textures.push_back(std::move(palette));
    SamplerData sample{};sample.wrapS=sample.wrapT=33071u;
    const auto sampler=uint32_t(scene.samplers.size());scene.samplers.push_back(sample);
    std::array<uint32_t,3> materials{Invalid,Invalid,Invalid};
    uint64_t triangles=0;
    size_t forms=0;
    for(unsigned model=0;model<result.size();++model){
        if(!used[model])continue;
        const auto species=model/Understory::Variants;
        const auto& definition=Understory::SpeciesList[species];
        const auto kind=definition.leaf==ULeafShape::Needle?2u:definition.family==UFamily::Grass?1u:0u;
        if(materials[kind]==Invalid){
            constexpr std::array<const char*,3> names{"Understory broadleaf","Understory grass","Understory conifer"};
            constexpr std::array<const char*,3> ids{"plant.leaf_living","plant.grass","plant.needle_living"};
            const auto material=AppendMaterial(scene,names[kind],ids[kind],{1,1,1},.84f);
            auto& m=scene.materials[material];m.doubleSided=1u;m.albedo=map;m.samplers[0]=sampler;
            materials[kind]=material;
        }
        const auto key=BotanicalBake::Key(L"botanical-understory-geometry",
            std::string(definition.family==UFamily::Shrub&&definition.accent==UAccent::BlueFruit?
                (singlePlant?"understory-single-v1/":"understory-v3/"):
                (singlePlant?"understory-single-volume-v2/":"understory-volume-v4/"))+definition.name+"/"+std::to_string(model%Understory::Variants)+"/"+std::to_string(BotanicalBake::MeshRevision)+"/"+
            std::to_string(sizeof(Vertex))+"/"+std::to_string(sizeof(MeshRange))+"/"+std::to_string(sizeof(Meshlet)));
        MeshData mesh;bool hit=false;
        if(!key.empty()){
            DiskBake::Reader io(key);
            hit=BotanicalBake::MeshFields(io,mesh)&&io.Finish()&&mesh.ranges.size()==1u&&
                !mesh.vertices.empty()&&!mesh.indices.empty()&&!mesh.meshlets.empty()&&
                mesh.ranges.front().vertexCount==mesh.vertices.size()&&mesh.ranges.front().indexCount==mesh.indices.size();
        }
        if(hit){++stats.hits;stats.readBytes+=BotanicalBake::Size(key);}
        else{
            ++stats.misses;mesh=CookMesh(UMakePatch(model,singlePlant));
            if(!key.empty()){
                DiskBake::Writer io(key);
                if(BotanicalBake::MeshFields(io,mesh)&&io.Finish()){++stats.writes;stats.writtenBytes+=BotanicalBake::Size(key);}
            }
        }
        triangles+=mesh.indices.size()/3u;
        auto object=AppendGeometry(scene,mesh,materials[kind]);
        const auto& bounds=scene.meshes.ranges[object.mesh].bounds;
        object.boundRadius=Length({bounds.x,bounds.y,bounds.z})+bounds.w;
        result[model]=object;++forms;
        MarkDiagnosticStartupProgress();
    }
    scene.meshes.skin.resize(scene.meshes.vertices.size());
    if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3u,Invalid);
    char line[512];std::snprintf(line,sizeof(line),
        "arb5_3_assets forms=%zu unique_triangles=%llu mesh_hits=%llu mesh_writes=%llu atlas_hits=%llu atlas_writes=%llu read_bytes=%llu written_bytes=%llu total_ms=%llu\r\n",
        forms,(unsigned long long)triangles,(unsigned long long)stats.hits,(unsigned long long)stats.writes,
        (unsigned long long)atlasStats.hits,(unsigned long long)atlasStats.writes,
        (unsigned long long)(stats.readBytes+atlasStats.readBytes),(unsigned long long)(stats.writtenBytes+atlasStats.writtenBytes),
        (unsigned long long)(GetTickCount64()-start));
    DiagnosticLine(line);
    return result;
}

 
// Continental beta: complete 3D rosettes and fruit-bearing shrubs.
// Same mesh cook and geometric primitives as the authored understory.
namespace {
unsigned ContinentalGreen(uint32_t seed,unsigned a,unsigned b){
    const float r=Variation(seed,a,b,713);
    return r<.20f?0u:r<.60f?1u:r<.90f?2u:3u;
}
TextureData ContinentalPalette(unsigned kind){
    constexpr uint32_t greens[6][4]{
        {0x324d24,0x4d6930,0x68823d,0x92a65b},
        {0x233b22,0x38572c,0x53743a,0x78934d},
        {0x263a26,0x3b5231,0x536b3d,0x71854c},
        {0x30452a,0x4a6335,0x688446,0x8c9e5c},
        {0x30483b,0x486447,0x658059,0x819b69},
        {0x35452a,0x526936,0x708443,0x94a75d}};
    std::array<uint32_t,16> c{greens[kind][0],greens[kind][1],greens[kind][2],greens[kind][3],
        greens[kind][1],greens[kind][2],greens[kind][0],0x71533a,
        0xc6a54c,0xc7c3a9,0x92434b,kind==5u?0x9f252bu:0xa02c3eu,
        0x424c79,0x6a7694,0xbb5356,0x865c38};
    constexpr unsigned N=512u,cell=N/4u;
    const auto& scan=ForestLeafScan();
    TextureData t{};t.width=t.height=N;t.format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    const auto byte=[](float value){
        value=std::clamp(value,0.f,1.f);
        const float s=value<=.0031308f?12.92f*value:1.055f*std::pow(value,1.f/2.4f)-.055f;
        return uint8_t(std::clamp(s,0.f,1.f)*255.f+.5f);
    };
    std::vector<uint8_t> pixels(size_t(N)*N*4u);
    for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x){
        const unsigned swatch=(y/cell)*4u+x/cell;
        const uint32_t rgb=c[swatch];const size_t at=(size_t(y)*N+x)*4u;
        const auto detail=swatch<7u?scan.Detail(float(x%cell)/float(cell-1u),float(y%cell)/float(cell-1u)):XMFLOAT3{1,1,1};
        pixels[at]=byte(LeafScan::Linear(float((rgb>>16)&255u)/255.f)*detail.x);
        pixels[at+1]=byte(LeafScan::Linear(float((rgb>>8)&255u)/255.f)*detail.y);
        pixels[at+2]=byte(LeafScan::Linear(float(rgb&255u)/255.f)*detail.z);
        pixels[at+3]=255u;
    }
    for(unsigned size=N;;size/=2u){
        t.offsets.push_back(t.bytes.size());++t.mips;
        const auto* bytes=reinterpret_cast<const std::byte*>(pixels.data());
        t.bytes.insert(t.bytes.end(),bytes,bytes+pixels.size());
        if(size==1u)break;
        const unsigned next=size/2u;
        std::vector<uint8_t> mip(size_t(next)*next*4u);
        for(unsigned y=0;y<next;++y)for(unsigned x=0;x<next;++x){
            const size_t at=(size_t(y)*next+x)*4u;
            for(unsigned channel=0;channel<3u;++channel){
                float sum=0.f;
                for(unsigned j=0;j<2u;++j)for(unsigned i=0;i<2u;++i)
                    sum+=LeafScan::Linear(float(pixels[(size_t(y*2u+j)*size+x*2u+i)*4u+channel])/255.f);
                mip[at+channel]=byte(sum*.25f);
            }
            mip[at+3]=255u;
        }
        pixels=std::move(mip);
    }
    return t;
}
void ContinentalFern(Triangles& g,unsigned form,XMFLOAT3 root,uint32_t seed){
    constexpr float low[]{.70f,.60f,.30f},high[]{1.20f,1.00f,.60f};
    constexpr float wideLo[]{.60f,.90f,.50f},wideHi[]{1.10f,1.50f,.90f};
    constexpr unsigned nMin[]{10,12,8},nSpan[]{5,7,5},pairs[]{16,14,12};
    const float h=std::lerp(low[form],high[form],Variation(seed,1));
    const float spread=.5f*std::lerp(wideLo[form],wideHi[form],Variation(seed,2));
    const unsigned count=nMin[form]+unsigned(Variation(seed,3)*float(nSpan[form]-1u));
    const float spin=Tau*Variation(seed,4);
    for(unsigned b=0;b<count;++b){
        const float a=spin+Tau*float(b)/float(count)+.20f*(Variation(seed,b,5)-.5f);
        const XMFLOAT3 radial{std::cos(a),0,std::sin(a)},side{-radial.z,0,radial.x};
        const float fh=h*(.70f+.30f*Variation(seed,b,6)),reach=spread*(.55f+.45f*Variation(seed,b,7));
        const auto curve=[&](float t){
            const float y=form==0u?fh*(1.32f*t-.36f*t*t):
                fh*std::sin(Pi*(form==1u?.81f:.73f)*t);
            return Add(root,Add(Scale(radial,reach*std::pow(t,form==0u?1.55f:1.05f)),{0,y,0}));
        };
        auto prev=root;
        for(unsigned k=0;k<pairs[form];++k){
            const float t=.10f+.83f*float(k+1u)/float(pairs[form]+1u);
            const auto p=curve(t);const unsigned shade=ContinentalGreen(seed,b,k);
            UStem(g,prev,p,.0035f*(1.f-t)+.0008f,.0025f*(1.f-t)+.0007f,shade);prev=p;
            const float taper=std::pow(std::sin(Pi*t),.78f);
            const float length=(form==0u?.15f:form==1u?.19f:.12f)*taper*(.85f+.30f*Variation(seed,b,k,8));
            for(float sign:{-1.f,1.f}){
                const auto q=Add(p,Add(Scale(side,sign*length),Add(Scale(radial,length*.24f),{0,-length*.16f,0})));
                if(form==1u){
                    UStem(g,p,q,.0014f,.0005f,shade);
                    for(unsigned j=0;j<2u;++j){
                        const auto at=Lerp(p,q,.24f+.30f*j);const float l=length*(.32f-.08f*j);
                        for(float d:{-1.f,1.f}){
                            const auto tip=Add(at,Add(Scale(radial,d*l),Scale(Unit(Sub(q,p)),l*.32f)));
                            UBlade(g,at,tip,side,l*.24f,l*.10f,ULeafShape::Lance,shade,true);
                        }
                    }
                    UBlade(g,Lerp(p,q,.66f),q,radial,length*.11f,length*.025f,ULeafShape::Lance,shade,true);
                }else UBlade(g,p,q,radial,length*(form==0u?.19f:.24f),length*.06f,ULeafShape::Lance,shade,true);
            }
        }
        const auto tip=curve(1.f);UStem(g,prev,tip,.0015f,.0005f,1u);
        UBlade(g,prev,tip,side,.010f,.003f,ULeafShape::Lance,2u,true);
    }
}
void ContinentalRoundBerry(Triangles& g,XMFLOAT3 p,float r,unsigned shade){
    constexpr unsigned segments=8,rings=4;
    const auto point=[&](unsigned ring,unsigned j){
        const float a=Tau*float(j%segments)/float(segments),b=Pi*float(ring)/float(rings);
        return Add(p,{r*std::sin(b)*std::cos(a),r*std::cos(b),r*std::sin(b)*std::sin(a)});
    };
    for(unsigned k=0;k<rings;++k)for(unsigned j=0;j<segments;++j){
        const auto a=point(k,j),b=point(k,j+1u),c=point(k+1u,j),d=point(k+1u,j+1u);
        UFace(g,a,c,b,shade);UFace(g,b,c,d,shade);
    }
}
void ContinentalShrub(Triangles& g,Triangles& berries,unsigned form,uint32_t seed){
    const auto& s=Understory::SpeciesList[form==0u?3u:form==1u?1u:4u];
    constexpr float heights[]{1.20f,.45f,1.10f},widths[]{1.05f,.80f,1.15f};
    constexpr unsigned branches[]{11,19,11},twigs[]{3,4,4},pairs[]{4,5,5};
    const float h=heights[form],spread=widths[form]*.5f;
    for(unsigned b=0;b<branches[form];++b){
        const float a=2.399963f*b+.35f*Variation(seed,b,1);
        const XMFLOAT3 radial{std::cos(a),0,std::sin(a)},side{-radial.z,0,radial.x};
        const XMFLOAT3 root{.035f*radial.x,0,.035f*radial.z};
        const float bh=h*(.70f+.30f*Variation(seed,b,2));
        const auto bend=Add(root,Add(Scale(radial,spread*.30f),{0,bh*.48f,0}));
        const auto end=Add(root,Add(Scale(radial,spread*(.55f+.35f*Variation(seed,b,3))),{0,bh,0}));
        UStem(g,root,bend,h*.012f,h*.006f);UStem(g,bend,end,h*.006f,h*.0018f);
        for(unsigned j=0;j<twigs[form];++j){
            const float t=.20f+.73f*float(j+1u)/float(twigs[form]+1u);
            const auto start=t<.5f?Lerp(root,bend,t*2.f):Lerp(bend,end,(t-.5f)*2.f);
            const float sign=j%2u?1.f:-1.f;
            const auto out=Add(start,Add(Scale(side,sign*spread*.34f),Add(Scale(radial,spread*.24f),{0,h*.09f,0})));
            UStem(g,start,out,h*.003f,h*.001f);
            for(unsigned k=0;k<pairs[form];++k){
                const auto at=Lerp(start,out,.15f+.82f*float(k+1u)/float(pairs[form]+1u));
                const float leaf=s.leafLength*(.82f+.35f*Variation(seed,b,j,k));
                for(float d:{-1.f,1.f}){
                    const auto tip=Add(at,Add(Scale(radial,d*leaf*.74f),Add(Scale(side,sign*leaf*.38f),{0,leaf*.22f,0})));
                    ULeaf(g,s,at,tip,side,s.leafWidth*(.88f+.18f*Variation(seed,j,k)),ContinentalGreen(seed,b*8u+j,k),true);
                }
            }
            if((b+j)%3u==0u){
                const unsigned cluster=form==2u?7u:3u;
                for(unsigned k=0;k<cluster;++k){
                    const float ang=2.399963f*k;
                    const auto p=Add(out,{.012f*std::cos(ang),-.018f-(form==2u?.012f*k:.006f*k),.012f*std::sin(ang)});
                    UStem(g,out,p,.0012f,.0006f);
                    if(form==0u){
                        for(unsigned d=0;d<10u;++d){
                            const float y=1.f-2.f*(float(d)+.5f)/10.f,az=2.399963f*d,rr=std::sqrt(std::max(0.f,1.f-y*y));
                            UBerry(berries,Add(p,{.009f*rr*std::cos(az),.012f*y,.009f*rr*std::sin(az)}),.0045f,d%4u?11u:14u);
                        }
                    }else{
                        const float r=form==1u?.0065f:.0055f;
                        ContinentalRoundBerry(berries,p,r,form==1u?12u:11u);
                        if(form==1u)UBerry(berries,Add(p,{0,r*.88f,0}),r*.24f,13u);
                    }
                }
            }
        }
    }
}
}
std::array<WorldObject,6> BuildContinentalUnderstorySources(SceneData& scene,unsigned fernCount){
    if(fernCount<16u||fernCount>64u)Fail("Continental fern stand count");
    std::array<WorldObject,6> result{};
    scene.forestUnderstory.clear();scene.forestUnderstory.reserve(result.size()+1u);
    for(unsigned kind=0;kind<result.size();++kind){
        const auto map=uint32_t(scene.textures.size());scene.textures.push_back(ContinentalPalette(kind));
        SamplerData sample{};sample.wrapS=sample.wrapT=33071u;
        const auto sampler=uint32_t(scene.samplers.size());scene.samplers.push_back(sample);
        const auto material=AppendMaterial(scene,"Continental understory","plant.leaf_living",{1,1,1},.84f);
        scene.materials[material].doubleSided=1u;scene.materials[material].albedo=map;scene.materials[material].samplers[0]=sampler;
        Triangles plant,berries;
        if(kind<3u){
            // Irregular stands, no internal lattice.
            for(unsigned i=0;i<fernCount;++i){
                const uint32_t seed=0x4645524eu^(kind+1u)*0x9e3779b9u^(i+1u)*0x85ebca6bu;
                const uint32_t cluster=0x46524e53u^(kind+1u)*0x9e3779b9u^(i%5u+1u)*0x85ebca6bu;
                const float angle=Tau*Variation(seed,10),r=2.7f*std::sqrt(Variation(seed,11));
                const XMFLOAT3 root{(Variation(cluster,1)-.5f)*5.f+r*std::cos(angle),0,
                    (Variation(cluster,2)-.5f)*5.f+r*std::sin(angle)};
                const auto first=plant.vertices.size();
                ContinentalFern(plant,kind,root,seed);
                // Keep the colony roots and scale the individual plant, not its spacing.
                for(size_t v=first;v<plant.vertices.size();++v){
                    auto& a=plant.vertices[v];
                    a.position={root.x+2.f*(a.position.x-root.x),1.2f*a.position.y,
                                root.z+2.f*(a.position.z-root.z)};
                    a.normal=Unit({a.normal.x*.5f,a.normal.y/1.2f,a.normal.z*.5f});
                }
            }
        }else{
            ContinentalShrub(plant,berries,kind-3u,0x46525549u^(kind+1u)*0x9e3779b9u);
            if(EarthFreeRoam()&&kind==5u){
                // Raise the entire fruiting crown with its original berry attachments.
                for(auto* g:{&plant,&berries})for(auto& v:g->vertices)v.position.y+=.63f;
                UStem(plant,{0,-.055f,0},{.026f,.31f,-.016f},.074f,.054f);
                UStem(plant,{.026f,.31f,-.016f},{0,.66f,0},.054f,.045f);
                for(unsigned i=0;i<6u;++i){
                    const float a=Tau*i/6.f;
                    UStem(plant,{0,.12f,0},{.18f*std::sin(a),-.012f,.18f*std::cos(a)},.035f,.01f);
                }
            }
        }
        const auto append=[&](Triangles&& g,uint32_t m){
            auto part=AppendGeometry(scene,CookMesh(std::move(g)),m);
            // Source only: no second route via the historical world publisher.
            if(scene.mg2ForestParts.empty()||scene.mg2ForestParts.back().mesh!=part.mesh)Fail("Continental understory source registry");
            scene.mg2ForestParts.pop_back();return part;
        };
        ForestUnderstorySource source{};
        auto part=append(std::move(plant),material);result[kind]=part;
        source.meshes[0]=part.mesh;source.materials[0]=part.material;source.radius=part.boundRadius;
        if(kind>=3u){
            const auto m=AppendMaterial(scene,"Continental berries","plant.leaf_living",{1,1,1},.52f);
            scene.materials[m].doubleSided=1u;scene.materials[m].albedo=map;scene.materials[m].samplers[0]=sampler;
            const auto fruit=append(std::move(berries),m);
            source.meshes[1]=fruit.mesh;source.materials[1]=fruit.material;source.radius=std::max(source.radius,fruit.boundRadius);
        }
        scene.forestUnderstory.push_back(source);MarkDiagnosticStartupProgress();
    }
    // Seventh continental source: one shared, jointive 10 m grass cell.
    // Random roots fill the entire square, not a circular clump. The
    // population centres and quarter-turns this source on its own cell.
    // Local Y remains normalized to one metre; curved blades naturally
    // lean across the cell edge without overlapping entire stands.
    {
        Triangles grass;
        constexpr unsigned tufts=Forest::Grass::TuftCount,blades=Forest::Grass::BladesPerTuft;
        for(unsigned i=0;i<tufts;++i){
            const uint32_t seed=Forest::Grass::Seed(i);
            // Same deterministic roots as the per-tuft contact catalogue.
            const auto p=Forest::Grass::Root(i);
            const XMFLOAT3 root{p.x,0.f,p.z};
            for(unsigned k=0;k<blades;++k){
                const float a=Tau*Variation(seed,k,3);
                const auto radial=Radial(a),side=Radial(a+Pi*.5f);
                const float h=.80f+.25f*Variation(seed,k,4),lean=.11f+.29f*Variation(seed,k,5);
                const float width=.85f*.85f*(.010f+.012f*Variation(seed,k,6))*BotanicalGrassWidth(seed,k);
                const auto base=Add(root,Scale(radial,.04f*Variation(seed,k,7)));
                const auto mid=Add(base,Add(Scale(radial,lean*.30f),{0,h*.58f,0}));
                const auto tip=Add(base,Add(Scale(radial,lean),{0,h,0}));
                // Seeded twist and a closed triangular section, baked once.
                // Keep the root, height, lean, count and pointed tip.
                const auto axis=Unit(Sub(tip,base));
                const auto twistedSide=[&](float angle){
                    const float c=std::cos(angle),s=std::sin(angle);
                    return Add(Add(Scale(side,c),Scale(Cross(axis,side),s)),
                               Scale(axis,Dot(axis,side)*(1.f-c)));
                };
                const float twist=(2.f*Variation(seed,k,12)-1.f)*.65f;
                const auto sideBase=twistedSide((2.f*Variation(seed,k,13)-1.f)*.16f);
                const auto sideMid=twistedSide(twist);
                // Preserve the stable continuous pigment coordinate per blade.
                const XMFLOAT2 pigment{(.5f+255.f*Variation(seed,k,8))/256.f,.5f};
                const float thickness=std::clamp(width*.42f,.0007f,.0025f);
                BotanicalGrassVolume(grass,base,mid,tip,sideBase,sideMid,
                                      width,width*.60f,thickness,pigment);
            }
        }
        // Two continuous sRGB intervals of botanical greens, joined at
        // the shared middle endpoint. No discrete leaf-color categories.
        constexpr std::array<XMFLOAT3,3> greens{{
            {52.f,86.f,32.f},{87.f,121.f,43.f},{113.f,143.f,60.f}
        }};
        TextureData palette{};
        palette.width=256u;palette.height=1u;palette.mips=1u;
        palette.format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        palette.offsets.push_back(0);palette.bytes.resize(256u*4u);
        for(unsigned x=0;x<256u;++x){
            const float t=2.f*float(x)/255.f;
            const unsigned interval=t<1.f?0u:1u;
            const auto rgb=Lerp(greens[interval],greens[interval+1u],t-float(interval));
            const auto at=size_t(x)*4u;
            palette.bytes[at]=std::byte(uint8_t(rgb.x+.5f));
            palette.bytes[at+1u]=std::byte(uint8_t(rgb.y+.5f));
            palette.bytes[at+2u]=std::byte(uint8_t(rgb.z+.5f));
            palette.bytes[at+3u]=std::byte{255};
        }
        const auto map=uint32_t(scene.textures.size());
        scene.textures.push_back(std::move(palette));
        SamplerData sample{};sample.wrapS=sample.wrapT=33071u;
        const auto sampler=uint32_t(scene.samplers.size());scene.samplers.push_back(sample);
        const auto material=AppendMaterial(scene,"Continental grass","plant.grass",{1,1,1},.89f);
        scene.materials[material].doubleSided=1u;
        scene.materials[material].albedo=map;
        scene.materials[material].samplers[0]=sampler;
        // One shared blade-only source with its own real CLOD hierarchy.
        const auto appendGrass=[&](Triangles&& mesh){
            auto part=AppendGeometry(scene,CookMesh(std::move(mesh)),material);
            if(scene.mg2ForestParts.empty()||scene.mg2ForestParts.back().mesh!=part.mesh)Fail("Continental grass source registry");
            scene.mg2ForestParts.pop_back();
            ForestUnderstorySource source{};
            source.meshes[0]=part.mesh;source.materials[0]=part.material;source.radius=part.boundRadius;
            MarkDiagnosticStartupProgress();return source;
        };
        scene.forestUnderstory.push_back(appendGrass(std::move(grass)));
    }
    scene.meshes.skin.resize(scene.meshes.vertices.size());
    if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3u,Invalid);
    return result;
}

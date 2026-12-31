#pragma once
#include "Assets.h"
#include "CandleRoomLayout.h"
#include "../core/CandleSettings.h"
#include "../core/HairScene.h"
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace OASIS::Social::CandleRoom {
using V=XMFLOAT3;
using UV=XMFLOAT2;
constexpr float tau=2*std::numbers::pi_v<float>;
constexpr V X{1,0,0},Y{0,1,0},Z{0,0,1};
static_assert(floorY==Hair02::pad.y+Hair02::pad.height/2);
static_assert(front==Hair02::pad.z-Hair02::pad.depth/2);
constexpr float joint=inch/2,board=inch*1.5f;
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline V point(V o,V u,float x,V v,float y){return Add(o,Add(Scale(u,x),Scale(v,y)));}
inline float fade(float t){return t*t*t*(t*(t*6-15)+10);}
// Same integer lattice mixer as LaraSurface. Only the room uses these coordinates.
inline float grain(unsigned x,unsigned y){
    unsigned z=x*374761393u+y*668265263u;
    z=(z^(z>>13))*1274126177u;
    return float((z^(z>>16))&65535)/65535.f;
}
inline float noise(float x,float y,unsigned nx,unsigned ny){
    x*=nx;y*=ny;
    const int i=int(std::floor(x)),j=int(std::floor(y));
    const float a=fade(x-i),b=fade(y-j);
    auto sample=[&](unsigned u,unsigned v){return grain(u%nx,v%ny)-.5f;};
    return std::lerp(std::lerp(sample(i,j),sample(i+1,j),a),
                     std::lerp(sample(i,j+1),sample(i+1,j+1),a),b);
}
struct Maps {unsigned colour,normal;};
inline unsigned texture(SceneData& scene,TextureData t){
    // Full mip chain, including the high frequency grain on oblique boards.
    for(unsigned size=t.width;size;size/=2){
        auto offset=t.offsets.empty()?0:t.offsets.back();
        t.offsets.push_back(size==t.width?0:t.bytes.size());
        ++t.mips;
        if(size==t.width)continue;
        for(unsigned y=0;y<size;++y)for(unsigned x=0;x<size;++x){
            auto i=offset+4*(2*y*(2*size)+2*x);
            for(unsigned k=0;k<4;++k,++i){
                auto row=i+8*size;
                auto sum=unsigned(t.bytes[i])+unsigned(t.bytes[i+4])+unsigned(t.bytes[row])+unsigned(t.bytes[row+4]);
                t.bytes.push_back(std::byte((sum+2)/4));
            }
        }
    }
    unsigned id=unsigned(scene.textures.size());
    scene.textures.push_back(std::move(t));return id;
}
inline Maps finish(SceneData& scene,bool timber){
    // Same tile resolution and linear texture format as the existing detail maps.
    constexpr unsigned side=512;
    std::vector<float> relief(side*side);
    TextureData colour{},normal{};
    for(auto* t:{&colour,&normal}){
        t->width=t->height=side;t->format=DXGI_FORMAT_R8G8B8A8_UNORM;
        t->bytes.reserve(side*side*6);
    }
    normal.normal=true;
    auto write=[](TextureData& t,V v){
        for(float f:{v.x,v.y,v.z,1.f})t.bytes.push_back(std::byte(unsigned(std::clamp(f,0.f,1.f)*255+.5f)));
    };
    for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x){
        float u=float(x)/side,v=float(y)/side;
        float fleck=grain(x,y)-.5f,h;
        V tint;
        if(timber){
            // Bend the latewood around two knot eyes. Grain runs along U.
            float a=std::sin(tau*(u-.25f)),b=std::sin(tau*(v-.25f));
            float knot=std::exp(-32*(a*a+b*b));
            float w=v+noise(u,v,4,4)/16+b*knot/4;
            float fibre=noise(u,w,8,128),pore=noise(u,w,32,256);
            float ring=std::sin(tau*(32*w+noise(u,w,4,32)));
            float saw=noise(u,v,128,4);
            h=(fibre+pore+ring/4+saw/2+fleck/4-knot)/2;
            float l=.70f+h*.48f+noise(u,w,4,16)*.32f;
            tint={l,l+fibre*.09f,l+pore*.10f};
        }else{
            float quartz=noise(u,v,8,8),chip=noise(u,v,32,32),grit=noise(u,v,128,128);
            float vein=std::pow(1-std::abs(2*quartz),16.f);
            h=quartz+chip+grit*.65f+fleck*.28f+vein*.15f;
            float l=.68f+.22f*h+.18f*vein+.18f*fleck;
            tint={l+.08f*quartz,l,l-.06f*quartz};
        }
        write(colour,tint);relief[y*side+x]=h;
    }
    auto sample=[&](unsigned x,unsigned y){return relief[(y%side)*side+x%side];};
    for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x){
        V n=Unit({sample(x-1,y)-sample(x+1,y),sample(x,y-1)-sample(x,y+1),2});
        write(normal,Add({.5f,.5f,.5f},Scale(n,.5f)));
    }
    return {texture(scene,std::move(colour)),texture(scene,std::move(normal))};
}

// Static relief is batched by finish. No per-stone draw object or animation.
struct Batch {
    unsigned material=Invalid;
    std::vector<Vertex> vertices;
    std::vector<unsigned> indices;
    void face(V a,V b,V c,UV u,UV v,UV w,V outward){
        V n=cross(Sub(b,a),Sub(c,a));
        if(Dot(n,n)==0)return;
        if(Dot(n,outward)<0){std::swap(b,c);std::swap(v,w);n=Scale(n,-1);}
        n=Unit(n);
        unsigned first=unsigned(vertices.size());
        vertices.insert(vertices.end(),{{a,n,u},{b,n,v},{c,n,w}});
        indices.insert(indices.end(),{first,first+1,first+2});
    }
    void quad(V a,V b,V c,V d,V outward,UV origin,UV size){
        UV end{origin.x+size.x,origin.y+size.y};
        face(a,b,c,origin,{end.x,origin.y},end,outward);
        face(a,c,d,origin,end,{origin.x,end.y},outward);
    }
    unsigned mesh(SceneData& s){
        auto& m=s.meshes;
        MeshRange r{};
        r.firstVertex=unsigned(m.vertices.size());r.firstIndex=unsigned(m.indices.size());
        r.firstMeshlet=unsigned(m.meshlets.size());
        m.vertices.insert(m.vertices.end(),vertices.begin(),vertices.end());
        for(auto i:indices)m.indices.push_back(r.firstVertex+i);
        FinishRange(m,r);
        unsigned id=unsigned(m.ranges.size());
        m.ranges.push_back(r);m.deformations.emplace_back();m.motions.emplace_back();
        return id;
    }
};
inline unsigned material(SceneData& s,const char* name,XMFLOAT4 colour,Maps maps={Invalid,Invalid},XMFLOAT4 glow={}){
    AssetMaterial m{};m.colorRoughness=colour;m.emissionMetallic=glow;
    m.albedo=maps.colour;m.normal=maps.normal;
    unsigned id=unsigned(s.materials.size());
    s.materials.push_back(m);s.materialNames.emplace_back(name);return id;
}
inline void add(SceneData& s,unsigned mesh,unsigned mat,V p,V scale,unsigned flags){
    RenderObject o{};o.mesh=mesh;o.material=mat;o.current.p=p;o.scale=scale;
    o.previous=o.current;o.flags=flags;s.objects.push_back(o);
}
enum Finish { Lime,Flint,Slate,Sandstone,Granite,Quartz,Oak,Honey,Ash,Smoke,Iron,Brass,Wax,Wick,Count };
using Stock=std::array<Batch,Count>;
inline void surfaces(SceneData& s,Stock& b){
    auto wood=finish(s,true),rock=finish(s,false);
    // Linear albedo, roughness and metalness swatches for this set.
    b[Lime].material=material(s,"Atelier / chaux",{.30f,.265f,.219f,.97f},rock);
    b[Flint].material=material(s,"Atelier / silex",{.263f,.244f,.221f,.82f},rock);
    b[Slate].material=material(s,"Atelier / schiste",{.217f,.233f,.258f,.84f},rock);
    b[Sandstone].material=material(s,"Atelier / gres",{.466f,.351f,.245f,.88f},rock);
    b[Granite].material=material(s,"Atelier / granite",{.38f,.352f,.321f,.91f},rock);
    b[Quartz].material=material(s,"Atelier / quartzite",{.48f,.463f,.416f,.85f},rock);
    b[Oak].material=material(s,"Atelier / chene",{.31f,.154f,.065f,.76f},wood);
    b[Honey].material=material(s,"Atelier / pin",{.405f,.231f,.119f,.8f},wood);
    b[Ash].material=material(s,"Atelier / bois use",{.322f,.235f,.165f,.64f},wood);
    b[Smoke].material=material(s,"Atelier / charpente",{.17f,.082f,.038f,.86f},wood);
    b[Iron].material=material(s,"Atelier / fer forge",{.115f,.095f,.08f,.51f},{Invalid,Invalid},{0,0,0,.78f});
    b[Brass].material=material(s,"Atelier / laiton",{.79f,.46f,.16f,.32f},{Invalid,Invalid},{0,0,0,.86f});
    b[Wax].material=material(s,"Atelier / cire",{.91f,.74f,.48f,.65f},{Invalid,Invalid},{.075f,.04f,.012f,0});
    b[Wick].material=material(s,"Atelier / meche",{.012f,.008f,.004f,1});
}

// Make each course from scattered centres. Clip its stones against the
// neighbours in stretched coordinates, then cut the joints in real metres.
using Polygon=std::vector<UV>;
inline void bisect(Polygon& p,UV a,UV b,Polygon& work){
    auto side=[&](UV v){return (v.x-(a.x+b.x)/2)*(b.x-a.x)+(v.y-(a.y+b.y)/2)*(b.y-a.y);};
    work.clear();
    UV last=p.back();
    float l=side(last);
    for(UV v:p){
        float d=side(v);
        if((d>0)!=(l>0)){
            float t=l/(l-d);
            work.push_back({std::lerp(last.x,v.x,t),std::lerp(last.y,v.y,t)});
        }
        if(d<=0)work.push_back(v);
        last=v;l=d;
    }
    p.swap(work);
}
inline void wall(Stock& stock,V origin,V u,V inward,float width,bool gable,unsigned seed){
    // Rubble stock about 16 by 9 inches. Mortar sits two inches behind
    // the nominal wall. Extend past the corners to close the returns.
    constexpr float span=16*inch,course=9*inch,recess=2*inch;
    V start=point(origin,u,-recess,inward,-recess);
    float w=(width+2*recess)/span,h=(eave-floorY+board)/course;
    float peak=gable?rise/course:0.f;
    Polygon contour={{0,0},{w,0},{w,h}};
    if(gable)contour.push_back({w/2,h+peak});
    contour.push_back({0,h});
    auto metric=[](UV p){return UV{p.x*span,p.y*course};};
    auto xyz=[&](UV p,float d){return Add(point(start,u,p.x,Y,p.y),Scale(inward,d));};
    for(unsigned i=2;i<contour.size();++i){
        UV a=metric(contour[0]),b=metric(contour[i-1]),c=metric(contour[i]);
        stock[Lime].face(xyz(a,0),xyz(b,0),xyz(c,0),a,b,c,inward);
    }
    Polygon centres,cell,work;
    for(unsigned y=0;y<h+peak;++y)for(unsigned x=0;x<w;++x){
        unsigned k=unsigned(centres.size());
        centres.push_back({x+grain(seed,k*2),y+grain(seed,k*2+1)});
    }
    for(unsigned i=0;i<centres.size();++i){
        cell=contour;
        for(unsigned j=0;j<centres.size()&&!cell.empty();++j)
            if(j!=i)bisect(cell,centres[i],centres[j],work);
        if(cell.size()<3)continue;
        UV centre{};
        for(auto& p:cell){
            p=metric(p);centre.x+=p.x;centre.y+=p.y;
        }
        centre.x/=float(cell.size());centre.y/=float(cell.size());
        const unsigned key=seed+4*i;
        auto& stone=stock[Flint+unsigned(grain(key,0)*65535)%unsigned(Oak-Flint)];
        const float depth=inch*(1+2*grain(key,1));
        const UV phase{grain(key,2),grain(key,3)};
        auto uv=[&](UV p){return UV{p.x+phase.x,p.y+phase.y};};
        auto inset=[&](UV p,float d){
            float dx=p.x-centre.x,dy=p.y-centre.y;
            float radius=std::hypot(dx,dy);
            float t=radius/(radius+d);
            return UV{centre.x+t*dx,centre.y+t*dy};
        };
        struct Edge {V foot,lip,front;UV tex;};
        auto corner=[&](unsigned j){
            UV a=inset(cell[j],joint/2),b=inset(cell[j],joint+inch*grain(key,j+4));
            return Edge{xyz(a,-joint),xyz(a,depth/2),xyz(b,depth+joint*(grain(j+4,key)-.5f)),uv(b)};
        };
        Edge a=corner(unsigned(cell.size()-1));
        V crown=xyz(centre,depth+joint);
        for(unsigned j=0;j<cell.size();++j){
            Edge b=corner(j);
            V radial=Sub(Scale(Add(a.foot,b.foot),.5f),xyz(centre,-joint));
            stone.quad(a.foot,b.foot,b.lip,a.lip,radial,a.tex,{Length(Sub(b.foot,a.foot)),depth/2+joint});
            stone.face(a.lip,b.lip,b.front,uv(cell[(j+cell.size()-1)%cell.size()]),uv(cell[j]),b.tex,inward);
            stone.face(a.lip,b.front,a.front,uv(cell[(j+cell.size()-1)%cell.size()]),b.tex,a.tex,inward);
            stone.face(a.front,b.front,crown,a.tex,b.tex,uv(centre),inward);
            a=b;
        }
    }
}

// A sawn board with the grain following the long axis, including on the
// chamfers. All four long arrises are eased by the width of one saw kerf.
constexpr float kerf=inch/8;
inline void timber(Batch& wood,V centre,V along,V across,float len,float width,float thick,unsigned seed){
    const float w=width/2,d=thick/2;
    V axis=cross(along,across),end=Scale(along,len/2);
    UV section[]={{-w+kerf,-d},{w-kerf,-d},{w,-d+kerf},{w,d-kerf},
                  {w-kerf,d},{-w+kerf,d},{-w,d-kerf},{-w,-d+kerf}};
    auto offset=[&](UV p){return point({},across,p.x,axis,p.y);};
    // A tile spans eight feet of length and a foot across the grain.
    float x=grain(seed,0),y=grain(seed,1);
    V left=Sub(centre,end),right=Add(centre,end);
    UV last=section[7];
    for(UV p:section){
        V a=offset(last),b=offset(p);
        float dy=Length(Sub(a,b))/(12*inch);
        wood.quad(Add(left,a),Add(right,a),Add(right,b),Add(left,b),Add(a,b),
                  {x,y},{len/(96*inch),dy});
        wood.face(left,Add(left,a),Add(left,b),{},last,p,Scale(along,-1));
        wood.face(right,Add(right,a),Add(right,b),{},last,p,along);
        y+=dy;last=p;
    }
}
inline void joinery(Stock& stock){
    unsigned seed=0;
    // Split lengths on alternate joists and sink paired iron nail heads.
    const int n=int(std::ceil(2*half/(9*inch)));
    const float pitch=2*half/n;
    for(int i=0;i<n;++i){
        float x=-half+pitch*(i+.5f);
        float split=front+length*(1+i%3)/4;
        for(auto range:{UV{front,split},UV{split,back}}){
            auto& wood=stock[std::abs(x)<pitch*2?Ash:grain(seed,1)>.5f?Oak:Honey];
            timber(wood,{x,floorY-board/2,(range.x+range.y)/2},Z,X,
                   range.y-range.x-kerf,pitch-kerf,board,seed++);
            for(float z:{range.x+inch,range.y-inch})for(float dx:{-pitch/3,pitch/3}){
                V a{x+dx-kerf,floorY+kerf/8,z-kerf},c{x+dx+kerf,a.y,z+kerf};
                stock[Iron].quad(a,{c.x,a.y,a.z},c,{a.x,a.y,c.z},Y,{},{1,1});
            }
        }
    }
    // Tongue-and-groove roof boards, exposed paired rafters and ridge.
    float slope=std::hypot(half,rise);
    int count=int(std::ceil(slope/(8*inch)));
    float step=slope/count;
    V ridge{0,eave+rise,middle};
    timber(stock[Smoke],Sub(ridge,Scale(Y,beam/2)),Z,X,length,beam,beam,seed++);
    for(float side:{-1.f,1.f}){
        V down=Unit({side*half,-rise,0}),up={-side*down.y,std::abs(down.x),0};
        for(int i=0;i<count;++i){
            auto& wood=stock[grain(seed,0)>.5f?Oak:Honey];
            timber(wood,point(ridge,down,step*(i+.5f),up,board/2),Z,down,
                   length+4*board,step,board,seed++);
        }
        for(float z:ties){
            V p=point({0,ridge.y,z},down,slope/2,up,-beam/2);
            timber(stock[Smoke],p,down,Z,slope,beam,beam,seed++);
        }
        timber(stock[Smoke],{side*(half-beam/2),eave-beam/2,middle},Z,X,length,beam,beam,seed++);
    }
    for(float z:ties){
        timber(stock[Smoke],{0,tieBottom+beam/2,z},X,Z,2*half,beam,beam,seed++);
        timber(stock[Oak],{0,eave+rise/2,z},Y,X,rise,beam/2,beam/2,seed++);
    }
}

// Turn a section about Y. Pairs are (height, radius) in metres.
// The V coordinate of the flame follows the wick-to-tip axis.
inline void turn(Batch& b,V origin,std::initializer_list<UV> profile,float uvHeight=1.f){
    constexpr unsigned sides=24;
    UV a=*profile.begin();
    for(auto it=profile.begin()+1;it!=profile.end();++it){
        UV c=*it;
        auto radial=[](unsigned i){
            float angle=tau*(i%sides)/sides;
            return V{std::cos(angle),0,std::sin(angle)};
        };
        V u=radial(0);
        for(unsigned i=0;i<sides;++i){
            V v=radial(i+1);
            V n=Add(Scale(Add(u,v),(c.x-a.x)/2),Scale(Y,a.y-c.y));
            b.quad(point(origin,u,a.y,Y,a.x),point(origin,v,a.y,Y,a.x),
                   point(origin,v,c.y,Y,c.x),point(origin,u,c.y,Y,c.x),n,
                   {float(i)/sides,a.x/uvHeight},{1.f/sides,(c.x-a.x)/uvHeight});
            u=v;
        }
        a=c;
    }
}

// 21 mm taper and 42 mm visible flame, from the NIST candle study.
// Set the key on a floor standard and the rim in a wall sconce. Keep
// them off the same diagonal through the head so their directions blend.
constexpr float waxRadius=.021f/2,flameHeight=.042f;
struct Stand {V wick;float taper;V tint;};
constexpr Stand stands[]={
    {{-.72f,1.96f,4.77f},10*inch,{1.f,.76f,.50f}},
    {{1.25f,1.80f,back-12*inch},8*inch,{1.f,.49f,.19f}}
};
inline void candlestick(Stock& stock,const Stand& stand,unsigned index){
    V tip=stand.wick,foot={tip.x,floorY,tip.z};
    float taper=stand.taper,pan=tip.y-foot.y-taper;
    auto& iron=stock[Iron];auto& brass=stock[Brass];
    if(index==0){
        // Turned floor candlestick, weighted foot and brass collars.
        float radius=6*inch;
        turn(iron,foot,{{0,0},{0,radius},{inch/2,radius},{inch,radius*2/3},
            {inch*2,radius/2},{inch*3,inch},{inch*4,inch/2},{pan-inch*2,inch/2},
            {pan-inch,inch},{pan,inch/2}});
        for(float y:{inch,inch*4,pan-inch*2,pan}){
            float r=y==inch?radius*2/3:inch/2;
            turn(brass,foot,{{y-joint,r},{y,r+joint},{y+joint,r}});
        }
    }else{
        // A wall plate, projecting arm and diagonal brace. Anchor the
        // plate through the stone relief so the sconce never floats.
        float y=floorY+pan-inch;
        float arm=back-tip.z;
        timber(iron,{tip.x,y-arm/4,back},Y,X,arm,4*inch,4*inch,0);
        timber(iron,{tip.x,y,tip.z+arm/2},Z,X,arm,inch,inch,0);
        timber(brass,{tip.x,y-arm/4,back-arm/4},Unit({0,1,-1}),X,
               arm/std::sqrt(2.f),joint,joint,0);
        turn(brass,foot,{{pan-2*inch,0},{pan-inch,inch},{pan,inch/2}});
    }
    turn(brass,foot,{{pan-inch/2,inch/2},{pan,inch*2},{pan+inch/2,inch*3},
        {pan+inch/2,inch*3-kerf},{pan+kerf,inch*2},{pan+kerf,inch},
        {pan+inch,inch},{pan+inch,0}});
    auto& wax=stock[Wax];
    float r=waxRadius;
    turn(wax,tip,{{inch-taper,r},{-r,r},{0,r},{-kerf,r/2},{-kerf,0}});
    for(unsigned i=0;i<3;++i){
        float angle=tau*(i+grain(index,i))/3,drop=r*(1+grain(i,index)*4);
        V p=point(tip,X,r*std::cos(angle),Z,r*std::sin(angle));
        turn(wax,p,{{-drop,0},{-drop+kerf,kerf},{-drop/2,kerf/2},{-kerf,kerf},{0,0}});
    }
    turn(stock[Wick],tip,{{-kerf,kerf/3},{r,kerf/3},{r,0}});
}
struct Flame {unsigned mesh,material;};
inline Flame flame{};
inline Flame makeFlame(SceneData& s){
    // Blue foot, creamy centre and amber at the tip. Extend the end
    // texels at both ends so the wrapped sampler never joins tip to root.
    constexpr unsigned char stops[][3]={{21,35,82},{21,35,82},{255,114,14},{255,235,150},
                                       {255,197,61},{255,114,11},{220,46,3},{220,46,3}};
    TextureData colours{};
    constexpr unsigned size=unsigned(std::size(stops));
    colours.width=colours.height=size;colours.format=DXGI_FORMAT_R8G8B8A8_UNORM;
    for(auto& rgb:stops)for(unsigned i=0;i<size;++i)
        colours.bytes.insert(colours.bytes.end(),{std::byte(rgb[0]),std::byte(rgb[1]),std::byte(rgb[2]),std::byte{255}});
    unsigned id=material(s,"Atelier / flamme",{0,0,0,1},{Invalid,Invalid},{4,3.2f,2.25f,0});
    s.materials[id].emissive=texture(s,std::move(colours));
    s.materials[id].unlit=1;
    Batch fire;
    float h=flameHeight,r=waxRadius;
    turn(fire,{},{{0,0},{h/8,r/2},{h/4,r*2/3},{h/2,r/2},{3*h/4,r/4},{h,0}},h);
    return {fire.mesh(s),id};
}

inline void build(SceneData& s,unsigned box){
    Stock stock{};
    surfaces(s,stock);
    wall(stock,{-half,floorY,front},Z,X,length,false,0);
    wall(stock,{ half,floorY,front},Z,Scale(X,-1),length,false,1);
    wall(stock,{-half,floorY,front},X,Z,2*half,true,2);
    wall(stock,{-half,floorY,back},X,Scale(Z,-1),2*half,true,3);
    joinery(stock);
    for(unsigned i=0;i<std::size(stands);++i)candlestick(stock,stands[i],i);
    // Backing beneath the board joints and behind the stonework.
    add(s,box,stock[Smoke].material,{0,floorY-board,middle},{2*half+4*board,board,length+4*board},0);
    for(const auto& w:walls){
        // Leave space in front of the backing for the recessed joints.
        V size{w.width,w.height,w.depth};
        if(w.x!=0)size.x-=3*board;
        else size.z-=3*board;
        add(s,box,stock[Lime].material,{w.x,w.y,w.z},size,0);
    }
    for(auto& b:stock){
        if(b.indices.empty())continue;
        unsigned flags=NoCollision;
        if(&b==&stock[Wax]||&b==&stock[Wick])flags|=NoShadow;
        add(s,b.mesh(s),b.material,{},{1,1,1},flags);
    }
    flame=makeFlame(s);
    s.meshes.skin.resize(s.meshes.vertices.size());
}

// Interpolate independent noise samples in world time. No integration,
// render-frame random numbers, timers or changes to the physics clock.
inline float drift(double t,unsigned channel){
    double i=std::floor(t);
    unsigned k=unsigned(int64_t(i));
    return std::lerp(grain(k,channel),grain(k+1,channel),fade(float(t-i)))*2-1;
}
struct Lights {
    std::array<Pose,std::size(stands)> last{};
    bool started=false;
    void append(RenderScene& scene,double time){
        auto settings=candleSettings.load();
        const bool still=settings.mode==CandleSettings::Still;
        // Artistic motion scales: free fall over a flame for flutter,
        // pendulum spanning the two stands for the slow sweep.
        constexpr double g=9.81;
        const double flutter=time*std::sqrt(g/(2*flameHeight));
        const double swing=time*std::sqrt(g/Length(Sub(stands[1].wick,stands[0].wick)));
        float balance=0;
        switch(settings.mode){
        case CandleSettings::Ballet:balance=float(std::sin(swing+drift(swing/tau,0)));break;
        case CandleSettings::Portrait:balance=1;break;
        case CandleSettings::Rim:balance=-1;break;
        default:break;
        }
        // Divide the previous lamp's nominal intensity between the wicks.
        // Two stops of separation at either end keep both candles alight.
        float ratio=std::exp2(balance*2);
        float total=32.f*std::exp2((int(settings.level)-CandleSettings::neutral)/float(CandleSettings::thirds));
        for(unsigned i=0;i<std::size(stands);++i){
            auto& stand=stands[i];
            constexpr float lean=waxRadius/flameHeight;
            float x=still?0:lean*drift(flutter*lean,1+3*i);
            float z=still?0:lean*drift(flutter*lean,2+3*i);
            float flicker=still?0:lean*drift(flutter,3+3*i)/2;
            V axis=Unit({x,1,z});
            float norm=std::sqrt(2*(1+axis.y));
            RenderObject fire{};
            fire.mesh=flame.mesh;fire.material=flame.material;
            fire.id=0x464c4100u+i; // FLA
            fire.flags=DynamicObject|NoCollision|NoShadow|NoRayTracing;
            fire.current.p=stand.wick;
            fire.current.q={axis.z/norm,0,-axis.x/norm,norm/2};
            fire.scale.y=1+flicker;
            fire.previous=started?last[i]:fire.current;
            last[i]=fire.current;
            scene.objects.push_back(fire);
            SceneLight light{};
            // Only the flame leans. Keep the shadow origin at the centre of
            // combustion so the changing intensity does not dirty the atlas.
            light.position=Add(stand.wick,Scale(Y,flameHeight/2));
            light.color=stand.tint;light.radius=9.f;
            light.power=total*(i?1.f:ratio)/(1+ratio)*(1+flicker);
            light.id=0x57415800u+i;light.revision=1; // WAX
            scene.lights.push_back(light);
        }
        started=true;
        scene.count=uint32_t(scene.objects.size());
        scene.lightCount=uint32_t(scene.lights.size());
    }
};
}

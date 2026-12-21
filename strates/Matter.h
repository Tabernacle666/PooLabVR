#pragma once
#include "Grain.h"
#include <bit>
#include <array>
#include <map>
#include <set>

namespace OASIS::Strates {
using Maree::V;
using Maree::Q;
using Maree::view;
using Maree::up;
using Maree::hash;

struct Edit{Point at;int size;int material;};
struct Face{Point at;int size,dir,material;};
struct Hit{bool valid{};Point at{},adjacent{};V point{};};
inline int snap(int x,int size){return x&-size;}
inline Point mm(V p){return {int(std::floor(p.x*1000)),int(std::floor(p.y*1000)),int(std::floor(p.z*1000))};}
inline V meters(Point p){return {p[0]*.001f,p[1]*.001f,p[2]*.001f};}

// One root per 1.024 m block, ten further bisections down to 1 mm.
// Uniform rock, open air and an isolated edit all have different costs.
struct Matter {
    static constexpr int block=1024,side=128,half=block*side/2;
    static constexpr unsigned branch=16;
    using Node=std::array<unsigned,8>;
    std::vector<unsigned> roots=std::vector<unsigned>(side*side*side);
    std::vector<Node> nodes;
    std::vector<unsigned> recycled;
    std::map<int,std::vector<Face>> surface;
    std::set<int> dirty;
    // Edited 32 mm regions cache their own exact surface. Invalidate only
    // regions whose volume or shared boundary intersects the change.
    struct alignas(16) Slab{V origin;uint32_t code;};
    using Packet=std::array<std::vector<Slab>,6>;
    std::map<Point,Packet> detail;
    void invalidate(Edit e){
        if(detail.empty())return;
        if(e.size<=32){
            Point p=e.at;for(int& c:p)c=snap(c,32);
            detail.erase(p);
            for(int d=0;d<6;d++){
                auto q=p;int k=d/2;
                if(e.at[k]-p[k]==((d&1)?32-e.size:0)){
                    q[k]+=(d&1)?32:-32;detail.erase(q);
                }
            }
        }else for(auto i=detail.begin();i!=detail.end();){
            bool overlap=true;int borders=0;
            for(int k=0;k<3;k++){
                int lo=i->first[k]+32-e.at[k],hi=e.at[k]+e.size-i->first[k];
                overlap&=lo>=0&&hi>=0;
                borders+=lo==0||hi==0;
            }
            if(overlap&&borders<=1)i=detail.erase(i);else ++i;
        }
    }
    struct Change{Edit edit;unsigned before;};
    std::vector<Change> history;
    static bool inside(Point p){
        for(int i:p)if(i< -half||i>=half)return false;
        return true;
    }
    static int key(Point p){
        return (p[0]+half)/block+side*((p[1]+half)/block+side*((p[2]+half)/block));
    }
    static Point corner(int i){return {(i%side)*block-half,((i/side)%side)*block-half,i/(side*side)*block-half};}
    static Point child(Point p,int i,int size){
        for(int k=0;k<3;k++)if(i&(1<<k))p[k]+=size;
        return p;
    }
    static int index(Point p,int bit){return !!(p[0]&bit)+2*!!(p[1]&bit)+4*!!(p[2]&bit);}
    unsigned find(Point p,int& size,int stop=1)const{
        size=block;if(!inside(p))return 0;
        unsigned id=roots[key(p)];
        while(id>=branch&&size>stop){
            size/=2;id=nodes[id-branch][index(p,size)];
        }
        return id;
    }
    unsigned cell(Point p)const{
        int s;auto id=find(p,s);
        if(s>=32&&Grain::native(id)&&Grain::pore(p))return 0;
        return Grain::mineral(p,id);
    }
    unsigned split(unsigned value){
        unsigned id;
        if(recycled.empty()){id=unsigned(nodes.size());nodes.emplace_back();}
        else{id=recycled.back();recycled.pop_back();}
        nodes[id].fill(value);return branch+id;
    }
    void release(unsigned id){
        if(id<branch)return;
        for(auto sub:nodes[id-branch])release(sub);
        recycled.push_back(id-branch);
    }
    // Replaced subtrees are retained by undo until their edit is reversed.
    unsigned replace(unsigned id,int size,const Edit& e,unsigned value,unsigned& before){
        if(size==e.size){before=id;return value;}
        if(size==32&&Grain::native(id)){
            // Copy on first sub-brick edit. Siblings and undo retain all
            // pre-existing pores. This never mutates the shared masks.
            id=split(id);
            Point base=e.at;for(int& a:base)a=snap(a,32);
            Grain::holes(base,[&](Point p){
                unsigned prior;
                id=replace(id,32,{p,1,0},0,prior);
            });
        }
        if(id<branch)id=split(id);
        size/=2;int k=index(e.at,size);
        auto sub=replace(nodes[id-branch][k],size,e,value,before);
        auto& children=nodes[id-branch];children[k]=sub;
        if(sub<branch&&std::all_of(children.begin(),children.end(),[&](unsigned c){return c==sub;})){
            recycled.push_back(id-branch);return sub;
        }
        return id;
    }
    static bool valid(Edit e){
        if(!inside(e.at)||e.size<1||e.size>block||!std::has_single_bit(unsigned(e.size))||e.material<0||e.material>6)return false;
        for(int a:e.at)if(a!=snap(a,e.size))return false;
        return true;
    }
    void mark(Point p){
        dirty.insert(key(p));
        for(int d=0;d<6;d++){
            Point q=p;q[d/2]+=(d&1)?block:-block;
            if(inside(q))dirty.insert(key(q));
        }
    }
    bool set(Edit e,bool remember=true){
        if(!valid(e))return false;
        int s;if(find(e.at,s,e.size)==unsigned(e.material))return false;
        if(e.size==1&&!e.material&&!cell(e.at))return false;
        unsigned before;
        auto& root=roots[key(e.at)];
        root=replace(root,block,e,unsigned(e.material),before);
        if(remember)history.push_back({e,before});else release(before);
        invalidate(e);mark(e.at);return true;
    }
    bool undo(){
        if(history.empty())return false;
        auto c=history.back();history.pop_back();
        auto& root=roots[key(c.edit.at)];
        unsigned removed;
        root=replace(root,block,c.edit,c.before,removed);
        release(removed);invalidate(c.edit);mark(c.edit.at);return true;
    }
    // If the opposite cell is divided, recurse only into its four touching
    // children. A one-millimetre bore in a metre wall is actually open.
    void boundary(std::vector<Face>& faces,Point p,int s,int d,int mat,unsigned other)const{
        // An entire native face backs any holes in an edited neighbour.
        if(!other||(s==32&&other>=branch&&Grain::native(mat))){
            faces.push_back({p,s,d,mat});return;
        }
        if(other<branch)return;
        int axis=1<<(d/2);
        for(int k=0;k<8;k++)if(!(k&axis)){
            int remote=k|((d&1)?0:axis);
            boundary(faces,child(p,k|((d&1)?axis:0),s/2),s/2,d,mat,nodes[other-branch][remote]);
        }
    }
    void mesh(std::vector<Face>& faces,Point p,int s,unsigned id){
        if(!id)return;
        if(s==32&&id>=branch){
            auto [it,fresh]=detail.try_emplace(p);
            if(fresh){
                std::vector<Face> tiles;
                for(int i=0;i<8;i++)mesh(tiles,child(p,i,16),16,nodes[id-branch][i]);
                for(auto& f:tiles)it->second[f.dir].push_back({meters(f.at),
                    uint32_t((f.size<<7)|(f.dir<<4)|f.material)});
            }
            return;
        }
        if(id>=branch){
            for(int i=0;i<8;i++)mesh(faces,child(p,i,s/2),s/2,nodes[id-branch][i]);
            return;
        }
        for(int d=0;d<6;d++){
            auto q=p;q[d/2]+=(d&1)?s:-1;
            if(!inside(q))continue;
            int depth;boundary(faces,p,s,d,int(id),find(q,depth,s));
        }
    }
    void rebuild(){
        for(auto k:dirty){
            auto& list=surface[k];list.clear();mesh(list,corner(k),block,roots[k]);
            if(list.empty())surface.erase(k);
        }
        dirty.clear();
    }
    Hit cast(V start,V direction,float reach=8)const{
        double o[]={start.x*1000.,start.y*1000.,start.z*1000.};
        double v[]={direction.x,direction.y,direction.z};
        double t=0;int axis=-1;
        while(t<=reach*1000.){
            Point p;
            for(int i=0;i<3;i++)p[i]=int(std::floor(o[i]+v[i]*(t+1e-5)));
            if(!inside(p))break;
            int s;
            unsigned id=find(p,s);
            if(s>=32&&Grain::native(id)&&Grain::pore(p)){id=0;s=1;}
            if(id){
                if(axis<0)break;
                auto q=p;q[axis]+=v[axis]>0?-1:1;
                return {true,p,q,start+direction*float(t*.001)};
            }
            double next=1e30;
            for(int i=0;i<3;i++)if(std::abs(v[i])>1e-9){
                double edge=snap(p[i],s)+(v[i]>0?s:0);
                double hit=(edge-o[i])/v[i];
                if(hit<next){axis=i;next=hit;}
            }
            if(next<=t)break;
            t=next;
        }
        return {};
    }
    bool clear(V center,float radius)const{
        // Exact box overlap, including single-grain protrusions.
        auto a=mm(center-V{radius,radius,radius}),b=mm(center+V{radius,radius,radius});
        if(!inside(a)||!inside(b))return false;
        auto test=[&](auto&& self,Point p,int size,unsigned id)->bool{
            if(!id)return true;
            for(int i=0;i<3;i++)if(p[i]>b[i]||p[i]+size<=a[i])return true;
            if(id<branch){
                if(size>=32&&Grain::native(id)){
                    Point lo,hi;
                    for(int i=0;i<3;i++){lo[i]=std::max(a[i],p[i]);hi[i]=std::min(b[i],p[i]+size-1);}
                    if(!Grain::pore(lo))return false;
                    for(int z=lo[2];z<=hi[2];z++)for(int y=lo[1];y<=hi[1];y++)
                        for(int x=lo[0];x<=hi[0];x++)if(!Grain::pore({x,y,z}))return false;
                    return true;
                }
                return false;
            }
            for(int k=0;k<8;k++)if(!self(self,child(p,k,size/2),size/2,nodes[id-branch][k]))return false;
            return true;
        };
        for(int z=snap(a[2],block);z<=b[2];z+=block)
        for(int y=snap(a[1],block);y<=b[1];y+=block)
        for(int x=snap(a[0],block);x<=b[0];x+=block)
            if(!test(test,{x,y,z},block,roots[key({x,y,z})]))return false;
        return true;
    }
    // The authored forms are octree solids. The last 32 mm are shared
    // native rock tiles, or individual crystal cells at the needle tips.
    void grow(Point p,int s,unsigned v){
        unsigned old;auto& root=roots[key(p)];
        root=replace(root,block,{p,s,0},v,old);release(old);mark(p);
    }
    // A quarter-metre ammonite at the bore. This is a 1 mm *solid*,
    // constructed bottom-up, including cross-sections under the surface.
    // No special rendering, targeting, collision or save path for the fossil.
    void fossil(){
        constexpr int n=256;
        struct Column{uint8_t h,stone;};
        std::vector<Column> field(n*n);
        for(int y=0;y<n;y++)for(int x=0;x<n;x++){
            float u=x-127.5f,v=y-127.5f;
            float r=std::hypot(u,v),a=std::atan2(v,u);
            float t=std::log(1+r/7)*13.5f-a;
            float ridge=.5f+.5f*std::cos(t);
            float ribs=.5f+.5f*std::cos(31*a+3*std::sin(t)+r*.115f);
            float edge=std::clamp((121+6*std::sin(7*a)-r)/12.f,0.f,1.f);
            float profile=(1+ridge*(13+12*ribs)+4*std::cos(r*.11f))*edge;
            int h=std::clamp(int(std::round(profile)),0,31);
            int rock=r<8||ridge>.92f?6:ridge>.65f?5:ridge>.32f?4:3;
            field[y*n+x]={uint8_t(h),uint8_t(rock)};
        }
        auto build=[&](auto&& self,int x,int y,int z,int size)->unsigned{
            auto c=field[y*n+x];
            if(size==1)return z>=c.h?0:(z+2>=c.h?c.stone:2u);
            int half=size/2;
            Node a{};
            for(int i=0;i<8;i++)a[i]=self(self,x+half*(i&1),y+half*((i>>1)&1),z+half*(i>>2),half);
            if(a[0]<branch&&std::all_of(a.begin()+1,a.end(),[&](unsigned id){return id==a[0];}))return a[0];
            auto id=split(0);nodes[id-branch]=a;return id;
        };
        for(int y=0;y<n;y+=32)for(int x=0;x<n;x+=32){
            auto id=build(build,x,y,0,32);
            if(id)grow({x-128,y+224,-5120},32,id);
        }
    }
    void cathedral(){
        // Faceted geode, open throat, radiating terraces of basalt and amber.
        for(int i=-48;i<48;i++)for(int j=-16;j<62;j++){
            float x=(i+.5f)*64,y=(j+.5f)*64-210;
            float a=std::atan2(y,x),r=std::hypot(x,y);
            float arc=r+71*std::sin(7*a)+32*std::cos(13*a);
            if(arc<1024||arc>2980)continue;
            int flutes=int(3+2.8*std::cos(a*31));
            int depth=1+int(6*std::max(0.f,1-std::abs(arc-1550)/800))+flutes;
            for(int k=0;k<depth;k++){
                int layer=int(arc)-k*14;
                unsigned rock=(layer>1190&&layer<1280)?13:(layer>1390&&layer<1500)?12:
                              (layer>1660&&layer<1960)?11:layer>2260?9:8;
                grow({i*64,j*64,-5120+k*64},64,rock);
            }
        }
        // A fan of mineral specimens around the approach. Each growth
        // terminates in a one-millimetre cell, even before the first edit.
        for(int sign:{-1,1})for(int i=0;i<17;i++){
            uint32_t h=hash(517+i+sign*113);
            int x=sign*(128+i*32)-(sign<0?32:0);
            int z=-5088+int(h%6)*32;
            int top=-96+int(h>>12)%183+int(i*i*1.75);
            int y=-1024;
            while(y+32<top){
                grow({x,y,z},32,y+88>=top?13:i%5==0?11:12);
                y+=32;
            }
            for(int s=16;s;s/=2){
                if(h&s)x+=s;
                if(h&(s<<5))z+=s;
                grow({x,y,z},s,s<=2?6:s<=8?5:4);
                y+=s;
            }
        }
    }
    void generate(){
        roots.assign(side*side*side,8);nodes.clear();recycled.clear();history.clear();surface.clear();dirty.clear();detail.clear();
        // The amber fault. An excavated basalt nave, stepped ribs, veins of
        // opal and a second cavity to discover through the far wall.
        for(int x=-16;x<16;x++)for(int y=-16;y<16;y++)for(int z=-16;z<16;z++){
            int i=key({x*block,y*block,z*block});
            float u=x+.5f,v=y+.5f,w=z+.5f;
            uint32_t h=hash(x+16+32*(y+16+32*(z+16))+181);
            bool hall=std::abs(u)<7&&y>=-2&&v<6-.11*u*u&&z>=-5&&z<8;
            bool rib=(z==1||z==5||z==-4)&&std::abs(u)>4&&v>3.5-.14*u*u;
            bool cave=u*u+(v+1)*(v+1)+(w+11)*(w+11)<16;
            bool stair=y==-2&&(std::abs(u)>3||z==-5);
            bool air=(hall&&!rib&&!stair)||cave;
            unsigned mat=1;
            if((x+2*y+z+128)%9==0&&h%3)mat=4;
            if(rib)mat=5;
            if((z==-6||z==8)&&std::abs(std::hypot(u,v-.7f)-3.25f)<.56f)mat=6;
            if(y==-3&&std::abs(u)<2)mat=3;
            if(y==-3&&std::abs(u)==2.5f)mat=5;
            roots[i]=air?0:mat+7;
            if(air)mark(corner(i));
        }
        for(int x:{-4,3})for(int z:{-4,0,4}){
            for(int y=-2;y<2;y++)roots[key({x*block,y*block,z*block})]=y==1?12:8;
            for(int n=0;n<3;n++)set({{x*block+256,2048+n*512,z*block+256},512,6},false);
        }
        // Interlocking, stepped crystal combs. Keep the central wall free to bore.
        for(int sign:{-1,1})for(int k=0;k<9;k++){
            int x=sign*(1792+256*k)-(sign<0?256:0),z=-5120+(k%3)*256;
            int n=2+int(hash(k+42*sign+100)%8);
            for(int j=0;j<n;j++){
                int m=j==n-1?6:(k%3==0?4:5);
                set({{x,-1024+j*256,z},256,m},false);
                if(j+1==n)set({{x, -1024+n*256,z},128,5},false);
            }
        }
        cathedral();fossil();
        // A winding fault leading from the second chamber to deep geodes.
        for(int z=-11;z>=-60;--z){
            int cx=int(6*std::sin(.19f*(z+11))),cy=int(4*std::sin(.16f*(z+11)))-1;
            int r=2+std::max(0,5-std::abs(((-z-5)%17)-8));
            for(int x=-r;x<=r;x++)for(int y=-r;y<=r;y++){
                int dist=x*x+y*y;
                if(dist>r*r+2*r)continue;
                Point p={(x+cx)*block,(y+cy)*block,z*block};
                auto& rock=roots[key(p)];
                if(dist<=r*r){rock=0;mark(p);}
                else if(rock)rock=unsigned(11+(-z/17)%3);
            }
        }
        rebuild();
    }
};
}

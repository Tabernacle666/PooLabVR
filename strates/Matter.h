#pragma once
#include "../maree/World.h"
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
using Point=std::array<int,3>;
struct Edit{Point at;int size;int material;};
struct Face{Point at;int size,dir,material;};
struct Hit{bool valid{};Point at{},adjacent{};V point{};};
inline int snap(int x,int size){return x&-size;}
inline Point mm(V p){return {int(std::floor(p.x*1000)),int(std::floor(p.y*1000)),int(std::floor(p.z*1000))};}
inline V meters(Point p){return {p[0]*.001f,p[1]*.001f,p[2]*.001f};}

// One root per 1.024 m block, ten further bisections down to 1 mm.
// Uniform rock, open air and an isolated edit all have different costs.
struct Matter {
    static constexpr int block=1024,side=32,half=block*side/2;
    static constexpr unsigned branch=16;
    using Node=std::array<unsigned,8>;
    std::vector<unsigned> roots=std::vector<unsigned>(side*side*side);
    std::vector<Node> nodes;
    std::vector<unsigned> recycled;
    std::map<int,std::vector<Face>> surface;
    std::set<int> dirty;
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
    unsigned cell(Point p)const{int s;return find(p,s);}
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
        unsigned before;
        auto& root=roots[key(e.at)];
        root=replace(root,block,e,unsigned(e.material),before);
        if(remember)history.push_back({e,before});else release(before);
        mark(e.at);return true;
    }
    bool undo(){
        if(history.empty())return false;
        auto c=history.back();history.pop_back();
        auto& root=roots[key(c.edit.at)];
        unsigned removed;
        root=replace(root,block,c.edit,c.before,removed);
        release(removed);mark(c.edit.at);return true;
    }
    // If the opposite cell is divided, recurse only into its four touching
    // children. A one-millimetre bore in a metre wall is actually open.
    void boundary(std::vector<Face>& faces,Point p,int s,int d,int mat,unsigned other)const{
        if(!other){faces.push_back({p,s,d,mat});return;}
        if(other<branch)return;
        int axis=1<<(d/2);
        for(int k=0;k<8;k++)if(!(k&axis)){
            int remote=k|((d&1)?0:axis);
            boundary(faces,child(p,k|((d&1)?axis:0),s/2),s/2,d,mat,nodes[other-branch][remote]);
        }
    }
    void mesh(std::vector<Face>& faces,Point p,int s,unsigned id)const{
        if(!id)return;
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
            if(find(p,s)){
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
            if(id<branch)return false;
            for(int k=0;k<8;k++)if(!self(self,child(p,k,size/2),size/2,nodes[id-branch][k]))return false;
            return true;
        };
        for(int z=snap(a[2],block);z<=b[2];z+=block)
        for(int y=snap(a[1],block);y<=b[1];y+=block)
        for(int x=snap(a[0],block);x<=b[0];x+=block)
            if(!test(test,{x,y,z},block,roots[key({x,y,z})]))return false;
        return true;
    }
    void generate(){
        roots.assign(side*side*side,0);nodes.clear();recycled.clear();history.clear();surface.clear();dirty.clear();
        // The amber fault. An excavated basalt nave, stepped ribs, veins of
        // opal and a second cavity to discover through the far wall.
        for(int i=0;i<int(roots.size());i++){
            auto p=corner(i);int x=p[0]/block,y=p[1]/block,z=p[2]/block;
            float u=x+.5f,v=y+.5f,w=z+.5f;
            uint32_t h=hash(i+181);
            bool hall=std::abs(u)<7&&y>=-2&&v<6-.11*u*u&&z>=-5&&z<8;
            bool rib=(z==1||z==5||z==-4)&&std::abs(u)>4&&v>3.5-.14*u*u;
            bool cave=u*u+(v+1)*(v+1)+(w+11)*(w+11)<16;
            bool stair=y==-2&&(std::abs(u)>3||z==-5);
            bool air=(hall&&!rib&&!stair)||cave;
            unsigned mat=1+(h%3);
            if((x+2*y+z+128)%9==0&&h%3)mat=4;
            if(rib)mat=5;
            if((z==-6||z==8)&&std::abs(std::hypot(u,v-.7f)-3.25f)<.56f)mat=6;
            if(y==-3&&std::abs(u)<2)mat=3;
            if(y==-3&&std::abs(u)==2.5f)mat=5;
            roots[i]=air?0:mat;
        }
        for(int x:{-4,3})for(int z:{-4,0,4}){
            for(int y=-2;y<2;y++)roots[key({x*block,y*block,z*block})]=y==1?5:1;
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
        for(int i=0;i<int(roots.size());i++)if(!roots[i])mark(corner(i));
        rebuild();
    }
};
}

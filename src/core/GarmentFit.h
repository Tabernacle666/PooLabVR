#pragma once
#include "HairScene.h"
#include <numbers>
#include <string_view>

namespace OASIS::Hair02::Fit {
inline double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V pos(const PatternVertex& p){return {p.start[0],p.start[1],p.start[2]};}

// Length of a taut tape on the projected section, in metres. The lower
// chain in the sagittal projection runs along the front (negative Z).
using Point=std::pair<double,double>;
inline double chain(const std::vector<Point>& sorted){
    std::vector<Point> path;
    for(auto p:sorted){
        while(path.size()>1){
            auto a=path[path.size()-2],b=path.back();
            if((b.first-a.first)*(p.second-a.second)>(b.second-a.second)*(p.first-a.first))break;
            path.pop_back();
        }
        path.push_back(p);
    }
    double d=0;
    for(size_t i=1;i<path.size();i++)
        d+=std::hypot(path[i].first-path[i-1].first,path[i].second-path[i-1].second);
    return d;
}
struct Mannequin {
    std::array<std::vector<V>,3> skin;
    std::vector<V> alternate;
    std::vector<unsigned> joint;

    Point measure(const std::vector<V>& p)const{
        double lo=INFINITY,hi=-INFINITY;
        for(size_t i=0;i<p.size();i++)if(joint[i]==23){
            lo=std::min(lo,p[i].y);hi=std::max(hi,p[i].y);
        }
        std::vector<Point> girth,front;
        for(size_t i=0;i<p.size();i++){
            if(joint[i]!=1&&joint[i]!=23)continue;
            auto q=p[i];
            if(q.y>=lo&&q.y<=hi)girth.emplace_back(q.x,q.z);
            if(joint[i]==23)front.emplace_back(q.y,q.z);
        }
        std::sort(girth.begin(),girth.end());
        std::sort(front.begin(),front.end());
        double around=chain(girth);
        std::reverse(girth.begin(),girth.end());
        return {around+chain(girth),chain(front)};
    }

    // Use the very same tape-bearing triangles on each waistband, without
    // counting the button, belt loops or pocket facings in the measurement.
    static Point belt(const Outfit& o){
        double height=-INFINITY,area=0;
        for(unsigned j=o.batches[o.batches[2]];j<o.batches[o.batches[3]];j++){
            const auto& r=o.rows[j];
            if(!(r.id[3]&0x80000000u))continue;
            for(unsigned k=0;k<3;k++)height=std::max(height,pos(o.vertices[o.split+r.id[k]]).y);
            area+=1./(r.u[3]*(r.id[3]&3u));
        }
        return {height,area};
    }

    // Offsets live in a skin triangle's basis. Translate the entire
    // trouser, including both legs and the fork, in mannequin space.
    void place(Outfit& o,const Layout& model,double rise,bool simulation)const{
        for(unsigned i=o.split;i<o.vertices.size();i++){
            auto& v=o.vertices[i];
            v.start[1]+=float(rise);
            if(!simulation)continue;
            auto id=v.bind;
            bool hand=id[3]==0&&(model.distalArm[id[0]]||model.distalArm[id[1]]||model.distalArm[id[2]]);
            if(!hand&&!rise)continue;
            auto q=pos(v);
            if(hand){
                // streetwear's nearest triangle can be a finger at hip
                // height. Only a pelvis or leg may carry a bottom at reset.
                double best=INFINITY;
                for(auto& item:model.items){
                    auto t=item.triangle;
                    if(t.part!=1||item.area<=0)continue;
                    auto delta=item.center-q;
                    double d=dot(delta,delta);
                    if(d>=best)continue;
                    best=d;
                    id[0]=t.a;id[1]=t.b;id[2]=t.c;id[3]=t.part;
                }
            }
            const auto& section=skin[id[3]];
            auto a=section[id[0]],x=section[id[1]]-a,z=cross(x,section[id[2]]-a);
            if(norm(z)==0)throw std::runtime_error("Degenerate trouser support");
            x=x*(1/norm(x));z=z*(1/norm(z));
            v.offset[0]=float(dot(q-a,x));
            v.offset[1]=float(dot(q-a,cross(z,x)));
            v.offset[2]=float(dot(q-a,z));
        }
    }

    void apply(Layout& model,bool hasAlternate)const{
        if(hasAlternate&&!alternate.empty()){
            auto [width,length]=measure(skin[0]);
            auto [nextWidth,nextLength]=measure(alternate);
            if(width>0&&length>0&&nextWidth>0&&nextLength>0){
                model.bustScale=float(nextWidth/width);
                model.strapScale=float(nextLength/length);
            }
        }
        auto& w=model.wardrobe;
        unsigned cord=topCount,denim=topCount;
        for(unsigned k:bottomSource){
            auto& name=w.outfits[k].swatch[1].name;
            if(name=="cord")cord=k;
            if(name=="denim")denim=k;
        }
        if(cord==topCount||denim==topCount)return;
        auto control=[&](unsigned k)->Outfit&{return w.links[k].empty()?w.outfits[k]:w.grids[k];};
        auto [height,area]=belt(control(cord));
        auto [goal,target]=belt(control(denim));
        if(!(area>0&&target>0))throw std::runtime_error("Missing street waistband");
        const double rise=goal-height;
        // Both folded bands have the same 33 mm height. Match their
        // relaxed widths via paper area, leaving the vertical yarn intact.
        const float ratio=float(std::min(1.,target/area));
        bool nativeTop=std::any_of(w.outfits.begin(),w.outfits.end(),[](const Outfit& o){
            return o.swatch[0].breakWork>0;
        });
        for(unsigned k:bottomSource){
            auto& surface=w.outfits[k];
            bool mapped=!w.links[k].empty();
            bool native=nativeTop||!mapped||surface.swatch[1].breakWork>0;
            double lift=k==cord?rise:0.;
            place(surface,model,lift,native);
            if(mapped)place(w.grids[k],model,lift,true);
            if(k!=cord)continue;
            for(auto* o:{&surface,&w.grids[k]}){
                if(o->batches.empty())continue;
                for(unsigned j=o->batches[o->batches[2]];j<o->batches[o->batches[3]];j++){
                    auto& r=o->rows[j];
                    if(r.id[3]&0x80000000u)for(auto& u:r.u)u/=ratio;
                }
            }
        }
    }
};

// Brume and Atelier start with complete sewn rings, followed by straps
// and collar inserts. Recover the strip layout before GPU tile renumbering.
struct Knit {
    unsigned around=0,rings=0,firstCup=0;
    bool vNeck=false;
    static double area(const MaterialRow& row){
        return .5/std::abs(double(row.u[1])*row.v[2]-double(row.u[2])*row.v[1]);
    }
    void flatten(Outfit& o,const Design& design){
        if(design.street||design.topOnly)return;
        vNeck=std::string_view(design.id)=="brume_v";
        around=o.indices[1];
        if(!around)return;
        while((rings+1)*2*around<=o.firstFaces){
            auto i=rings*6*around;
            if(o.indices[i]!=rings*around||o.indices[i+1]!=(rings+1)*around)break;
            ++rings;
        }
        if(!rings)return;

        // One flat chart for each side of the bridge. Average the course
        // widths down each column, then walk the column length in V. The
        // same paper vertex is shared by every triangle of the panel.
        std::vector<double> x(around+1),y((rings+1)*around);
        for(unsigned i=0;i<around;i++){
            double width=0;
            for(unsigned j=0;j<=rings;j++){
                unsigned k=j*around+i;
                auto p=pos(o.vertices[k]);
                width+=norm(pos(o.vertices[j*around+(i+1)%around])-p);
                if(j)y[k]=y[k-around]+norm(p-pos(o.vertices[k-around]));
            }
            x[i+1]=x[i]+width/(rings+1);
        }
        auto paper=[&](unsigned i){return V{x[i%around],y[i],0};};
        auto first=o.batches[o.batches[0]],bend=o.batches[o.batches[1]];
        auto last=o.batches[o.batches[2]-1];
        firstCup=rings;
        for(unsigned i=first;i<bend;i++){
            auto& row=o.rows[i];
            if((row.id[3]&3u)!=3u)continue;
            firstCup=std::min(firstCup,std::min({row.id[0],row.id[1],row.id[2]})/around);
            auto a=paper(row.id[0]),b=paper(row.id[1])-a,c=paper(row.id[2])-a;
            double det=b.x*c.y-b.y*c.x;
            if(det==0)throw std::runtime_error("Degenerate knit panel");
            row.u[1]=float(c.y/det);row.u[2]=float(-b.y/det);
            row.v[1]=float(-c.x/det);row.v[2]=float(b.x/det);
            row.u[0]=-row.u[1]-row.u[2];row.v[0]=-row.v[1]-row.v[2];
            row.u[3]=float(1./(3*area(row))); // three sliding plies, no rigid shell
        }
        // Same two half-triangles in series as dress.mechanics. SI bending
        // coefficients at 0, 45 and 90 degrees from patterns.py (micro N m).
        const bool swim=o.swatch[0].name=="swim";
        double across=swim?60.237942:46.237591,bias=swim?58.803211:30.015930;
        double along=swim?51.018833:32.243889;
        for(unsigned i=bend;i<last;i++){
            auto& row=o.rows[i];
            if(row.u[1]!=0)continue;
            auto a=paper(row.id[0]),edge=paper(row.id[1])-a;
            double angle=std::atan2(std::abs(edge.y),std::abs(edge.x))*4/std::numbers::pi;
            double B=(angle<=1?std::lerp(across,bias,angle):std::lerp(bias,along,angle-1))*1e-6;
            double twiceArea=norm(cross(edge,paper(row.id[2])-a))+norm(cross(edge,paper(row.id[3])-a));
            row.u[0]=0;
            row.u[1]=float(twiceArea/(3*3*B*dot(edge,edge)));
        }
    }

    // Adjust only the light garments. The rear panels and neck/bust
    // casings run across U. Straps were cut with U along their length.
    template<class Data>
    void adjust(Data& data,const Layout& body)const{
        for(const auto& f:data.indices){
            if(f.part)continue;
            auto& row=data.rows[f.row];
            bool tape=(row.id[3]&0x80000000u)!=0;
            bool cup=(row.id[3]&3u)==3;
            float u=1,v=1;
            if(f.draw<2*around*rings){
                // Cup changes leave the underlying rib cage alone.
                if(f.draw<2*around*firstCup)continue;
                if(cup)v=body.strapScale;
                u=body.bustScale;
            }else if(tape&&(!vNeck||!(row.id[3]&0x3ffffffcu))){
                // The V's neck loop has extensible stock; its two slings
                // have zero declared extension. Leave the neck loop alone.
                u=body.strapScale;
            }
            for(unsigned j=0;j<3;j++){
                row.u[j]/=u;
                row.v[j]/=v;
            }
            row.u[3]/=u*v;
        }
    }
};
}

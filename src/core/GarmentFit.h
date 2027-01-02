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

    // Same donning support as basics.Envelope. A triangle on the moving
    // bust can turn through the cloth when the exported torso changes.
    // Express those offsets in the stable rib cage frame only at reset.
    void supportTops(Layout& model)const{
        std::vector<bool> chest(joint.size());
        for(auto site:model.chest[0])chest[site.vertex]=true;
        auto trunk=[&](unsigned i){return joint[i]==1&&!chest[i];};
        const Item* support=nullptr;
        for(auto& item:model.items){
            auto t=item.triangle;
            if(t.part||item.area<=0||!trunk(t.a)||!trunk(t.b)||!trunk(t.c))continue;
            if(!support||item.area>support->area)support=&item;
        }
        if(!support)return;
        auto t=support->triangle;
        auto a=skin[0][t.a],x=skin[0][t.b]-a,z=cross(x,skin[0][t.c]-a);
        x=x*(1/norm(x));z=z*(1/norm(z));
        auto& w=model.wardrobe;
        for(unsigned k=0;k<topCount;k++){
            if(tops[k].topOnly)continue;
            for(auto* o:{&w.outfits[k],&w.grids[k]})for(unsigned i=0;i<o->split;i++){
                auto& v=o->vertices[i];
                auto id=v.bind;
                if(id[3]||!(chest[id[0]]||chest[id[1]]||chest[id[2]]))continue;
                id[0]=t.a;id[1]=t.b;id[2]=t.c;
                auto d=pos(v)-a;
                v.offset[0]=float(dot(d,x));
                v.offset[1]=float(dot(d,cross(z,x)));
                v.offset[2]=float(dot(d,z));
            }
        }
    }

    void apply(Layout& model,bool hasAlternate)const{
        supportTops(model);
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

// Recut the two legacy collections in paper space before tile numbering.
// Keep the sewn topology, draw UVs, calipers and separate donning envelope.
struct Knit {
    // Half-inch squares and the two half-panel widths from basics.py.
    static constexpr double pitch=.0254/2,teeFront=14*pitch,teeBack=12*pitch;
    static constexpr double tankFront=13*pitch,tankBack=11*pitch,taper=2*pitch;
    static constexpr double ease=.85; // brume.waist_ease for finished casings
    static constexpr unsigned tape=0x80000000u;
    unsigned around=0,rings=0,firstCup=0;
    bool vNeck=false;

    static double area(const MaterialRow& r){
        return .5/std::abs(double(r.u[1])*r.v[2]-double(r.u[2])*r.v[1]);
    }
    static void chart(MaterialRow& r,V a,V b,V c){
        b=b-a;c=c-a;
        double det=b.x*c.y-b.y*c.x;
        if(det==0)throw std::runtime_error("Degenerate knit panel");
        r.u[1]=float(c.y/det);r.u[2]=float(-b.y/det);
        r.v[1]=float(-c.x/det);r.v[2]=float(b.x/det);
        r.u[0]=-r.u[1]-r.u[2];r.v[0]=-r.v[1]-r.v[2];
        r.u[3]=float(1./((r.id[3]&3u)*area(r)));
    }

    // Face order is the order of the sewn quads. Material rows were
    // independently coloured for the GPU, so match by oriented edge.
    using Edge=std::pair<unsigned,unsigned>;
    using Rows=std::map<Edge,MaterialRow*>;
    static void quad(Outfit& o,const Rows& rows,unsigned f,V a,V b,V c,V d){
        auto ids=o.indices.data()+3*f;
        chart(*rows.at({ids[0],ids[1]}),a,b,c);
        chart(*rows.at({ids[3],ids[4]}),a,c,d);
    }

    void light(Outfit& o,const Rows& rows,const Design& design){
        vNeck=std::string_view(design.id)=="brume_v";
        around=o.indices[1];
        if(!around)throw std::runtime_error("Missing knit circumference");
        while((rings+1)*2*around<=o.firstFaces){
            auto i=rings*6*around;
            if(o.indices[i]!=rings*around||o.indices[i+1]!=(rings+1)*around)break;
            ++rings;
        }
        firstCup=rings;
        for(unsigned j=0;j<rings;j++){
            auto i=6*around*j;
            for(unsigned k=0;k<around;k++,i+=6){
                auto& r=*rows.at({o.indices[i],o.indices[i+1]});
                if((r.id[3]&3u)==3u){firstCup=j;break;}
            }
            if(firstCup!=rings)break;
        }
        if(firstCup==rings)throw std::runtime_error("Missing knit front");
        // One quarter turn is a half-panel. No bust arc in either axis.
        // Keep the cradle below the cups and the height of the neckline.
        // Brume and Atelier use detail subdivisions per half-inch binding.
        const unsigned side=around/4;
        const unsigned trim=around/(o.swatch[0].name=="swim"?40u:56u);
        auto height=[&](unsigned i){
            return pos(o.vertices[rings*around+i]).y-pos(o.vertices[firstCup*around+i]).y;
        };
        for(unsigned i=0;i<around;i++){
            unsigned k=(i+1)%around;
            bool front=std::min(i,around-1-i)<side;
            double width=(front?tankFront:tankBack)/side;
            double h=height(i),next=height(k);
            for(unsigned j=firstCup;j<rings;j++){
                unsigned f=2*(j*around+i);
                double lo=double(j-firstCup)/(rings-firstCup),hi=double(j+1-firstCup)/(rings-firstCup);
                V a{0,lo*h,0},b{0,hi*h,0},c{width,hi*next,0},d{width,lo*next,0};
                if(j+trim>=rings){
                    // Close the upper elastic across the front too, including
                    // Brume HD. Follow the sloped neckline along the tape.
                    auto tangent=(c-b)+(d-a);
                    tangent=tangent*(1/norm(tangent));
                    auto turn=[&](V p){return V{ease*dot(p,tangent),cross(tangent,p).z,0};};
                    a=turn(a);b=turn(b);c=turn(c);d=turn(d);
                    for(unsigned face:{f,f+1}){
                        auto t=o.indices.data()+3*face;
                        rows.at({t[0],t[1]})->id[3]|=tape;
                    }
                }
                quad(o,rows,f,a,b,c,d);
            }
        }
    }

    // streetwear.upper emits 13 and 8 columns per half, 9 courses
    // below the pit and 8 above it, then the sleeves and rolled collar.
    static void shirt(Outfit& o,const Rows& rows,const Design& design){
        bool longSleeve=std::string_view(design.id)=="intello";
        unsigned res=(o.indices[1]-1)/26;
        if(!res||o.indices[1]!=26*res+1)throw std::runtime_error("Unknown street shirt");
        unsigned edge=9*res,top=edge+8*res,face=0;
        // Original pit, shoulder, neck and scoop dimensions in metres.
        constexpr double pit=1.164,shoulder=1.365,tip=.119;
        const double collar=longSleeve?.048:.076;
        double hem=pos(o.vertices[o.indices[0]]).y;
        for(bool front:{true,false}){
            unsigned half=(front?13:8)*res,neck=half-5*res;
            double width=front?teeFront:teeBack;
            auto point=[&](unsigned i,unsigned j){
                double t=double(i)/half-1;
                if(j<=edge){
                    double s=double(j)/edge;
                    return V{t*(width-taper*(1-s)),std::lerp(hem,pit,s),0};
                }
                double s=double(j-edge)/(top-edge);
                double col=std::abs(t)*half;
                double x=col<=neck?collar*col/neck:std::lerp(collar,tip,(col-neck)/(half-neck));
                double end=shoulder;
                if(col<neck){
                    double u=col/neck;
                    if(longSleeve)end+=.012*(1-u*u);
                    else if(front)end-=.170*std::pow(std::cos(std::numbers::pi*u/2),1.5);
                    else end-=.026*(1-u*u);
                }
                return V{std::lerp(std::copysign(x,t),width*t,(1-s)*(1-s)),std::lerp(pit,end,s),0};
            };
            for(unsigned j=0;j<top;j++)for(unsigned i=0;i<2*half;i++,face+=2){
                unsigned left=front?i:2*half-i,right=front?i+1:left-1;
                quad(o,rows,face,point(left,j),point(left,j+1),point(right,j+1),point(right,j));
            }
        }
    }

    // Recover the two incident half-triangles in their own grain frames.
    // As in dress.mechanics, add their compliances in series. Each ply
    // slides in bending. No signed rest angle survives from the old mould.
    static bool swim(const MaterialRow& r){
        // XPD4 cross-grain draw, in hundredths of a percent (patterns.py).
        return ((r.id[3]>>2)&0x3fffu)==5080;
    }
    static Point halfHinge(const MaterialRow& r,unsigned vertex){
        V b{r.v[2],-r.u[2],0},c{-r.v[1],r.u[1],0};
        auto edge=vertex==r.id[0]?b:vertex==r.id[1]?c-b:c*(-1.);
        double angle=std::atan2(std::abs(edge.y),std::abs(edge.x))*4/std::numbers::pi;
        // Measured bending at 0, 45, 90 degrees, micro N m (patterns.py).
        double across=swim(r)?60.237942:46.237591,bias=swim(r)?58.803211:30.015930;
        double along=swim(r)?51.018833:32.243889;
        double B=(angle<=1?std::lerp(across,bias,angle):std::lerp(bias,along,angle-1))*1e-6;
        double twiceArea=2*area(r);
        return {twiceArea*norm(edge),twiceArea/(B*(r.id[3]&3u))};
    }

    void flatten(Outfit& o,const Design& design){
        if(design.topOnly)return; // Lagon and Cerise already have flat panels
        auto first=o.batches[o.batches[0]],bend=o.batches[o.batches[1]];
        auto last=o.batches[o.batches[2]-1];
        Rows rows;
        std::vector<double> oldArea(bend-first);
        for(unsigned i=first;i<bend;i++){
            auto& r=o.rows[i];
            oldArea[i-first]=area(r);
            for(unsigned j=0;j<3;j++)rows[{r.id[j],r.id[(j+1)%3]}]=&r;
        }
        if(design.street)shirt(o,rows,design);
        else light(o,rows,design);

        // Only the paper changed. Update lumped masses by the actual change
        // in area, including mixed rib/swim seams and folded pieces. Material
        // densities in kg/m² from patterns.py (cable uses the rib base).
        std::vector<double> delta(o.split);
        std::vector<bool> changed(bend-first);
        for(unsigned i=first;i<bend;i++){
            auto& r=o.rows[i];
            double diff=area(r)-oldArea[i-first];
            if(diff==0&&r.u[3]!=0)continue;
            changed[i-first]=true;
            double mass=diff*(swim(r)?.204:.276)*(r.id[3]&3u)/3;
            for(unsigned k=0;k<3;k++)delta[r.id[k]]+=mass;
        }
        for(unsigned i=0;i<o.split;i++)if(delta[i]!=0){
            auto& inv=o.vertices[i].inverseMass;
            inv=float(1./(1./inv+delta[i]));
        }
        for(unsigned i=bend;i<last;i++){
            auto& r=o.rows[i];
            auto a=r.id[0],b=r.id[1];
            auto l=rows.at({a,b}),h=rows.at({b,a});
            if(r.u[1]!=0&&!changed[l-&o.rows[first]]&&!changed[h-&o.rows[first]])continue;
            auto [d,u]=halfHinge(*l,a);
            auto [e,v]=halfHinge(*h,b);
            r.u[0]=0;
            r.u[1]=float((u+v)/(3*d*e));
        }
    }

    // Keep one front block. Adjust the rear and the shoulder take-up
    // for the smaller export without changing the collar or cradle.
    template<class Data>
    void adjust(Data& data,const Layout& body)const{
        for(const auto& f:data.indices){
            if(f.part)continue;
            auto& row=data.rows[f.row];
            float u=1;
            if(f.draw<2*around*rings){
                if(f.draw<2*around*firstCup)continue;
                unsigned i=(f.draw/2)%around;
                if(std::min(i,around-1-i)<around/4)continue;
                u=std::min(1.f,body.bustScale);
            }else if((row.id[3]&tape)&&(!vNeck||!(row.id[3]&0x3ffffffcu))){
                // Only the two V slings have zero declared extension.
                u=std::min(1.f,body.strapScale);
            }
            for(auto& x:row.u)x/=u;
        }
    }
};
}

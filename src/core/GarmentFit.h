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
inline bool moulded(const Design& d){
    std::string_view id=d.id;
    return id=="brume_realhd"||id=="brume_v"||id=="iris";
}

// brume.upper and front_v sew a closed body, then a collar, then two
// straight slings. Their width is one half-inch in both sewing grids.
struct BrumeV {
    unsigned n,rails,top,neck;
    explicit BrumeV(const Outfit& o):n(o.indices[1]),rails(n/56),top(13*rails),neck((top+1)*n){
        // 56 columns, one course under the cups and twelve above.
        if(!rails||neck>=o.split||2*n*top>=o.firstFaces)
            throw std::runtime_error("Invalid Brume V grid");
    }
    bool landing(const MaterialRow& r)const{
        // The last folded course joins each sling to the mould. Keeping
        // this tab elastic would leave a gap in the load path.
        unsigned start=(n/4-rails)/2;
        for(unsigned j=0;j<3;j++){
            unsigned k=r.id[j],i=k%n,col=std::min(i,n-i);
            if(k>=neck||k/n<top-rails||col<start||col>start+rails)return false;
        }
        return true;
    }

    // Each rail runs directly from a stitch on the new cup to a stitch
    // on the unchanged collar. Read both ends from the actual seam IDs.
    template<class Place>
    void slings(const Outfit& o,const std::vector<PatternVertex>& out,Place place)const{
        unsigned f=2*n*top;
        auto collar=o.indices.data()+3*f;
        unsigned width=collar[1]-collar[0];
        f+=2*width*rails;
        unsigned end=neck+width*(rails+1);
        for(unsigned side=0;side<2;side++){
            auto first=f;
            do{
                if(f+2*rails>o.firstFaces)throw std::runtime_error("Incomplete Brume V sling");
                f+=2*rails;
            }while(o.indices[3*(f-2*rails)+1]>=end);
            unsigned spans=(f-first)/(2*rails);
            for(unsigned i=0;i<=rails;i++){
                auto ids=[&](unsigned j){
                    return o.indices.data()+3*(first+2*(j*rails+std::min(i,rails-1)));
                };
                // Quad corners [a,b,c,d] are stored as [a,b,c,a,c,d].
                auto a=pos(out[ids(0)[i==rails?5:0]]);
                auto b=pos(out[ids(spans-1)[i==rails?2:1]]);
                for(unsigned j=1;j<spans;j++)
                    place(ids(j)[i==rails?5:0],a+(b-a)*(double(j)/spans));
            }
        }
    }
};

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
            if(tops[k].topOnly||moulded(tops[k]))continue;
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

    void prepareCuts(Layout& model,bool hasAlternate)const;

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
        prepareCuts(model,hasAlternate);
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

    void light(Outfit& o,const Rows& rows){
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
                    // Follow the sloped neckline along the existing tape.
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
        constexpr double pit=1.164,shoulder=1.365;
        // Artiste gets the five-square shoulder of the working Lagon tee.
        // Keep its own scoop and the sleeve crown sewn to each armhole.
        const double collar=longSleeve?.048:5*pitch,tip=longSleeve?.119:10*pitch;
        double hem=pos(o.vertices[o.indices[0]]).y;
        for(bool front:{true,false}){
            unsigned half=(front?13:8)*res,neck=half-5*res;
            double width=front?teeFront:teeBack;
            // Walk each physical sleeve seam from the pit. The two edges
            // of the seam must agree in paper space, including the turn
            // over the shoulder. A vertical projection loses that turn.
            std::array<std::vector<double>,2> walk;
            if(!longSleeve)for(unsigned side=0;side<2;side++){
                auto& d=walk[side];
                d.resize(top-edge+1);
                for(unsigned j=edge;j<top;j++){
                    unsigned k=(side==unsigned(front))?2*half-1:0;
                    auto ids=o.indices.data()+3*(face+2*(2*half*j+k));
                    unsigned a=ids[k?5:0],b=ids[k?2:1];
                    if(!k)std::swap(a,b); // directed edge on the sleeve
                    const auto& r=*rows.at({a,b});
                    d[j+1-edge]=d[j-edge]+halfHinge(r,a).first;
                }
            }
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
                if(!longSleeve){
                    const auto& d=walk[i>half];
                    double arc=d.back(),dx=width-tip;
                    double rise=std::sqrt(std::max(0.,arc*arc-dx*dx));
                    double blend=std::min(1.,col/neck);
                    double along=d[j-edge]/arc;
                    double armX=std::lerp(width,tip,along);
                    double innerX=std::lerp(x,width*std::abs(t),(1-s)*(1-s));
                    double depth=front?.170*std::pow(std::cos(std::numbers::pi*blend/2),1.5):.026*(1-blend*blend);
                    double y=std::lerp((shoulder-pit)*s,rise*along,blend)-depth*s;
                    // Blend only across the shoulder strip, keeping the
                    // centre scoop and the exact cap length at its ends.
                    double shoulderPart=std::max(0.,(col-neck)/(half-neck));
                    double innerArm=std::lerp(tip,width,(1-s)*(1-s));
                    return V{std::copysign(innerX+shoulderPart*(armX-innerArm),t),pit+y,0};
                }
                if(col<neck){
                    double u=col/neck;
                    end+=.012*(1-u*u);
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

    static void supportV(Outfit& o){
        BrumeV grid(o);
        // The XPD4 extension bits are cutting allowances only. membrane()
        // uses u.w for compliance, including the tape contribution. Set it
        // to zero without locking hinges or pinning anything to the body.
        auto first=o.batches[o.batches[0]],end=o.batches[o.batches[1]];
        for(unsigned j=first;j<end;j++){
            auto& r=o.rows[j];
            if(std::max({r.id[0],r.id[1],r.id[2]})<grid.neck){
                if(!grid.landing(r))continue;
                // This section used to be cut as a gathered elastic. Use
                // its sewn dimensions before making it non-extensible.
                auto a=pos(o.vertices[r.id[0]]);
                auto b=pos(o.vertices[r.id[1]])-a,c=pos(o.vertices[r.id[2]])-a;
                auto x=b*r.u[1]+c*r.u[2],normal=cross(b,c);
                if(!norm(x)||!norm(normal))throw std::runtime_error("Degenerate Brume V tab");
                x=x*(1/norm(x));
                auto y=cross(normal*(1/norm(normal)),x);
                auto old=area(r);
                chart(r,{},{dot(b,x),dot(b,y),0},{dot(c,x),dot(c,y),0});
                // Same folded rib as brume.upper, kg/m² from patterns.py.
                double dm=(area(r)-old)*.276*(r.id[3]&3u)/3;
                for(unsigned k=0;k<3;k++){
                    auto& inv=o.vertices[r.id[k]].inverseMass;
                    inv=float(1./(1./inv+dm));
                }
            }
            r.id[3]&=tape|3u;
            r.u[3]=0;
        }
    }

    void flatten(Outfit& o,const Design& design){
        if(std::string_view(design.id)=="brume_v"){
            supportV(o);
            return;
        }
        if(design.topOnly||moulded(design))return; // archived shells retain their original cut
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
        else light(o,rows);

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
            }else if(row.id[3]&tape){
                u=std::min(1.f,body.strapScale);
            }
            for(auto& x:row.u)x/=u;
        }
    }
};

// Replace only the initial position, in the basis consumed by Dress.
// The binding is discarded as soon as the cloth has been donned.
inline void locate(PatternVertex& v,V q,const std::vector<V>& skin){
    auto id=v.bind;
    auto a=skin[id[0]],x=skin[id[1]]-a,z=cross(x,skin[id[2]]-a);
    if(!norm(z))return;
    x=x*(1/norm(x));z=z*(1/norm(z));
    v.start[0]=float(q.x);v.start[1]=float(q.y);v.start[2]=float(q.z);
    v.offset[0]=float(dot(q-a,x));
    v.offset[1]=float(dot(q-a,cross(z,x)));
    v.offset[2]=float(dot(q-a,z));
}

// Cut the two sides independently from the centre front to centre back.
// Like brume.front_block, include the sagittal intersections so the
// closing edge of the hull cannot span both cups.
struct Section {
    std::vector<Point> points;
    std::vector<V> path;
    std::vector<double> distance;
    void finish(){
        std::sort(points.begin(),points.end());
        points.erase(std::unique(points.begin(),points.end()),points.end());
        if(points.empty()||points.front().first!=0)return;
        auto append=[&](Point p,size_t start){
            V q{p.first,0,p.second};
            while(path.size()>=start+2){
                auto a=path[path.size()-2],b=path.back();
                if(cross(b-a,q-b).y<0)break;
                path.pop_back();
            }
            path.push_back(q);
        };
        for(auto p:points)append(p,0);
        auto pivot=path.size()-1;
        for(size_t j=points.size()-1;j>0;){
            auto p=points[--j];append(p,pivot);
            if(p.first==0)break;
        }
        distance.push_back(0);
        for(size_t i=1;i<path.size();i++)distance.push_back(distance.back()+norm(path[i]-path[i-1]));
    }
    V at(double fraction)const{
        double s=fraction*distance.back();
        auto end=std::lower_bound(distance.begin()+1,distance.end(),s);
        if(end==distance.end())return path.back();
        auto j=size_t(end-distance.begin());
        return path[j-1]+(path[j]-path[j-1])*((s-distance[j-1])/(distance[j]-distance[j-1]));
    }
};
using Sections=std::map<double,std::array<Section,2>>;
inline void slice(Sections& cuts,const Layout& model,const Mannequin& fit){
    if(cuts.empty())return;
    auto arm=[&](unsigned i){
        auto j=fit.joint[i];
        return (j>=7&&j<=9)||(j>=13&&j<=15)||j==34||j==35;
    };
    for(auto& item:model.items){
        auto t=item.triangle;
        if(t.part||arm(t.a)||arm(t.b)||arm(t.c))continue;
        V p[]={fit.alternate[t.a],fit.alternate[t.b],fit.alternate[t.c]};
        double low=std::min({p[0].y,p[1].y,p[2].y}),high=std::max({p[0].y,p[1].y,p[2].y});
        if(high<=cuts.begin()->first||low>cuts.rbegin()->first)continue;
        for(auto it=cuts.lower_bound(low);it!=cuts.end()&&it->first<high;++it){
            double y=it->first;
            V segment[2];unsigned count=0;
            for(unsigned j=0;j<3;j++){
                auto a=p[j],b=p[(j+1)%3];
                if((a.y>y)==(b.y>y))continue;
                auto q=a+(b-a)*((y-a.y)/(b.y-a.y));
                segment[count++]=q;
                it->second[q.x<0].points.emplace_back(std::abs(q.x),q.z);
            }
            if(count!=2)continue;
            auto a=segment[0],b=segment[1];
            if((a.x<0)==(b.x<0)&&a.x!=0&&b.x!=0)continue;
            double z=a.x==b.x?a.z:a.z-a.x*(b.z-a.z)/(b.x-a.x);
            for(auto& side:it->second)side.points.emplace_back(0,z);
        }
    }
    for(auto& level:cuts)for(auto& side:level.second)side.finish();
}

// Both patterns have 56 columns in the control mesh. The number of
// subdivisions is also the number of intervals across a Brume strap.
inline std::vector<PatternVertex> sizeMould(const Outfit& o,const Mannequin& fit,
                                             const Layout& model,const Design& design){
    bool vNeck=std::string_view(design.id)=="brume_v";
    bool brume=vNeck||std::string_view(design.id)=="brume_realhd";
    auto n=o.indices[1],res=n/56;
    auto base=(brume?1u:4u)*res,top=base+(brume?12u:11u)*res;
    if(!res||(top+1)*n>o.split)throw std::runtime_error("Unknown bust grid");
    std::vector<PatternVertex> out(o.vertices.begin(),o.vertices.begin()+o.split);
    Sections cuts;
    for(unsigned k=base*n;k<(top+1)*n;k++)cuts.try_emplace(pos(out[k]).y);
    slice(cuts,model,fit);
    auto place=[&](unsigned k,V q){
        auto& v=out[k];
        locate(v,q,v.bind[3]?fit.skin[v.bind[3]]:fit.alternate);
    };
    for(unsigned k=base*n;k<(top+1)*n;k++){
        auto q=pos(out[k]);
        unsigned i=k%n,col=std::min(i,n-i);
        auto& level=cuts.at(q.y)[i>n/2];
        if(level.path.size()<3||level.distance.back()<=0)continue;
        auto centre=(level.path.front()+level.path.back())*.5;
        double fraction=double(col)/(n/2);
        if(vNeck){
            // Preserve the half-inch landing in brume.upper.sample on a
            // smaller section too. Keep the other panel seams in place.
            unsigned start=(n/4-res)/2,end=start+res;
            double centreLine=double(start+end)/n;
            double halfWidth=Knit::pitch/(2*level.distance.back());
            if(col<start)fraction=(centreLine-halfWidth)*col/start;
            else if(col<=end)fraction=centreLine+halfWidth*(2.*(col-start)/res-1);
            else if(col<n/4)fraction=std::lerp(centreLine+halfWidth,.5,double(col-end)/(n/4-end));
        }
        auto point=level.at(fraction);
        auto radial=point-centre;
        if(norm(radial)>0)point=point+radial*(out[k].radius/norm(radial));
        if(i>n/2)point.x=-point.x;
        point.y=q.y;
        place(k,point);
    }
    if(vNeck){
        BrumeV(o).slings(o,out,place);
    }else if(brume){
        // Carry each strap landing to its new cup and back seam. The
        // shoulder summit, collar and cross links stay at their old sites.
        auto length=24*res;
        for(unsigned side=0;side<2;side++)for(unsigned rail=0;rail<=res;rail++){
            std::vector<unsigned> path;
            auto first=2*(n*top+side*length*res);
            for(unsigned j=0;j<length;j++){
                auto ids=o.indices.data()+3*(first+2*(j*res+std::min(rail,res-1)));
                if(!j)path.push_back(ids[rail==res?5:0]);
                path.push_back(ids[rail==res?2:1]);
            }
            std::vector<double> d(length+1);
            unsigned crown=0;
            for(unsigned j=1;j<=length;j++){
                auto q=pos(o.vertices[path[j]]);
                d[j]=d[j-1]+norm(q-pos(o.vertices[path[j-1]]));
                if(q.y>pos(o.vertices[path[crown]]).y)crown=j;
            }
            for(unsigned j=1;j<length;j++){
                auto end=j<crown?0u:length;
                auto delta=pos(out[path[end]])-pos(o.vertices[path[end]]);
                double span=d[end]-d[crown];
                if(span!=0)place(path[j],pos(o.vertices[path[j]])+delta*((d[j]-d[crown])/span));
            }
        }
    }
    return out;
}

// The old max(arch, gusset rise) left a horizontal shelf followed by a
// corner over each thigh. Start the curve at the sewn gusset edge and
// meet the side seam horizontally. Sample along the existing panel so
// that the turn also follows the thigh in depth.
inline std::vector<PatternVertex> legs(const Outfit& o,const Mannequin& fit){
    std::vector<PatternVertex> out(o.vertices.begin()+o.split,o.vertices.end());
    auto ids=o.indices.data()+3*o.firstFaces;
    unsigned n=ids[1]-o.split,rows=0,faces=unsigned(o.indices.size()/3)-o.firstFaces;
    if(!n)return {};
    while(2*n*(rows+1)<=faces&&ids[6*n*rows]==o.split+n*rows&&
          ids[6*n*rows+1]==o.split+n*(rows+1))++rows;
    if(!rows||2*n*rows>=faces)return {};
    unsigned seam=ids[6*n*rows]-o.split,side=n/4;
    if(seam>=side)return {};
    unsigned waist=rows;
    for(unsigned j=o.batches[o.batches[2]];j<o.batches[o.batches[3]];j++){
        auto& r=o.rows[j];
        if(!(r.id[3]&Knit::tape))continue;
        unsigned low=std::min({r.id[0],r.id[1],r.id[2]});
        // The centre-front column never belongs to either leg tape.
        if(low%n==0&&low/n<rows)waist=std::min(waist,low/n);
    }
    if(!waist)return {};
    for(unsigned mirror:{0u,1u}){
        auto column=[&](unsigned i){return mirror?n-i:i;};
        auto p=[&](unsigned i,unsigned j){return pos(o.vertices[o.split+column(i)+j*n]);};
        double start=p(seam,0).y,end=p(side,0).y;
        for(unsigned i=seam+1;i<side;i++){
            double t=double(i-seam)/(side-seam);
            double y=std::lerp(start,end,std::sin(t*std::numbers::pi/2));
            double lift=y-p(i,0).y;
            if(lift<=0||y>=p(i,waist).y)continue;
            for(unsigned j=0;j<waist;j++){
                auto& v=out[column(i)+j*n];
                double target=p(i,j).y+lift*(1-double(j)/waist);
                unsigned k=j;
                while(k+1<waist&&p(i,k+1).y<target)++k;
                auto a=p(i,k),b=p(i,k+1);
                if(b.y>a.y)locate(v,a+(b-a)*((target-a.y)/(b.y-a.y)),fit.skin[v.bind[3]]);
            }
        }
    }
    return out;
}

inline void Mannequin::prepareCuts(Layout& model,bool hasAlternate)const{
    auto& w=model.wardrobe;
    bool changed=hasAlternate&&!alternate.empty()&&std::any_of(model.chest[0].begin(),model.chest[0].end(),
        [&](auto site){return norm(alternate[site.vertex]-skin[0][site.vertex])>0;});
    for(unsigned i=0;i<topCount;i++){
        if(!changed||!moulded(tops[i]))continue;
        auto& target=model.mould18[i];
        target.surface=sizeMould(w.outfits[i],*this,model,tops[i]);
        if(!w.links[i].empty())target.grid=sizeMould(w.grids[i],*this,model,tops[i]);
    }
    for(unsigned i:bottomSource){
        if(tops[i].street)continue;
        auto& target=model.legOpening[i];
        target.surface=legs(w.outfits[i],*this);
        if(!w.links[i].empty())target.grid=legs(w.grids[i],*this);
    }
}

// Transfer the original grain and ease to the new sewing surface. Resolve
// the new triangle in the old triangle's orthonormal edge frame, then map
// those coordinates into the original paper chart. A moulded cup therefore
// acquires the new 3D metric, while a tensioned tape keeps its initial draw.
inline void recut(Outfit& o,unsigned part,const std::vector<PatternVertex>& replacement){
    if(replacement.empty())return;
    unsigned offset=part?o.split:0;
    unsigned count=part?unsigned(o.vertices.size())-o.split:o.split;
    if(replacement.size()!=count)throw std::runtime_error("Incompatible textile grid");
    auto before=[&](unsigned i){return pos(o.vertices[offset+i]);};
    auto after=[&](unsigned i){return pos(replacement[i]);};
    std::vector<bool> moved(count);
    for(unsigned i=0;i<count;i++)moved[i]=norm(after(i)-before(i))>0;
    auto first=o.batches[o.batches[2*part]],bend=o.batches[o.batches[2*part+1]];
    auto last=o.batches[part?o.batches.back():o.batches[2]-1];
    Knit::Rows rows;
    std::vector<double> delta(count);
    for(unsigned i=first;i<bend;i++){
        auto& r=o.rows[i];
        for(unsigned j=0;j<3;j++)rows[{r.id[j],r.id[(j+1)%3]}]=&r;
        auto a=r.id[0],b=r.id[1],c=r.id[2];
        if(!moved[a]&&!moved[b]&&!moved[c])continue;
        auto e=before(b)-before(a),f=before(c)-before(a);
        auto g=after(b)-after(a),h=after(c)-after(a);
        double l=norm(e),m=norm(g),s=norm(cross(e,f)),t=norm(cross(g,h));
        if(!(s>0&&t>0))continue;
        double old=Knit::area(r);
        double det=double(r.u[1])*r.v[2]-double(r.v[1])*r.u[2];
        V u=V{r.v[2],-r.u[2],0}*(1/det),v=V{-r.v[1],r.u[1],0}*(1/det);
        V second=u*(dot(g,h)/(l*m))+(v-u*(dot(e,f)/(l*l)))*(t*l/(s*m));
        bool shell=r.u[3]==0;
        Knit::chart(r,{},u*(m/l),second);
        if(shell)r.u[3]=0;
        double mass=(Knit::area(r)-old)*(Knit::swim(r)?.204:.276)*(r.id[3]&3u)/3;
        for(auto j:{a,b,c})delta[j]+=mass;
    }
    for(unsigned i=bend;i<last;i++){
        auto& r=o.rows[i];
        auto a=r.id[0],b=r.id[1],c=r.id[2],d=r.id[3];
        if(!moved[a]&&!moved[b]&&!moved[c]&&!moved[d])continue;
        if(r.u[1]==0){
            auto edge=after(b)-after(a);
            auto n=cross(edge,after(c)-after(a)),v=cross(after(d)-after(a),edge);
            if(norm(edge)>0)r.u[0]=float(std::atan2(dot(edge,cross(n,v))/norm(edge),dot(n,v)));
        }else{
            auto [x,u]=Knit::halfHinge(*rows.at({a,b}),a);
            auto [y,v]=Knit::halfHinge(*rows.at({b,a}),b);
            r.u[1]=float((u+v)/(3*x*y));
        }
    }
    std::copy(replacement.begin(),replacement.end(),o.vertices.begin()+offset);
    for(unsigned i=0;i<count;i++)if(delta[i]!=0){
        auto& inv=o.vertices[offset+i].inverseMass;
        inv=float(1./(1./inv+delta[i]));
    }
}

inline void fitLower(Wardrobe::Pair& pair,const Layout& model,unsigned index){
    unsigned k=bottomSource[index/topCount];
    auto& cut=pair.cut;
    auto& alternate=model.legOpening[k];
    if(!alternate.surface.empty()){
        recut(cut,1,pair.binding.empty()?alternate.surface:alternate.grid);
        std::copy(alternate.surface.begin(),alternate.surface.end(),pair.visual.vertices.begin()+pair.visual.split);
    }
    if(cut.swatch[1].name!="cord")return;
    // streetwear.trousers reserves sqrt(draw) for movement. Use the
    // remaining half of the declared cross-grain draw on the heavy trouser.
    // The XPD4 field stores hundredths of one percent. U alone runs around
    // the belt. The rise, fork, legs and vertical grain do not change.
    for(unsigned j=cut.batches[cut.batches[2]];j<cut.batches[cut.batches[3]];j++){
        auto& r=cut.rows[j];
        if(!(r.id[3]&Knit::tape))continue;
        float draw=1+float((r.id[3]>>2)&0x3fffu)/10000.f;
        for(auto& u:r.u)u*=std::sqrt(draw);
    }
}
}

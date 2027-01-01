#pragma once
#include "HairScalp.h"
#include "HairStyle.h"
#include <numbers>
#include <limits>
namespace OASIS::Hair02 {
// All contact and mesh positions are in the same moving head frame (metres).
// Each guide owns at most one clasp. The path is only used to fit a style,
// never as a spring towards a stored pose.
struct HairClips {
    static constexpr unsigned samples=Scalp::pointsPerGuide;
    struct Point {float x,y,z,w;};
    struct Vertex {Point p,n;};
    struct Rail {V a,b;double width;};
    std::vector<Point> paths;
    std::vector<Vertex> mesh;
    struct Range {unsigned first=0,count=0,held=0;double worst=0;};
    std::array<Range,HairStyle::FitCount> ranges{};
    static size_t pathStart(unsigned style,size_t guides){
        return (style?style-1:0)*guides*samples;
    }
    static double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    static V unit(V a){double d=norm(a);return d>0?a*(1/d):V{};}
    static Point point(V p,double w){return {float(p.x),float(p.y),float(p.z),float(w)};}
    // Surface intersection of a ray with the same support inequalities as
    // the eye-safe scalp, offset by the actual width of the bundle.
    static V shell(const Scalp& s,V p,double gap){
        double inverse=0;
        for(size_t i=1;i<s.headMap.size();i++){
            auto h=s.headMap[i];
            inverse=std::max(inverse,dot(p,{h[0],h[1],h[2]})/(h[3]+gap));
        }
        return inverse>0&&inverse<1?p*(1/inverse):p;
    }
    // Slide a sphere along the mounting axis until it touches the
    // visible mesh. Its radius includes half the requested 0..1 mm gap.
    // The first contact can lie on a face, an edge or a vertex.
    static constexpr double maxGap=.001;
    static V seat(const Scalp& s,V p,V axis,double radius){
        const double r=radius+maxGap/2;
        double high=-std::numeric_limits<double>::infinity();
        auto sphere=[&](V delta,V direction){
            double a=dot(direction,direction),b=dot(delta,direction);
            double disc=b*b-a*(dot(delta,delta)-r*r);
            return disc>=0&&a>0?(std::sqrt(disc)-b)/a:-std::numeric_limits<double>::infinity();
        };
        auto outside=[&](double a,double b,double c){
            return std::min({a,b,c})>r||std::max({a,b,c})< -r;
        };
        for(const auto& f:s.clipSkin){
            V a=f[0]-p,b=f[1]-p,c=f[2]-p;
            if(outside(a.y,b.y,c.y)||(axis.x?outside(a.z,b.z,c.z):outside(a.x,b.x,c.x)))continue;
            if(std::max({dot(a,axis),dot(b,axis),dot(c,axis)})+r<=high)continue;
            V n=unit(cross(b-a,c-a));
            double d=dot(axis,n);
            if(d!=0){
                double h=(dot(a,n)+std::copysign(r,d))/d;
                V q=axis*h;
                if(h>high&&dot(cross(b-a,q-a),n)>=0&&dot(cross(c-b,q-b),n)>=0&&
                   dot(cross(a-c,q-c),n)>=0)high=h;
            }
            for(unsigned j=0;j<3;++j){
                V delta=p-f[j],e=f[(j+1)%3]-f[j];
                high=std::max(high,sphere(delta,axis));
                double len=dot(e,e);
                if(!len)continue;
                double k=dot(delta,e)/len,m=dot(axis,e)/len;
                double h=sphere(delta-e*k,axis-e*m);
                if(h>high&&k+h*m>=0&&k+h*m<=1)high=h;
            }
        }
        if(!std::isfinite(high))throw std::runtime_error("Hair accessory misses visible head");
        return p+axis*high;
    }
    // Settle the short captured span with the two endpoints kinematic.
    // Edge projections use inverse mass zero at the follicle and clasp.
    // Each free point keeps its separating plane during relaxation.
    // The tail remains completely free in the live solver.
    static double relax(const Scalp& s,Point* path,double ds,double diameter,V route){
        double length=path[0].w;
        unsigned pin=unsigned(std::ceil(float(length)/float(ds)));
        if(pin<2||pin>=samples)return 0;
        std::array<V,samples> x{},n{};
        double h[samples]{};
        auto pos=[&](unsigned j){return V{path[j].x,path[j].y,path[j].z};};
        // The material point chosen by ceil can leave nearly one edge
        // of slack. Spread it in a single convex arc instead of buckling
        // a straight seed at the follicle. Solve the regular polygon chord
        // ds*sin(pin*t)/sin(t) = |B-A| by monotone interval subdivision.
        V a=pos(0),b=pos(samples-1),u=unit(b-a),mid=(a+b)*.5;
        V out=unit(mid+route-u*dot(mid+route,u));
        double chord=norm(b-a),lo=0,hi=std::numbers::pi/pin;
        while(chord<pin*ds){
            double t=(lo+hi)/2;
            if(t==lo||t==hi)break;
            if(ds*std::sin(pin*t)>chord*std::sin(t))lo=t;else hi=t;
        }
        double half=chord<pin*ds?(lo+hi)/2:0;
        double radius=half>0?ds/(2*std::sin(half)):0;
        for(unsigned j=0;j<=pin;j++){
            double angle=(2*double(j)-pin)*half;
            x[j]=!j?a:j==pin?b:half==0?a+(b-a)*(double(j)/pin):mid+u*(radius*std::sin(angle))+
                                out*(radius*(std::cos(angle)-std::cos(pin*half)));
            if(!j||j==pin)continue;
            double nearest=-std::numeric_limits<double>::infinity();
            for(size_t i=1;i<s.headMap.size();i++){
                auto plane=s.headMap[i];V normal{plane[0],plane[1],plane[2]};
                double gap=dot(normal,x[j])-plane[3];
                if(gap>nearest){nearest=gap;n[j]=normal;h[j]=plane[3]+diameter/2;}
            }
        }
        auto solve=[&](unsigned j){
            V d=x[j]-x[j-1];
            V dx=unit(d)*((norm(d)-ds)/(unsigned(j>1)+unsigned(j<pin)));
            if(j>1)x[j-1]=x[j-1]+dx;
            if(j<pin)x[j]=x[j]-dx;
        };
        double error=0;
        // Same sweep budget and dimensional tolerance as HairSolve.
        for(unsigned pass=0;pass<(samples+1)/2;pass++){
            for(unsigned j=1;j<=pin;j++)solve(j);
            for(unsigned j=pin;j;j--)solve(j);
            error=0;
            for(unsigned j=1;j<=pin;j++){
                if(j<pin)x[j]=x[j]+n[j]*std::max(0.,h[j]-dot(n[j],x[j]));
                error=std::max(error,std::abs(norm(x[j]-x[j-1])-ds));
            }
            if(error<=diameter/2)break;
        }
        // Keep the actual material nodes. A second uniform interpolation
        // would shorten curved segments even on the reference cut.
        error=0;
        for(unsigned j=0;j<=pin;j++){
            path[j]=point(x[j],j==1?double(pin):length);
            if(j)error=std::max(error,std::abs(norm(pos(j)-pos(j-1))-ds));
        }
        return error;
    }
    // A tube follows the profile of the head. Ring pitch is inherited
    // from the scalp's quarter-turn tessellation.
    void tube(const std::vector<V>& line,double radius,unsigned finish,V axis,bool closed=false){
        constexpr unsigned sides=Scalp::ring/4;
        std::array<Vertex,sides> last{},ring{};
        for(unsigned i=0;i<line.size();i++){
            size_t prev=i?i-1:closed?line.size()-2:0;
            size_t next=i+1<line.size()?i+1:closed?1:i;
            V p=line[i],t=unit(line[next]-line[prev]);
            V u=unit(cross(t,axis)),v=cross(t,u);
            for(unsigned j=0;j<sides;j++){
                double a=j*2*std::numbers::pi/sides;
                V n=u*std::cos(a)+v*std::sin(a);
                ring[j]={point(p+n*radius,finish),point(n,0)};
            }
            for(unsigned j=0;j<sides;j++){
                unsigned k=(j+1)%sides;
                if(i)mesh.insert(mesh.end(),{last[j],last[k],ring[j],ring[j],last[k],ring[k]});
                if(!closed&&(!i||i+1==line.size())){
                    Vertex c{point(p,finish),point(t*(i?1:-1),0)};
                    mesh.insert(mesh.end(),{c,ring[j],ring[k]});
                }
            }
            last=ring;
        }
    }
    // Same frame and pitch for the enamel rim and the brass centerline.
    template<class At>
    void barrette(double span,double width,V axis,At at){
        unsigned steps=unsigned(std::ceil(span/maxGap)),ends=unsigned(std::ceil(width/maxGap));
        std::vector<V> rail;
        for(unsigned j=0;j<steps;j++)rail.push_back(at(double(j)/steps,width/2,width/6));
        for(unsigned j=0;j<ends;j++)rail.push_back(at(1,width*(.5-double(j)/ends),width/6));
        for(unsigned j=0;j<steps;j++)rail.push_back(at(1-double(j)/steps,-width/2,width/6));
        for(unsigned j=0;j<ends;j++)rail.push_back(at(0,width*(double(j)/ends-.5),width/6));
        rail.push_back(rail.front());
        tube(rail,width/6,0,axis,true);
        rail.clear();
        for(unsigned j=0;j<=steps;j++)rail.push_back(at(double(j)/steps,0,width/8));
        tube(rail,width/8,1,axis);
    }
    void capture(const Scalp& s,unsigned style,unsigned g,V anchor,V route={}){
        V q=s.origins[g],prev=q;
        double length=0;
        // For rear clips, steer the initial arc over the crown or around
        // the temple. A straight chord can point through the head center.
        for(unsigned j=1;j<samples;j++){
            double u=double(j)/(samples-1);
            V ray=q+(anchor-q)*u+route*(4*u*(1-u));
            V next=j+1==samples?anchor:shell(s,ray,s.reach[g]*u);
            length+=norm(next-prev);prev=next;
        }
        double ds=s.guides[g].drop/(samples-1);
        if(length<=ds||length>s.guides[g].drop)return;
        auto* path=&paths[pathStart(style,s.guides.size())+g*samples];
        path[0]=point(q,length);
        path[samples-1]=point(anchor,length);
        auto& range=ranges[style];
        range.worst=std::max(range.worst,relax(s,path,ds,s.guides[g].diameter,route));
        ++range.held;
    }
    void build(const Scalp& s,size_t reference=0){
        if(!reference)reference=s.guides.size();
        using Style=HairStyle;
        paths.assign(pathStart(Style::FitCount,s.guides.size()),Point{});
        mesh.clear();ranges={};
        double top=0,breadth=0,nape=std::numeric_limits<double>::max();
        for(size_t i=0;i<reference;i++){
            V p=s.origins[i];
            top=std::max(top,p.y);nape=std::min(nape,p.y);
            breadth=std::max(breadth,std::abs(p.x));
        }
        V ear=(s.earMin+s.earMax)*.5;
        const double gap=*std::max_element(s.reach.begin(),s.reach.begin()+reference);
        // Photo coordinates and landmark sources are in docs/social/Hair02.md.
        // Classic uses the ear center. The new profiles use the visible helix.
        auto profile=[&](double xEar,double yEar,double crown,double height,double facing,
                         double x0,double y0,double x1,double y1,double width){
            double scale=(top-height)/(yEar-crown);
            auto photo=[&](double x,double y){
                return V{0,height+(yEar-y)*scale,ear.z+facing*(x-xEar)*scale};
            };
            return Rail{photo(x0,y0),photo(x1,y1),width*scale};
        };
        auto lateral=[&](unsigned style,Rail bar){
            auto& range=ranges[style];
            range.first=unsigned(mesh.size());
            V d=bar.b-bar.a;
            for(int side:{-1,1}){
                if(style==Style::Asymmetric&&side>0)continue;
                V axis{double(side),0,0};
                barrette(norm(d),bar.width,axis,[&](double u,double shift,double radius){
                    V p=bar.a+d*u+unit(V{0,-d.z,d.y})*shift;
                    return seat(s,p,axis,radius);
                });
                for(unsigned g=0;g<s.guides.size();g++){
                    V q=s.origins[g];
                    if(q.x*side<=0)continue;
                    double low=s.earMax.y,back=bar.a.z;
                    if(style==Style::School){low=ear.y;back=ear.z;}
                    if(q.y<low||q.z>=back)continue;
                    // Leave the locks between the hairline and the front
                    // edge of the ear loose below the part in the photo.
                    if(style==Style::Romantic&&q.z<s.earMin.z&&
                       q.y<top-(top-low)*(35-5)/(83-5))continue;
                    double slot=std::clamp((q.y-low)/(top-low),0.,1.);
                    V p=bar.a+d*slot;
                    capture(s,style,g,seat(s,p,axis,bar.width/8));
                }
            }
            range.count=unsigned(mesh.size())-range.first;
        };
        lateral(Style::Classic,profile(125,94,1,ear.y,-1,159,48,112,25,8));
        lateral(Style::Romantic,profile(171,83,5,s.earMax.y,1,167,74,207,62,9));
        lateral(Style::School,profile(156,102,21,s.earMax.y,1,143,96,169,87,8));
        lateral(Style::Asymmetric,profile(124,95,16,s.earMax.y,-1,129,93,102,75,3));

        auto posterior=[&](unsigned style,double y,double span,double width){
            auto& range=ranges[style];
            range.first=unsigned(mesh.size());
            // One elastic, normal to the outgoing tail. Reserve half a
            // packed bundle inside the rim around the outermost anchors.
            bool pony=style==Style::Pony||style==Style::HighPony;
            V center{};
            if(pony){
                center={0,y,0};
                std::vector<V> band;
                unsigned steps=unsigned(std::ceil(std::numbers::pi*(span+width)/maxGap));
                for(unsigned j=0;j<steps;j++){
                    double a=j*2*std::numbers::pi/steps;
                    V p=center+V{std::cos(a),std::sin(a),0}*((span+width)/2);
                    band.push_back(seat(s,p,{0,0,1},width/2));
                }
                band.push_back(band.front());
                tube(band,width/2,2,{0,0,1},true);
            }else{
                barrette(span,width,{0,0,1},[&](double u,double shift,double radius){
                    return seat(s,{(u-.5)*span,y+shift,0},{0,0,1},radius);
                });
            }
            range.count=unsigned(mesh.size())-range.first;
            for(unsigned g=0;g<s.guides.size();g++){
                V q=s.origins[g];
                if(!pony&&q.y<s.earMax.y)continue;
                // Keep each side on its own half of the clip. The crown
                // collects only two temple sections, leaving the top loose.
                double rank=std::clamp(q.x/breadth,-1.,1.);
                if(style==Style::Crown){
                    if(q.z>=ear.z||std::abs(q.x)<s.earMin.x)continue;
                    rank=std::copysign(std::clamp((top-q.y)/(top-s.earMax.y),0.,1.),q.x);
                }
                V anchor;
                if(pony){
                    // Preserve lateral and vertical ordering through the tie.
                    double row=std::clamp((q.y-y)/(q.y>=y?top-y:y-nape),-1.,1.);
                    V section{rank*std::sqrt(1-row*row/2),row*std::sqrt(1-rank*rank/2),0};
                    anchor=seat(s,center+section*((span-width)/2),{0,0,1},width/2);
                }else anchor=seat(s,{rank*span/2,y,0},{0,0,1},width/8);
                V route{};
                if(q.z<ear.z){
                    // A temple root sweeps around the side, a medial root
                    // passes over the top. Taper the detour continuously
                    // to zero as the follicle reaches the ear plane.
                    V via=style==Style::Crown?V{std::copysign(s.earMax.x,q.x),y,ear.z}
                                             :shell(s,{q.x,q.y,ear.z},gap);
                    double t=(ear.z-q.z)/(anchor.z-q.z);
                    route=(via-(q+anchor)*.5)*(4*t*(1-t));
                }
                capture(s,style,g,anchor,route);
            }
        };
        // Heights relative to the ear, spans relative to the visible
        // head breadth in the corresponding rear views.
        double halfScale=(top-s.earMax.y)/(100-29);
        posterior(Style::HalfUp,s.earMax.y+(100-99)*halfScale,
                  2*breadth*(378-327)/(440-328),9*halfScale);
        double crownScale=(top-s.earMax.y)/(153-58);
        posterior(Style::Crown,s.earMax.y+(153-121)*crownScale,
                  2*breadth*(875-840)/(922-798),12*crownScale);
        // Inner diameter from the combined dry cross-sections at the
        // reference gauge. The cord has the diameter of one packed
        // reference bundle, independent of the active guide resolution.
        double sumSquares=0;
        // One fixed tie for every level. Reserve the centre section,
        // not the size of the entire preallocated drawing buffer.
        for(unsigned i=0;i<Scalp::drawCount(Scalp::middle);++i){
            double diameter=s.roots[Scalp::rootStart(Scalp::middle)+i].diameter;
            sumSquares+=diameter*diameter;
        }
        double opening=std::sqrt(sumSquares);
        double cord=opening/std::sqrt(double(reference));
        posterior(Style::Pony,s.earMax.y,opening,cord);
        posterior(Style::HighPony,(s.earMax.y+top)/2,opening,cord);
    }
};
}

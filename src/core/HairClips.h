#pragma once
#include "HairScalp.h"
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
    std::array<unsigned,3> first{},count{},held{};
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
    static V surface(const Scalp& s,int side,double y,double z,double gap){
        double x=s.headMap[0][1]+gap;
        for(size_t i=1;i<s.headMap.size();i++){
            auto h=s.headMap[i];
            if(h[0]*side>0)x=std::min(x,(h[3]+gap-h[1]*y-h[2]*z)/(h[0]*side));
        }
        return {side*std::max(0.,x),y,z};
    }
    // Settle the short captured span with the two endpoints kinematic.
    // Edge projections use inverse mass zero at the follicle and clasp.
    // Each free point keeps its separating plane during relaxation.
    // The tail remains completely free in the live solver.
    static double relax(const Scalp& s,Point* path,double ds,double diameter){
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
        V out=unit(mid-u*dot(mid,u));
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
    std::array<double,3> worst{};
    // A tube follows the profile of the head. Ring pitch is inherited
    // from the scalp's quarter-turn tessellation.
    void tube(const std::vector<V>& line,double radius,unsigned finish){
        constexpr unsigned sides=Scalp::ring/4;
        std::array<Vertex,sides> last{},ring{};
        for(unsigned i=0;i<line.size();i++){
            V p=line[i],t=unit(line[std::min<size_t>(i+1,line.size()-1)]-line[i?i-1:0]);
            V u=unit(cross(t,{1,0,0})),v=cross(t,u);
            for(unsigned j=0;j<sides;j++){
                double a=j*2*std::numbers::pi/sides;
                V n=u*std::cos(a)+v*std::sin(a);
                ring[j]={point(p+n*radius,finish),point(n,0)};
            }
            for(unsigned j=0;j<sides;j++){
                unsigned k=(j+1)%sides;
                if(i)mesh.insert(mesh.end(),{last[j],last[k],ring[j],ring[j],last[k],ring[k]});
                if(!i||i+1==line.size()){
                    Vertex c{point(p,finish),point(t*(i?1:-1),0)};
                    mesh.insert(mesh.end(),{c,ring[j],ring[k]});
                }
            }
            last=ring;
        }
    }
    // Profile coordinates digitised on the two reference thumbnails.
    // x = depth, y = height. Register the ear and the visible crown in
    // each photograph, then solve the missing lateral coordinate on Lara.
    void build(const Scalp& s){
        paths.resize(2*s.guides.size()*samples);
        double top=0;
        for(V p:s.origins)top=std::max(top,p.y);
        V ear=(s.earMin+s.earMax)*.5;
        const double gap=*std::max_element(s.reach.begin(),s.reach.end());
        for(unsigned style=1;style<=2;style++){
            first[style]=unsigned(mesh.size());
            bool fan=style==2;
            double scale=(top-ear.y)/(fan?84-7:94-1);
            auto photo=[&](double x,double y){
                return V{0,ear.y+(fan?84-y:94-y)*scale,ear.z+(fan?x-119:125-x)*scale};
            };
            std::vector<Rail> bars;
            if(!fan)bars.push_back({photo(159,48),photo(112,25),8*scale});
            else{
                // Endpoints in the 205 x 256 profile. The last rays
                // turn over the top of the ear, leaving the pinna free.
                constexpr int strokes[][4]={
                    {66,39,77,72},{71,38,82,74},{76,37,87,76},{81,36,92,79},
                    {86,35,96,80},{91,35,100,79},{96,34,103,76},{101,34,106,73},
                    {106,33,109,71},{111,33,112,69},{116,33,115,68},{121,33,118,68},
                    {126,34,121,68},{131,35,124,69},{136,36,127,70},{141,38,130,72},
                    {146,40,133,75},{151,43,136,78},{156,46,139,81}};
                for(auto& b:strokes)bars.push_back({photo(b[0],b[1]),photo(b[2],b[3]),scale});
            }
            // Fit the bare ear opening to Lara rather than laying metal
            // through a taller pinna than the one in the profile.
            if(fan)for(auto& b:bars){
                double z=(b.b.z-ear.z)/((s.earMax.z-s.earMin.z)/2+gap);
                if(std::abs(z)<1)b.b.y=std::max(b.b.y,ear.y+(s.earMax.y+gap-ear.y)*std::sqrt(1-z*z));
            }
            for(int side:{-1,1}){
                if(fan&&side>0)continue;
                for(auto bar:bars){
                    auto at=[&](double u,double shift){
                        V d=bar.b-bar.a,p=bar.a+d*u+unit(V{0,-d.z,d.y})*shift;
                        return surface(s,side,p.y,p.z,2*gap);
                    };
                    unsigned steps=unsigned(std::ceil(norm(bar.a-bar.b)/gap));
                    std::vector<V> rail;
                    if(fan){
                        for(unsigned j=0;j<=steps;j++)rail.push_back(at(double(j)/steps,0));
                        tube(rail,bar.width/2,2);
                        tube({rail.front(),rail[1]},bar.width,3);
                    }else{
                        for(unsigned j=0;j<=steps;j++)rail.push_back(at(double(j)/steps,bar.width/2));
                        for(unsigned j=steps+1;j-->0;)rail.push_back(at(double(j)/steps,-bar.width/2));
                        rail.push_back(rail.front());
                        tube(rail,bar.width/6,0);
                        rail.clear();
                        for(unsigned j=0;j<=steps;j++)rail.push_back(at(double(j)/steps,0));
                        tube(rail,bar.width/8,1);
                    }
                }
                // Capture the swept front section. The fan also holds the
                // temporal strip. Rank across the section sets the rail slot.
                double front=0;
                for(auto q:s.origins)front=std::min(front,q.z);
                for(unsigned g=0;g<s.guides.size();g++){
                    V q=s.origins[g];
                    if(q.x*side<=0)continue;
                    double end=fan?ear.z:bars[0].a.z;
                    if(q.z>=end||q.y<s.earMax.y)continue;
                    if(fan&&q.y>bars.front().a.y)continue;
                    double t=std::clamp((q.z-front)/(end-front),0.,1.);
                    double h=std::clamp((q.y-s.earMax.y)/(top-s.earMax.y),0.,1.);
                    auto& bar=bars[fan?size_t(std::round(t*(bars.size()-1))):0];
                    double slot=fan?std::clamp((bar.a.y-q.y)/(bar.a.y-bar.b.y),0.,1.):h;
                    V p=bar.a+(bar.b-bar.a)*slot;
                    V anchor=surface(s,side,p.y,p.z,gap);
                    // Estimate the material length needed to pass the
                    // crown before choosing the first reachable node.
                    V prev=q;
                    double length=0;
                    for(unsigned j=1;j<samples;j++){
                        double u=double(j)/(samples-1);
                        V next=j+1==samples?anchor:shell(s,q+(anchor-q)*u,s.reach[g]*u);
                        length+=norm(next-prev);prev=next;
                    }
                    if(length<=s.guides[g].drop/(samples-1)||length>s.guides[g].drop)continue;
                    auto* path=&paths[((style-1)*s.guides.size()+g)*samples];
                    path[0]=point(q,length);
                    path[samples-1]=point(anchor,length);
                    worst[style]=std::max(worst[style],relax(s,path,s.guides[g].drop/(samples-1),s.guides[g].diameter));
                    ++held[style];
                }
            }
            count[style]=unsigned(mesh.size())-first[style];
        }
    }
};
}

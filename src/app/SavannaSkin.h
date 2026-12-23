#pragma once
#include "SavannaRig.h"
#include <algorithm>
#include <stdexcept>

namespace OASIS::Sweni {
inline constexpr unsigned pigment[]{
  0xaa7740,0xc49354,0xd8b787,0x82512d,0x744123,0x492c1b,0x2b1a15,0x1d1413,
  0x231817,0x88501f,0x0e0b0a,0xffe0ac,0x86786e,0x716961,0x665d54,0x463d34,
  0x87766b,0x796b60,0x65584d,0x4c4035,0x725952,0x614e49,0x916c61,0xab826d,
  0xdbbd83,0x917558,0x74614b,0x45362d,0xd7a688,0x241f1c,0x584934,0xefcf9c};
enum Shade:unsigned {Ochre,Gold,Cream,Brown,Umber,Brunette,Charcoal,Black,Nose,Amber,Pupil,Glint,
    Dust,Grey,Slate,Crease,Stone,Clay,Lava,Shadow,Hide,Plum,Blush,Salmon,Ivory,Keratin,Horn,Toe,Whisker,Socket,Hair,Sand};
inline unsigned blendColor(unsigned a,unsigned b,double h,double scale=1.){
    unsigned rgb=0;
    for(unsigned i=0;i<24;i+=8){
        auto c=mix((a>>i)&255u,(b>>i)&255u,std::clamp(h,0.,1.))*scale;
        rgb|=unsigned(std::clamp(c,0.,255.))<<i;
    }
    return rgb;
}
struct SurfaceVertex {V p,n;unsigned color,bone,other;double blend;unsigned rgb{};unsigned third{},fourth{};double w3{},w4{};
    V apply(const Skeleton& s,bool normal=false)const{
        auto t=[&](unsigned j){return normal?s.bone[j].vector(n):s.bone[j](p);};
        V q=t(bone)*(1.-blend-w3-w4)+t(other)*blend;
        if(w3>0.)q=q+t(third)*w3;
        if(w4>0.)q=q+t(fourth)*w4;
        return normal?q.normal():q;
    }};
struct Skin {
    std::vector<SurfaceVertex> vertices;
    std::vector<unsigned> indices;
    unsigned add(V p,V n,unsigned c,unsigned j,unsigned k=0,double weight=0.){
        vertices.push_back({p,n,c,j,k,weight,pigment[c]});return unsigned(vertices.size()-1);
    }
    void tri(unsigned a,unsigned b,unsigned c){
        const auto& p=vertices[a];const auto& q=vertices[b];const auto& r=vertices[c];
        V cross=(q.p-p.p).cross(r.p-p.p);
        if(cross.dot(p.n+q.n+r.n)<0.)std::swap(b,c);
        indices.insert(indices.end(),{a,b,c});
    }
    void strip(unsigned a,unsigned count){
        for(unsigned k=0;k<count;++k){
            const auto i=a+k,j=a+(k+1)%count;
            tri(i,j,i+count);tri(i+count,j,j+count);
        }
    }
    void oval(V p,V r,unsigned col,unsigned j,unsigned n,double angle=0.,double yaw=0.){
        const auto t=Transform::At({},angle,yaw);
        const unsigned m=std::max(3u,n/2u);
        const unsigned a=add(p-t.x*r.x,t.x*(-1.),col,j);
        for(unsigned u=1;u<m;++u){
            const double h=pi*u/m;
            unsigned b=unsigned(vertices.size());
            for(unsigned k=0;k<n;++k){
                const double f=tau*k/n;
                const V v{-std::cos(h),std::sin(h)*std::cos(f),std::sin(h)*std::sin(f)};
                add(p+t.vector({r.x*v.x,r.y*v.y,r.z*v.z}),t.vector({v.x/r.x,v.y/r.y,v.z/r.z}).normal(),col,j);
            }
            if(u==1)for(unsigned k=0;k<n;++k)tri(a,b+k,b+(k+1)%n);
            else strip(b-n,n);
        }
        const unsigned b=add(p+t.x*r.x,t.x,col,j);
        for(unsigned k=0;k<n;++k)tri(b,b-n+k,b-n+(k+1)%n);
    }
    template<class Sample>void tube(unsigned rings,unsigned n,Sample sample){
        V last{0,0,1};
        for(unsigned k=0;k<=rings;++k){
            auto s=sample(double(k)/rings);
            auto dir=(sample(std::min(1.,(k+.02)/rings)).p-sample(std::max(0.,(k-.02)/rings)).p).normal();
            if(std::abs(last.dot(dir))>.995)last={0,1,0};
            auto a=dir.cross(last).normal(),b=a.cross(dir);last=b;
            unsigned base=unsigned(vertices.size());
            for(unsigned i=0;i<n;++i){
                const double u=tau*i/n;
                auto v=a*std::cos(u)+b*std::sin(u);
                add(s.p+v*s.r,v,s.c,s.b,s.j,s.w);
            }
            if(k==1){
                for(unsigned i=0;i<n;++i){
                    const auto u=base-n-1+i,v=base-n-1+(i+1)%n;
                    tri(u,v,base+i);tri(base+i,v,base+(i+1)%n);
                }
            }else if(k>1)strip(base-n,n);
            if(!k||k==rings){
                unsigned centre=add(s.p,dir*(k?1.:-1.),s.c,s.b,s.j,s.w);
                for(unsigned i=0;i<n;++i)tri(centre,base+i,base+(i+1)%n);
            }
        }
    }
    struct Ring {V p;double r;unsigned c,b,j{};double w{};};
    void lock(V p,V end,V out,double w,V normal,unsigned c,unsigned bone,unsigned second=0,double influence=0.){
        const auto v=out.normal()*w;
        const V mid=p*.43+end*.57+normal*(w*1.63);
        auto a=add(p-v,normal,c,bone,second,influence);
        add(p+v,normal,c,bone,second,influence);
        add(mid-v*.61,normal,c,bone,second,influence);
        add(mid+v*.61,normal,c,bone,second,influence);
        add(end,normal,c,bone,second,influence);
        tri(a,a+1,a+2);tri(a+1,a+2,a+3);tri(a+2,a+3,a+4);
    }
};
// Sample the continuous anatomical envelope only during source construction.
// Surface nets give each crossing cell one vertex shared by adjacent quads.
// Each field primitive carries a skeletal influence into the blended seam.
class Envelope {
    struct Field {float v=2.f;uint8_t a{},b{};float f{};};
    V origin;
    double step;
    int x,y,z,xy;
    std::vector<Field> fields;
    int index(int i,int j,int k)const{return i+j*x+k*xy;}
    V at(int i,int j,int k)const{return origin+V{double(i),double(j),double(k)}*step;}
    template<class Eval>void sample(V center,V reach,unsigned bone,double blend,Eval distance){
        auto lo=[&](double a){return std::max(0,int(std::floor(a/step)));};
        auto hi=[&](double a,int n){return std::min(n-1,int(std::ceil(a/step)));};
        const auto pad=V{1,1,1}*(blend+step*2.5);
        V l=center-origin-reach-pad,h=center-origin+reach+pad;
        for(int k=lo(l.z);k<=hi(h.z,z);++k)for(int j=lo(l.y);j<=hi(h.y,y);++j)for(int i=lo(l.x);i<=hi(h.x,x);++i){
            auto& old=fields[index(i,j,k)];double d=distance(at(i,j,k));
            if(d>=old.v+blend)continue;
            const auto a=std::clamp(.5+.5*(old.v-d)/blend,0.,1.);
            old.v=float(mix(old.v,d,a)-blend*a*(1.-a));
            unsigned prev=old.f>.5f?old.b:old.a;
            if(a>=.5){old.a=uint8_t(bone);old.b=uint8_t(prev);old.f=prev==bone?0.f:float(1.-a);}
            else if(prev!=bone){old.a=uint8_t(prev);old.b=uint8_t(bone);old.f=float(a);}
        }
    }
public:
    Envelope(Form f,unsigned tier){
        step=f.height*(tier==0?.019:tier==1?.04:.073);
        origin=V{-(f.hippo()?1.3:1.2),-.31,-.73}*f.height;
        if(f.bull())origin.z=-step*std::round(-origin.z/step);
        if(f.bull()&&tier==1)origin.y+=.25*step; // Keep the carpal fold clear of a saddle cell.
        x=int((f.hippo()?3.12:3.00)*f.height/step)+1;y=int(1.93*f.height/step)+1;z=int(1.46*f.height/step)+1;
        xy=x*y;fields.resize(size_t(xy)*z);
    }
    void mass(V p,V r,unsigned b,double blend,double angle=0.){
        const auto t=Transform::At({},-angle);
        const double size=std::min({r.x,r.y,r.z});
        sample(p,{r.x+std::abs(t.y.x)*r.y,r.y+std::abs(t.x.y)*r.x,r.z},b,blend,[&](V v){
            auto a=t.vector(v-p);
            return (V{a.x/r.x,a.y/r.y,a.z/r.z}.length()-1.)*size;
        });
    }
    void muscle(V a,V b,double r,double s,unsigned joint,double blend){
        const V d=b-a;
        const double big=std::max(r,s);
        sample((a+b)*.5,{std::abs(d.x)*.5+big,std::abs(d.y)*.5+big,std::abs(d.z)*.5+big},joint,blend,[&](V p){
            double t=std::clamp((p-a).dot(d)/d.dot(d),0.,1.);
            return (p-a-d*t).length()-mix(r,s,t);
        });
    }
    // An optional outlet leaves the last row of cells open for a sweep
    // to continue from those exact vertices, without any cap or overlap.
    struct Outlet {double minX,cutY;std::vector<unsigned> rim;};
    template<class Tint>void finish(Skin& out,Tint tint,Outlet* outlet=nullptr)const{
        const int row=outlet?int((outlet->cutY-origin.y)/step):-1;
        const int col=outlet?int((outlet->minX-origin.x)/step):x;
        std::vector<unsigned> cell(fields.size(),~0u);
        auto val=[&](int n){return fields[n].v;};
        auto grad=[&](int n){return V{val(n+1)-val(n-1),val(n+x)-val(n-x),val(n+xy)-val(n-xy)}.normal();};
        const int axis[]{1,x,xy};const V shift[]{{step,0,0},{0,step,0},{0,0,step}};
        for(int k=1;k<z-2;++k)for(int j=1;j<y-2;++j)for(int i=1;i<x-2;++i){
            if(j<row&&i>=col)continue;
            int o=index(i,j,k);
            V p{},n{};unsigned hits=0;
            std::array<double,JointCount> weights{};
            for(int a=0;a<3;++a)for(int m=0;m<4;++m){
                const int b=(a+1)%3,c=(a+2)%3;
                int u=o+(m&1)*axis[b]+(m>>1)*axis[c],v=u+axis[a];
                if((val(u)<0)==(val(v)<0))continue;
                const double f=val(u)/(val(u)-val(v));
                p=p+shift[b]*(m&1)+shift[c]*(m>>1)+shift[a]*f;
                n=n+grad(u)*(1.-f)+grad(v)*f;++hits;
                for(auto end:{u,v}){
                    auto& sample=fields[end];
                    double h=end==u?1.-f:f;
                    weights[sample.a]+=(1.-sample.f)*h;weights[sample.b]+=sample.f*h;
                }
            }
            if(!hits)continue;
            p=at(i,j,k)+p*(1./hits);n=n.normal();
            const auto a=unsigned(std::max_element(weights.begin(),weights.end())-weights.begin());
            const auto h=weights[a];weights[a]=0.;
            const auto b=unsigned(std::max_element(weights.begin(),weights.end())-weights.begin());
            cell[o]=out.add(p,n,tint(p,n),a,b,weights[b]/(h+weights[b]));
            const bool open=j==row&&i>=col;
            if(open){
                // Only cells intersected on their lower face belong to the
                // perimeter. A cell can also enter on the opposite face.
                const bool inside=val(o)<0;
                if(inside!=(val(o+1)<0)||inside!=(val(o+xy)<0)||inside!=(val(o+xy+1)<0))
                    outlet->rim.push_back(cell[o]);
            }
            for(int t=0;t<3;++t){
                if(open&&t!=1)continue;
                if((val(o)<0)==(val(o+axis[t])<0))continue;
                const int u=axis[(t+1)%3],v=axis[(t+2)%3];
                auto h0=cell[o],h1=cell[o-u],h2=cell[o-u-v],h3=cell[o-v];
                if(h1==~0u||h2==~0u||h3==~0u)throw std::runtime_error("Sweni skin outside volume");
                out.tri(h0,h1,h2);out.tri(h0,h2,h3);
            }
        }
    }
};
}

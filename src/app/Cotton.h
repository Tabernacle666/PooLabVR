#pragma once
#include "CottonContact.h"
#include <map>
#include <future>
#include <utility>

namespace OASIS::Social::Review::Cotton {
// Wang, O'Brien & Ramamoorthi (2011), supplemental table "Ivory Rib
// Knit". SI, tangent at zero strain. Both integrators use the same rest
// configuration, areal mass and material coefficients. XPBD discretizes
// stretch on edges, implicit Euler resolves the complete triangle tensor.
inline constexpr float density=.276f;
inline constexpr float C11=42.871021f,C12=-.234556f,C22=65.166023f,C33=83.175644f;
inline constexpr float B0=46.237591e-6f,B45=30.015930e-6f,B90=32.243889e-6f;
// Lower end for cotton on dry skin, Tribology Letters (2020),
// doi:10.1007/s11249-020-01341-6. Proxy, not a rib-knit torso measurement.
inline constexpr float friction=.91f;
inline constexpr float quantum=metric/16000.f; // Lara17 position storage
enum class Method : unsigned { Legacy, XPBD, Implicit, Count };
struct Triangle {
    Face id;
    float u[3],v[3],area;
};
// XPBD equation with critical damping of a scalar mode. The inverse
// effective mass is invariant under rotations of an edge or bending vector.
struct Mode {
    float gain=0,damping=0;
    void update(float h,float k,float w){
        if(w==0)return;
        float compliance=1/(h*h*k);
        damping=2*btSqrt(compliance/w);
        gain=1/(compliance+(1+damping)*w);
    }
    Vec correction(Vec now,Vec before,float rest)const{
        float len=now.length();
        if(len==0)return Vec(0,0,0);
        Vec dir=now/len;
        return dir*(-gain*(len-rest+damping*dir.dot(now-before)));
    }
};
struct Hinge {
    std::array<Index,4> id;
    float rest,stiffness;
    float weight[4],curvature;
    Mode mode{};
};
inline float angle(Vec e,Vec n,Vec m){
    return btAtan2(e.dot(n.cross(m)),n.dot(m));
}
template<unsigned N> struct Row {
    std::array<Index,N> id;
    Vec gradient[N];
    float stiffness,error;
};
using Field=std::vector<Vec>;
struct Piece : Mesh {
    unsigned boneStart=0;
    std::vector<Triangle> triangles;
    std::vector<Hinge> hinges;
    std::vector<float> mass,inv;
    Field x,velocity,normal,target,motion;
    std::vector<Contact> contact;
    // Work arrays are allocated once, also when switching methods.
    Field step,residual,search,product,preconditioned,diagonal;
    std::vector<Row<3>> membrane;
    std::vector<Row<4>> bending;
    std::vector<unsigned> seeds,faceSeeds,activeFaces;
    struct Edge {Index a,b;float length,k;Mode mode{};};
    std::vector<Edge> edges;
    float gap=0,frequency=0,previousStep=0;
    void prepare(const std::vector<Index>& band,float clearance){
        gap=clearance;
        const auto& bind=samples.front();
        size_t n=bind.size();
        mass.assign(n,0);inv.resize(n);contact.resize(n);
        for(auto* f:{&motion,&x,&velocity,&normal,&target,&step,&residual,&search,
                     &product,&preconditioned,&diagonal})f->assign(n,Vec(0,0,0));
        struct Adj {Index opposite;float area;};
        std::map<std::pair<Index,Index>,Adj> open;
        std::map<std::pair<Index,Index>,float> springs;
        for(auto f:faces){
            Vec a=bind[f[0]].p,b=bind[f[1]].p,c=bind[f[2]].p;
            Vec cross=(b-a).cross(c-a);
            float det=cross.length();
            if(!(det>0))continue;
            Vec nrm=cross/det;
            Vec horizontal=unit(Vec(0,1,0).cross(nrm),(b-a).normalized());
            Vec vertical=nrm.cross(horizontal);
            Triangle tri{};tri.id=f;tri.area=det/2;
            for(unsigned k=0;k<3;k++){
                auto i=f[k],j=f[(k+1)%3],l=f[(k+2)%3];
                mass[i]+=density*tri.area/3;
                Vec grad=nrm.cross(bind[l].p-bind[j].p)/det;
                tri.u[k]=horizontal.dot(grad);
                tri.v[k]=vertical.dot(grad);
                Vec dir=bind[j].p-bind[i].p;
                float len=dir.length();dir/=len;
                float xx=dir.dot(horizontal)*dir.dot(horizontal),yy=dir.dot(vertical)*dir.dot(vertical);
                float modulus=C11*xx*xx+C22*yy*yy+2*(C12+2*C33)*xx*yy;
                springs[std::minmax(i,j)]+=tri.area*modulus/(3*len*len);
                auto it=open.find({j,i});
                if(it==open.end()){open.emplace(std::make_pair(i,j),Adj{l,tri.area});continue;}
                auto r=it->second.opposite;
                Vec edge=bind[j].p-bind[i].p,t=edge.normalized();
                Vec other=(bind[r].p-bind[i].p).cross(edge).normalized();
                // Curvature is measured across the edge, perpendicular to t.
                float bias=btFabs(t.dot(vertical));
                float phi=btAsin(std::min(1.f,bias))/(SIMD_PI/4);
                float rigidity=phi<=1?B0+(B45-B0)*phi:B45+(B90-B45)*(phi-1);
                float kappa=rigidity*3*edge.length2()/(2*(tri.area+it->second.area));
                // Normalized cotangent stencil of the two incident faces.
                Hinge hinge{{i,j,l,r},angle(t,nrm,other),kappa,{},0};
                auto& w=hinge.weight;
                Vec p=bind[l].p-bind[i].p,q=bind[r].p-bind[i].p;
                w[2]=edge.length()/(2*tri.area);
                w[3]=edge.length()/(2*it->second.area);
                w[1]=-(w[2]*p.dot(edge)+w[3]*q.dot(edge))/edge.length2();
                w[0]=-w[1]-w[2]-w[3];
                hinge.curvature=(edge*w[1]+p*w[2]+q*w[3]).length();
                hinges.push_back(hinge);
                open.erase(it);
            }
            triangles.push_back(tri);
        }
        for(auto [key,k]:springs){
            auto [i,j]=key;
            edges.push_back({i,j,(bind[i].p-bind[j].p).length(),k});
        }
        float totalLength=0;
        for(auto e:edges)totalLength+=e.length;
        frequency=btSqrt(std::max({C11,C22,C33})/density)*float(edges.size())/totalLength;
        for(size_t i=0;i<n;i++)inv[i]=mass[i]>0?1/mass[i]:0;
        for(Index i:band)inv[i]=0;
        membrane.reserve(3*triangles.size());bending.reserve(hinges.size());
    }
    // Columns of the in-plane deformation gradient. Completing the
    // square in C couples the two stretch modes without losing C12.
    template<class Emit> void strain(const Field& pos,Emit emit)const{
        for(const auto& t:triangles){
            auto [a,b,c]=t.id;
            Vec e=pos[b]-pos[a],f=pos[c]-pos[a];
            Vec u=e*t.u[1]+f*t.u[2],v=e*t.v[1]+f*t.v[2];
            float lu=u.length(),lv=v.length();
            if(!(lu>0&&lv>0))continue;
            Vec du=u/lu,dv=v/lv;
            constexpr float mix=C12/C11;
            Row<3> row;row.id=t.id;
            row.stiffness=t.area*C11;row.error=lu-1+mix*(lv-1);
            for(unsigned i=0;i<3;i++)row.gradient[i]=du*t.u[i]+dv*(mix*t.v[i]);
            emit(row);
            row.stiffness=t.area*(C22-mix*C12);row.error=lv-1;
            for(unsigned i=0;i<3;i++)row.gradient[i]=dv*t.v[i];
            emit(row);
            // Normalized shear has the same rest tangent as u.v.
            row.stiffness=t.area*C33;row.error=du.dot(dv);
            for(unsigned i=0;i<3;i++)row.gradient[i]=(dv-du*row.error)*(t.u[i]/lu)+(du-dv*row.error)*(t.v[i]/lv);
            emit(row);
        }
    }
    template<class Emit> void bend(const Field& pos,Emit emit)const{
        for(const auto& h:hinges){
            auto [a,b,c,d]=h.id;
            Vec e=pos[b]-pos[a],p=pos[c]-pos[a],q=pos[d]-pos[a];
            Vec u=e.cross(p),v=q.cross(e);
            float l=e.length(),uu=u.length2(),vv=v.length2();
            if(!(l>0&&uu>0&&vv>0))continue;
            Row<4> row;row.id=h.id;row.stiffness=h.stiffness;
            row.error=btNormalizeAngle(angle(e/l,u,v)-h.rest);
            auto& g=row.gradient;
            g[2]=u*(-l/uu);g[3]=v*(-l/vv);
            g[1]=-(g[2]*p.dot(e)+g[3]*q.dot(e))/(l*l);
            g[0]=-g[1]-g[2]-g[3];
            emit(row);
        }
    }
    // Small Steps (Macklin et al. 2019). A single Gauss-Seidel pass
    // per substep starts each XPBD constraint with a fresh multiplier.
    void xpbd(float h){
        if(h!=previousStep){
            previousStep=h;
            for(auto& e:edges)e.mode.update(h,e.k,inv[e.a]+inv[e.b]);
            for(auto& b:hinges){
                float w=0;
                for(unsigned k=0;k<4;k++)w+=inv[b.id[k]]*b.weight[k]*b.weight[k];
                b.mode.update(h,b.stiffness,w);
            }
        }
        for(const auto& e:edges){
            auto i=e.a,j=e.b;
            Vec impulse=e.mode.correction(step[j]-step[i],x[j]-x[i],e.length);
            step[i]-=impulse*inv[i];step[j]+=impulse*inv[j];
        }
        // Isometric bending. Work with differences to avoid cancellation
        // of absolute world coordinates in the zero-sum stencil.
        for(const auto& b:hinges){
            auto [i,j,k,l]=b.id;const auto& w=b.weight;
            auto curvature=[&](const Field& p){
                return (p[j]-p[i])*w[1]+(p[k]-p[i])*w[2]+(p[l]-p[i])*w[3];
            };
            Vec impulse=b.mode.correction(curvature(step),curvature(x),b.curvature);
            step[i]+=impulse*(inv[i]*w[0]);step[j]+=impulse*(inv[j]*w[1]);
            step[k]+=impulse*(inv[k]*w[2]);step[l]+=impulse*(inv[l]*w[3]);
        }
    }
    // Baraff & Witkin, SIGGRAPH 1998. Linearized backward Euler in
    // displacement form. Positive semidefinite Gauss-Newton tangent
    // K=sum(k J^T J). Fixed DOFs are eliminated from the CG search.
    void implicit(float h){
        const size_t n=x.size();
        const float h2=h*h;
        for(size_t i=0;i<n;i++){
            residual[i]=inv[i]>0?(step[i]-x[i])*mass[i]:Vec(0,0,0);
            step[i]=inv[i]>0?Vec(0,0,0):target[i]-x[i];
            diagonal[i]=Vec(mass[i],mass[i],mass[i]);
        }
        membrane.clear();bending.clear();
        strain(x,[&](const Row<3>& row){membrane.push_back(row);});
        bend(x,[&](const Row<4>& row){bending.push_back(row);});
        auto assemble=[&](auto& rows){
            for(auto& r:rows){
                float strain0=r.error;
                for(size_t k=0;k<r.id.size();k++)strain0+=r.gradient[k].dot(step[r.id[k]]);
                float w=0;
                for(size_t k=0;k<r.id.size();k++)w+=inv[r.id[k]]*r.gradient[k].length2();
                float scale=h2*r.stiffness;
                if(w>0)r.stiffness*=1+2*btSqrt(1/(scale*w));
                for(size_t k=0;k<r.id.size();k++){
                    auto i=r.id[k];Vec g=r.gradient[k];
                    residual[i]-=g*(scale*strain0);
                    diagonal[i]+=g*g*(h2*r.stiffness);
                }
            }
        };
        assemble(membrane);assemble(bending);
        auto precondition=[&](){
            double dot=0;
            for(size_t i=0;i<n;i++){
                preconditioned[i]=inv[i]>0?residual[i]/diagonal[i]:Vec(0,0,0);
                dot+=residual[i].dot(preconditioned[i]);
            }
            return dot;
        };
        auto multiply=[&](const auto& rows){
            for(const auto& r:rows){
                float v=0;
                for(size_t k=0;k<r.id.size();k++)v+=r.gradient[k].dot(search[r.id[k]]);
                v*=h2*r.stiffness;
                for(size_t k=0;k<r.id.size();k++)product[r.id[k]]+=r.gradient[k]*v;
            }
        };
        double rr=precondition();
        search=preconditioned;
        // CG is finite in the dimension of its Krylov space. Stop when
        // the RMS position correction is below Lara17 storage resolution.
        for(size_t it=0;it<3*n&&rr>0;it++){
            for(size_t i=0;i<n;i++)product[i]=search[i]*mass[i];
            multiply(membrane);multiply(bending);
            double pq=0;
            for(size_t i=0;i<n;i++)pq+=search[i].dot(product[i]);
            if(!(pq>0))break;
            float alpha=float(rr/pq);
            double change=0;
            for(size_t i=0;i<n;i++){
                Vec dx=search[i]*alpha;
                step[i]+=dx;residual[i]-=product[i]*alpha;change+=dx.length2();
            }
            if(change<=n*quantum*quantum)break;
            double next=precondition();
            float beta=float(next/rr);rr=next;
            for(size_t i=0;i<n;i++)search[i]=preconditioned[i]+search[i]*beta;
        }
        for(size_t i=0;i<n;i++)step[i]+=x[i];
    }
    // A straight triangle spanning a curved patch can cut through it even
    // when all three vertices are outside. Sample the centroid and distribute
    // the unilateral contact by its barycentric gradient and inverse mass.
    void faceContacts(Skin& skin){
        for(size_t i=0;i<faces.size();i++){
            auto [a,b,c]=faces[i];
            Vec point=(x[a]+x[b]+x[c])/3;
            auto hit=skin.track(point,activeFaces[i],faceSeeds[i]);activeFaces[i]=hit.face;
            float depth=hit.n.dot(hit.p-point);
            float weight=inv[a]+inv[b]+inv[c];
            if(depth>0&&weight>0){
                Vec push=hit.n*(3*(depth+quantum)/weight);
                for(auto j:faces[i])x[j]+=push*inv[j];
            }
        }
    }
    void normals(){
        std::fill(normal.begin(),normal.end(),Vec(0,0,0));
        for(auto [a,b,c]:faces){
            Vec n=(x[b]-x[a]).cross(x[c]-x[a]);
            normal[a]+=n;normal[b]+=n;normal[c]+=n;
        }
        for(size_t i=0;i<x.size();i++)normal[i]=unit(normal[i],samples.front()[i].n);
    }
};
struct Outfit {
    Skin skin[2];
    Piece pieces[2];
    void bind(){
        for(int g=0;g<2;g++){
            for(const auto& v:pieces[g].samples.front()){
                Contact hit;skin[g].nearest(v.p,hit);
                pieces[g].seeds.push_back(hit.face);
            }
            const auto& bind=pieces[g].samples.front();
            for(auto [a,b,c]:pieces[g].faces){
                Contact hit;skin[g].nearest((bind[a].p+bind[b].p+bind[c].p)/3,hit);
                pieces[g].faceSeeds.push_back(hit.face);
            }
        }
    }
    Method last=Method::Legacy;
    unsigned lastPose=0;
    void advance(Method method,unsigned pose,Vec root,const Tr* d,float dt){
        if(method==Method::Legacy){last=method;return;}
        // A pose index selects a different sampled mesh with no physical
        // transition time. Do not infer an impulse from that discontinuity.
        if(lastPose!=pose)last=Method::Legacy;
        lastPose=pose;
        if(last==method&&dt<=0)return;
        for(auto& s:skin)s.animate(pose,root,d);
        auto solve=[&](int g){
            auto& piece=pieces[g];
            const auto& bind=piece.sample(pose);
            for(size_t i=0;i<bind.size();i++){
                Vec target=bind[i].world(root,d);
                // Predict the contact patch in the moving material frame.
                // Subtract frame motion from velocity before integration,
                // then restore it to preserve free-flight inertia.
                piece.motion[i]=method==last?target-piece.target[i]:Vec(0,0,0);
                Vec query=method==last?piece.x[i]+piece.motion[i]:target;
                auto& hit=piece.contact[i];
                hit=skin[g].track(query,method==last?hit.face:piece.seeds[i],piece.seeds[i]);
                if(method!=last){
                    piece.x[i]=target;
                    hit.project(piece.x[i],piece.gap);
                    piece.velocity[i].setZero();
                }
                piece.target[i]=target;
                if(method==last){
                    piece.x[i]+=piece.motion[i];
                    if(dt>0)piece.velocity[i]-=piece.motion[i]/dt;
                }
            }
            if(method==last&&dt>0){
                // XPBD substeps resolve an elastic wave crossing the mean
                // edge. Backward Euler integrates the full display interval.
                unsigned count=method==Method::XPBD?unsigned(std::ceil(dt*piece.frequency)):1u;
                const float h=dt/count;
                for(unsigned pass=0;pass<count;pass++){
                    for(size_t i=0;i<bind.size();i++){
                        Vec p=piece.inv[i]>0?piece.x[i]+h*(piece.velocity[i]+Vec(0,-9.81f*h,0)):piece.target[i];
                        piece.step[i]=p;
                    }
                    if(method==Method::XPBD)piece.xpbd(h);else piece.implicit(h);
                    for(size_t i=0;i<bind.size();i++){
                        auto& p=piece.step[i];
                        const auto& surface=piece.contact[i];
                        float depth=piece.gap-surface.n.dot(p-surface.p);
                        if(depth>0){
                            Vec slip=p-piece.x[i];
                            slip-=surface.n*surface.n.dot(slip);
                            p+=surface.n*depth-unit(slip,Vec(0,0,0))*std::min(slip.length(),friction*depth);
                        }
                        Vec travel=p-piece.x[i];
                        piece.velocity[i]=travel/h;
                        if(depth>0)piece.velocity[i]-=surface.n*surface.n.dot(piece.velocity[i]);
                        if(pass+1==count)piece.velocity[i]+=piece.motion[i]/dt;
                    }
                    piece.x.swap(piece.step);
                }
            }
            if(method!=last)piece.activeFaces=piece.faceSeeds;
            piece.faceContacts(skin[g]);
            piece.normals();
        };
        auto lower=std::async(std::launch::async,solve,1);
        solve(0);
        lower.get();
        last=method;
    }
};
}

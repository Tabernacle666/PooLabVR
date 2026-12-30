#pragma once
#include "LaraPhysics.h"
#include <BulletSoftBody/btSoftBody.h>
#include <BulletCollision/NarrowPhaseCollision/btVoronoiSimplexSolver.h>
#include <limits>

namespace OASIS::Social::Review {
struct ClothPattern {
    int first,cols,rows;
    Vec sample[9][72];
    unsigned char weights[72][8];
    template<class Read> void read(Read& take){
        int size=rows*cols;
        for(auto& pose:sample)for(int j=0;j<size;j++){
            float xyz[3];take(xyz,sizeof xyz);pose[j]=metric*Vec(xyz[0],xyz[1],xyz[2]);
        }
        take(weights,size*8);
        for(int j=0;j<size;j++)for(int k=0;k<4;k++)
            if(weights[j][k]>=45)throw AssetImportError("Invalid cloth binding");
    }
};
inline ClothPattern patterns[4]={{45,12,6},{117,12,3},{153,6,8},{201,6,8}};

// Use the same weighted vertices, pose samples and triangle winding as
// the renderer. Meshlets only prune the nearest-triangle search.
struct ClothSkin {
    struct Point { Vec rest; unsigned joint[4]; float weight[4]; };
    struct Patch { unsigned first,end; Vec lo,hi; };
    std::vector<Point> points;
    std::vector<std::array<unsigned,3>> triangles;
    std::vector<Patch> patches;
    std::vector<Vec> posed;
    void add(const MeshData& mesh,const MeshRange& r){
        const unsigned offset=unsigned(points.size());
        for(unsigned i=r.firstVertex;i<r.firstVertex+r.vertexCount;i++){
            const auto& v=mesh.vertices[i].position;
            const auto& j=mesh.skin[i].joints;
            const auto& w=mesh.skin[i].weights;
            points.push_back({Vec(v.x,v.y,v.z),{j.x,j.y,j.z,j.w},{w.x,w.y,w.z,w.w}});
        }
        for(unsigned i=r.firstMeshlet;i<r.firstMeshlet+r.meshletCount;i++){
            const auto& m=mesh.meshlets[i];
            unsigned first=unsigned(triangles.size());
            for(unsigned k=0;k<m.triangleCount;k++){
                auto t=mesh.triangles[m.triangleOffset+k];
                for(auto& index:t)index=offset+(mesh.remap[m.vertexOffset+index]-r.firstVertex);
                triangles.push_back(t);
            }
            patches.push_back({first,unsigned(triangles.size()),Vec(0,0,0),Vec(0,0,0)});
        }
        posed.resize(points.size());
    }
    void update(Vec origin,const Tr* d){
        for(size_t i=0;i<points.size();i++){
            const auto& v=points[i];
            Vec p=origin+v.rest,x(0,0,0);
            for(unsigned j=0;j<4;j++)if(v.weight[j]>0)x+=(d[v.joint[j]]*p)*v.weight[j];
            posed[i]=x;
        }
        for(auto& b:patches){
            b.lo=b.hi=posed[triangles[b.first][0]];
            for(unsigned k=b.first;k<b.end;k++)for(auto i:triangles[k]){
                b.lo.setMin(posed[i]);b.hi.setMax(posed[i]);
            }
        }
    }
    void contact(Vec& p)const{
        btVoronoiSimplexSolver solver;
        btSubSimplexClosestResult result;
        float best=std::numeric_limits<float>::max();
        // Any actual vertex supplies an upper bound, with no search radius.
        for(const auto& b:patches)best=std::min(best,(p-posed[triangles[b.first][0]]).length2());
        Vec corrected=p;
        for(const auto& b:patches){
            Vec q=p;q.setMax(b.lo);q.setMin(b.hi);
            if((q-p).length2()>best)continue;
            for(unsigned k=b.first;k<b.end;k++){
                auto t=triangles[k];
                const Vec &a=posed[t[0]],&u=posed[t[1]],&v=posed[t[2]];
                Vec normal=(u-a).cross(v-a);
                if(normal.length2()==0)continue;
                solver.closestPtPointTriangle(p,a,u,v,result);
                Vec hit=result.m_closestPointOnSimplex;
                float dist=(p-hit).length2();
                if(dist<=best){
                    best=dist;
                    corrected=normal.dot(p-hit)<0?hit:p;
                }
            }
        }
        p=corrected;
    }
};
inline ClothSkin torsoSkin;
inline std::array<ClothSkin,9> legSkin;

// The existing lattice and its moving seams keep the authored cut.
struct ClothPanel {
    btSoftBodyWorldInfo info;
    std::unique_ptr<btSoftBody> fabric;
    float accumulator=0;
    int lastPose=-1;
    void advance(const ClothPattern& pat,int pose,Tr* d,float elapsed,bool visible){
        const int start=pat.first,n=pat.cols*pat.rows,c=pat.cols;
        if(!visible){fabric.reset();lastPose=-1;return;}
        const bool skirt=start==45,top=start==117;
        Vec target[72],rest[72];float mass[72];
        Vec origin=base(pose);
        for(int i=0;i<n;i++){
            rest[i]=origin+pat.sample[pose][i];
            const auto* w=pat.weights[i];
            int total=0;Vec x(0,0,0);
            for(int k=0;k<4;k++){
                total+=w[4+k];x+=(d[w[k]]*rest[i])*float(w[4+k]);
            }
            target[i]=x/float(std::max(1,total));
            mass[i]=i<c?0.f:.006f;
            d[start+i]=d[w[0]];
            d[start+i].setOrigin(target[i]-d[start+i].getBasis()*rest[i]);
        }
        if(!fabric||pose!=lastPose){
            info.m_gravity=Vec(0,-9.81f,0);
            fabric=std::make_unique<btSoftBody>(&info,n,rest,mass);
            auto& f=*fabric;
            f.m_cfg.piterations=7;f.m_cfg.kDP=.09f;
            f.m_materials[0]->m_kLST=skirt?.78f:.93f;
            auto* bending=f.appendMaterial();bending->m_kLST=skirt?.052f:.16f;
            for(int i=c;i<n;i++){
                int right=i-i%c+(i+1)%c;
                auto link=[&](int a,int b,btSoftBody::Material* material){
                    if((rest[a]-rest[b]).length2()>1.e-8f)f.appendLink(a,b,material);
                };
                link(i,right,nullptr);link(i,i-c,nullptr);link(i,right-c,nullptr);link(right,i-c,nullptr);
                if(i>=2*c)link(i,i-2*c,bending);
            }
            for(int i=0;i<n;i++)f.m_nodes[i].m_x=f.m_nodes[i].m_q=target[i];
            lastPose=pose;accumulator=0;
        }
        auto& f=*fabric;
        constexpr float step=1.f/120;
        accumulator+=elapsed;
        while(accumulator>=step){
            accumulator-=step;
            for(int i=0;i<n;i++){
                auto& node=f.m_nodes[i];
                if(i<c||!std::isfinite(node.m_x.length2())||(node.m_x-target[i]).length2()>.49f){
                    node.m_x=node.m_q=target[i];node.m_v.setZero();
                }
            }
            f.predictMotion(step);
            f.solveConstraints();
            for(int i=c;i<n;i++){
                auto& node=f.m_nodes[i];
                float row=float(i/c)/(pat.rows-1);
                float limit=skirt?.19f*row*row:top?.017f*row:.004f;
                Vec displacement=node.m_x-target[i];
                if(!std::isfinite(displacement.length2())){node.m_x=target[i];node.m_v.setZero();continue;}
                if(displacement.length2()>limit*limit)displacement=displacement.normalized()*limit;
                node.m_x=target[i]+displacement;
                if(top)torsoSkin.contact(node.m_x);
                else legSkin[pose].contact(node.m_x);
                if(skirt){
                    if(std::abs(node.m_x.x())<1.525f&&std::abs(node.m_x.z()-6.22f)<.21f&&node.m_x.y()>.60f)
                        node.m_x.setY(std::max(.662f,node.m_x.y()));
                }
                node.m_x.setY(std::max(.162f,node.m_x.y()));
                node.m_v=(node.m_x-node.m_q)*(.91f/step);
                if(node.m_v.length2()>16)node.m_v=node.m_v.normalized()*4;
            }
        }
        for(int i=c;i<n;i++){
            auto& transform=d[start+i];
            transform.setOrigin(f.m_nodes[i].m_x-transform.getBasis()*rest[i]);
        }
    }
};
}

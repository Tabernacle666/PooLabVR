#pragma once
#include "LaraPhysics.h"
#include <BulletSoftBody/btSoftBody.h>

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

// A closed Bullet SoftBody lattice for each panel. Animated samples provide
// moving seam targets and an inner envelope, never the direction of gravity.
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
                Vec mid(0,0,0);
                for(int j=0;j<c;j++)mid+=target[i-i%c+j];
                Vec normal=target[i]-mid/float(c);
                if(normal.length2()>1.e-8f){
                    normal.normalize();
                    displacement-=normal*std::min(0.f,normal.dot(displacement)+.0015f);
                }
                node.m_x=target[i]+displacement;
                if(skirt){
                    // Thigh capsules and bench remain active even when the ragdoll sleeps.
                    for(int leg:{4,10}){
                        Vec a=d[leg]*(origin+anchors[pose][leg]);
                        Vec axis=d[leg]*(origin+anchors[pose][leg+1])-a;
                        Vec r=node.m_x-a-axis*std::clamp((node.m_x-a).dot(axis)/std::max(.00001f,axis.length2()),0.f,1.f);
                        if(r.length2()<.073f*.073f&&r.length2()>1.e-9f)node.m_x+=r.normalized()*.073f-r;
                    }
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

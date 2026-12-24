#pragma once
#include <btBulletDynamicsCommon.h>
#include <BulletDynamics/ConstraintSolver/btGeneric6DofSpring2Constraint.h>
#include <array>
#include <memory>
#include <vector>
#include <algorithm>
#include <cmath>

namespace OASIS::Social::Review {
using Vec=btVector3;
using Tr=btTransform;
inline Tr at(Vec p){return Tr(btQuaternion::getIdentity(),p);}
// Bare soles to scalp, excluding hair. The shelter floor is at 0.16 m.
inline constexpr float metric=1.6002f/(1.806f-.0159375f);
inline Vec base(int pose){return {0,.16f-metric*(.0159375f+.305f*pose/8),5.707f+metric*.383f*pose/8};}
inline constexpr int countBones=21, channels=255;
inline constexpr int parent[]={-1,0,1,2,0,4,5,1,7,8,0,10,11,1,13,14,3,16,17,18,19};
inline constexpr const char* names[]={"pelvis","chest","neck","head","thigh.L","shin.L","foot.L","arm.L","forearm.L","hand.L","thigh.R","shin.R","foot.R","arm.R","forearm.R","hand.R","braid1","braid2","braid3","braid4","braid5"};
inline Vec anchors[9][countBones];
struct Grip {bool down=false;Vec p{0,0,0};btQuaternion q{0,0,0,1};bool pinch=false;};
class Puppet {
    btDefaultCollisionConfiguration config;
    btCollisionDispatcher dispatcher{&config};
    btDbvtBroadphase broad;
    btSequentialImpulseConstraintSolver solver;
    btDiscreteDynamicsWorld world{&dispatcher,&broad,&solver,&config};
    std::vector<std::unique_ptr<btCollisionShape>> shapes;
    std::vector<std::unique_ptr<btRigidBody>> bodies;
    std::vector<std::unique_ptr<btTypedConstraint>> joints;
    Tr handOffset[2];
    float savedMass[2]{};
    int priority=0;
    int held[2]{-1,-1};
    Tr bind[countBones];
    Vec lower[countBones],upper[countBones];
    float radius[countBones]{},half[countBones]{};
    void add(btCollisionShape* shape,const Tr& t,float mass){
        shapes.emplace_back(shape);
        Vec inertia(0,0,0);
        if(mass)shape->calculateLocalInertia(mass,inertia);
        auto& b=bodies.emplace_back(std::make_unique<btRigidBody>(mass,nullptr,shape,inertia));
        b->setWorldTransform(t);b->setInterpolationWorldTransform(t);
        b->setDamping(.16f,.65f);b->setFriction(.78f);
        if(mass)b->setActivationState(DISABLE_DEACTIVATION);
        world.addRigidBody(b.get());
    }
    void box(Vec p,Vec size){add(new btBoxShape(size*.5f),at(p),0);}
    static Vec end(int pose,int i){
        Vec p=anchors[pose][i];
        switch(i){
        case 0:return {0,metric*1.053f,0};
        case 1:case 2:return anchors[pose][i+1];
        case 3:return p+metric*Vec(0,.058f,0);
        case 6:case 12:return p+metric*Vec(0,-.03f,-.135f);
        case 9:case 15:return p+metric*Vec(0,-.116f,-.061f);
        case 20:return p+metric*Vec(0,-.085f,0);
        default:return anchors[pose][i+1];
        }
    }
    static Vec axis(int pose,int i){return (end(pose,i)-anchors[pose][i]).normalized();}
    void release(int h){
        if(held[h]<0)return;
        auto& body=*bodies[held[h]];
        world.removeRigidBody(&body);
        Vec inertia(0,0,0);
        body.getCollisionShape()->calculateLocalInertia(savedMass[h],inertia);
        body.setCollisionFlags(body.getCollisionFlags()&~btCollisionObject::CF_KINEMATIC_OBJECT);
        body.setMassProps(savedMass[h],inertia);
        body.updateInertiaTensor();
        body.setLinearVelocity({0,0,0});body.setAngularVelocity({0,0,0});
        world.addRigidBody(&body);
        body.forceActivationState(DISABLE_DEACTIVATION);
        held[h]=-1;
    }
    void pick(int h,const Tr& hand){
        Vec p=hand.getOrigin();
        int id=-1;float best=.14f;
        for(int i=0;i<countBones;i++){
            const auto& t=bodies[i]->getWorldTransform();
            auto local=t.invXform(p);local.setY(local.y()-std::clamp(local.y(),-half[i],half[i]));
            float distance=local.length()-radius[i];
            if(distance<best){best=distance;id=i;}
        }
        if(id<0)return;
        if(held[1-h]==id)release(1-h);
        priority=h;held[h]=id;
        auto& b=*bodies[id];
        handOffset[h]=hand.inverse()*b.getWorldTransform();
        savedMass[h]=1.f/b.getInvMass();
        world.removeRigidBody(&b);
        b.setMassProps(0,Vec(0,0,0));
        b.setCollisionFlags((b.getCollisionFlags()&~btCollisionObject::CF_STATIC_OBJECT)|btCollisionObject::CF_KINEMATIC_OBJECT);
        b.updateInertiaTensor();
        world.addRigidBody(&b);
        b.forceActivationState(DISABLE_DEACTIVATION);
    }
    bool wasDown[2]{};
public:
    bool frozen=false;
    explicit Puppet(int pose){
        world.setGravity({0,-9.81f,0});
        world.getSolverInfo().m_numIterations=32;
        const float widths[]={.107f,.118f,.043f,.094f,.075f,.054f,.054f,.045f,.037f,.035f,.075f,.054f,.054f,.045f,.037f,.035f,.018f,.017f,.016f,.015f,.013f};
        const float mass[]={10,16,1.2f,4.6f,6,3,1,1.9f,1.35f,.5f,6,3,1,1.9f,1.35f,.5f,.15f,.14f,.13f,.12f,.10f};
        std::array<Tr,countBones> rest;
        for(int i=0;i<countBones;i++){
            Vec a=anchors[pose][i],z=end(pose,i);
            radius[i]=(widths[i]*metric);half[i]=std::max(.002f,(z-a).length()*.5f-(widths[i]*metric)*.78f);
            Vec center=(a+z)*.5f+base(pose);
            if(i==0)center.setY(base(pose).y()+metric*.985f);
            if(i==1)center.setZ(center.z()-metric*.03f);
            rest[i]=Tr(shortestArcQuat(Vec(0,1,0),axis(0,i)),center);
            bind[i]=Tr(shortestArcQuat(axis(0,i),axis(pose,i))*rest[i].getRotation(),center);
            add(new btCapsuleShape((widths[i]*metric),2*half[i]),bind[i],mass[i]);
            if(i==0)continue;
            const int j=parent[i];
            auto frame=[&](int k){return Tr(rest[k].getRotation().inverse(),bind[k].invXform(a+base(pose)));};
            auto joint=std::make_unique<btGeneric6DofSpring2Constraint>(*bodies[j],*bodies[i],frame(j),frame(i));
            joint->setLinearLowerLimit({0,0,0});joint->setLinearUpperLimit({0,0,0});
            Vec lo(-.4f,-.47f,-.37f),hi(.58f,.47f,.37f);
            if(i==4||i==10){lo={-2.28f,-.62f,-.66f};hi={.42f,.62f,.66f};}
            if(i==5||i==11){lo={-.04f,-.08f,-.055f};hi={2.56f,.08f,.055f};}
            if(i==7||i==13){lo={-2.55f,-1.1f,-1.65f};hi={1.2f,1.1f,1.65f};}
            if(i==8||i==14){lo={-2.1f,-.6f,-.15f};hi={.36f,.6f,.15f};}
            if(i>=16){lo={-.55f,-.35f,-.55f};hi={.55f,.35f,.55f};}
            lower[i]=lo;upper[i]=hi;
            joint->setAngularLowerLimit(lo);joint->setAngularUpperLimit(hi);
            world.addConstraint(joint.get(),true);joints.emplace_back(std::move(joint));
        }
        box({0,.08f,5.4f},{10,.16f,5});
        box({0,.04f,0},{80,.08f,80});
        box({0,.60f,6.22f},{3.05f,.12f,.42f});
        box({0,1.39f,6.65f},{3.8f,2.3f,.025f});
        box({0,2.62f,5.65f},{4.05f,.15f,2.25f});
        for(float x:{-1.f,1.f}){
            box({1.9f*x,1.39f,5.65f},{.05f,2.3f,2});
            box({1.25f*x,.365f,6.22f},{.09f,.41f,.28f});
        }
        box({-2.24f,1.69f,3.18f},{.1f,3.06f,.1f});
    }
    static bool talkUpper(int i){return !(i>=4&&i<=6)&&!(i>=10&&i<=12);}
    void releaseHands(){release(0);release(1);wasDown[0]=wasDown[1]=false;}
    void talkStep(float dt,const Tr* target){
        // Bullet integrates both legs against the bench and the floor.
        // Reconnect the hip chains after constraining the upper body.
        for(auto& j:joints)j->setEnabled(true);
        world.stepSimulation(dt,6,1.f/120);
        for(int i=0;i<countBones;i++){
            auto& b=*bodies[i];
            Tr next=b.getWorldTransform();
            if(talkUpper(i)){
                next=target[i]*bind[i];b.setLinearVelocity({0,0,0});b.setAngularVelocity({0,0,0});
            }else{
                auto& j=static_cast<btGeneric6DofSpring2Constraint&>(*joints[i-1]);
                Vec shift=(transform(parent[i])*j.getFrameOffsetA()).getOrigin()-(next*j.getFrameOffsetB()).getOrigin();
                next.setOrigin(next.getOrigin()+shift);
            }
            b.setCenterOfMassTransform(next);b.setInterpolationWorldTransform(next);
            world.updateSingleAabb(&b);
        }
    }
    void adopt(const Tr* pose){
        for(int i=0;i<countBones;i++){
            Tr t=pose[i]*bind[i];
            bodies[i]->setCenterOfMassTransform(t);
            bodies[i]->setInterpolationWorldTransform(t);
            world.updateSingleAabb(bodies[i].get());
        }
        stop();
    }
    ~Puppet(){
        release(0);release(1);
        for(auto& j:joints)world.removeConstraint(j.get());
        for(auto& b:bodies)world.removeRigidBody(b.get());
    }
    Tr transform(int i)const{return bodies[i]->getWorldTransform();}
    Tr delta(int i)const{return transform(i)*bind[i].inverse();}
    void stop(){
        for(int i=0;i<countBones;i++){bodies[i]->setLinearVelocity({0,0,0});bodies[i]->setAngularVelocity({0,0,0});}
    }
    void freeze(bool value){
        frozen=value;stop();world.setGravity({0,frozen?0.f:-9.81f,0});
        for(int i=0;i<countBones;i++)bodies[i]->setDamping(frozen?.99998f:.16f,frozen?.99999f:.65f);
    }
    bool limits=true;
    void setLimits(bool enabled){
        if(limits==enabled)return;
        limits=enabled;
        Tr before[countBones];
        for(int i=0;i<countBones;i++)before[i]=transform(i);
        for(int i=1;i<countBones;i++){
            auto& joint=static_cast<btGeneric6DofSpring2Constraint&>(*joints[i-1]);
            joint.setAngularLowerLimit(enabled?lower[i]:Vec(1,1,1));
            joint.setAngularUpperLimit(enabled?upper[i]:Vec(-1,-1,-1));
            if(!enabled)continue;
            // Work in the original parent frame so a corrected shoulder carries the elbow.
            auto pa=before[parent[i]]*joint.getFrameOffsetA();
            auto rel=pa.inverse()*before[i]*joint.getFrameOffsetB();
            Vec angles;
            btGeneric6DofSpring2Constraint::matrixToEulerXYZ(rel.getBasis(),angles);
            for(int k=0;k<3;k++)angles[k]=std::clamp(angles[k],lower[i][k],upper[i][k]);
            btQuaternion q;q.setEulerZYX(-angles.z(),-angles.y(),-angles.x());
            auto next=transform(parent[i])*joint.getFrameOffsetA()*Tr(q)*joint.getFrameOffsetB().inverse();
            bodies[i]->setCenterOfMassTransform(next);
            bodies[i]->setInterpolationWorldTransform(next);
            world.updateSingleAabb(bodies[i].get());
        }
        if(enabled)stop();
    }
    void drop(){bodies[1]->applyCentralImpulse({2,0,5});}
    // Project the chain outward from the last grabbed link, leaving small
    // compliance but never allowing a second kinematic target to tear it apart.
    float closeLinks(){
        int first=held[priority]>=0?held[priority]:held[1-priority];
        if(first<0)return 0;
        bool seen[countBones]{};seen[first]=true;
        float maximum=0;
        for(int pass=0;pass<countBones;pass++){
            bool changed=false;
            for(int i=1;i<countBones;i++){
                int a=parent[i],b=i;
                if(seen[a]==seen[b])continue;
                auto& j=static_cast<btGeneric6DofSpring2Constraint&>(*joints[i-1]);
                Vec error=(transform(a)*j.getFrameOffsetA()).getOrigin()-(transform(b)*j.getFrameOffsetB()).getOrigin();
                int id=seen[a]?b:a;
                if(id==a)error=-error;
                float d=error.length(),slack=i>=16?.001f:.0025f;
                if(d>slack){
                    auto& link=*bodies[id];Tr next=transform(id);
                    next.setOrigin(next.getOrigin()+error*((d-slack)/d));
                    link.setCenterOfMassTransform(next);
                    link.setInterpolationWorldTransform(next);
                    if(d>.04f)link.setLinearVelocity({0,0,0});
                    world.updateSingleAabb(&link);
                }
                maximum=std::max(maximum,std::min(d,slack));seen[id]=true;changed=true;
            }
            if(!changed)break;
        }
        return maximum;
    }
    // Keep the two cervical links inside a shared cone even for two kinematic grips.
    void protectNeck(){
        for(int i:{2,3}){
            auto& joint=static_cast<btGeneric6DofSpring2Constraint&>(*joints[i-1]);
            Tr baseFrame=transform(parent[i])*joint.getFrameOffsetA();
            Tr local=baseFrame.inverse()*transform(i)*joint.getFrameOffsetB();
            auto q=local.getRotation().normalized();
            float angle=btQuaternion::getIdentity().angleShortestPath(q);
            float cap=i==2?.43f:.56f;
            if(angle>cap)q=btQuaternion::getIdentity().slerp(q,cap/angle).normalized();
            Vec slack=local.getOrigin();
            if(slack.length2()>.0025f*.0025f)slack*=.0025f/slack.length();
            Tr fixed=baseFrame*Tr(q,slack)*joint.getFrameOffsetB().inverse();
            bodies[i]->setCenterOfMassTransform(fixed);
            bodies[i]->setInterpolationWorldTransform(fixed);
            world.updateSingleAabb(bodies[i].get());
        }
    }
    Tr guardGrab(int id,Tr desired)const{
        if(id<4||id>=16)return desired;
        // Sample the swept capsule so a fast controller cannot jump through the torso.
        Vec start=transform(id).getOrigin(),endPoint=desired.getOrigin();
        int steps=std::clamp(int((endPoint-start).length()/.024f)+1,1,48);
        Vec point=start,dir=desired.getBasis().getColumn(1);
        for(int s=0;s<steps;s++){
            point+=(endPoint-start)/float(steps);
            for(int other=0;other<16;other++){
                if(other==id||parent[id]==other||parent[other]==id)continue;
                Tr obstacle=transform(other);
                Vec axisY=obstacle.getBasis().getColumn(1);
                float clearance=radius[id]+radius[other]+(other<2?.021f:.006f);
                for(int k=-2;k<=2;k++){
                    Vec diff=point+dir*(half[id]*k*.5f)-obstacle.getOrigin();
                    diff-=axisY*std::clamp(diff.dot(axisY),-half[other],half[other]);
                    float dist=diff.length();
                    if(dist<clearance&&dist>.00001f)point+=diff*((clearance-dist)/dist);
                }
            }
        }
        desired.setOrigin(point);return desired;
    }
    void step(float dt,const Grip* hands){
        for(int h=0;h<2;h++){
            const Tr hand(hands[h].q,hands[h].p);
            if(!hands[h].down)release(h);
            else if(!wasDown[h])pick(h,hand);
            wasDown[h]=hands[h].down;
            if(held[h]>=0){
                auto& b=*bodies[held[h]];
                b.setWorldTransform(guardGrab(held[h],hand*handOffset[h]));
                world.updateSingleAabb(&b);
            }
        }
        // Never solve a constraint between two infinite masses.
        for(int i=1;i<countBones;i++){
            const bool both=(held[0]==i&&held[1]==parent[i])||(held[1]==i&&held[0]==parent[i]);
            joints[i-1]->setEnabled(!both);
        }
        if(frozen&&held[0]<0&&held[1]<0){protectNeck();stop();return;}
        if(held[0]>=0&&held[1]>=0)closeLinks();
        world.stepSimulation(std::clamp(dt,0.f,.05f),6,1.f/120);
        closeLinks();
        protectNeck();
    }
};
}

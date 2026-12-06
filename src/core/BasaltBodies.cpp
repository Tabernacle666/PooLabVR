#include "BasaltBodies.h"

namespace OASIS {
namespace {
constexpr float StepSeconds=1.f/120.f;
constexpr float PalmRadius=.035f;

XMFLOAT3 CrossProduct(XMFLOAT3 a,XMFLOAT3 b){
    XMFLOAT3 value;
    XMStoreFloat3(&value,XMVector3Cross(XMLoadFloat3(&a),XMLoadFloat3(&b)));
    return value;
}

XMFLOAT3 Multiply(XMFLOAT3 a,XMFLOAT3 b){return {a.x*b.x,a.y*b.y,a.z*b.z};}
XMFLOAT3 InertiaAt(const Pose& pose,XMFLOAT3 inverseInertia,XMFLOAT3 v){
    const auto rotation=XMMatrixRotationQuaternion(XMLoadFloat4(&pose.q));
    return TransformDirection(Multiply(TransformDirection(v,XMMatrixTranspose(rotation)),inverseInertia),rotation);
}
XMFLOAT3 Center(const BasaltBodies::Fragment& f){return Transform(f.center,f.pose);}
bool Finite(XMFLOAT3 a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
}

BasaltBodies::Cell BasaltBodies::CellAt(XMFLOAT3 point){
    return {int(std::floor(point.x)),int(std::floor(point.z))};
}

bool BasaltBodies::Insert(const Fragment& fragment){
    const auto e=fragment.halfExtent;
    if(!fragment.id||ids_.contains(fragment.id)||!Finite(fragment.pose.p)||!Finite(e)||
       !Finite(fragment.center)||!std::isfinite(fragment.mass)||fragment.mass<=0||
       std::min({e.x,e.y,e.z})<=.001f)return false;
    const float q2=XMVectorGetX(XMVector4LengthSq(XMLoadFloat4(&fragment.pose.q)));
    if(!std::isfinite(q2)||q2<.5f||q2>1.5f)return false;

    Body body{};
    body.fragment=fragment;
    XMStoreFloat4(&body.fragment.pose.q,XMQuaternionNormalize(XMLoadFloat4(&fragment.pose.q)));
    body.radius=Length(e);
    // A solid box with these half extents has Ixx = m*(ey²+ez²)/3.
    const float m=3.f/fragment.mass;
    body.inverseInertia={m/(e.y*e.y+e.z*e.z),m/(e.x*e.x+e.z*e.z),m/(e.x*e.x+e.y*e.y)};
    const auto index=uint32_t(bodies_.size());
    bodies_.push_back(body);
    ids_.emplace(fragment.id,index);
    Index(index,true);
    if(!fragment.anchored)Activate(index);
    return true;
}

void BasaltBodies::Index(uint32_t index,bool initial){
    auto& body=bodies_[index];
    const XMFLOAT3 radius{body.radius,0,body.radius};
    const auto center=Center(body.fragment);
    const auto low=CellAt(Sub(center,radius)),high=CellAt(Add(center,radius));
    if(!initial&&body.low==low&&body.high==high)return;
    if(!initial){
        for(int z=body.low.z;z<=body.high.z;++z)for(int x=body.low.x;x<=body.high.x;++x){
            auto bucket=cells_.find({x,z});
            std::erase(bucket->second,index);
            if(bucket->second.empty())cells_.erase(bucket);
        }
    }
    for(int z=low.z;z<=high.z;++z)for(int x=low.x;x<=high.x;++x)cells_[{x,z}].push_back(index);
    body.low=low;
    body.high=high;
}

void BasaltBodies::Query(XMFLOAT3 low,XMFLOAT3 high){
    nearby_.clear();
    const auto a=CellAt(low),b=CellAt(high);
    for(int z=a.z;z<=b.z;++z)for(int x=a.x;x<=b.x;++x){
        auto cell=cells_.find({x,z});
        if(cell!=cells_.end())nearby_.insert(nearby_.end(),cell->second.begin(),cell->second.end());
    }
    std::sort(nearby_.begin(),nearby_.end());
    nearby_.erase(std::unique(nearby_.begin(),nearby_.end()),nearby_.end());
}

void BasaltBodies::MarkChanged(uint32_t index){
    auto& body=bodies_[index];
    if(body.dirty)return;
    body.dirty=true;
    dirty_.push_back(index);
}

void BasaltBodies::Activate(uint32_t index){
    auto& body=bodies_[index];
    if(body.fragment.anchored)return;
    body.quietTime=0;
    if(body.awakeIndex!=Invalid)return;
    body.awakeIndex=uint32_t(awake_.size());
    awake_.push_back(index);
    MarkChanged(index);
}

std::optional<BasaltBodies::Contact> BasaltBodies::Sweep(const Fragment& f,XMFLOAT3 from,XMFLOAT3 to,float radius){
    const auto inverse=XMMatrixInverse(nullptr,Matrix(f.pose));
    const auto start=Sub(TransformPoint(from,inverse),f.center);
    const auto end=Sub(TransformPoint(to,inverse),f.center);
    const auto delta=Sub(end,start);
    const float s[]{start.x,start.y,start.z},v[]{delta.x,delta.y,delta.z};
    const float ext[]{f.halfExtent.x+radius,f.halfExtent.y+radius,f.halfExtent.z+radius};
    float enter=0.f,leave=1.f,side{};
    int axis=-1;
    for(int i=0;i<3;++i){
        if(std::abs(v[i])<1e-6f){
            if(std::abs(s[i])>ext[i])return {};
            continue;
        }
        const float a=(-ext[i]-s[i])/v[i],b=(ext[i]-s[i])/v[i];
        if(std::min(a,b)>=enter){
            enter=std::min(a,b);
            axis=i;
            side=v[i]>0.f?-1.f:1.f;
        }
        leave=std::min(leave,std::max(a,b));
        if(enter>leave)return {};
    }
    if(axis<0)return {}; // A palm already inside cannot pull at a distance.
    const XMFLOAT3 localNormal{axis==0?side:0,axis==1?side:0,axis==2?side:0};
    const auto normal=TransformDirection(localNormal,Matrix(f.pose));
    return Contact{Sub(Add(from,Scale(Sub(to,from),enter)),Scale(normal,radius)),normal,enter};
}

float BasaltBodies::Response(const Body& body,XMFLOAT3 arm,XMFLOAT3 normal){
    const auto rotation=InertiaAt(body.fragment.pose,body.inverseInertia,CrossProduct(arm,normal));
    return 1.f/body.fragment.mass+Dot(normal,CrossProduct(rotation,arm));
}

void BasaltBodies::ApplyImpulse(Body& body,XMFLOAT3 arm,XMFLOAT3 impulse){
    body.linear=Add(body.linear,Scale(impulse,1.f/body.fragment.mass));
    body.angular=Add(body.angular,InertiaAt(body.fragment.pose,body.inverseInertia,CrossProduct(arm,impulse)));
}

void BasaltBodies::Push(XMFLOAT3 from,XMFLOAT3 to,float dt){
    const auto delta=Sub(to,from);
    const float length=Length(delta);
    if(length<.001f||length>.35f)return;
    Query({std::min(from.x,to.x)-PalmRadius,0,std::min(from.z,to.z)-PalmRadius},
          {std::max(from.x,to.x)+PalmRadius,0,std::max(from.z,to.z)+PalmRadius});
    uint32_t nearest=Invalid;
    Contact hit{};
    for(const auto index:nearby_){
        const auto candidate=Sweep(bodies_[index].fragment,from,to,PalmRadius);
        if(candidate&&(nearest==Invalid||candidate->fraction<hit.fraction)){
            nearest=index;
            hit=*candidate;
        }
    }
    if(nearest==Invalid||bodies_[nearest].fragment.anchored)return;
    auto& body=bodies_[nearest];
    const auto arm=Sub(hit.position,Center(body.fragment));
    const auto pointVelocity=Add(body.linear,CrossProduct(body.angular,arm));
    const auto palmVelocity=Scale(delta,std::min(1.f/dt,2.2f/length));
    const float closing=Dot(Sub(pointVelocity,palmVelocity),hit.normal);
    if(closing<=.03f)return;
    Activate(nearest);
    const float impulse=std::min(closing/Response(body,arm,hit.normal),body.fragment.mass*1.4f);
    ApplyImpulse(body,arm,Scale(hit.normal,-impulse));
}

void BasaltBodies::Integrate(float dt){
    constexpr XMFLOAT3 up{0,1,0};

    for(size_t i=0;i<awake_.size();++i){
        const auto index=awake_[i];
        auto& body=bodies_[index];
        auto& f=body.fragment;
        body.linear.y-=9.81f*dt;
        auto center=Add(Center(f),Scale(body.linear,dt));
        const float speed=Length(body.angular);
        if(speed>.0001f){
            const auto axis=XMLoadFloat3(&body.angular);
            auto q=XMLoadFloat4(&f.pose.q);
            const auto increment=XMQuaternionRotationAxis(axis,speed*dt);
            XMStoreFloat4(&f.pose.q,XMQuaternionNormalize(XMQuaternionMultiply(q,increment)));
        }
        const auto rotation=XMMatrixRotationQuaternion(XMLoadFloat4(&f.pose.q));
        f.pose.p=Sub(center,TransformDirection(f.center,rotation));
        std::array<XMFLOAT3,8> corners{};
        float bottom=std::numeric_limits<float>::infinity();
        for(uint32_t j=0;j<corners.size();++j){
            corners[j]=Add(center,TransformDirection({(j&1)?f.halfExtent.x:-f.halfExtent.x,
                (j&2)?f.halfExtent.y:-f.halfExtent.y,(j&4)?f.halfExtent.z:-f.halfExtent.z},rotation));
            bottom=std::min(bottom,corners[j].y);
        }
        const bool grounded=bottom<=.0025f;
        body.supported=grounded;
        uint32_t supportCount=0;
        if(grounded){
            XMFLOAT3 support{};
            // Use the supporting face/edge midpoint on flat ground. A
            // vertical supported piece receives no artificial tipping torque.
            for(const auto corner:corners)if(corner.y<=bottom+.002f){
                support=Add(support,corner);
                ++supportCount;
            }
            const auto arm=Sub(Scale(support,1.f/float(supportCount)),center);
            f.pose.p.y-=std::min(bottom,0.f);
            const auto velocity=Add(body.linear,CrossProduct(body.angular,arm));
            if(velocity.y<0.f){
                const float normalImpulse=-velocity.y/Response(body,arm,up);
                ApplyImpulse(body,arm,Scale(up,normalImpulse));
                const auto tangent=Add(body.linear,CrossProduct(body.angular,arm));
                const XMFLOAT3 slide{tangent.x,0,tangent.z};
                const float slideSpeed=Length(slide);
                if(slideSpeed>.0001f){
                    const auto direction=Scale(slide,1.f/slideSpeed);
                    const float friction=std::min(slideSpeed/Response(body,arm,direction),normalImpulse*.65f);
                    ApplyImpulse(body,arm,Scale(direction,-friction));
                }
            }
            body.angular=Scale(body.angular,1.f-2.f*dt);
        }
        Index(index,false);
        MarkChanged(index);

    }
}

void BasaltBodies::SolveContacts(){
    struct Box {
        XMFLOAT3 center;
        std::array<XMFLOAT3,3> axes;
        std::array<float,3> extent;
    };
    auto makeBox=[](const Fragment& f)->Box{
        const auto rotation=XMMatrixRotationQuaternion(XMLoadFloat4(&f.pose.q));
        return {Center(f),{TransformDirection({1,0,0},rotation),TransformDirection({0,1,0},rotation),
                           TransformDirection({0,0,1},rotation)},
                {f.halfExtent.x,f.halfExtent.y,f.halfExtent.z}};
    };
    auto support=[](const Box& box,XMFLOAT3 other,XMFLOAT3 direction){
        auto point=box.center;
        const auto relative=Sub(other,box.center);
        for(uint32_t i=0;i<3;++i){
            const float normal=Dot(box.axes[i],direction);
            const float position=std::abs(normal)>.001f?std::copysign(box.extent[i],normal):
                std::clamp(Dot(box.axes[i],relative),-box.extent[i],box.extent[i]);
            point=Add(point,Scale(box.axes[i],position));
        }
        return point;
    };
    const size_t initialAwake=awake_.size();
    for(size_t i=0;i<initialAwake;++i){
        const uint32_t id=awake_[i];
        auto& a=bodies_[id];
        const auto at=Center(a.fragment);
        const XMFLOAT3 extent{a.radius,0,a.radius};
        Query(Sub(at,extent),Add(at,extent));
        for(const uint32_t other:nearby_){
            if(other==id)continue;
            auto& b=bodies_[other];
            if(other<id&&b.awakeIndex<initialAwake)continue;
            const auto axisDistance=Sub(Center(b.fragment),Center(a.fragment));
            const float reach=a.radius+b.radius;
            if(Dot(axisDistance,axisDistance)>reach*reach)continue;
            const auto boxA=makeBox(a.fragment),boxB=makeBox(b.fragment);
            float penetration=std::numeric_limits<float>::infinity();
            XMFLOAT3 normal{};
            auto overlap=[&](XMFLOAT3 axis){
                const float squared=Dot(axis,axis);
                if(squared<1e-8f)return true;
                axis=Scale(axis,1.f/std::sqrt(squared));
                float sum=0.f;
                for(uint32_t k=0;k<3;++k){
                    sum+=std::abs(Dot(boxA.axes[k],axis))*boxA.extent[k];
                    sum+=std::abs(Dot(boxB.axes[k],axis))*boxB.extent[k];
                }
                const float separation=Dot(axisDistance,axis);
                const float depth=sum-std::abs(separation);
                if(depth<=0.f)return false;
                if(depth<penetration){
                    penetration=depth;
                    normal=Scale(axis,separation<0.f?-1.f:1.f);
                }
                return true;
            };
            bool colliding=true;
            for(uint32_t j=0;j<3&&colliding;++j)colliding=overlap(boxA.axes[j])&&overlap(boxB.axes[j]);
            for(uint32_t j=0;j<3&&colliding;++j)for(uint32_t k=0;k<3&&colliding;++k)
                colliding=overlap(CrossProduct(boxA.axes[j],boxB.axes[k]));
            if(!colliding)continue;
            const auto point=Scale(Add(support(boxA,boxB.center,normal),support(boxB,boxA.center,Scale(normal,-1))),.5f);
            const auto armA=Sub(point,boxA.center),armB=Sub(point,boxB.center);
            const auto velA=Add(a.linear,CrossProduct(a.angular,armA));
            const auto velB=Add(b.linear,CrossProduct(b.angular,armB));
            const float closing=Dot(Sub(velA,velB),normal);
            if(normal.y<-.65f)a.supported=true;
            if(normal.y>.65f)b.supported=true;
            const bool sleeping=b.awakeIndex==Invalid;
            if(sleeping&&closing>.08f)Activate(other);
            const bool movesB=b.awakeIndex!=Invalid;
            const float responseA=Response(a,armA,normal),responseB=movesB?Response(b,armB,normal):0.f;
            if(closing>0.f){
                const auto impulse=Scale(normal,closing/(responseA+responseB));
                ApplyImpulse(a,armA,Scale(impulse,-1.f));
                if(movesB)ApplyImpulse(b,armB,impulse);
            }
            const float correction=std::max(penetration-.001f,0.f)*.55f;
            if(correction<=0.f)continue;
            const float fractionA=movesB?b.fragment.mass/(a.fragment.mass+b.fragment.mass):1.f;
            a.fragment.pose.p=Sub(a.fragment.pose.p,Scale(normal,correction*fractionA));
            Index(id,false);
            MarkChanged(id);
            if(movesB){
                b.fragment.pose.p=Add(b.fragment.pose.p,Scale(normal,correction*(1.f-fractionA)));
                Index(other,false);
                MarkChanged(other);
            }
        }
    }
}

void BasaltBodies::Settle(float dt){
    for(size_t i=0;i<awake_.size();){
        const auto index=awake_[i];
        auto& body=bodies_[index];
        const bool quiet=body.supported&&Dot(body.linear,body.linear)<.065f*.065f&&
                         Dot(body.angular,body.angular)<.30f*.30f;
        body.quietTime=quiet?body.quietTime+dt:0.f;
        if(body.quietTime<.25f){++i;continue;}
        body.linear=body.angular={};
        const auto last=awake_.back();
        awake_[i]=last;
        bodies_[last].awakeIndex=uint32_t(i);
        awake_.pop_back();
        body.awakeIndex=Invalid;
        MarkChanged(index);
    }
}

void BasaltBodies::Step(double time,uint64_t trackingRevision,std::optional<XMFLOAT3> palm){
    movements_.clear();
    const double elapsed=time-previousTime_;
    if(palm&&!Finite(*palm))palm.reset();
    if(previousTime_>0&&elapsed>0&&elapsed<=.05){
        if(palm&&previousPalm_&&trackingRevision==trackingRevision_)Push(*previousPalm_,*palm,float(elapsed));
        if(!awake_.empty())accumulator_+=elapsed;
        else accumulator_=0;
        while(accumulator_>=StepSeconds){
            Integrate(StepSeconds);
            SolveContacts();
            Settle(StepSeconds);
            accumulator_-=StepSeconds;
        }
    }else accumulator_=0;
    previousTime_=time;
    previousPalm_=palm;
    trackingRevision_=trackingRevision;
    for(const auto i:dirty_){
        auto& body=bodies_[i];
        movements_.push_back({body.fragment.id,body.fragment.pose,body.awakeIndex!=Invalid});
        body.dirty=false;
    }
    dirty_.clear();
}
}

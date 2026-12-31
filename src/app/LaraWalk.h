#pragma once
#include <Xinput.h>
#include <numbers>
#include "LaraPhysics.h"
#include "LaraJump.h"

namespace OASIS::Social::Review {
struct Walk {
    struct Contact { Vec point{0,0,0}; btQuaternion rot{0,0,0,1}; bool down=false,moving=false; Vec landing{0,0,0}; };
    Contact feet[2],hands[2],knees[2];
    int steerEdge=0;
    float steerTime=0,turnSpeed=0;
    bool toePivot=false;
    static constexpr float dwell=.34f;
    float supportLift=0;
    // Contact landmarks sampled from the mirrored Lara17 skin during Load.
    static inline std::array<std::vector<Vec>,countBones> supports;
    struct KneeSample {Vec point;float thigh;};
    static inline std::vector<KneeSample> cap;
    static void beginSkin(){
        for(auto& points:supports)points.clear();
        cap.clear();
    }
    static void sampleSkin(Vec pt,unsigned j,float thigh){
        if(j==4||j==5||j==36){
            Vec v=pt-anchors[0][5];
            Vec upper=anchors[0][4]-anchors[0][5],lower=anchors[0][6]-anchors[0][5];
            if(2*v.dot(upper)<=upper.length2()&&2*v.dot(lower)<=lower.length2())
                cap.push_back({v,thigh});
        }
        if(j!=5&&j!=6&&j!=8&&j!=9)return;
        pt-=anchors[0][j];
        if(j==5||j==8){
            auto link=anchors[0][j+1]-anchors[0][j];
            if(2*pt.dot(link)>link.length2())return;
        }
        supports[j].push_back(pt);
    }
    static float kneeClearance(int joint,const Tr* d){
        Vec thigh=-d[joint-1].getBasis()[1],shin=-d[joint].getBasis()[1];
        if(joint==11){thigh.setX(-thigh.x());shin.setX(-shin.x());}
        float height=0;
        for(const auto& v:cap){
            height=std::max(height,shin.lerp(thigh,v.thigh).dot(v.point));
        }
        return height;
    }
    static float clearance(int joint,const btQuaternion& rotation){
        Vec down=quatRotate(rotation.inverse(),Vec(0,-1,0));
        if(joint>=10){joint-=6;down.setX(-down.x());}
        float height=0;
        for(const auto& point:supports[joint])height=std::max(height,down.dot(point));
        return height;
    }
    static btQuaternion palm(int side){
        return btQuaternion(Vec(0,0,1),side?1.42f:-1.42f)*btQuaternion(Vec(1,0,0),1.20f);
    }
    Vec location{0,0,0},velocity{0,0,0};
    float heading=0,look=0,tilt=0,stride=0,weight=0;
    int stance=3; // prone, all fours, stealth, standing
    float level=3,hold=0,pause=0,toes=0;
    float levelRate=0,lookRate=0,tiltRate=0,toeRate=0;
    Vec acceleration{0,0,0};
    int edge=0;
    static constexpr float response=11.f; // existing stick response, per second
    // A quintic starts and ends each change with zero speed and acceleration.
    // Its peak derivative is 15/8. Keep the original 2.6 levels/s as the
    // peak instead of reaching it in the first frame.
    static constexpr float transition=(15.f/8.f)/2.6f;
    static float ease(float x){
        x=std::clamp(x,0.f,1.f);
        const float u=std::min(x,1-x);
        const float amount=u*u*u*(10+u*(6*u-15));
        return x<=.5f?amount:1-amount;
    }
    // Exact critically damped response to a held command. Two poles at
    // twice the old rate preserve the mean delay, including on reversal.
    template<class T>
    static void follow(T& value,T& rate,T target,float frequency,float dt){
        if(dt<=0)return;
        const float omega=2*frequency,decay=std::exp(-omega*dt);
        const T offset=value-target,slope=rate+offset*omega;
        value=target+(offset+slope*dt)*decay;
        rate=(rate-slope*(omega*dt))*decay;
    }
    void posture(float y,float dt){
        int sign=y>.965f?1:y<-.965f?-1:0;
        if(std::abs(y)<.84f||edge*y<0){edge=0;hold=0;}
        if(sign)edge=sign;
        pause=std::max(0.f,pause-dt);
        if(level!=stance){
            // A jump requested on the way down first brakes the descent.
            const float target=std::copysign(1/transition,float(stance)-level);
            const float before=levelRate;
            levelRate+=(target-before)*(1-std::exp(-response*dt));
            level=std::clamp(level+target*dt+(before-levelRate)/response,0.f,3.f);
            if((stance-level)*target<=0){level=float(stance);levelRate=0;}
        }
        if(edge&&pause==0&&level==stance){
            hold+=dt;
            if(hold>dwell){
                int desired=std::clamp(stance+edge,0,3);
                if(desired!=stance){stance=desired;hold=0;pause=.56f;}
            }
        }
        follow(toes,toeRate,stance==3&&edge==1&&hold>dwell?1.f:0.f,9.f,dt);
    }
    static float smooth(float x){x=std::clamp(x,0.f,1.f);return x*x*(3-2*x);}
    static float axis(int raw){
        const float x=std::clamp(float(raw)/32767.f,-1.f,1.f);
        return std::copysign(std::max(0.f,std::abs(x)-.17f)/.83f,x);
    }
    Jump jump;
    void requestJump(){
        if(!jump.active){
            jump.queued=true;stance=3;
            edge=0;hold=0;
        }
    }
    float animate(const XINPUT_GAMEPAD& pad,float dt,Tr* d){
        jump.advance(dt,level==3);
        const bool gathering=jump.queued||jump.active;
        const float gain=1-std::exp(-response*dt);
        float steer=-axis(pad.sThumbRX);
        float vertical=axis(pad.sThumbRY);
        // A circular stick cannot reach both axis stops on the diagonal.
        bool rise=stance==3&&vertical>.50f&&std::hypot(steer,vertical)>.81f;
        // Soft deflection looks around indefinitely. Require a fresh, deliberate
        // hold on the horizontal stop or high diagonal before moving the feet.
        const bool diagonal=rise&&std::abs(steer)>.50f;
        if(diagonal!=toePivot||steer*steerEdge<0||(!diagonal&&(rise||std::abs(steer)<.84f))){
            steerEdge=0;steerTime=0;
        }
        toePivot=diagonal;
        if(diagonal||(!rise&&std::abs(steer)>.965f))steerEdge=steer>0?1:-1;
        if(steerEdge)steerTime+=dt;
        const float turnRate=toePivot?2.05f*toes:1.72f;
        turnSpeed+=gain*((steerTime>dwell?-turnRate*steer:0.f)-turnSpeed);
        follow(look,lookRate,-std::clamp(steer*.82f,-.7854f,.7854f),response,dt);
        const float previousProne=ease(1-level);
        posture(gathering?0.f:rise?1.f:vertical,dt);
        follow(tilt,tiltRate,std::clamp((rise?1.f:vertical)*.82f,-.7854f,.7854f),response,dt);
        float low=ease(2-level),prone=ease(1-level);
        float crouch=ease(3-level);
        heading=std::remainder(heading+turnSpeed*dt*(1-.62f*low),6.2831853f);
        Vec input(-axis(pad.sThumbLX),0,-axis(pad.sThumbLY));
        input/=std::max(1.f,input.length());
        input.setX(input.x()*.79f);
        input.setZ(input.z()*(input.z()<0?1.14f:.72f));
        input*=1-.31f*crouch-.32f*low-.08f*prone-.25f*toes;
        // Two-foot vertical jump. Brake during the arm raise, keep the
        // landing spot fixed through flight, then return the left stick.
        if(gathering)input.setZero();
        follow(velocity,acceleration,input,response,dt);
        const btQuaternion facing(Vec(0,1,0),heading);
        location+=quatRotate(facing,velocity)*dt;
        const float speed=velocity.length();
        weight+=gain*(std::min(1.f,speed*3.f+std::abs(turnSpeed)*.23f)-weight);
        const float rate=.88f+.48f*toes*std::abs(turnSpeed)+.54f*prone+.36f*speed;
        stride=std::fmod(stride+dt*rate,1.f);
        const float sway=weight*std::sin(stride*6.2831853f);
        const Vec root=base(0);
        auto pivot=[&](int k){return root+anchors[0][k];};
        auto turn=[&](int k,Vec axis,float angle){return at(pivot(k))*Tr(btQuaternion(axis,angle))*at(-pivot(k));};
        // Standing hip height from the measured chain, leaving 0.1 mm of IK slack.
        Vec span=pivot(6)-pivot(4);span.setX(span.x()+.027f);
        float reach=(pivot(5)-pivot(4)).length()+(pivot(6)-pivot(5)).length()-.0001f;
        float stand=std::sqrt(std::max(0.f,reach*reach-span.x()*span.x()-span.z()*span.z()))+span.y();
        const float glide=(1-crouch)*(1-toes)*std::min(1.f,std::abs(velocity.z())*2);
        const float twist=weight*std::cos(stride*6.2831853f);
        // Match the support height to the rotated sole, including partial heel raises.
        const Vec ankleAxis(1,0,0);
        const float fullPitch=-.55f; // same plantar flexion used on tiptoe
        const float neutral=pivot(6).y()-.16f;
        Jump::Pose leap;
        if(jump.active){
            // Derivative of ankle lift at full roll, from the support vertex.
            const auto roll=btMatrix3x3(btQuaternion(ankleAxis,fullPitch));
            float raised=0,slope=0;
            for(const auto& p:supports[6]){
                float h=-roll[1].dot(p)-neutral;
                if(h>raised){raised=h;slope=fullPitch*roll[2].dot(p);}
            }
            leap=Jump::sample(jump.time,raised,slope);
        }
        float point=std::max(toes,leap.point);
        const btQuaternion plantar(ankleAxis,fullPitch*point);
        const float lift=point>0?std::max(0.f,clearance(6,plantar)-neutral):0.f;
        float bend=crouch;
        if(jump.active)bend=std::clamp((lift+leap.air-leap.body)/Jump::depth,0.f,1.f);
        const float postureY=jump.active?leap.body+(1-leap.gather)*lift:lift-.207f*crouch;
        const Vec pelvis(-(.018f+.017f*glide)*sway,stand-weight*((.024f+.040f*crouch)*(1-.8f*toes)+.012f*std::cos(stride*12.56637f))+postureY,0);
        d[0]=at(root+location)*Tr(facing)*at(pelvis-root)*turn(0,{0,0,1},-(.031f+.055f*glide)*sway)*turn(0,{0,1,0},-(.084f+.056f*glide)*twist);
        d[1]=d[0]*turn(1,{1,0,0},-.40f*bend)*turn(1,{0,1,0},(.185f+.066f*glide)*twist+.18f*look)*turn(1,{0,0,1},(.042f+.055f*glide)*sway);
        d[2]=d[1]*turn(2,{0,1,0},look*.26f)*turn(2,{1,0,0},tilt*.32f+.14f*bend);
        d[3]=d[2]*turn(3,{0,1,0},look*.56f)*turn(3,{1,0,0},tilt*.68f+.13f*bend);
        for(int side=0;side<2;side++){
            int leg=4+side*6,arm=leg+3;
            float sign=side?1.f:-1.f;
            const float phase=std::fmod(stride+.5f*side,1.f);
            float swing=std::max(0.f,(phase-.5f)*2);
            float along=phase<.5f?.25f-phase:-.25f+.5f*swing*swing*(3-2*swing);
            // Hold world-space ankle and yaw for the entire support interval.
            auto& pin=feet[side];
            Vec rest=pivot(leg+2)-root;
            rest.setX(rest.x()-(.027f+.033f*glide)*sign);
            Vec foot=root+location+quatRotate(facing,rest);
            // Release the planted foot only once its pose carries no weight.
            if(low==1)pin.down=pin.moving=false;
            if(!pin.down){pin.point=foot;pin.rot=facing;pin.down=true;}
            if(swing>0){
                float u=smooth(swing);
                Vec ahead=root+location+quatRotate(facing,rest+velocity*(.25f/rate));
                foot=pin.point.lerp(ahead,u);
                pin.moving=true;pin.landing=ahead;
            }else {
                if(pin.moving){pin.moving=false;pin.point=pin.landing;pin.rot=facing;}
                foot=pin.point;
            }
            if(jump.active){
                Vec centre=root+location+quatRotate(facing,rest);
                foot=foot.lerp(centre,leap.gather);
                if(leap.gather==1){pin.point=centre;pin.rot=facing;pin.moving=false;}
            }
            foot.setY(foot.y()+lift+leap.air+weight*(1-leap.gather)*(.064f-.041f*toes)*std::pow(std::sin(swing*3.14159265f),2.f));
            Vec hip=d[0]*pivot(leg);
            Vec line=foot-hip;
            float upper=(pivot(leg+1)-pivot(leg)).length(),lower=(pivot(leg+2)-pivot(leg+1)).length();
            float length=std::clamp(line.length(),.15f,upper+lower-.0001f);
            Vec dir=line.normalized(),pole=quatRotate(facing,Vec(.045f*sign,0,-1));
            pole=(pole-dir*dir.dot(pole)).normalized();
            float mid=(upper*upper-lower*lower+length*length)/(2*length);
            Vec knee=hip+dir*mid+pole*std::sqrt(std::max(0.f,upper*upper-mid*mid));
            Vec ankle=hip+dir*length;
            auto align=[&](int k,Vec a,Vec b){
                Vec rest=quatRotate(facing,(pivot(k+1)-pivot(k)).normalized());
                return at(a)*Tr(shortestArcQuat(rest,(b-a).normalized())*facing)*at(-pivot(k));
            };
            d[leg]=align(leg,hip,knee);d[leg+1]=align(leg+1,knee,ankle);
            d[leg+2]=at(ankle)*Tr(pin.rot.slerp(facing,smooth(swing))*plantar)*at(-pivot(leg+2));
            d[arm]=d[1]*turn(arm,{0,0,1},.035f*sign)*turn(arm,{1,0,0},-.042f+along*velocity.z()*.99f+std::numbers::pi_v<float>*leap.arms);
            d[arm+1]=d[arm]*turn(arm+1,{1,0,0},-.16f+.034f*twist*sign);
            d[arm+2]=d[arm+1]*turn(arm+2,{0,1,0},sign*(.15f+.05f*sway));
        }
        const Vec shin(-.014f,.009f,.41f);
        float kneeHeight=0;
        if(low==0){
            supportLift=0;
            for(auto& h:hands)h.down=h.moving=false;
            for(auto& k:knees)k.down=k.moving=false;
        }else{
            // Build the complete support pose, then blend its rotations through
            // the same chain on descent and ascent. No snap at a mode switch.
            Tr upright[16];
            std::copy_n(d,16,upright);
            Vec up(0,1,0),right(1,0,0);
            Vec ground=root+location+Vec(0,.16f-root.y(),0);
            float y=.389f-.214f*prone;
            Vec centre=ground+quatRotate(facing,Vec(.023f*sway,y,.03f));
            btQuaternion q[4];
            q[0]=facing*btQuaternion(up,.16f*sway)*btQuaternion(right,-1.22f-.30f*prone);
            q[1]=facing*btQuaternion(up,-.12f*sway+.14f*look)*btQuaternion(right,-1.91f+.50f*prone+.035f*sway);
            q[2]=q[1]*btQuaternion(right,.45f+.33f*tilt)*btQuaternion(up,.4f*look);
            q[3]=q[2]*btQuaternion(right,.43f+.52f*tilt)*btQuaternion(up,.6f*look);
            for(int k=0;k<4;k++){
                Vec anchor=pivot(k);
                Vec point=k?d[parent[k]]*anchor:centre;
                d[k]=at(point)*Tr(q[k])*at(-anchor);
            }
            const float palmHeight=clearance(9,palm(0));
            // Measure clearance on the horizontal shin. Extend to Social's
            // prone target as the back of the thigh rotates toward the floor.
            auto bent=shortestArcQuat((pivot(6)-pivot(5)).normalized(),shin.normalized());
            kneeHeight=std::lerp(clearance(5,bent),.054f,prone);
            for(int order=0;order<2;order++){
                int side=stride<.5f?order:1-order;
                int leg=4+6*side,arm=leg+3;
                float sign=side?1.f:-1.f;
                auto plant=[&](Contact& c,Vec local,int offset,float reachChange){
                    // The contact must follow the change of stance even during
                    // the support half of the stride, or a knee can fold back.
                    if(c.down&&prone!=previousProne){
                        Vec step=quatRotate(facing,Vec(0,0,reachChange*(prone-previousProne)));
                        c.point+=step;c.landing+=step;
                    }
                    local.setZ(local.z()+reachChange*prone);
                    float phase=std::fmod(stride+.5f*offset,1.f);
                    Vec origin=root+location;origin.setY(.16f);
                    auto next=origin+quatRotate(facing*btQuaternion(Vec(0,1,0),turnSpeed*.38f*.25f/rate),local+velocity*(.25f/rate));
                    if(!c.down){c.point=origin+quatRotate(facing,local);c.rot=facing;c.down=true;}
                    if(phase<.5f){if(c.moving){c.point=c.landing;c.rot=facing;c.moving=false;}return c.point;}
                    float u=2*phase-1;
                    Vec out=c.point.lerp(next,smooth(u));
                    out.setY(out.y()+.043f*weight*std::sin(3.141593f*u));
                    c.moving=true;c.landing=next;
                    return out;
                };
                auto aim=[&](int i,Vec from,Vec target){
                    Vec start=quatRotate(facing,pivot(i+1)-pivot(i));
                    Vec dest=target-from;
                    auto rotation=shortestArcQuat(start.normalized(),dest.normalized())*facing;
                    d[i]=at(from)*Tr(rotation)*at(-pivot(i));
                    return d[i]*pivot(i+1);
                };
                Vec hip=d[0]*pivot(leg);
                Vec knee=plant(knees[side],{.121f*sign,kneeHeight,.047f},side,.33f);
                // On all fours the supporting knee sets pelvis height. Blend that
                // support out continuously as the thigh extends behind the pelvis.
                const float radius=(pivot(leg+1)-pivot(leg)).length();
                if(order==0){
                    Vec ray=knee-hip;
                    float h=std::sqrt(std::max(0.f,radius*radius-ray.x()*ray.x()-ray.z()*ray.z()));
                    supportLift+=gain*((knee.y()+h-hip.y())*(1-prone)-supportLift);
                    Vec correction(0,supportLift,0);
                    for(int j=0;j<16;j++)d[j]=at(correction)*d[j];
                    hip+=correction;
                }
                // A planted knee can slide along the floor while lowering the body.
                // Project onto the reachable circle without lifting the entire torso.
                if(prone>0){
                    Vec flat=knee-hip;flat.setY(0);
                    float height=hip.y()-knee.y();
                    float reach=std::sqrt(std::max(0.f,radius*radius-height*height));
                    Vec aimDir=flat.length2()>0?flat.normalized():quatRotate(facing,Vec(0,0,1));
                    knee+=(aimDir*reach-flat)*prone;
                }
                Vec actual=aim(leg,hip,knee);
                Vec heel=aim(leg+1,actual,actual+quatRotate(facing,Vec(-shin.x()*sign,shin.y(),shin.z())));
                d[leg+2]=at(heel)*Tr(facing*btQuaternion(Vec(1,0,0),-2.81f))*at(-pivot(leg+2));
                Vec shoulder=d[1]*pivot(arm);
                Vec wrist=plant(hands[side],{.169f*sign,palmHeight,-.39f},1-side,-.125f);
                float a=(pivot(arm+1)-pivot(arm)).length(),b=(pivot(arm+2)-pivot(arm+1)).length();
                Vec ray=wrist-shoulder;
                float len=std::clamp(ray.length(),.05f,a+b-.0001f);
                ray.normalize();
                Vec pole=quatRotate(facing,Vec(sign*.64f,-.45f*(1-prone),1));
                pole=(pole-ray*ray.dot(pole)).normalized();
                float mid=(a*a-b*b+len*len)/(2*len);
                Vec elbow=aim(arm,shoulder,shoulder+ray*mid+pole*std::sqrt(std::max(0.f,a*a-mid*mid)));
                Vec end=aim(arm+1,elbow,wrist);
                d[arm+2]=at(end)*Tr(hands[side].rot*palm(side))*at(-pivot(arm+2));
            }
            if(low<1)for(int k=0;k<16;k++){
                Vec anchor=pivot(k);
                Vec point=k?d[parent[k]]*anchor:(upright[k]*anchor).lerp(d[k]*anchor,low);
                auto rot=upright[k].getRotation().slerp(d[k].getRotation(),low).normalized();
                d[k]=at(point)*Tr(rot)*at(-anchor);
            }
        }
        // Interpolating rotations alone can send feet or palms through the
        // slab. Lift the end of each affected link on its own reach sphere.
        if(low>0)for(int baseJoint:{4,7,10,13}){
            for(int i=baseJoint;i<baseJoint+2;i++){
                int end=i+1;
                Vec p=d[i]*pivot(i),q=d[i]*pivot(end);
                float floor=.16f+clearance(end,d[end].getRotation());
                if(end==5||end==11)floor=std::max(floor,.16f+std::max(kneeHeight,kneeClearance(end,d)));
                if(q.y()>=floor)continue;
                Vec line=q-p;
                float len=line.length(),dy=std::min(len,floor-p.y());
                Vec flat=line;flat.setY(0);
                if(flat.length2()==0)flat=quatRotate(facing,Vec(0,0,i==baseJoint?-1:1));
                Vec dest=flat.normalized()*std::sqrt(std::max(0.f,len*len-dy*dy));
                dest.setY(dy);
                auto spin=shortestArcQuat(line.normalized(),dest.normalized());
                d[i]=at(p)*Tr(spin)*at(-p)*d[i];
                Vec shift=d[i]*pivot(end)-q;
                for(int j=end;j<=baseJoint+2;j++)d[j]=at(shift)*d[j];
            }
        }
        return leap.body; // vertical input for offline calibration
    }
};
}

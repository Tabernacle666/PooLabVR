#pragma once
#include <Xinput.h>
#include "LaraPhysics.h"

namespace OASIS::Social::Review {
struct Walk {
    struct Contact { Vec point{0,0,0}; btQuaternion rot{0,0,0,1}; bool down=false,moving=false; Vec landing{0,0,0}; };
    Contact feet[2],hands[2],knees[2];
    int steerEdge=0;
    float steerTime=0,turnSpeed=0;
    bool approach=false;
    Vec destination{0,0,0};
    float bearing=0;
    Vec supportOffset{0,0,0};
    Vec location{0,0,0},velocity{0,0,0};
    float heading=0,look=0,tilt=0,stride=0,weight=0;
    int stance=3; // prone, all fours, stealth, standing
    float level=3,hold=0,pause=0,toes=0;
    int edge=0;
    void posture(float y,float dt){
        int sign=y>.965f?1:y<-.965f?-1:0;
        if(std::abs(y)<.84f||edge*y<0){edge=0;hold=0;}
        if(sign)edge=sign;
        pause=std::max(0.f,pause-dt);
        level+=std::clamp(float(stance)-level,-dt*2.6f,dt*2.6f);
        if(edge&&pause==0&&std::abs(level-stance)<.001f){
            hold+=dt;
            if(hold>.34f){
                int desired=std::clamp(stance+edge,0,3);
                if(desired!=stance){stance=desired;hold=0;pause=.56f;}
            }
        }
        toes+=((stance==3&&edge==1&&hold>.34f?1.f:0.f)-toes)*(1-std::exp(-9.f*dt));
    }
    static float smooth(float x){x=std::clamp(x,0.f,1.f);return x*x*(3-2*x);}
    static float axis(int raw){
        const float x=std::clamp(float(raw)/32767.f,-1.f,1.f);
        return std::copysign(std::max(0.f,std::abs(x)-.17f)/.83f,x);
    }
    void animate(const XINPUT_GAMEPAD& pad,float dt,Tr* d){
        const float gain=1-std::exp(-11.f*dt);
        float steer=-axis(pad.sThumbRX);
        float vertical=axis(pad.sThumbRY);
        // A circular stick cannot reach both axis stops on the diagonal.
        bool rise=stance==3&&vertical>.50f&&std::hypot(steer,vertical)>.81f;
        if(std::abs(steer)<.84f||steer*steerEdge<0){steerEdge=0;steerTime=0;}
        if(std::abs(steer)>.965f)steerEdge=steer>0?1:-1;
        if(steerEdge)steerTime+=dt;
        const bool pivotReady=std::abs(look)>=.7854f*std::abs(steer);
        if(!approach)turnSpeed+=gain*((rise&&toes>.12f&&pivotReady?-2.05f*steer:!rise&&steerTime>.34f?-1.72f*steer:0.f)-turnSpeed);
        look+=gain*(-std::clamp(steer*.82f,-.7854f,.7854f)-look);
        posture(rise?1.f:vertical,dt);
        tilt+=gain*(std::clamp((rise?1.f:vertical)* .82f,-.7854f,.7854f)-tilt);
        float low=1-smooth(level-1),prone=1-smooth(level);
        float crouch=1-smooth(level-2);
        heading=std::remainder(heading+turnSpeed*dt*(1-.62f*low),6.2831853f);
        Vec input(-axis(pad.sThumbLX),0,-axis(pad.sThumbLY));
        input/=std::max(1.f,input.length());
        input.setX(input.x()*.79f);
        input.setZ(input.z()*(input.z()<0?1.14f:.72f));
        input*=1-.31f*crouch-.32f*low-.08f*prone-.25f*toes;
        if(approach){
            Vec diff=destination-location;
            float angle=std::remainder(bearing-heading,6.2831853f);
            turnSpeed=std::clamp(angle*5,-2.f,2.f);
            input=quatRotate(btQuaternion(Vec(0,1,0),-heading),diff)*(level>2.99f?4.f:0.f);
            input/=std::max(1.f,input.length());
        }
        velocity+=(input-velocity)*gain;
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
        const Vec pelvis(-(.018f+.017f*glide)*sway,stand-weight*((.024f+.040f*crouch)*(1-.8f*toes)+.012f*std::cos(stride*12.56637f))-.207f*crouch+.075f*toes,0);
        d[0]=at(root+location)*Tr(facing)*at(pelvis-root)*turn(0,{0,0,1},-(.031f+.055f*glide)*sway)*turn(0,{0,1,0},-(.084f+.056f*glide)*twist);
        d[1]=d[0]*turn(1,{1,0,0},-.40f*crouch)*turn(1,{0,1,0},(.185f+.066f*glide)*twist+.18f*look)*turn(1,{0,0,1},(.042f+.055f*glide)*sway);
        d[2]=d[1]*turn(2,{0,1,0},look*.26f)*turn(2,{1,0,0},tilt*.32f+.14f*crouch);
        d[3]=d[2]*turn(3,{0,1,0},look*.56f)*turn(3,{1,0,0},tilt*.68f+.13f*crouch);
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
            if(low>.001f)pin.down=pin.moving=false;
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
            foot.setY(foot.y()+.075f*toes+weight*(.064f-.041f*toes)*std::pow(std::sin(swing*3.14159265f),2.f));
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
            d[leg+2]=at(ankle)*Tr(pin.rot.slerp(facing,smooth(swing))*btQuaternion(Vec(1,0,0),-.55f*toes))*at(-pivot(leg+2));
            d[arm]=d[1]*turn(arm,{0,0,1},.035f*sign)*turn(arm,{1,0,0},-.042f+along*velocity.z()*.99f);
            d[arm+1]=d[arm]*turn(arm+1,{1,0,0},-.16f+.034f*twist*sign);
            d[arm+2]=d[arm+1]*turn(arm+2,{0,1,0},sign*(.15f+.05f*sway));
        }
        if(low>0){
            // Floor-relative targets, followed by forward reconstruction to keep bone lengths.
            Vec up(0,1,0),right(1,0,0);
            Vec ground=root+location+Vec(0,.16f-root.y(),0);
            float y=.389f-.214f*prone;
            Vec centre=ground+quatRotate(facing,Vec(.023f*sway,y,.03f));
            btQuaternion q[countBones];
            q[0]=facing*btQuaternion(up,.16f*sway)*btQuaternion(right,-1.22f-.30f*prone);
            q[1]=facing*btQuaternion(up,-.12f*sway+.14f*look)*btQuaternion(right,-1.91f+.50f*prone+.035f*sway);
            q[2]=q[1]*btQuaternion(right,.45f+.33f*tilt)*btQuaternion(up,.4f*look);
            q[3]=q[2]*btQuaternion(right,.43f+.52f*tilt)*btQuaternion(up,.6f*look);
            for(int side=0;side<2;side++){
                int leg=4+6*side,arm=leg+3;
                float sign=side?1.f:-1.f;
                float ph=6.2831853f*stride+side*3.14159265f;
                Vec drive=velocity*std::cos(ph)*.24f;
                auto orient=[&](int i,Vec direction){
                    return facing*shortestArcQuat((pivot(i+1)-pivot(i)).normalized(),direction.normalized());
                };
                Vec thigh=Vec(.055f*sign,-.36f+.30f*prone,.019f+.345f*prone)+drive;
                Vec shin=Vec(.014f*sign,-.019f,.405f);
                q[leg]=orient(leg,thigh);
                q[leg+1]=orient(leg+1,shin);
                q[leg+2]=facing*btQuaternion(right,-2.81f);
                // Opposite arm and knee advance together. Elbows stay outboard.
                Vec upper(.055f*sign,-.222f+.08f*prone,.045f-.20f*prone);
                Vec lower(-.031f*sign,-.196f+.132f*prone,-.076f-.13f*prone);
                float lift=std::max(0.f,std::sin(ph))*weight;
                upper-=drive*.55f;lower-=drive*.45f;
                lower.setZ(lower.z()-.075f*lift);
                q[arm]=orient(arm,upper);q[arm+1]=orient(arm+1,lower);
                q[arm+2]=facing*btQuaternion(right,1.035f);
            }
            for(int k=0;k<16;k++){
                auto rot=d[k].getRotation().slerp(q[k],low).normalized();
                Vec anchor=pivot(k);
                Vec point=k?d[parent[k]]*anchor:(d[0]*anchor).lerp(centre,low);
                d[k]=at(point)*Tr(rot)*at(-anchor);
            }
        }
        if(low<.999f){
            supportOffset.setZero();
            for(auto& h:hands)h.down=h.moving=false;
            for(auto& k:knees)k.down=k.moving=false;
        }else for(int order=0;order<2;order++){
            int side=stride<.5f?order:1-order;
            int leg=4+6*side,arm=leg+3;
            float sign=side?1.f:-1.f;
            auto plant=[&](Contact& c,Vec local,int offset){
                float phase=std::fmod(stride+.5f*offset,1.f);
                Vec origin=root+location;origin.setY(.16f);
                auto next=origin+quatRotate(facing*btQuaternion(Vec(0,1,0),turnSpeed*.38f*.25f/rate),local+velocity*(.25f/rate));
                if(offset==side&&phase>=.5f){
                    // Predict touchdown on the sphere swept by the thigh.
                    Vec hip=d[0]*pivot(leg)+supportOffset*.14f+quatRotate(facing,velocity*((1-phase)/rate));
                    float reach=(pivot(leg+1)-pivot(leg)).length();
                    Vec line=next-hip;
                    if(prone>.5f){
                        line.setY(0);
                        float y=hip.y()-next.y();
                        next=hip+line.normalized()*std::sqrt(std::max(.001f,reach*reach-y*y));
                        next.setY(origin.y()+local.y());
                    }
                }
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
            Vec knee=plant(knees[side],{.121f*sign,.054f,.047f+.33f*prone},side);
            // Adjust pelvis height to the supporting thigh before solving the arms.
            if((stride<.5f?0:1)==side){
                Vec ray=knee-hip;
                float radius=(pivot(leg+1)-pivot(leg)).length();
                Vec correction;
                if(prone>.5f){
                    float height=hip.y()-knee.y();
                    ray.setY(0);
                    float reach=std::sqrt(std::max(.001f,radius*radius-height*height));
                    Vec bias=supportOffset*(1-std::min(1.f,dt*6));
                    correction=ray-(ray-bias).normalized()*reach;
                }else{
                    float h=std::sqrt(std::max(.0001f,radius*radius-ray.x()*ray.x()-ray.z()*ray.z()));
                    correction={0,knee.y()+h-hip.y(),0};
                }
                supportOffset=correction;
                for(int j=0;j<16;j++)d[j]=at(correction)*d[j];
                hip+=correction;
            }
            Vec actual=aim(leg,hip,knee);
            Vec heel=aim(leg+1,actual,actual+quatRotate(facing,Vec(.014f*sign,.009f,.41f)));
            d[leg+2]=at(heel)*Tr(facing*btQuaternion(Vec(1,0,0),-2.81f))*at(-pivot(leg+2));
            Vec shoulder=d[1]*pivot(arm);
            Vec wrist=plant(hands[side],{.169f*sign,.045f,-.39f-.125f*prone},1-side);
            float a=(pivot(arm+1)-pivot(arm)).length(),b=(pivot(arm+2)-pivot(arm+1)).length();
            Vec ray=wrist-shoulder;
            float len=std::clamp(ray.length(),.05f,a+b-.0001f);
            ray.normalize();
            Vec pole=quatRotate(facing,Vec(sign*.64f,-.45f,1));
            pole=(pole-ray*ray.dot(pole)).normalized();
            float mid=(a*a-b*b+len*len)/(2*len);
            Vec elbow=aim(arm,shoulder,shoulder+ray*mid+pole*std::sqrt(std::max(0.f,a*a-mid*mid)));
            Vec end=aim(arm+1,elbow,wrist);
            d[arm+2]=at(end)*Tr(hands[side].rot*btQuaternion(Vec(0,0,1),1.42f*sign)*btQuaternion(Vec(1,0,0),1.20f))*at(-pivot(arm+2));
        }
        for(int k=16;k<21;k++)d[k]=d[k==16?3:k-1]*turn(k,{0,0,1},.028f*weight*std::sin(6.2831853f*stride-.48f*(k-16)));
    }
};
}

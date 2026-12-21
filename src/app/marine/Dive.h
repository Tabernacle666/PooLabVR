#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Metres, +Y up, +Z out to sea. No dependency on a renderer or headset.
namespace marine {
constexpr float tau=6.2831853f;
struct V {
    float x{},y{},z{};
    V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator*(float k)const{return {x*k,y*k,z*k};}
};
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float len(V a){return std::sqrt(dot(a,a));}
inline V unit(V a){return a*(1/std::max(.000001f,len(a)));}
inline V limit(V a,float n){return a*(n/std::max(n,len(a)));}
inline V mix(V a,V b,float t){return a+(b-a)*t;}
inline float sat(float a){return std::clamp(a,0.f,1.f);}
inline float ramp(float x){x=sat(x);return x*x*(3-2*x);}
inline V rotate(V a,float yaw,float pitch=0){
    float s=std::sin(yaw),c=std::cos(yaw),z=a.z*std::cos(pitch)-a.y*std::sin(pitch);
    return {c*a.x+s*z,a.y*std::cos(pitch)+a.z*std::sin(pitch),c*z-s*a.x};
}
inline float surface(V p,float t){
    return .095f*std::sin(p.z*1.6f+p.x*.55f+t*1.7f)+.055f*std::sin(p.x*2.3f-t*2.1f);
}
inline float bed(float z){
    if(z<0)return std::min(1.6f,-.26f*z);
    if(z<9)return -std::min(2.25f,z*.32f);
    return -2.25f-299.25f*ramp((z-9)/6)-10600.f*ramp((z-26)/7);
}
struct Sand {
    static constexpr int N=81;
    static constexpr float cell=.05f;
    std::array<float,N*N> cut{};
    static float gx(float x){return (x+2)/cell;}
    static float gz(float z){return (z-3)/cell;}
    float height(float x,float z)const{
        float u=gx(x),v=gz(z);
        if(u<0||u>=N-1||v<0||v>=N-1)return bed(z);
        int i=int(u),j=int(v),k=i+j*N;
        return bed(z)-std::lerp(std::lerp(cut[k],cut[k+1],u-i),
            std::lerp(cut[k+N],cut[k+N+1],u-i),v-j);
    }
    float dig(V p,float amount){
        int u=int(gx(p.x)+.5f),v=int(gz(p.z)+.5f);
        float moved=0;
        for(int j=std::max(1,v-5);j<=std::min(N-2,v+5);++j)
        for(int i=std::max(1,u-5);i<=std::min(N-2,u+5);++i){
            auto& d=cut[i+j*N];
            float a=std::min(.28f-d,amount*sat(1-((i-u)*(i-u)+(j-v)*(j-v))/25.f));
            d+=a;moved+=a;
        }
        return moved*cell*cell;
    }
};
struct Hand { V local{}; bool valid{},grip{},scoop{}; };
struct Controls {
    Hand hand[2]{};
    float strafe{},forward{},turn{},lift{},heading{};
    bool next{},back{},home{},lamp{},assist{};
};
struct Item { V p,v; float radius,buoyancy; bool buried{}; int owner=-1; };
struct Anchor { V a,b; float r; };
struct Pulse { V p,dir; float birth=-100; bool dust{}; };
struct Dive {
    Sand sand;
    std::vector<Anchor> anchors;
    std::array<Item,4> items{{
        {{-.36f,bed(5)-.075f,5},{},.052f,-2,true},
        {{.28f,bed(5.25f)+.095f,5.25f},{},.095f,-3},
        {{.58f,bed(4.9f)+.105f,4.9f},{},.105f,1.8f},
        {{-.78f,bed(5.2f)+.18f,5.2f},{},.18f,-5}
    }};
    std::array<Pulse,64> waves{};
    unsigned cursor{};
    V eye{0,3.15f,-9},velocity{},palm[2]{},last[2]{},fixed[2]{},pinOffset[2]{};
    V fish{.3f,-.72f,6.4f},fishV{},crab{-.62f,-1.56f,5.1f};
    int hold[2]{-1,-1}; // -2 fixed, -1 free, otherwise item index
    bool valid[2]{},closed[2]{},lamp=true,assist=true,diving{},wet{},moving{};
    float time{},yaw{},pitch{},strength[2]{},lastWave[2]{},lastTap[2]{};
    float entry=-100,exitWater=-100,flash=-100,travel{},duration{};
    V from{},to{};
    static constexpr V stops[]={{0,3.15f,-9},{0,-1.02f,4.5f},{0,-300,20},{0,-10900,37}};
    int destination(bool forward)const{
        if(forward){
            if(eye.y<-296)return 3;
            return (eye.y<-2||eye.z>3.8f)?2:1;
        }
        return eye.y<-304?2:eye.y<-3?1:0;
    }
    float floor(V p)const{return sand.height(p.x,p.z);}
    void release(int i){
        if(hold[i]>=0)items[hold[i]].owner=-1;
        hold[i]=-1;
    }
    void go(int n){
        for(int i=0;i<2;i++){release(i);valid[i]=false;}
        from=eye;to=stops[std::clamp(n,0,3)];
        travel=0;duration=n==0||from.z<3?3.f:4.f;
        moving=true;velocity={};yaw=pitch=0;
    }
    void pulse(V p,V v,bool dust=false){waves[cursor++%waves.size()]={p,v,time,dust};}
    V wake(V p)const{
        V sum{};
        for(auto& w:waves){
            float t=time-w.birth;
            if(t>2.2f||w.dust)continue;
            V d=p-w.p;float r=len(d);
            float k=sat(1-std::abs(r-t*1.45f)/.62f)*sat(1-t/2.2f);
            sum=sum+(unit(d)*.35f+w.dir)*k;
        }
        return limit(sum,.8f);
    }
    void take(int i){
        float best=.32f;V p=palm[i];
        for(int j=0;j<int(items.size());++j){
            auto& o=items[j];float d=len(p-o.p)-o.radius;
            if(o.owner<0&&!o.buried&&d<best){best=d;hold[i]=j;}
        }
        if(hold[i]>=0)items[hold[i]].owner=i;
        else for(auto& a:anchors){
            V ab=a.b-a.a,q=a.a+ab*sat(dot(p-a.a,ab)/std::max(.00001f,dot(ab,ab)));
            float d=len(p-q)-a.r;
            if(d<best){hold[i]=-2;best=d;fixed[i]=q+unit(p-q)*a.r;pinOffset[i]=p-fixed[i];}
        }
        if(hold[i]!=-1)strength[i]=.65f;
    }
    void fauna(float dt){
        V target{1.2f*std::sin(time*.75f),-.76f+.28f*std::sin(time*1.35f),6+.65f*std::cos(time*.8f)};
        V flee{},run{};
        for(int i=0;i<2;i++)if(valid[i]){
            V d=fish-palm[i],c=crab-palm[i];
            flee=flee+unit(d)*sat(1-len(d)/1.25f);
            run=run+unit(c)*sat(1-len(c)/.85f);
        }
        fishV=mix(fishV,limit((target-fish)*2+flee*5,2.4f),sat(dt*6));
        fish=fish+fishV*dt;fish.y=std::clamp(fish.y,-1.32f,-.24f);
        crab=crab+limit(run*2+(V{-.62f,crab.y,5.1f}-crab)*.18f,.85f)*dt;
        crab.y=floor(crab)+.065f;
    }
    void step(const Controls& c,float dt){
        dt=std::clamp(dt,.001f,.05f);time+=dt;
        if(c.lamp)lamp=!lamp;
        if(c.assist)assist=!assist;
        if(c.home)go(0);
        else if(c.next||c.back){
            if(moving){
                moving=false;diving=eye.y<0;velocity={};
            }
            else go(destination(c.next));
        }
        if(moving){
            // Traverse the upper lip before descending. Reverse that path on ascent.
            float t=sat((travel+=dt)/duration);
            bool down=to.z>from.z;
            eye=mix(from,to,down?ramp(t*1.8f):ramp((t-.445f)*1.802f));
            eye.y=std::max(floor(eye)+.46f,std::lerp(from.y,to.y,down?ramp((t-.445f)*1.802f):ramp(t*1.8f)));
            if(t>=1){eye=to;moving=false;diving=eye.y<0;}
        }
        float clearance=eye.y-floor(eye);
        float gain=1+11*ramp((clearance-.38f)/1.65f);
        V push{},pull{};int pinned=0;
        if(!moving)yaw+=c.turn*dt*1.65f;
        for(int i=0;i<2;i++){
            strength[i]=0;
            const auto& a=c.hand[i];
            V delta=a.local-last[i];
            bool tracked=a.valid&&valid[i]&&len(delta)<.24f;
            last[i]=a.local;valid[i]=a.valid;
            if(!a.valid||moving){release(i);valid[i]=false;closed[i]=a.grip;continue;}
            V r=rotate(a.local,yaw,pitch);
            palm[i]=eye+r+V{0,a.scoop?-.36f:0,0};
            if(a.grip&&!closed[i])take(i);
            if(!a.grip)release(i);
            closed[i]=a.grip;
            V v=tracked?rotate(delta,yaw,pitch)*(1/dt):V{};
            if(hold[i]==-2){
                pull=pull+fixed[i]+pinOffset[i]-palm[i];++pinned;
                palm[i]=fixed[i];
            }else if(hold[i]<0){
                if(a.scoop){
                    if(palm[i].y<floor(palm[i])+.14f&&sand.dig(palm[i],dt*.42f)>0){
                        if(time-lastTap[i]>.08f){
                            pulse(palm[i],limit(v,.6f),true);lastTap[i]=time;strength[i]=.32f;
                        }
                    }
                }else if(len(v)>.14f&&palm[i].y<surface(palm[i],time)){
                    // A relaxed, slow recovery produces very little opposing thrust.
                    float weight=ramp((len(v)-.14f)/.65f);
                    push=push-limit(v,2.2f)*weight;
                }
            }
            if(len(v)>.13f&&palm[i].y<0&&time-lastWave[i]>.075f){
                pulse(palm[i],limit(v,.7f));lastWave[i]=time;
                if(eye.y<-1000&&time-flash>1.85f&&len(palm[i]-V{0,-10900,39.5f})<2.55f)flash=time;
            }
        }
        if(!moving){
            V before=eye;
            float bottom=floor(eye),sea=surface(eye,time);
            bool shore=bottom>-1.36f;
            V walk=rotate({c.strafe,0,c.forward},yaw+c.heading);
            if(pinned){
                V d=limit(pull*(1.f/pinned),3.f*dt);
                eye=eye+d;velocity=limit(d*(1/dt),1.6f);
                diving=!shore;
            }else if(shore){
                diving=false;velocity={};eye=eye+walk*(dt*1.85f);
                eye.y+=std::clamp(std::max(floor(eye)+1.55f,sea+.035f)-eye.y,-dt*2,dt*2);
            }else{
                if(c.lift<-.25f||push.y<-.28f)diving=true;
                if(eye.y>sea+.04f&&velocity.y>=0&&c.lift>=0&&push.y>=0)diving=false;
                velocity=limit((velocity+push*(dt*gain*1.25f))*std::exp(-dt*1.48f),1.5f+gain*.52f);
                eye=eye+(velocity+walk*1.9f+V{0,c.lift*2.15f,0})*dt;
                if(!diving){
                    eye.y+=std::clamp(.045f+.35f*sea-eye.y,-dt*2,dt*2);velocity.y=0;
                }
                if(floor(eye)>-1.36f)diving=false;
            }
            // Walk along a cliff instead of being lifted by a steep heightfield.
            if(floor(eye)+.32f>before.y+dt*2.5f){
                float a=before.z,b=eye.z;
                for(int k=0;k<16;k++){
                    float z=(a+b)*.5f;
                    if(sand.height(eye.x,z)+.32f>before.y)b=z;
                    else a=z;
                }
                eye.z=a;velocity.z=std::max(velocity.z,0.f);
            }
            eye.y=std::clamp(eye.y,floor(eye)+.32f,std::max(1.55f+floor(eye),.14f));
            if(shore)eye.y=std::min(eye.y,before.y+dt*2.5f);
            if(eye.y<=floor(eye)+.321f)velocity.y=std::max(0.f,velocity.y);
            float angle=0;
            if(assist&&diving&&!pinned&&len(velocity)>.32f){
                angle=std::asin(std::clamp(velocity.y/len(velocity),-.98f,.98f))*.82f;
                float lateral=std::hypot(velocity.x,velocity.z);
                if(lateral>.45f&&std::abs(c.turn)<.1f){
                    float error=std::remainder(std::atan2(velocity.x,velocity.z)-yaw-c.heading,tau);
                    yaw+=std::clamp(error,-.85f,.85f)*dt;
                }
            }
            pitch+=std::clamp(angle-pitch,-dt*1.32f,dt*1.32f);
        }
        for(int i=0;i<2;i++)if(valid[i]&&hold[i]!=-2)
            palm[i]=eye+rotate(c.hand[i].local,yaw,pitch)+V{0,c.hand[i].scoop?-.36f:0,0};
        for(auto& o:items){
            if(o.buried&&floor(o.p)<o.p.y+.02f)o.buried=false;
            if(o.buried)continue;
            if(o.owner>=0){o.v=limit((palm[o.owner]-o.p)*(1/dt),3);o.p=palm[o.owner];continue;}
            bool submerged=o.p.y<surface(o.p,time);
            o.v=(o.v+V{0,submerged?o.buoyancy:-9.81f,0}*dt)*std::exp(-dt*(submerged?2.4f:.1f));
            o.p=o.p+o.v*dt;
            if(o.p.y<floor(o.p)+o.radius){o.p.y=floor(o.p)+o.radius;o.v=o.v*.7f;o.v.y=0;}
        }
        fauna(dt);
        bool now=eye.y<surface(eye,time);
        if(now!=wet){(now?entry:exitWater)=time;wet=now;}
    }
};
}

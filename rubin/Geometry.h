#pragma once
#include "Race.h"

namespace OASIS::Rubin {
struct Geometry {
    // Position, normal and material occupy the same 40 bytes as the museum vertices.
    struct Point {V p,n;float u,v,kind,hue;};
    static_assert(sizeof(Point)==40);
    static constexpr size_t capacity=90000;
    std::vector<Point> mesh;
    Station origin;
    V camera;
    Q rig;
    Geometry(){mesh.reserve(capacity);}
    V local(V p)const{
        V d=p-origin.p;
        return {dot(d,origin.r),dot(d,origin.n),-dot(d,origin.f)};
    }
    void face(V a,V b,V c,float type,float hue){
        V n=cross(b-a,c-a).unit();
        for(V p:{a,b,c})mesh.push_back({p,n,0,0,type,hue});
    }
    void quad(V a,V b,V c,V d,float type,float hue){
        face(a,b,c,type,hue);face(a,c,d,type,hue);
    }
    void hull(const Ship& p,float t){
        Q turn=view(-p.drift*.006f,0,p.roll);
        V pos{p.x,1.48f+.055f*std::sin(4*t),0};
        auto v=[&](float x,float y,float z){return pos+turn.turn({x,y,z});};
        // Central lenticular canopy, two swept hydrofoils and split jet housings.
        for(int side:{-1,1}){
            float k=float(side);
            V tip=v(0,0,-3.4f),keel=v(0,-.44f,1.4f),peak=v(0,.63f,.3f);
            V shoulder=v(k*.71f,.07f,.9f),tail=v(0,.28f,1.96f);
            face(tip,shoulder,keel,1,.05f);
            face(tip,shoulder,peak,2,.7f);
            // A bright chine carries the tint from each wing to the nose.
            face(v(0,.02f,-3.36f),v(k*.72f,.1f,.9f),v(k*.60f,.19f,.85f),3,.78f);
            face(shoulder,peak,tail,1,.13f);
            face(keel,shoulder,tail,1,.84f);
            for(int j=0;j<3;j++){
                float w=.22f+j*.065f,y=.24f-j*.125f,z=1.97f-j*.095f;
                quad(v(0,y-.12f,z),v(k*w,y,z-.12f),v(k*w,y+.042f,z-.12f),v(0,y-.078f,z),3,p.scrape>0?.1f:.92f);
            }
            V a=v(k*.44f,.04f,-1.86f),b=v(k*1.65f,-.2f,1.93f);
            V c=v(k*.9f,.28f,1.58f),d=v(k*.32f,-.25f,1.22f);
            face(a,b,c,1,.02f);face(a,c,d,1,.8f);face(b,c,d,1,.65f);
            face(a,b,d,2,.1f);
            face(v(k*.8f,.08f,.08f),v(k*1.44f,1.f,2.14f),c,1,.24f);
            face(v(k*.9f,.32f,.66f),v(k*1.44f,1.02f,2.16f),v(k*1.31f,.79f,2),3,.8f);
            face(v(k*.56f,.109f,-1.25f),v(k*1.47f,-.08f,1.55f),v(k*1.24f,.04f,1.51f),3,.8f);
            for(int i=0;i<12;i++){
                auto jet=[&](int j,float r,float z){
                    float h=tau*j/12;
                    return v(k*(.97f+r*std::cos(h)),r*std::sin(h)-.06f,z);
                };
                quad(jet(i,.33f,1.47f),jet(i+1,.33f,1.47f),jet(i+1,.258f,2.1f),jet(i,.258f,2.1f),1,.57f);
                quad(jet(i,.26f,2.1f),jet(i+1,.26f,2.1f),jet(i+1,.18f,2.12f),jet(i,.18f,2.12f),3,.94f);
                face(jet(i,.18f,2.12f),jet(i+1,.18f,2.12f),jet(0,0,2.2f),3,.5f);
                face(jet(i,.16f,2.13f),jet(i+1,.16f,2.13f),
                     jet(0,0,2.35f+.00065f*p.speed+(p.boost>0?1.3f:0)+.06f*std::sin(t*19)),4,.9f);
            }
        }
        face(v(-.25f,.36f,1.68f),v(.25f,.36f,1.68f),v(0,.24f,2.01f),3,0);
    }
    void gate(int m,bool finish,float t){
        auto& a=course->get(m);
        auto ring=[&](float angle,float radius,float offset){
            return local(a.at(std::cos(angle)*radius,std::sin(angle)*radius)+a.f*offset);
        };
        for(int i=0;i<48;i++){
            float h=tau*i/48,j=h+tau/48;
            float hue=finish?.5f:.5f+.5f*std::sin(h*3+t+m*.01f);
            quad(ring(h,19,0),ring(j,19,0),ring(j,20.2f,0),ring(h,20.2f,0),i%4?1:3,hue);
            quad(ring(h,19,0),ring(j,19,0),ring(j,19,2),ring(h,19,2),2,hue);
            quad(ring(h,18.8f,-.1f),ring(j,18.8f,-.1f),ring(j,19.15f,-.1f),ring(h,19.15f,-.1f),3,hue);
            if(finish&&i<24)quad(ring(h,21,0),ring(j,21,0),ring(j,24,0),ring(h,24,0),i%2?2:3,.5f);
        }
    }
    const Course* course{};
    void build(const Race& g){
        mesh.clear();course=&g.course;
        const auto& p=g.ship;auto q=g.quality();float t=g.animation();
        origin=course->sample(p.s);
        camera={p.x*.90f,4.5f,8.7f};
        rig=view(-course->bend(int(p.s))*24,-.108f);
        hull(p,t);
        int base=int(p.s)/4*4;
        for(int m=base/200*200;m<base+1500;m+=200)gate(m,m%circuit==0,t);
        for(int m=base/40*40-80;m<base+1480;m+=40){
            auto& a=course->get(m);
            int id=(m+circuit)%circuit;
            for(float side:{-1.f,1.f}){
                auto point=[&](float x,float y){return local(a.at(side*x,y));};
                float h=1+2*rnd(id);
                quad(point(16,0),point(16,h),point(16.38f,h),point(16.38f,0),3,side>0?0:1);
                float radius=2+12*rnd(id+1);
                V c=point(45+106*rnd(id+4),-48+105*rnd(id+8)+6*std::sin(t+id));
                V r{radius,0,0},u=up*radius,f{0,0,radius};
                for(float x:{-1.f,1.f})for(float y:{-1.f,1.f})for(float z:{-1.f,1.f})
                    face(c+r*x,c+u*y,c+f*z,1,rnd(id+2));
            }
        }
        // Spiral galleries alternate with open spans. Raised glass ribs stay
        // clear of the 32 m riding surface, even on the inside of the bend.
        for(int m=base/12*12-24;m<base+900;m+=12){
            int id=(m+circuit)%circuit;
            int sector=id/1500;
            if(id%1500<800||id%1500>1210)continue;
            auto& a=course->get(m);
            for(int j=0;j<5;++j){
                float h=tau*j/5+id*.021f*(sector%2?1:-1)+.29f*t;
                auto v=[&](float angle,float r,float offset){
                    return local(a.at(std::cos(angle)*r,std::sin(angle)*r)+a.f*offset);
                };
                float hue=.5f+.5f*std::sin(h+sector);
                for(int i=0;i<6;i++){
                    float u=h+i*.16f,w=u+.16f;
                    quad(v(u,25,0),v(w,25,0),v(w,25,4),v(u,25,4),1,hue);
                    quad(v(u,25,0),v(w,25,0),v(w,26,0),v(u,26,0),3,hue);
                }
            }
        }
        // Fixed world stations avoid texture swimming. Draw the outer shell
        // first, then the suspended sugar ribbons, then the translucent deck.
        for(int layer=q.layers-1;layer>=0;--layer){
            for(int m=base+1500;m>=base-120;m-=4){
                int id=(m+circuit)%circuit;
                float lane=100;
                for(auto r:ramps)if(id>=r.start&&id<r.start+rampLength)lane=r.lane;
                auto strip=[&](float x,float y,float X,float Y,float kind,float hue){
                    auto pt=[&](int i,float u,float v){
                        auto& a=course->get(i);
                        return Point{local(a.at(u,v)),{0,1,0},u,float(i),kind,hue};
                    };
                    Point a=pt(m,x,y),b=pt(m,X,Y),c=pt(m+4,X,Y),d=pt(m+4,x,y);
                    mesh.insert(mesh.end(),{a,b,c,a,c,d});
                };
                if(layer){strip(-16,-.46f*layer,16,-.46f*layer,6,layer*.33f);continue;}
                strip(-16,0,16,0,5,lane);
                for(float k:{-1.f,1.f}){
                    strip(k*16,-1.25f,k*16,.94f,7,k>0?0:1);
                    strip(k*16,.94f,k*16.72f,1.18f,3,k>0?0:1);
                    strip(k*16.72f,1.18f,k*17.4f,.72f,1,k>0?0:1);
                }
            }
        }
        if(mesh.size()>capacity)throw std::runtime_error("Rubin mesh capacity");
    }
};
}

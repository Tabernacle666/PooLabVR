#pragma once
#include "Race.h"

namespace OASIS::Rubin {
struct Geometry {
    // Position, normal and material occupy the same 40 bytes as the museum vertices.
    struct Point {V p,n;float u,v,kind,hue;};
    static_assert(sizeof(Point)==40);
    static constexpr size_t capacity=125000;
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
        // Cross sections of the fuselage, smoked canopy and segmented aft cowl.
        struct Ring {float z,width,height,center;};
        auto loft=[&](std::initializer_list<Ring> rings,float material,float color){
            auto section=[&](Ring r,float angle){
                return v(r.width*std::cos(angle),r.center+r.height*std::sin(angle),r.z);
            };
            auto a=*rings.begin();
            for(auto it=rings.begin()+1;it!=rings.end();++it){
                for(int j=0;j<24;++j){
                    float u=tau*j/24,w=tau*(j+1)/24;
                    quad(section(a,u),section(a,w),section(*it,w),section(*it,u),material,color);
                }
                a=*it;
            }
        };
        loft({{-3.6f,.02f,.02f,.02f},{-1.6f,.43f,.22f,0},{-.12f,.70f,.37f,0},
              {.95f,.74f,.43f,0},{1.74f,.53f,.34f,0},{2.15f,.12f,.13f,-.04f},
              {2.16f,0,0,0}},8,.06f);
        loft({{-2.1f,.05f,.03f,.15f},{-1.06f,.32f,.22f,.26f},{-.23f,.46f,.39f,.30f},
              {.38f,.43f,.38f,.32f},{.93f,.37f,.21f,.34f},{1.34f,.12f,.03f,.34f}},9,.93f);
        for(int j=0;j<5;++j){
            float z=1.02f+j*.158f,w=.51f-.028f*j,y=.56f-.038f*j;
            loft({{z,w,.18f,y-.18f},{z+.036f,w,.18f,y-.18f},{z+.118f,w*.92f,.16f,y-.22f}},10,.4f);
        }
        for(float k:{-1.f,1.f}){
            auto side=[&](float x,float y,float z){return v(k*x,y,z);};
            // Swept wings, a movable split brake and a thin lit rudder.
            V a=side(.32f,.06f,-2.05f),b=side(1.77f,-.12f,1.76f);
            V c=side(.77f,.26f,1.56f),d=side(.33f,-.25f,1.45f);
            face(a,b,c,8,.06f);face(a,c,d,8,.8f);face(b,c,d,10,.65f);face(a,b,d,10,.1f);
            quad(side(.38f,.09f,-1.94f),side(.43f,.09f,-1.94f),side(1.77f,-.1f,1.76f),side(1.65f,-.04f,1.68f),3,.92f);
            V root=side(1.06f,.23f,.47f),end=side(1.32f,.18f,1.87f);
            V tip=side(1.59f,1.03f,2.15f),crest=side(1.5f,1.01f,1.67f);
            quad(root,end,tip,crest,8,.08f);
            quad(crest,tip,tip-up*.066f,crest-up*.066f,3,.93f);
            quad(root,crest,side(1.50f,.94f,1.72f),side(1.14f,.24f,.73f),10,.4f);
            float lift=.08f+.48f*sat(-k*p.helm)+.15f*sat(p.scrape*4);
            quad(side(1.27f,.02f,1.31f),side(1.62f,-.05f,1.51f),
                 side(1.73f,lift,2.07f),side(1.30f,lift,1.91f),8,.28f);
            quad(side(1.30f,lift,1.91f),side(1.73f,lift,2.07f),
                 side(1.73f,lift-.05f,2.07f),side(1.30f,lift-.05f,1.91f),3,lift>.18f?.03f:.88f);
            for(int j=0;j<3;++j){
                float w=.21f+j*.07f,y=.30f-j*.097f,z=2.19f-j*.034f;
                quad(side(0,y-.11f,z),side(w,y,z-.09f),side(w,y+.042f,z-.09f),side(0,y-.068f,z),3,p.scrape>0?.05f:.93f);
            }
            auto jet=[&](float angle,float radius,float z){
                return side(.96f+radius*std::cos(angle),radius*std::sin(angle)-.045f,z);
            };
            for(int i=0;i<32;i++){
                float h=tau*i/32,w=tau*(i+1)/32;
                auto band=[&](float r,float z,float R,float Z,float type,float hue){
                    quad(jet(h,r,z),jet(w,r,z),jet(w,R,Z),jet(h,R,Z),type,hue);
                };
                band(.115f,-1.20f,.36f,.52f,8,.05f);
                band(.36f,.52f,.39f,1.31f,8,.06f);
                band(.39f,1.31f,.392f,1.39f,3,.97f);
                band(.392f,1.39f,.36f,1.83f,10,.16f);
                band(.36f,1.83f,.37f,1.92f,8,.04f);
                band(.37f,1.92f,.325f,2.08f,i%4?10:3,.96f);
                band(.325f,2.08f,.278f,2.09f,3,.78f);
                band(.278f,2.09f,.221f,1.95f,10,.22f);
                band(.22f,1.95f,.18f,2.04f,3,.93f);
                float a=h+t*4;
                face(jet(a,.238f,2.06f),jet(a+.14f,.238f,2.06f),jet(a+.5f,.1f,2.12f),10,.55f);
                float length=.24f+.00041f*p.speed+1.0f*sat(p.boost*3)+.055f*std::sin(19*t);
                band(.175f,2.09f,.088f,2.09f+.52f*length,4,.97f);
                face(jet(h,.088f,2.09f+.52f*length),jet(w,.088f,2.09f+.52f*length),
                     jet(0,0,2.09f+length),4,.12f);
            }
        }
    }
    // Fluted glass pylons with orbiting illuminated crowns. The crown
    // windows point along the tangent, giving a visual cue before each bend.
    void beacon(int m,float side,float time){
        const auto& a=course->get(m);
        int seed=(m+circuit)%circuit;
        float hue=.5f+.45f*std::sin(seed*.032f+side);
        float x=side*(25+6*rnd(seed+4)),y=7+13*rnd(seed+7);
        auto point=[&](float r,float h,float z){
            return local(a.at(x+side*r,h)+a.f*z);
        };
        for(int i=0;i<10;i++){
            float u=tau*i/10,w=tau*(i+1)/10;
            auto lathe=[&](float angle,float height,float width){
                return point(width*std::cos(angle),height,width*std::sin(angle));
            };
            auto span=[&](float bottom,float top,float r,float R,float mat){
                quad(lathe(u,bottom,r),lathe(w,bottom,r),lathe(w,top,R),lathe(u,top,R),mat,hue);
            };
            span(-38,-3,1,3.8f,2);
            span(-3,-2.5f,3.8f,4,3);
            span(-2.5f,y,4,1.15f,i%2?1:2);
            span(y,y+.52f,1.15f,1.35f,3);
        }
        float angle=seed*.013f+time*.62f;
        for(int i=0;i<24;i++){
            auto ring=[&](int j,float r){
                float h=tau*j/24+angle;
                return point(r*std::cos(h),y+5+r*std::sin(h),1.32f*std::sin(3*h+angle));
            };
            quad(ring(i,4),ring(i+1,4),ring(i+1,5.6f),ring(i,5.6f),i%4?1:3,hue);
            quad(ring(i,3.65f),ring(i+1,3.65f),ring(i+1,4),ring(i,4),3,1-hue);
        }
        // Luminous chevrons mark the outside rail on approach to a turn.
        float curve=course->bend(m+40);
        if(curve*side<-.00065f){
            for(int j=0;j<3;j++){
                float z=j*3.f;
                for(float k:{-1.f,1.f}){
                    auto p=[&](float d,float h){return local(a.at(side*(17+d),3.8f+k*h)+a.f*(z-.9f*d));};
                    quad(p(0,0),p(.56f,0),p(2.21f,1.65f),p(1.65f,1.65f),3,.54f);
                }
            }
        }
    }
    void gate(int m,bool finish,float t){
        auto& a=course->get(m);
        auto ring=[&](float angle,float radius,float offset){
            return local(a.at(std::cos(angle)*radius,std::sin(angle)*radius)+a.f*offset);
        };
        for(int i=0;i<48;i++){
            float h=tau*i/48,j=h+tau/48;
            float hue=finish?.5f:.5f+.5f*std::sin(h*3+t+(m%circuit)*.01f);
            quad(ring(h,19,0),ring(j,19,0),ring(j,20.2f,0),ring(h,20.2f,0),i%4?1:3,hue);
            quad(ring(h,19,0),ring(j,19,0),ring(j,19,2),ring(h,19,2),2,hue);
            quad(ring(h,18.8f,-.1f),ring(j,18.8f,-.1f),ring(j,19.15f,-.1f),ring(h,19.15f,-.1f),3,hue);
            if(i%3==0){
                float r=22+1.8f*std::sin(h*5+t*1.4f+(m%circuit)*.002f);
                quad(ring(h,20.2f,0),ring(j,20.2f,0),ring(j,r,1),ring(h,r,1),2,hue);
                quad(ring(h,r,1),ring(j,r,1),ring(j,r+.33f,1),ring(h,r+.33f,1),3,1-hue);
            }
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
        for(int m=base/60*60-60;m<base+780;m+=60){
            beacon(m,-1,t);beacon(m,1,t);
        }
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
                float radius=25+3*std::sin(t*.7f+id*.052f+sector);
                auto v=[&](float angle,float r,float offset){
                    return local(a.at(std::cos(angle)*r,std::sin(angle)*r)+a.f*offset);
                };
                float hue=.5f+.5f*std::sin(h+sector);
                for(int i=0;i<6;i++){
                    float u=h+i*.16f,w=u+.16f;
                    quad(v(u,radius,0),v(w,radius,0),v(w,radius,4),v(u,radius,4),1,hue);
                    quad(v(u,radius,0),v(w,radius,0),v(w,radius+1,0),v(u,radius+1,0),3,hue);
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

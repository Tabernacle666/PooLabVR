#pragma once
#include "Dive.h"

namespace marine {
struct Vertex { V p,n,c; float material; };
enum Skin { Solid, SandBed, Glow, Sky, Steel, Leaf, Powder };
constexpr V bone{.94f,.81f,.54f},ink{.012f,.022f,.043f},blue{.03f,.23f,.66f},
    rust{.44f,.105f,.026f},cyan{.06f,.94f,.84f},gold{1,.48f,.025f},white{.94f,.95f,.89f};
struct Mesh {
    std::vector<Vertex> verts;
    std::vector<Anchor>* grips{};
    unsigned seed=1789;
    float rng(){seed=1664525u*seed+1013904223u;return float(seed>>8)/16777216.f;}
    void tri(V a,V b,V c,V tint,float mat=Solid){
        V n=unit(cross(b-a,c-a));
        verts.push_back({a,n,tint,mat});verts.push_back({b,n,tint,mat});verts.push_back({c,n,tint,mat});
    }
    void quad(V a,V b,V c,V d,V tint,float mat=Solid){
        tri(a,b,c,tint,mat);tri(a,c,d,tint,mat);
    }
    void box(V p,V r,V c,float mat=Solid,float angle=0){
        V v[8];
        for(int i=0;i<8;i++)v[i]=p+rotate({i&1?r.x:-r.x,i&2?r.y:-r.y,i&4?r.z:-r.z},angle);
        for(int j=1;j<=4;j*=2){
            int a=j%7,b=j*2%7,d=j*4%7;
            for(int i:{0,a})quad(v[i],v[i+b],v[i+b+d],v[i+d],c,mat);
        }
    }
    void tube(V a,V b,float r,float end,V c,float mat=Solid,bool grab=false,int n=7){
        V w=unit(b-a),u=unit(cross(w,std::abs(w.y)<.95f?V{0,1,0}:V{1,0,0})),v=cross(w,u);
        if(grab&&grips)grips->push_back({a,b,(r+end)*.5f});
        V m=u;
        for(int i=1;i<=n;i++){
            float t=i*tau/n;
            V h=u*std::cos(t)+v*std::sin(t);
            quad(a+m*r,a+h*r,b+h*end,b+m*end,c,mat);
            if(end>.001f)tri(b,b+m*end,b+h*end,c,mat);
            m=h;
        }
    }
    void oval(V p,V r,V c,float mat=Solid,float angle=0,int n=10){
        auto point=[&](int i,int j){
            float a=i*tau/n,b=j*tau/n-tau*.25f;
            return p+rotate({r.x*std::cos(a)*std::cos(b),r.y*std::sin(b),r.z*std::sin(a)*std::cos(b)},angle);
        };
        for(int j=0;j<n/2;j++)for(int i=0;i<n;i++)
            quad(point(i,j),point(i+1,j),point(i+1,j+1),point(i,j+1),c,mat);
    }
    void coral(V a,V dir,float r,int depth){
        V b=a+dir;
        tube(a,b,r,r*.73f,mix({1,.06f,.045f},gold,depth*.12f),Solid,true);
        if(!depth){oval(b,{.039f,.045f,.039f},{1,.48f,.31f},Glow,0,6);return;}
        for(int j=-1;j<=1;j++){
            float phi=rng()*tau;
            coral(b,unit(dir+V{.55f*j+.13f*std::sin(phi),.12f,.22f*std::cos(phi)})*(len(dir)*.75f),
                r*.62f,depth-1);
        }
    }
    void coast(){
        for(int i=0;i<39;i++){
            float x=(i%2?-1.f:1.f)*(1.65f+10*rng()),z=-4-13*rng(),h=3.5f+4*rng();
            V a{x,bed(z)-.1f,z},b=a+V{rng()-.5f,h,.25f};
            tube(a,b,.32f,.12f,{.19f,.078f,.027f},Solid,true,10);
            for(int j=0;j<7;j++){
                V f=rotate({1.4f*rng()+.6f,rng()-.5f,0},j*2.4f);
                V k=b+f-V{0,j*.27f,0};
                tube(b-V{0,j*.27f+1,0},k,.11f,.028f,{.17f,.07f,.032f},Solid,true);
                oval(k,{1.55f,.82f,1.25f},{.045f+.08f*rng(),.17f+.24f*rng(),.036f},Leaf,j,6);
                for(int l=0;l<12;l++){
                    V p=k+rotate({1.2f,rng()*.8f-.36f,0},l*2.4f);
                    tri(p,p+V{.22f,.21f,.12f},p+unit(p-k)*.64f,{.18f,.42f,.045f},Leaf);
                }
            }
        }
        for(int i=0;i<360;i++){
            float x=(rng()-.5f)*24,z=rng()*21-12;
            if(std::abs(x)<2.1f)continue;
            V p{x,bed(z),z};
            float r=.12f+rng()*rng()*1.45f;
            oval(p,{r,r*.76f,r*.85f},{.11f,.13f,.115f},Solid,x,6);
            if(r>.42f)grips->push_back({p,p,r*.81f});
        }
        coral({1.15f,bed(6.3f),6.3f},{.04f,.66f,0},.21f,4);
        // A line of wave-washed wood marks the high-water line.
        tube({-2,.52f,-1},{-.78f,.17f,.44f},.17f,.09f,{.53f,.32f,.13f},Solid,true);
    }
    void trawler(){
        V hull{1,-301.5f,24};
        for(int side:{-1,1}){
            V rail=hull+V{side*2.2f,2,0};
            tube(rail+V{0,0,-2.5f},rail+V{0,0,3.9f},.067f,.067f,rust,Steel,true);
            for(int j=-2;j<4;j++){
                V p=rail+V{0,0,float(j)};
                tube(p,p-V{0,1.4f,0},.044f,.05f,rust,Steel,true);
                if(j!=0)box(p-V{0,1.52f,0},{.09f,.64f,.485f},rust*(.6f+.35f*rng()),Steel);
            }
        }
        box(hull+V{0,.34f,0},{2.12f,.24f,3.1f},{.22f,.11f,.05f});
        for(float x:{-1.2f,1.2f})for(float z:{-.74f,1.5f}){
            auto p=hull+V{x,.53f,z};
            tube(p,p+V{0,2.3f,0},.096f,.082f,bone,Steel,true);
        }
        box(hull+V{0,2.85f,.38f},{1.5f,.09f,1.45f},bone,Steel);
        tube(hull+V{0,2.9f,0},hull+V{.6f,6,0},.16f,.075f,rust,Steel,true);
        for(int k=0;k<14;k++){
            V p{-3+rng(),-301.5f,21+3*rng()};
            tube(p,p+V{rng()-.5f,.5f+2*rng(),0},.11f,.22f,{.76f,.19f,.48f},Solid,true);
        }
    }
    void aircraft(){
        V p{0,-10900.45f,41};
        // Broken fuselage, open cockpit and cabin hoops with two rows of portholes.
        oval(p-V{0,0,1.44f},{1.02f,.81f,1.28f},white,Steel,0,18);
        oval(p-V{0,.065f,1.68f},{1.06f,.47f,1.26f},blue,Steel,0,18);
        box(p+V{0,-.61f,1},{.92f,.15f,2.26f},blue,Steel);
        for(float z:{-.92f,.32f,1.56f,2.8f}){
            for(int i=0;i<12;i++){
                float a=i*tau/12,b=(i+1)*tau/12;
                tube(p+V{std::cos(a),.85f*std::sin(a),z},p+V{std::cos(b),.85f*std::sin(b),z},.046f,.046f,white,Steel,true);
            }
        }
        box(p+V{0,.82f,1.7f},{.45f,.052f,1.13f},white,Steel);
        box(p+V{0,-.18f,.2f},{.36f,.36f,.12f},{.21f,.11f,.037f});
        for(int side:{-1,1}){
            float k=float(side);
            box(p+V{k*.91f,-.14f,1},{.08f,.24f,1.92f},blue,Steel);
            box(p+V{k*3.36f,-.26f,.27f},{2.62f,.13f,1.12f},white,Steel,k*-.085f);
            box(p+V{k*5.69f,-.26f,.47f},{.39f,.14f,1.08f},blue,Steel);
            V motor=p+V{k*2.25f,-.09f,-.85f},axis=motor-V{0,0,1.03f};
            oval(motor,{.56f,.56f,1.03f},blue,Steel,0,14);
            for(int i=0;i<3;i++){
                float a=i*tau/3+.19f;
                V end=axis+V{1.32f*std::sin(a),1.32f*std::cos(a),-.27f};
                tube(axis,end,.127f,.055f,ink,Steel,true);
                tube(end,end+unit(end-axis)*.14f,.056f,.052f,gold,Steel,true);
            }
            oval(axis,{.23f,.23f,.28f},white,Steel);
        }
        tube(p+V{0,0,2.8f},p+V{0,.38f,7.4f},.88f,.19f,white,Steel,true,16);
        box(p+V{0,.38f,6.74f},{2,.085f,.58f},blue,Steel);
        tri(p+V{0,.38f,5.7f},p+V{0,.38f,7.7f},p+V{0,2.5f,7.6f},blue,Steel);
    }
    void landscape(Dive& s){
        grips=&s.anchors;grips->clear();
        auto patch=[&](float a,float b,float z,float t){
            V c=z<-3?V{.15f,.24f,.053f}:z<9?bone:V{.35f,.39f,.42f};
            quad({a,bed(z),z},{b,bed(z),z},{b,bed(t),t},{a,bed(t),t},c,SandBed);
        };
        patch(-100,100,-100,-7);
        for(int i=-140;i<680;i++){
            float z=i*.05f,t=(i+1)*.05f;
            if(i>=60&&i<140){patch(-100,-2,z,t);patch(2,100,z,t);}
            else patch(-100,100,z,t);
        }
        patch(-100,100,34,140);
        coast();trawler();aircraft();
        grips->push_back({{-1.75f,0,20.44f},{-1.75f,bed(20),20.44f},.018f});
        grips->push_back({{-1.75f,-295,37.44f},{-1.75f,bed(37),37.44f},.018f});
        for(int i=0;i<130;i++){
            float x=(rng()-.5f)*40,z=17+9*rng()+(i%2?18:0);
            if(std::abs(x)<4.5f)continue;
            float r=.3f+rng()*1.9f;
            oval({x,bed(z),z},{r,r*1.35f,r},{.085f,.11f,.15f},Solid,x,8);
        }
    }
    void kelp(const Dive& s,V base,float height,int count,bool abyss){
        for(int i=0;i<count;i++){
            float h=height*(.55f+.45f*rng());
            V p=base+V{rng()-.5f,0,rng()-.5f},a=p,b=p;
            V wake=s.wake(p+V{0,h*.58f,0});
            for(int j=1;j<=14;j++){
                float t=j/14.f,phase=s.time*1.6f-t*4+i;
                V q=p+(V{std::sin(phase)*.23f+.32f,std::cos(phase)*.03f,std::cos(phase)*.16f}+wake)*t+V{0,h*t,0};
                V w=rotate({(.018f+.047f*std::sin(t*3.12f))*(j==14?.08f:1.f),0,0},phase*.38f+i);
                V c=abyss?mix({.07f,.11f,.26f},cyan,sat(1-std::abs((s.time-s.flash)*1.3f-t-.25f*i/count))):
                    mix({.026f,.12f,.015f},{.54f,.68f,.054f},t);
                quad(a,b,q+w,q-w,c,abyss?Glow:Leaf);a=q-w;b=q+w;
            }
        }
    }
    void littoral(const Dive& s){
        auto pt=[&](int i,int j){
            float x=i*.05f-2,z=j*.05f+3;
            return V{x,s.sand.height(x,z),z};
        };
        for(int j=0;j<80;j++)for(int i=0;i<80;i++)
            quad(pt(i,j),pt(i+1,j),pt(i+1,j+1),pt(i,j+1),bone,SandBed);
        kelp(s,{-1.14f,bed(5.85f),5.85f},1.8f,21,false);
        kelp(s,{.86f,bed(4.58f),4.58f},.46f,32,false);
        V p=s.fish;
        float a=std::atan2(s.fishV.x,s.fishV.z);
        auto at=[&](V d){return p+rotate(d,a);};
        oval(p,{.075f,.14f,.254f},gold,Solid,a);
        for(float z:{-.12f,.065f})oval(at({0,0,z}),{.078f,.14f,.031f},white,Solid,a);
        float flap=.1f*std::sin(s.time*12);
        tri(at({0,0,-.19f}),at({flap,.135f,-.38f}),at({flap,-.135f,-.38f}),gold);
        for(float side:{-1.f,1.f}){
            oval(at({.053f*side,.04f,.166f}),{.018f,.022f,.019f},ink,Solid,0,6);
            tri(at({0,0,.09f}),at({0,0,-.16f}),at({side*.16f,flap*.42f,-.1f}),rust);
        }
        oval(s.crab,{.12f,.057f,.09f},rust);
        for(float e:{-1.f,1.f})for(int j=0;j<4;j++){
            V k=s.crab+V{.14f*e,.023f,.06f*j-.106f};
            tube(s.crab,k,.015f,.008f,rust);
            tube(k,k+V{.06f*e,-.084f,0},.012f,.003f,rust);
        }
    }
    void deep(const Dive& s){
        V p{-.6f,-300.68f,21.3f};
        float retract=0;
        for(int i=0;i<2;i++)if(s.valid[i])retract=std::max(retract,sat(1-len(s.palm[i]-p)));
        V colour=mix({.74f,.095f,.024f},{.29f,.16f,.37f},retract);
        oval(p,{.24f,.32f,.23f},colour);
        for(float x:{-.105f,.105f}){
            oval(p+V{x,.065f,-.188f},{.074f,.066f,.058f},gold);
            oval(p+V{x,.065f,-.23f},{.054f,.018f,.021f},ink);
        }
        for(int j=0;j<8;j++){
            V q=p;
            for(int k=1;k<=10;k++){
                float t=k*.1f;
                V b=p+rotate({t*(.83f-.39f*retract),-.56f*t+.082f*std::sin(t*6+s.time+j),
                    std::sin(t*6+s.time+j)*.16f*t},j*tau/8);
                tube(q,b,.088f-.007f*k,.081f-.007f*k,colour);q=b;
            }
        }
        // A contracting bell trailing filaments.
        V jell{1.3f+.46f*std::sin(s.time*.65f),-299.7f+.24f*std::cos(s.time*1.63f),21.97f};
        float w=.29f+.049f*std::sin(s.time*3);
        oval(jell,{w,.155f,w},{.14f,.46f,.85f},Glow);
        for(int i=0;i<9;i++){
            V q=jell+rotate({w*.7f,0,0},i*.698f);
            for(int j=0;j<8;j++){
                V b=q+V{.026f*std::sin(s.time*2-j+i),-.113f,.028f*std::cos(s.time-j)};
                tube(q,b,.009f,.007f,cyan,Glow,false,4);q=b;
            }
        }
    }
    // One swimmer per propulsion style. Axial oscillation for fish, vertical
    // flukes for a whale. The tail trails the moving spine with a phase lag.
    void swimmer(V origin,float angle,float size,float t,int kind){
        bool whale=kind==0;
        V back=whale?V{.087f,.14f,.21f}:kind==1?V{.23f,.32f,.37f}:V{.04f,.14f,.34f};
        auto at=[&](float x,float y,float z){
            float k=sat(-z/3);
            float sway=k*k*.62f*std::sin(t-k*3);
            return origin+rotate(V{x+(whale?0:sway),y+(whale?sway:0),z}*size,angle);
        };
        auto skin=[&](float z,float a){
            float r=z<0?.7f*std::max(.13f,1+z*.32f):.7f*std::sqrt(sat(1-z*z/4.84f));
            return at(r*std::cos(a),r*std::sin(a)*.87f,z);
        };
        for(int j=0;j<22;j++)for(int i=0;i<14;i++){
            float a=i*tau/14,b=(i+1)*tau/14,z=-3.3f+j*.25f;
            quad(skin(z,a),skin(z,b),skin(z+.25f,b),skin(z+.25f,a),i<8||i>12?back:V{.54f,.61f,.59f});
        }
        tri(at(0,.41f,-1),at(0,whale?.69f:1.19f,-.87f),at(0,.55f,0),back);
        for(float e:{-1.f,1.f}){
            oval(at(.53f*e,.064f,1.36f),V{.048f,.05f,.06f}*size,ink);
            tri(at(.52f*e,0,.6f),at((whale?2.1f:1.45f)*e,-.42f,-1.1f),at(.58f*e,-.13f,-.35f),back);
            tri(at(0,0,-2.91f),at(whale?e*1.33f:0,whale?0:e*.99f,-3.95f),at(0,0,-3.55f),back);
        }
    }
    void trench(const Dive& s){
        kelp(s,{0,-10901.17f,40.65f},4.1f,25,true);
        V p{.6f+.44f*std::sin(s.time*.8f),-10901.41f,38.34f};
        for(int j=0;j<8;j++){
            V q=p+V{.04f*j,.06f*std::sin(j*.44f),.018f*std::sin(s.time*5-j)};
            oval(q,{.037f,.064f,.056f},j%2?bone:rust,Solid,0,6);
            for(float side:{-1.f,1.f})
                tube(q,q+V{.03f*std::sin(s.time*9+j),-.1f,.086f*side},.007f,.003f,bone,Solid,false,4);
        }
    }
    void frame(const Dive& s){
        verts.clear();seed=333;
        box(s.eye,{52,52,52},white,Sky);
        if(s.eye.y>-70)littoral(s);
        if(std::abs(s.eye.y+300)<60)deep(s);
        if(s.eye.y<-10840)trench(s);
        if(s.eye.y>-70){
            float phase=s.time*.24f;
            swimmer({7*std::sin(phase),-1.05f,9.4f+1.7f*std::cos(phase)},phase+tau*.25f,.35f,s.time*6,1);
            swimmer({4*std::cos(phase*2),-.66f,8+std::sin(phase*2)},-phase*2,.19f,s.time*11,2);
        }
        if(std::abs(s.eye.y+300)<60){
            float a=s.time*.139f;
            swimmer({11*std::sin(a),-296.4f,28+4*std::cos(a)},a+tau*.25f,2.65f,s.time*1.28f,0);
        }
        // Reflective sounding line marking the route through open water.
        for(int leg=0;leg<2;leg++){
            float z=leg?37.f:20.f,top=leg?-295.f:0.f;
            float lo=std::max(bed(z),s.eye.y-40),hi=std::min(top,s.eye.y+40);
            if(hi<=lo)continue;
            tube({-1.75f,lo,z+.44f},{-1.75f,hi,z+.44f},.018f,.018f,gold);
            for(float y=std::ceil(lo/6)*6;y<hi;y+=6)
                tube({-1.75f,y,z+.44f},{-1.75f,y+.25f,z+.44f},.036f,.036f,cyan,Glow);
        }
        for(int i=0;i<4;i++){
            V p=s.items[i].p;
            if(len(p-s.eye)>40)continue;
            if(i==0){
                for(int j=-5;j<=5;j++)tube(p,p+rotate({0,.015f,.10f},j*.17f),.006f,.012f,j%2?white:V{1,.39f,.22f});
            }else if(i==1){
                tube(p-V{0,.09f,0},p+V{0,.09f,0},.068f,.068f,rust,Steel,false,14);
                for(float y:{-.074f,.045f})tube(p+V{0,y,0},p+V{0,y+.021f,0},.07f,.07f,bone,Steel,false,14);
            }else if(i==2){
                tube(p-V{0,.1f,0},p+V{0,.064f,0},.052f,.052f,{.026f,.42f,.19f},Steel,false,12);
                tube(p+V{0,.064f,0},p+V{0,.129f,0},.052f,.02f,{.03f,.38f,.16f},Steel);
                tube(p+V{0,.129f,0},p+V{0,.17f,0},.02f,.02f,bone);
            }else oval(p,{.22f,.17f,.19f},{.24f,.19f,.15f});
        }
        for(int i=0;i<2;i++)if(s.valid[i]){
            V p=s.palm[i];
            oval(p,{.061f,.043f,.074f},ink);
            tube(p-V{0,0,.058f},p+V{0,0,.012f},.053f,.05f,i?gold:cyan,Steel);
            for(int k=0;k<4;k++){
                V q=p+rotate({(k-1.5f)*.023f,.012f,.037f},s.yaw,s.pitch);
                tube(q,q+rotate({0,s.closed[i]?-.055f:0,s.closed[i]?.023f:.089f},s.yaw,s.pitch),.013f,.01f,bone);
            }
        }
        for(auto& w:s.waves){
            float t=s.time-w.birth;
            if(!w.dust||t>1.7f)continue;
            for(int k=0;k<42;k++){
                V p=w.p+w.dir*(t*.26f)+V{rng()-.32f,rng()*.82f-.28f*t,rng()-.5f}*(.12f+t*.35f);
                float r=.023f*(1-t/1.7f);
                tri(p,p+V{r,r,0},p+V{-r,r,r},bone,Powder);
            }
        }
        if(s.eye.y<.5f)for(int k=0;k<540;k++){
            V p{rng()*14,rng()*12,rng()*14};
            auto wrap=[](float a,float b){return a-b*std::floor(a/b+.5f);};
            p=s.eye+V{wrap(p.x+.11f*s.time-s.eye.x,14),wrap(p.y-.046f*s.time-s.eye.y,12),wrap(p.z-s.eye.z,14)};
            if(p.y<0)tri(p,p+V{.004f,.007f,0},p+V{-.005f,.003f,.003f},bone,Powder);
        }
    }
};
}

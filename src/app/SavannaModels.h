#pragma once
#include "SavannaSkin.h"
#include <map>
namespace OASIS::Sweni {
struct Sculpt {
    Form f;unsigned tier;
    Skin m;
    unsigned segments()const{return tier==0?24u:tier==1?14u:8u;}
    unsigned base()const{return f.cat()?Ochre:f.bull()?Grey:f.rhino()?Clay:Hide;}
    unsigned dark()const{return f.cat()?Umber:f.bull()?Crease:f.rhino()?Shadow:Plum;}
    static double taper(double u){
        return .218-.16*std::pow(u,.65)+.009*std::cos(4*pi*u)+.022*std::exp(-u*10.);
    }
    // Continue the facial surface past the jaw with evenly spaced sections.
    // The distal folds need much finer spacing than the torso, even on a calf.
    void trunk(std::vector<unsigned>& rim){
        if(rim.size()<4)throw std::runtime_error("Sweni trunk outlet");
        double y=0.;
        for(auto i:rim)y+=m.vertices[i].p.y;
        const double start=f.trunkU(y/rim.size()-(tier==1?.047:.018));
        const auto q=f.trunkAt(start);
        auto angle=[&](unsigned i){const V p=m.vertices[i].p-q;return std::atan2(p.z,p.x);};
        std::sort(rim.begin(),rim.end(),[&](unsigned a,unsigned b){return angle(a)<angle(b);});
        const unsigned n=unsigned(rim.size()),rings=tier==0?122:tier==1?35:17;
        double initial=0.;
        for(unsigned i=0;i<n;++i)initial+=angle(rim[i])-tau*i/n;
        initial/=n;
        auto last=rim;
        for(unsigned j=0;j<=rings;++j){
            const double u=mix(start,1.,double(j)/rings);
            const V center=f.trunkAt(u);
            const V axis=(f.trunkAt(u+.0001)-f.trunkAt(u-.0001)).normal();
            const V across=V{-axis.y,axis.x,0};
            const double ridge=std::sin(112*pi*u);
            const double strength=tier?0.:smooth(double(j)/4.);
            const double r=taper(u)*(1.+.034*ridge*strength);
            for(unsigned i=0;i<n;++i){
                const double a=initial+tau*i/n;
                const V normal=across*std::cos(a)+V{0,0,std::sin(a)};
                const V p=center+normal*r;
                if(j==0){
                    auto& v=m.vertices[rim[i]];
                    v.p=p;v.n=normal;
                }else{
                    rim[i]=m.add(p,normal,Grey,Trunk);
                }
            }
            if(j)for(unsigned i=0;i<n;++i){
                unsigned h=(i+1)%n;
                m.tri(last[i],last[h],rim[i]);m.tri(rim[i],last[h],rim[h]);
            }
            last=rim;
        }
        const auto cap=m.add(f.trunk(12),{0,-1,0},Slate,Trunk+11);
        for(unsigned i=0;i<n;++i)m.tri(rim[i],rim[(i+1)%n],cap);
    }
    void shape(){
        Envelope e(f,tier);
        if(f.cat()){
            // Long thorax, tucked flank, projecting shoulder blades, broad jaw.
            const bool female=f.species==Species::Lioness;
            e.mass({.201,.709,0},{.471,female?.236:.254,female?.182:.202},Chest,.054,-.036);
            e.mass({-.198,.751,0},{.401,female?.190:.203,female?.147:.163},Spine,.075,-.041);
            e.mass({-.503,.743,0},{.288,.237,female?.191:.211},Spine,.070);
            e.muscle({-.578,.852,0},{.414,.863,0},.107,.112,Spine,.060);
            e.mass({.435,.787,0},{.234,.229,female?.175:.199},Chest,.043);
            e.muscle({.483,.844,0},{.773,.946,0},female?.164:.183,.146,Neck,.081);
            e.mass({.858,.946,0},{.185,.164,female?.146:.158},Head,.042,-.23);
            e.mass({.907,.891,0},{.159,.105,female?.132:.143},Head,.038,-.17);
            e.mass({1.01,.922,0},{.129,.083,.099},Head,.049,-.305);
            e.mass({1.003,.795,0},{.128,.065,.1},Jaw,.033);
            for(double s:{-1.,1.}){
                e.mass({.961,1.011,.094*s},{.082,.04,.047},Head,.026,-.122);
                e.mass({1.067,.858,.058*s},{.092,.055,.066},Head,.022);
                e.mass({.416,.851,.115*s},{.124,.167,.103},Leg+(s>0?4:0),.056,-.29);
            }
        }else if(f.bull()){
            e.mass({-.28,1.839,0},{1.405,.899,.755},Spine,.21,-.17);
            e.mass({.50,1.91,0},{.956,.823,.725},Chest,.22,.145);
            e.mass({1.012,2.07,0},{.612,.811,.667},Chest,.20,-.124);
            e.muscle({1.04,2.20,0},{1.54,2.286,0},.577,.445,Neck,.20);
            e.mass({1.686,2.38,0},{.486,.54,.458},Head,.137,-.25);
            e.mass({1.848,2.107,0},{.355,.354,.364},Head,.115,-.52);
            e.mass({1.84,1.886,0},{.302,.152,.213},Jaw,.078,-.12);
            for(double s:{-1.,1.}){
                e.mass({1.929,2.314,.317*s},{.164,.105,.092},Head,.071,-.41);
                e.mass({2.002,2.009,.273*s},{.236,.145,.134},Head,.101,-.79);
            }
            // A single surface from the brow down to the tip. The trunk
            // starts within the skull and tapers between the tusk sockets.
            e.muscle({1.887,2.548,0},f.trunk(0),.246,.236,Head,.17);
            for(unsigned j=0;j<6;++j)
                e.muscle(f.trunk(j),f.trunk(j+1),taper(j/12.),taper((j+1)/12.),Trunk+j,j<3?.074:.021);
        }else if(f.rhino()){
            e.mass({-.624,1.049,0},{.763,.639,.585},Spine,.141,-.12);
            e.mass({.04,.989,0},{1.057,.565,.565},Spine,.097);
            e.mass({.62,1.114,0},{.63,.615,.541},Chest,.134);
            e.mass({.84,1.456,0},{.483,.323,.374},Neck,.144,-.45);
            e.mass({1.171,1.136,0},{.561,.391,.407},Neck,.109,-.48);
            e.mass({1.427,.978,0},{.41,.323,.315},Head,.092,-.59);
            e.mass({1.727,.76,0},{.425,.231,.256},Head,.085,-.48);
            e.mass({1.734,.598,0},{.443,.19,.225},Jaw,.06,-.35);
            e.mass({1.987,.642,0},{.248,.179,.246},Head,.06);
            e.mass({2.091,.563,0},{.154,.096,.274},Head,.042);
            e.mass({2.031,.466,0},{.172,.075,.241},Jaw,.036);
            for(double s:{-1.,1.})e.mass({2.095,.705,.186*s},{.109,.071,.069},Head,.038,-.34);
            for(double s:{-1.,1.})e.mass({1.623,1.061,.216*s},{.176,.074,.074},Head,.062,-.25);
        }else{
            e.mass({-.125,.923,0},{1.18,.58,.611},Spine,.118);
            e.mass({-.788,.918,0},{.586,.526,.539},Spine,.148,-.13);
            e.mass({.533,.934,0},{.652,.559,.6},Chest,.135);
            e.mass({.925,.924,0},{.512,.438,.512},Neck,.126,.08);
            e.mass({1.249,.987,0},{.464,.34,.418},Head,.09);
            e.mass({1.561,.962,0},{.442,.245,.359},Head,.08,-.1);
            e.mass({1.639,.753,0},{.477,.226,.402},Jaw,.063,-.023);
            e.mass({1.861,.991,0},{.329,.272,.445},Head,.061);
            for(double s:{-1.,1.}){
                e.mass({1.397,1.239,.243*s},{.141,.14,.122},Head,.054);
                e.mass({2.016,1.224,.211*s},{.108,.083,.086},Head,.051,-.15);
            }
        }
        for(unsigned i=0;i<4;++i){
            const auto v=f.limb(i);const auto first=Leg+4*i;
            const bool front=i<2;double s=i%2?1.:-1.;
            if(f.cat()){
                e.mass({v[0].x,.674,s*.148},{front?.111:.161,front?.222:.251,front?.091:.099},
                    first,.051,front?-.26:.28);
                e.muscle(v[0],v[1],front?.083:.114,.069,first,.034);
                e.muscle(v[1],v[2],front?.069:.079,.044,first+1,.036);
                e.muscle(v[2],v[3],.047,.042,first+2,.026);
                e.mass(v[3]+V{.034,-.013,0},{.092,.055,.067},first+3,.023);
            }else{
                const double h=f.bull()?1.:f.rhino()?.786:.724;
                auto q=v[0];q.z*=.87;
                e.mass((q+v[1])*.5,{(front?.325:.398)*h,.555*h,.305*h},first,.11*h,front?-.19:.26);
                e.muscle(q,v[1],.312*h,.236*h,first,.089*h);
                e.muscle(v[1],v[2],.219*h,.176*h,first+1,.073*h);
                e.muscle(v[2],v[3],.181*h,.191*h,first+2,.064*h);
                e.mass({v[3].x+.052*h,.132*h,v[3].z},{.277*h,.156*h,.235*h},first+3,.057*h);
            }
        }
        Envelope::Outlet outlet{1.91,1.458,{}};
        e.finish(m,[&](V p,V n)->unsigned{
            double z=std::abs(p.z);
            if(f.cat()){
                if(p.x>.92&&p.y<.884)return Cream;
                if(p.x>.80&&p.y<.826)return Cream;
                if(p.y<.56&&n.y<-.52&&z<.18)return Cream;
                if(n.y<-.32||p.y<.31)return Gold;
                return Ochre;
            }
            if(f.bull())return p.y<.52?Slate:n.y<-.48?Slate:Grey;
            if(f.rhino())return p.y<.4?Lava:n.y<-.4?Lava:Clay;
            if(p.y<.45||p.y>1.17||p.x>1.59&&p.y<.88)return Plum;
            if(p.x>1.61&&p.y<1.076||p.y<.66&&n.y<-.2)return Blush;
            return Hide;
        },f.bull()?&outlet:nullptr);
        if(f.bull())trunk(outlet.rim);
        if(f.hippo()||f.rhino())lipCrease();
    }
    double lipHeight(double x)const{
        const double d=2.14-x;
        return f.rhino()?.495-.078*d+.25*d*d:.854-.081*d+.128*d*d;
    }
    // Cut the folds directly in the muzzle. Every new edge vertex belongs
    // to both adjacent triangles, so the lip line follows the jaw in motion.
    void lipCrease(){
        const double back=f.rhino()?1.60:1.32;
        for(double level:{-.019,0.,.019}){
            std::map<std::pair<unsigned,unsigned>,unsigned> cuts;
            auto edge=[&](unsigned i,unsigned j,double t){
                auto key=std::minmax(i,j);
                if(auto it=cuts.find(key);it!=cuts.end())return it->second;
                const auto a=m.vertices[i],b=m.vertices[j];
                return cuts[key]=m.add(a.p*(1.-t)+b.p*t,(a.n*(1.-t)+b.n*t).normal(),base(),Head);
            };
            const auto end=m.indices.size();
            for(size_t k=0;k<end;k+=3){
                double d[3];
                for(int j=0;j<3;++j){
                    const V p=m.vertices[m.indices[k+j]].p;
                    d[j]=p.y-lipHeight(p.x)-level+3.*std::max(0.,back-p.x);
                }
                for(int a=0;a<3;++a){
                    const int b=(a+1)%3,c=(a+2)%3;
                    if((d[a]<0.)==(d[b]<0.)||(d[a]<0.)==(d[c]<0.))continue;
                    const unsigned i=m.indices[k+a],j=m.indices[k+b],l=m.indices[k+c];
                    const unsigned u=edge(i,j,d[a]/(d[a]-d[b])),v=edge(i,l,d[a]/(d[a]-d[c]));
                    m.indices[k+b]=u;m.indices[k+c]=v;
                    m.tri(u,j,l);m.tri(u,l,v);
                    break;
                }
            }
        }
    }
    void bindLimbs(){
        // Diffuse anatomical weights only over connected surface edges.
        // Opposite flanks can never influence each other by proximity.
        using Weights=std::array<float,JointCount>;
        std::vector<Weights> w(m.vertices.size()),next(w.size());
        std::vector<float> neighbours(w.size());
        for(unsigned i=0;i<w.size();++i){
            auto& v=m.vertices[i];
            w[i][v.bone]+=float(1.-v.blend);
            w[i][v.other]+=float(v.blend);
        }
        for(auto j:m.indices)neighbours[j]+=2.f;
        for(int k=0;k<(tier?2:10);++k){
            for(auto& q:next)q.fill(0.f);
            for(unsigned i=0;i<m.indices.size();i+=3){
                for(unsigned j=0;j<3;++j){
                    unsigned a=m.indices[i+j],b=m.indices[i+(j+1)%3];
                    for(unsigned t=0;t<JointCount;++t){
                        next[a][t]+=w[b][t];next[b][t]+=w[a][t];
                    }
                }
            }
            for(unsigned i=0;i<w.size();++i){
                for(unsigned j=0;j<JointCount;++j)
                    w[i][j]=w[i][j]*.25f+next[i][j]*(.75f/std::max(1.f,neighbours[i]));
            }
        }
        for(unsigned i=0;i<w.size();++i){
            auto& v=m.vertices[i];
            auto& a=w[i];
            for(unsigned j=0;j<4;++j){
                const auto l=f.limb(j);
                const double h=(v.p.y-l[1].y)/f.height;
                if(h<-.111)continue;
                double shoulder=smooth((h+.10)/.31);
                const double side=smooth((std::abs(v.p.z)/f.track-.18)/.7);
                double fade=std::max(shoulder,smooth((h+.11)/.14)*(1.-side));
                for(unsigned bone=Leg+4*j;bone<Leg+4*j+4;++bone){
                    float amount=float(fade)*a[bone];a[bone]-=amount;
                    a[j<2?Chest:Spine]+=amount;
                }
            }
            // A hard weight threshold makes a visible ledge behind the eye
            // on a turned head. Ease into the skull over the cheek instead.
            const double face=smooth((v.p.x-f.head.x+.045*f.height)/(.175*f.height));
            if(face>0.){
                const double jaw=.75*smooth((f.mouth.y-v.p.y)/(.067*f.height));
                for(auto& value:a)value*=float(1.-face);
                a[Head]+=float(face*(1.-jaw));a[Jaw]+=float(face*jaw);
            }
            v.bone=unsigned(std::max_element(a.begin(),a.end())-a.begin());
            float h=a[v.bone];a[v.bone]=0.f;
            v.other=unsigned(std::max_element(a.begin(),a.end())-a.begin());
            const auto second=a[v.other];a[v.other]=0.f;
            v.third=unsigned(std::max_element(a.begin(),a.end())-a.begin());
            const auto third=a[v.third];a[v.third]=0.f;
            v.fourth=unsigned(std::max_element(a.begin(),a.end())-a.begin());
            const auto fourth=a[v.fourth];
            const double sum=std::max(1.e-5f,h+second+third+fourth);
            v.blend=second/sum;v.w3=third/sum;v.w4=fourth/sum;
            if(f.bull()&&v.p.x>1.974){
                // Quadratic weights spread each bend across three joints.
                // The skull controls the brow and the sides of the sockets.
                const double u=std::clamp(f.trunkU(v.p.y),0.,1.);
                const V axis=(f.trunkAt(u+.0001)-f.trunkAt(u-.0001))*(.5e4);
                const double h=12.*std::clamp(u+(v.p-f.trunkAt(u)).dot(axis)/axis.dot(axis),0.,1.);
                const double free=smooth((h-.33)/3.18)*smooth((v.p.x-1.977+.66*std::max(0.,1.84-v.p.y))/.328)
                                 *smooth((.391-std::abs(v.p.z))/.219);
                const double b=phase(h);
                const unsigned j=Trunk+unsigned(h);
                v.bone=Head;v.other=std::max(unsigned(Trunk),j-1);
                v.third=std::min(j,Trunk+11);v.fourth=std::min(j+1,Trunk+11);
                v.blend=free*.5*(1.-b)*(1.-b);v.w4=free*.5*b*b;v.w3=free-v.blend-v.w4;
            }
        }
    }
    void surface(){
        for(auto& v:m.vertices){
            const V p=v.p;
            double x=p.x,y=p.y,z=std::abs(p.z);
            auto bell=[](double t){return std::exp(-t*t);};
            const double noise=.33*(std::sin(x*63.+y*77.)+std::sin(x*53.-z*31.)+std::cos(y*123.-z*28.));
            const double eye=bell((x-f.eye.x)/.062)*bell((y-f.eye.y)/.036)*smooth(z/.07);
            unsigned tint=pigment[base()];
            double k=0.;
            if(f.cat()){
                const bool male=f.species==Species::Lion;
                double head=smooth((x-.78)/.19);
                const double chin=smooth((.891-y-.047*bell((x-.899)/.09))/.047)*smooth((x-.719)/.233);
                const double lighter=std::max(chin,smooth((.54-y)/.128)*smooth(-v.n.y+.2)*smooth((.19-z)/.115));
                tint=blendColor(tint,pigment[Gold],.77*smooth((.88-y)/.66)+.34*head);
                tint=blendColor(tint,pigment[Cream],lighter);
                tint=blendColor(tint,pigment[Umber],.44*bell((x-1.046)/.106)*bell(z/.076)*bell((y-.952)/.054));
                tint=blendColor(tint,pigment[Brunette],.94*eye);
                tint=blendColor(tint,pigment[Cream],.84*bell((x-.99)/.051)*bell((y-.949)/.016)*smooth(z/.082));
                if(male){
                    tint=blendColor(tint,pigment[Brown],smooth((.93-x)/.094)*smooth((x-.23)/.183)*smooth((y-.42)/.259));
                    double jaw=smooth((.965-y)/.073)*head;
                    v.p.z*=1.+.152*jaw;
                    v.p.y-=.019*jaw*smooth((.801-y)/.082);
                }
                k=.073*noise;
                if(y>.82&&y<.895&&x>1.016){
                    const double u=std::cos(x*310.+y*120.),v=std::cos(y*540.);
                    if(u*v>.47)k-=.166*(u*v);
                }
            }else{
                const double t=f.bull()?1.:f.rhino()?.73:.54;
                const double foldRegion=bell((x-f.neck.x)/(.44*t));
                const double limb=smooth((f.height*.53-y)/(.35*t));
                double ridge=.5+.5*std::cos((x+.21*y+.13*std::sin(y*4.3+z*1.16))/t*41.+noise*.37);
                double wrinkle=std::pow(ridge,4.)*foldRegion;
                wrinkle+=std::pow(.5+.5*std::cos(67.*(y+.039*std::sin(x*10.+z*6.))/t),4.)*limb;
                if(f.bull())wrinkle+=.72*std::pow(.5+.5*std::cos(y*62.+z*z*22.),5.)*smooth((y-2.32)/.31)*smooth((x-1.71)/.45);
                k=.051*noise-.092*wrinkle;
                v.p=v.p+v.n*((noise*.0046-wrinkle*.011)*t);
                if(f.bull()&&x>2.08){
                    const double u=f.trunkU(y);
                    const double bridge=smooth((x-2.08)/.27)*smooth((2.53-y)/.49);
                    const double crease=std::pow(.5+.5*std::cos(u*46*pi+z*z*27.+noise*.45),3.);
                    const double distal=smooth((u-.30)/.10);
                    const double fine=.5-.5*std::sin(112*pi*u);
                    v.p=p+(v.p-p+v.n*(bridge*(.004-.009*crease)))*(1.-distal);
                    k=mix(k-.102*bridge*crease,-.138*fine,distal);
                    tint=blendColor(tint,pigment[Grey],distal);
                }
                if(f.hippo()){
                    tint=blendColor(tint,pigment[Plum],smooth((y-1.007)/.278)+limb);
                    tint=blendColor(tint,pigment[Blush],smooth((.81-y)/.38)*(1.-limb)+smooth((x-1.638)/.32)*bell((y-1.004)/.143));
                }else tint=blendColor(tint,pigment[f.rhino()?Lava:Slate],.74*limb+.2*noise);
                tint=blendColor(tint,pigment[Black],.65*eye);
                if(f.rhino()||f.hippo()){
                    const double mask=smooth((x-(f.rhino()?1.66:1.39))/.18);
                    const double crease=mask*smooth(1.-std::abs(y-lipHeight(x))/.018);
                    v.p=v.p-v.n*(.009*crease);
                    tint=blendColor(tint,pigment[Black],.92*crease);
                }
            }
            v.rgb=blendColor(tint,tint,0.,1.+k);
        }
    }
    void tail(){
        m.tube(tier?16:36,tier?6:12,[&](double t){
            const auto bone=std::min(3u,unsigned(t*4.));
            const double r=(f.cat()?.026:f.hippo()?.068:.057)*(1.-.73*t);
            return Skin::Ring{f.tailAt(t),r,base(),Tail+bone,Tail+std::min(3u,bone+1),smooth(t*4.-bone-.35)};
        });
        if(f.hippo())return;
        for(unsigned j=0;j<(tier?26:174);++j){
            auto t=1.-unit(j*19)*.119;
            const auto p=f.tailAt(t);
            const auto a=unit(j)*tau;
            const auto out=V{std::cos(a),.11,std::sin(a)};
            m.lock(p+out*.008,p+out*(unit(j+11)*.041)+V{-.02,-.125*unit(j+18)-.043,0},
                out.cross({0,1,0}),.007,out,j%3?Black:Brunette,Tail+3);
        }
    }
    void feet(){
        const unsigned n=segments();
        for(unsigned i=0;i<4;++i){
            const auto p=f.limb(i)[3];const auto b=Leg+i*4+3;
            unsigned toes=f.cat()||f.hippo()?4u:f.rhino()?3u:i<2?4u:3u;
            for(unsigned j=0;j<toes;++j){
                double u=j-(toes-1)*.5;
                if(f.cat()){
                    m.oval({p.x+.092-.014*u*u,.034,p.z+u*.032},{.053,.034,.023},Gold,b,n/2,0,u*.054);
                }else if(f.bull()){
                    double a=.439*u;
                    m.oval({p.x+.046+.224*std::cos(a),.076,p.z+.196*std::sin(a)},
                        {.038,.063,.054},Keratin,b,n/2,.1,a);
                }else if(f.rhino()){
                    m.oval({p.x+.212-.066*u*u,.064,p.z+.122*u},{.092,.074,.083},Toe,b,n/2,-.15,u*.6);
                }else {
                    m.oval({p.x+.177-.033*u*u,.055,p.z+.086*u},{.094,.063,.058},Plum,b,n/2,0,u*.31);
                    m.oval({p.x+.25-.042*u*u,.044,p.z+.097*u},{.032,.032,.043},Hair,b,n/2,-.14,u*.28);
                }
            }
        }
    }
    void eyes(){
        const unsigned n=segments();
        for(unsigned i=0;i<2;++i){
            double s=i?1.:-1.;
            V p=f.eye;p.z*=s;
            const auto b=EyeL+i;
            const double a=s*(f.cat()?.27:f.bull()?1.18:1.34);
            const auto t=Transform::At(p,0,a);
            const double r=f.cat()?.0178:f.rhino()?.026:.033;
            if(f.cat()){
                m.oval(p-t.x*(.78*r)+V{0.,r*.54,0.},{r*1.37,r*1.14,r*2.06},Brown,Head,n,.24,a);
                m.oval(p-t.x*(.54*r)+V{0.,-r*.41,0.},{r*.941,r*.55,r*1.43},Umber,Head,n,-.09,a);
            }
            m.oval(p,{r*.83,r*.81,r*1.47},Socket,b,n,.06,a);
            p=p+t.x*(.51*r);
            m.oval(p,{r*.79,r*.695,r*1.17},Black,b,n,0,a);
            m.oval(p+t.x*(r*.496),{r*.45,r*.58,r*.675},f.cat()?Amber:Brunette,b,n,0,a);
            m.oval(p+t.x*(r*.691),{r*.34,r*.46,r*.483},Pupil,b,n,0,a);
            m.oval(p+t.x*(r*1.033)+V{0,r*.25,0}+t.z*(r*.23*s),{r*.108,r*.124,r*.135},Glint,b,n/2,0,a);
            for(double h:{-1.,1.})m.tube(n/2,6,[&](double u){
                const double v=u*2.-1.,w=std::sin(pi*u);
                return Skin::Ring{p+t.z*(v*r*1.41)+t.x*((w*.96-.245)*r)+V{0.,(.595*w*h+v*.19*s)*r,0.},
                    r*(.137+.139*w),f.cat()?(h>0.?Charcoal:Brunette):dark(),b};
            });
        }
    }
    void ears(){
        const unsigned n=segments()*2,rings=segments()/2;
        for(unsigned i=0;i<2;++i){
            double s=i?1.:-1.;const unsigned bone=EarL+i;
            auto p=f.ear;p.z*=s;
            auto point=[&](double u,double r){
                double h=std::cos(u)*r,v=std::sin(u)*r;
                if(f.bull()){
                    double fold=.035*r*std::sin(u*5.)+.063*std::sin(5.*v+h*.84);
                    const double x= -.241-.478*h+.055*r*r+.18*v+fold;
                    const double drop=smooth((h+.54)/1.29);
                    const double y=-.233+.746*v-.14*drop+.052*std::sin(5*u)*r*r;
                    return p+V{x,y,s*(.364+(.689+.199*v)*h+.155*v)};
                }
                if(f.cat())return p+V{.005-.044*h+.031*r*r,.019+.067*v+.015*h,s*(.019+.057*h+.012*v)};
                if(f.rhino())return p+V{-.018-.07*v-.051*h+.076*r*r,.064+.156*v,s*(.05+.067*h+.091*v)};
                return p+V{-.015-.052*h+.043*r*r,.026+.072*v,s*(.035+.063*h+.037*v)};
            };
            const auto start=m.add(point(0,0),{1,0,0},f.bull()?Slate:f.cat()?Brunette:dark(),bone);
            for(unsigned j=1;j<=rings;++j){
                const double r=double(j)/rings;
                auto a=unsigned(m.vertices.size());
                for(unsigned k=0;k<n;++k){
                    double u=k*tau/n;
                    auto normal=(point(u+.01,r)-point(u-.01,r)).cross(point(u,r+.01)-point(u,r-.01)).normal();
                    if(normal.x<0)normal=normal*(-1.);
                    const unsigned c=f.bull()?(r>.82?Slate:Grey):r<.73?(f.cat()?Brunette:dark()):base();
                    m.add(point(u,r),normal,c,bone);
                    if(f.bull())m.vertices.back().rgb=blendColor(pigment[Grey],pigment[Slate],smooth((r-.65)/.33),1.+.025*std::sin(u*16.+r*7.));
                    else m.vertices.back().rgb=blendColor(pigment[f.cat()?Brunette:dark()],pigment[base()],smooth((r-.57)/.33));
                }
                if(j==1)for(unsigned k=0;k<n;++k)m.tri(start,a+k,a+(k+1)%n);
                else m.strip(a-n,n);
            }
            m.tube(n,8,[&](double u){
                return Skin::Ring{point(u*tau,1.),f.bull()?.021:f.cat()?.009:.013,f.cat()?Brown:f.hippo()?Blush:dark(),bone};
            });
            if(f.bull()&&!tier)for(unsigned j=0;j<8;++j)m.tube(13,5,[&](double v){
                double u=.6*j-1.;
                auto q=point(u+.109*std::sin(pi*v),.16+v*.686);
                return Skin::Ring{q+V{.001,0,0},.004*(1.-v*.82),Slate,bone};
            });
        }
    }
    void muzzle(){
        auto n=segments();
        if(f.cat()){
            const auto noseStart=m.vertices.size();
            m.oval({1.125,.909,0},{.043,.033,.069},Nose,Head,n*2,-.23);
            for(size_t j=noseStart;j<m.vertices.size();++j){
                auto& v=m.vertices[j];
                double u=std::clamp(std::abs(v.p.z)/.069,0.,1.);
                v.p.y+=.018*u-.009*u*u;
                v.p.z*=.69+.34*smooth((v.p.y-.884)/.033);
                v.p.x+=.006*u+.005*smooth((.91-v.p.y)/.025);
                v.rgb=blendColor(pigment[Nose],pigment[Brown],.26*smooth((v.p.y-.886)/.05));
            }
            m.oval({1.149,.864,0},{.012,.04,.004},Black,Head,n/2,-.19);
            m.oval({1.047,.796,0},{.107,.053,.095},Cream,Jaw,n);
        }
        for(double s:{-1.,1.}){
            if(f.cat()){
                m.oval({1.16,.912,s*.041},{.006,.008,.018},Pupil,Head,n,-.105,.395*s);
                m.tube(n,6,[&](double u){
                    return Skin::Ring{{1.163-.031*u,.905+.016*std::sin(pi*u),s*(.029+.033*u)},.0027,Nose,Head};
                });
                m.tube(n,6,[&](double u){
                    return Skin::Ring{{1.153-.133*u+(f.species==Species::Lioness?.0028*std::sin(pi*u):0.),.833-.027*std::sin(pi*u)-.022*u,s*((f.species==Species::Lion?.138:.122+.004*std::sin(pi*u))*std::sqrt(u)-.002*u*u)},
                        .001+.004*std::sin(pi*u),Black,Jaw};
                });
                m.tube(n,6,[&](double u){
                    return Skin::Ring{{1.025+.031*u,.972-.026*u,s*(.11-.006*u)},
                        .001+.003*std::sin(pi*u),Brunette,Head};
                });
                if(!tier)for(unsigned j=0;j<27;++j){
                    V p{1.039+.011*(j%9),.876-.012*(j/9),s*((f.species==Species::Lion?.142:.122)-.012*std::pow((j%9)/5.,2.))};
                    m.oval(p,{.003,.0025,.003},Brown,Head,6);
                    m.tube(7,4,[&](double t){
                        return Skin::Ring{p+V{t*(unit(j+88)*.136-.058),.022*t-.051*t*t*(1.+unit(j)),s*t*(.074+.049*unit(j+53))},
                            .00011+.00046*(1.-t),Whisker,Head};
                    });
                }
            }else if(f.rhino()){
                m.oval({2.112,.708,.206*s},{.079,.044,.053},Shadow,Head,n,-.41,.21*s);
                m.oval({2.127,.706,.235*s},{.062,.024,.033},Black,Head,n,-.41,.27*s);
            }else if(f.hippo()){
                m.oval({2.032,1.285,s*.211},{.072,.021,.049},Plum,Head,n,-.32,.18*s);
                m.oval(f.hippoNostril(s),{.044,.012,.023},Nose,Head,n,-.29,.14*s);
                if(!tier)for(unsigned j=0;j<96;++j){
                    const auto u=unit(j)*1.43,h=.55*unit(j+1)-.34;
                    const V v{std::cos(u)*std::cos(h),std::sin(h),s*std::sin(u)*std::cos(h)};
                    const V p=V{1.861,.991,0}+V{v.x*.331,v.y*.274,v.z*.446};
                    m.lock(p,p+v*.015,{0,1,0},.0013,v,Brown,Head);
                }
            }
        }
    }
    void keratin(){
        unsigned n=segments();
        if(f.rhino()){
            for(unsigned i=0;i<2;++i)m.tube(n*2,n,[&](double u){
                double l=i?.37:.784;
                V a=i?V{1.636,1.021,0}:V{1.894,.797,0};
                a=a+V{l*(.36*u+.045*std::sin(pi*u)),l*u,.021*u};
                return Skin::Ring{a,(i?.141:.171)*std::pow(1.-u,1.39)+.006,u<.25?Lava:u<.85?Horn:Keratin,Head};
            });
        }
        if(!f.bull())return;
        for(double s:{-1.,1.})m.tube(n*2,n,[&](double u){
            double a=2.073+1.024*u;
            V q{a,1.964-.548*std::sin(2.14*u)-.035*u+.191*u*u,s*(.298+.206*std::sin(1.86*u))};
            return Skin::Ring{q,.092*std::pow(1.-u,.62)+.005,u<.196?Keratin:Ivory,Tusks};
        });
        for(double s:{-1.,1.})m.oval(f.trunk(12)+V{0,-.003,s*.029},{.032,.012,.017},Crease,Trunk+11,n/2);
    }
    void coat(){
        const unsigned end=unsigned(m.indices.size());
        if(!f.cat()||tier>1)return;
        const bool male=f.species==Species::Lion;
        unsigned j=1;
        for(unsigned k=0;k<end;k+=3){
            const auto a=m.vertices[m.indices[k]],b=m.vertices[m.indices[k+1]],c=m.vertices[m.indices[k+2]];
            const bool mane=male&&a.p.x>=.21&&a.p.x+.12*(a.p.y-.972)<.897+.026*std::sin(a.p.y*31.+a.p.z*17.)&&a.p.y>.441&&
                (a.p.x>.32||a.p.y>.786)&&a.p.x<.935;
            const double area=(a.p-b.p).cross(a.p-c.p).length()*.5;
            const double count=area*(mane?30800.:6200.)/(tier?6.:1.);
            unsigned hairs=unsigned(count+unit(k+97));
            while(hairs--){
                j+=43;
                double u=std::sqrt(unit(j)),v=unit(j+19);
                const V p=a.p*(1.-u)+b.p*(u*(1.-v))+c.p*(u*v);
                const auto normal=(a.n+b.n+c.n).normal();
                if(p.y<.145||p.x>.958)continue;
                if(mane&&p.x>.714&&p.y>1.022&&std::abs(p.z)>.075&&std::abs(p.z)<.184)continue;
                const double length=mane?(.102+.113*unit(j+14))*(.66+.34*smooth((p.x-.205)/.27)):.008+.009*unit(j+14);
                const double crown=smooth((p.y-.972)/.127);
                V flow=V{-.28-.81*crown,-.88+1.08*crown,0}+normal*(.38+.39*unit(j+11));
                if(mane&&p.x>.787)flow.x-=.07;
                if(!mane)flow={-.8,-.38,.06};
                V dir=(flow+V{.28*unit(j+31)-.14,.21*unit(j+38)-.105,.32*unit(j+15)-.16}).normal();
                const double shade=unit(j+1)+.19*std::sin(p.z*43.+p.y*21.+p.x*15.)+crown*.29;
                const auto col=mane?(shade<.20?Charcoal:shade<.55?Brunette:shade<.85?Umber:shade<1.03?Brown:Ochre):
                    a.color==Ochre?(shade>.72?Gold:Ochre):a.color;
                const auto width=mane?.0021+.003*unit(j+12):.0017;
                m.lock(p-normal*.003,p+dir*length,normal.cross(dir),width*(tier?1.68:1.),normal,col,a.bone,a.other,a.blend);
                for(size_t l=m.vertices.size()-5;l<m.vertices.size();++l){
                    auto& v=m.vertices[l];v.third=a.third;v.fourth=a.fourth;v.w3=a.w3;v.w4=a.w4;
                    if(!mane)v.rgb=blendColor(a.rgb,pigment[col],.12,.93+.14*unit(j+16));
                }
            }
        }
    }
    void profile(){
        if(!f.cat())return;
        for(auto& v:m.vertices)if(v.p.x>.64){
            const V p=v.p;
            // Inverse transpose of the local deformation of the face.
            const V x=f.profile(p+V{.0001,0,0})-f.profile(p-V{.0001,0,0});
            const V y=f.profile(p+V{0,.0001,0})-f.profile(p-V{0,.0001,0});
            const V z=f.profile(p+V{0,0,.0001})-f.profile(p-V{0,0,.0001});
            v.n=(y.cross(z)*v.n.x+z.cross(x)*v.n.y+x.cross(y)*v.n.z).normal();
            v.p=f.profile(p);
        }
    }
    Skin build(){
        shape();bindLimbs();surface();coat();tail();feet();eyes();ears();muzzle();keratin();profile();
        return std::move(m);
    }
};
}

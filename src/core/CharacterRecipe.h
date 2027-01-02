#pragma once
#include "HairScalp.h"
#include <string>

namespace OASIS::Hair02 {
// Authoring coordinates in native Lara millimetres (before Review::metric).
// The labels order silhouettes at a fixed rib cage, not bra measurements.
struct CharacterRecipe {
    enum Axis { Cup, Base, Projection, Height, Separation, Upper, Lower, Drop, Direction, Balance,
        Jaw, JawAngle, ChinWidth, ChinHeight, ChinDepth, CheekWidth, CheekHeight, CheekDepth,
        CheekSoft, BridgeWidth, BridgeDepth, NoseLength, NoseTip, NoseWing, TipLift,
        MouthWidth, LipTop, LipBottom, LipDepth, Corners, SmileBias, ChinBias,
        EyeSize, EyeSpace, EyeLevel, EyeDepth, NoseWidth, MouthHeight, Count };
    struct Field { const char *key,*label; };
    static constexpr Field fields[]={
        {"cup","BONNET"},{"base","BASE BUSTE"},{"projection","PROJECTION"},{"height","HAUTEUR BUSTE"},
        {"separation","ECARTEMENT"},{"upper","PLEIN HAUT"},{"lower","PLEIN BAS"},{"drop","TOMBE"},
        {"direction","ORIENTATION"},{"balance","ASYM BUSTE"},
        {"jaw","MACHOIRE"},{"jawAngle","ANGLE MACH."},{"chinWidth","LARG MENTON"},
        {"chinHeight","HAUT MENTON"},{"chinDepth","AVANCE MENTON"},{"cheekWidth","POMMETTES"},
        {"cheekHeight","HAUT POMMETTES"},{"cheekDepth","AV POMMETTES"},{"cheekSoft","JOUES"},
        {"bridgeWidth","LARG ARETE"},{"bridgeDepth","PROFIL NEZ"},{"noseLength","LONG NEZ"},
        {"noseTip","AVANCE NEZ"},{"noseWing","AILES NEZ"},{"tipLift","HAUT POINTE"},
        {"mouthWidth","LARG BOUCHE"},{"lipTop","LEVRE HAUTE"},{"lipBottom","LEVRE BASSE"},
        {"lipDepth","AV LEVRES"},{"corners","COMMISSURES"},{"smileBias","ASYM BOUCHE"},{"chinBias","ASYM MENTON"},
        {"eyeSize","TAILLE YEUX"},{"eyeSpace","ECART YEUX"},{"eyeLevel","HAUTEUR YEUX"},
        {"eyeDepth","AVANCE YEUX"},{"noseWidth","LARGEUR NEZ"},{"mouthHeight","HAUT BOUCHE"}
    };
    static_assert(std::size(fields)==Count);
    static constexpr const char* cups[]={"AA","A","B","C","D","DD","E","F","FF","G","GG","H","HH","J","JJ","K","KK"};
    static constexpr int reference=13,steps=HairStyle::steps,range=2*steps;
    std::array<int,Count> values{reference};
    static constexpr int low(int i){return i==Cup?-1:-range;}
    static constexpr int high(int i){return i==Cup?int(std::size(cups))-2:range;}
    bool operator==(const CharacterRecipe&)const=default;
    double operator[](Axis a)const{return double(values[a])/steps;}
    static double ramp(double a,double b,double v){
        double t=std::clamp((v-a)/(b-a),0.,1.);
        return t*t*(3-2*t);
    }
    static double bell(double t){return std::exp(-t*t);}
    static constexpr bool primary(int a){
        switch(a){
        case Cup:case Projection:case Separation:case Drop:
        case Jaw:case ChinDepth:case CheekWidth:
        case NoseWidth:case NoseLength:case NoseTip:
        case MouthWidth:case MouthHeight:case LipDepth:
        case EyeSize:case EyeSpace:case EyeLevel:case EyeDepth:return true;
        default:return false;
        }
    }
    // Coordinates in the three precomputed MakeHuman shapes, relative to
    // Lara17. A=0, D=3, G=8 and JJ=13 stay compatible with v1 recipes.
    V torso(V p,V a,V d,V g)const{
        double cup=values[Cup];
        V delta=cup<=3?a+(d-a)*(cup/3):
                cup<=8?d+(g-d)*((cup-3)/5):g*((reference-cup)/(reference-8));
        // Secondary controls follow the tissue that actually moved between
        // the two meshes. They do not define the underlying rib surface.
        auto q=p+delta;
        constexpr double centre=90,tip=115,apex=1341,fold=1265,top=1452;
        double span=tip-centre,x=std::abs(q.x),sign=q.x<0?-1.:1.;
        double weight=ramp(0,199.25-130,norm(a));
        double t=(q.y-apex)/(q.y<apex?apex-fold:top-apex);
        auto amount=[&](Axis axis){return (*this)[axis];};
        double pole=amount(t<0?Lower:Upper)*t*t*bell(t);
        double lateral=amount(Base)*(x-centre)/centre+amount(Separation)+amount(Direction)*weight;
        double depth=amount(Projection)+pole+sign*amount(Balance);
        V edit{sign*ramp(0,centre,x)*lateral,amount(Height)-amount(Drop)*weight,-depth};
        return delta+edit*(span*weight);
    }
    // Globe, tear film, lid shells and socket share a similarity transform.
    // The two lids rotate about the same X axis, independent of eye separation.
    double eyeScale()const{return 1+(*this)[EyeSize]/steps;}
    V eyeCenter(double side)const{
        constexpr double radius=16; // lid span 15..47 mm about X=31
        auto travel=[&](Axis axis){return 2*radius*(*this)[axis]/steps;};
        return {side*(31+travel(EyeSpace)),1693.85+travel(EyeLevel),-129-travel(EyeDepth)};
    }
    V eyeDelta(V p,bool shell)const{
        double s=p.x<0?-1.:1.,x=std::abs(p.x);
        V c{s*31,1693.85,-129};
        double mask=shell?1.:ramp(0,14,x)*ramp(73,48,x)*ramp(1650,1678,p.y)*
                              ramp(1749,1710,p.y)*ramp(-60,-115,p.z);
        return ((eyeCenter(s)-c)+(p-c)*(eyeScale()-1))*mask;
    }
    // Supplement MakeHuman's paired sculpts with independent cheek, jaw,
    // bridge and asymmetry fields in the native expression rig.
    V face(V p)const{
        const auto& f=*this;
        double x=std::abs(p.x),y=p.y,z=-p.z,s=p.x<0?-1.:1.;
        if(y<=1568||y>=1709||z<=60)return {};
        double front=ramp(60,103,z)*ramp(1568,1589,y)*ramp(1709,1678,y);
        front*=1-ramp(7,14,x)*ramp(1655,1678,y);
        double jaw=front*ramp(1632,1621,y)*ramp(0,42,x);
        double chin=front*bell((y-1601)/21)*bell(x/26);
        double cheek=front*bell((x-42)/25)*bell((y-1650)/23)*bell((z-118)/35);
        double soft=front*bell((x-45)/18)*bell((y-1629)/22);
        double bridge=front*bell(x/11)*bell((y-1678)/22);
        double corner=front*bell((y-1628)/15)*ramp(112,132,z)*bell((x-23)/12);
        return V{s*42*(jaw*f[Jaw]+cheek*f[CheekWidth])+26*chin*f[ChinBias]+p.x*bridge*f[BridgeWidth],
                 42*jaw*f[JawAngle]*bell((x-45)/18)+23*cheek*f[CheekHeight]+19*s*corner*f[SmileBias],
                 -35*(cheek*f[CheekDepth]+soft*f[CheekSoft])-22*bridge*f[BridgeDepth]}*(1./steps);
    }
};
}

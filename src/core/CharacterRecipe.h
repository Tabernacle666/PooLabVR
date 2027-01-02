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
        MouthWidth, LipTop, LipBottom, LipDepth, Corners, SmileBias, ChinBias, Count };
    struct Field { const char *key,*label; };
    static constexpr Field fields[]={
        {"cup","BONNET"},{"base","BASE BUSTE"},{"projection","PROJECTION"},{"height","HAUTEUR BUSTE"},
        {"separation","ECARTEMENT"},{"upper","PLEIN HAUT"},{"lower","PLEIN BAS"},{"drop","TOMBE"},
        {"direction","ORIENTATION"},{"balance","ASYM BUSTE"},
        {"jaw","MACHOIRE"},{"jawAngle","ANGLE MACH."},{"chinWidth","LARG MENTON"},
        {"chinHeight","HAUT MENTON"},{"chinDepth","AVANCE MENTON"},{"cheekWidth","POMMETTES"},
        {"cheekHeight","HAUT POMMETTES"},{"cheekDepth","AV POMMETTES"},{"cheekSoft","JOUES"},
        {"bridgeWidth","LARG ARETE"},{"bridgeDepth","PROFIL NEZ"},{"noseLength","LONG NEZ"},
        {"noseTip","AV POINTE"},{"noseWing","AILES NEZ"},{"tipLift","HAUT POINTE"},
        {"mouthWidth","LARG BOUCHE"},{"lipTop","LEVRE HAUTE"},{"lipBottom","LEVRE BASSE"},
        {"lipDepth","AV LEVRES"},{"corners","COMMISSURES"},{"smileBias","ASYM BOUCHE"},{"chinBias","ASYM MENTON"}
    };
    static_assert(std::size(fields)==Count);
    static constexpr const char* cups[]={"A","B","C","D","DD","E","F","FF","G","GG","H","HH","J","JJ"};
    static constexpr int reference=int(std::size(cups))-1,steps=HairStyle::steps;
    std::array<int,Count> values{reference};
    static constexpr int low(int i){return i==Cup?0:-steps;}
    static constexpr int high(int i){return i==Cup?reference:steps;}
    bool operator==(const CharacterRecipe&)const=default;
    double operator[](Axis a)const{return double(values[a])/steps;}
    static double ramp(double a,double b,double v){
        double t=std::clamp((v-a)/(b-a),0.,1.);
        return t*t*(3-2*t);
    }
    static double bell(double t){return std::exp(-t*t);}
    V torso(V p,double spine)const{
        // Lara17 bind landmarks: medial insertion 12050, fold 9295, axilla
        // 23810, superior attachment 15573 and apex 1109. Use the fold
        // and sternum to express depth along a curved thorax, not origin Z.
        constexpr double fold=1265,top=1452,apex=1341,centre=90,tip=115;
        constexpr double sternum=130,under=83,side=124,axilla=37;
        double x=std::abs(p.x),y=p.y;
        if(!spine||y<=1160||y>=1520||p.z>=-15)return {};
        auto wall=[=](double u){
            if(u<=centre)return -sternum+(sternum-under)*(u/centre)*(u/centre);
            // Match the slope at the fold and reach the axilla tangentially.
            double t=std::min(1.,(u-centre)/(side-centre));
            double tangent=2*(sternum-under)*(side-centre)/centre;
            return -under+(under-axilla)*t*t*(3-2*t)+tangent*t*(1-t)*(1-t);
        };
        // The same torso support interval used to assign channel 23 in export.py.
        const auto& f=*this;
        double anchor=spine*ramp(1160,fold,y)*ramp(1520,top,y)*ramp(15,axilla,-p.z);
        double depth=wall(x)-p.z;
        if(depth<=0)return {};
        const double offset=tip-centre;
        double sideSign=p.x<0?-1.:1.;
        // Volume progression in equal ordinal increments. Two transverse
        // axes follow the fourth root, the outward axis the square root.
        double volume=double(values[Cup]+1)/(reference+1);
        double outward=std::sqrt(volume),width=std::sqrt(outward);
        double free=anchor*ramp(0,under,depth);
        double pole=(y-apex)/(y<apex?apex-fold:top-apex);
        double poleWeight=pole<0?f[Lower]:f[Upper];
        double fullness=poleWeight*pole*pole*bell(pole);
        double shift=offset*(f[Separation]+f[Direction]*depth/(199.25+wall(tip)));
        double lateral=(width-1+width*f[Base]*offset/centre)*(x-centre)+width*shift;
        double u=x+free*ramp(0,centre,x)*lateral;
        double lift=((top+fold)*.5-apex)*(1-outward);
        double h=lift+(width-1)*(y-apex)+width*offset*(f[Height]-f[Drop]*depth/(199.25+wall(tip)));
        double profile=1+(f[Projection]+fullness+sideSign*f[Balance]*.5)*offset/(apex-fold);
        // An integrated depth ramp keeps the depth mapping increasing even at A.
        double root=(apex-fold)/steps;
        double d=depth+anchor*(depth+root*std::expm1(-depth/root))*(outward*profile-1);
        return {sideSign*(u-x),free*h,wall(u)-wall(x)+depth-d};
    }
    V face(V p)const{
        // Use the same feature centres and falloffs as the rig channels
        // in tools/social/export.py. Keep orbital rims, lids and scalp fixed.
        const auto& f=*this;
        double x=std::abs(p.x),y=p.y,z=-p.z,s=p.x<0?-1.:1.;
        if(y<=1568||y>=1709||z<=60)return {};
        double front=ramp(60,103,z)*ramp(1568,1589,y)*ramp(1709,1678,y);
        // Fade to zero below the lid attachments. Only the bridge continues
        // between the eyes, inward of the medial corners.
        front*=1-ramp(7,14,x)*ramp(1655,1678,y);
        double jaw=front*ramp(1632,1621,y)*ramp(0,42,x);
        double chin=front*bell((y-1601)/21)*bell(x/26);
        double cheek=front*bell((x-42)/25)*bell((y-1650)/23)*bell((z-118)/35);
        double soft=front*bell((x-45)/18)*bell((y-1629)/22);
        // Excursions are fractions of the local feature span, using the
        // same number of divisions as the other fine adjustments.
        V d{};
        d.x=(s*(42*jaw*f[Jaw]+x*chin*f[ChinWidth]+42*cheek*f[CheekWidth])+26*chin*f[ChinBias])/steps;
        d.y=(42*jaw*f[JawAngle]*bell((x-45)/18)-42*chin*f[ChinHeight]+23*cheek*f[CheekHeight])/steps;
        d.z=-(42*chin*f[ChinDepth]+35*cheek*f[CheekDepth]+35*soft*f[CheekSoft])/steps;

        double bridge=front*bell(x/11)*bell((y-1678)/22);
        double nose=front*bell(x/18)*bell((y-1655)/15)*ramp(118,132,z);
        double tip=nose*bell(x/11)*ramp(132,147,z);
        double wing=front*bell((x-11)/7)*bell((y-1655)/6)*ramp(118,132,z);
        d.x+=(p.x*bridge*f[BridgeWidth]+s*18*wing*f[NoseWing])/steps;
        d.y+=(15*tip*f[TipLift]-22*nose*f[NoseLength])/steps;
        d.z-=(22*bridge*f[BridgeDepth]+26*tip*f[NoseTip])/steps;

        double mouth=front*bell((y-1628)/15)*ramp(112,132,z);
        double rim=mouth*bell(x*x/(26*26));
        double corner=mouth*bell((x-23)/12);
        double t=(y-1628)/9;
        double lip=t>0?f[LipTop]:f[LipBottom];
        d.x+=p.x*mouth*bell(x*x/(35*35))*f[MouthWidth]/steps;
        d.y+=(rim*15*t*bell(t)*lip+corner*19*(f[Corners]+s*f[SmileBias]))/steps;
        d.z-=rim*(15*f[LipDepth]+9*std::abs(t)*bell(t)*lip)/steps;
        return d;
    }
};
}

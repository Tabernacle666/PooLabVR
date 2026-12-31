#pragma once
#include "BrumeWeave.h"

namespace OASIS::Social::Review {
// Two shared atlases. Yarn colours in linear light, relief in texel units.
// Fields and UV charts are authored together in tools/social/streetwear.py.
struct StreetWeave {
    using Yarn=BrumeWeave::Yarn;
    static constexpr float tau=BrumeWeave::tau;
    static float phase(float x){return BrumeWeave::phase(x);}
    static float ridge(float x){return BrumeWeave::ridge(x);}
    static float square(float x){return x*x;}

    // A distressed three-ink transfer. Cut the stencil on the front panel
    // so the entire winged skull stretches with the jersey.
    static Yarn print(Yarn ground,float u,float v,float wear){
        float a=std::abs(u-.5f)*2,b=(v-.57f)*1.46f;
        float d=std::hypot(a,b);
        int ink=(d<.47f||std::abs(d-.51f)<.012f)?1:0;
        // Fanned flight feathers with a stepped trailing edge.
        for(int j=0;j<6;j++){
            float t=(a-.16f)/(.79f-.066f*j);
            if(t<0||t>1)continue;
            float h=b-(.08f-.065f*j+.36f*t-.10f*std::sin(t*tau/2));
            if(std::abs(h)<.05f*(1-t))ink=0;
            if(std::abs(h)<.033f*(1-t))ink=j<2?2:3;
        }
        float bolt=std::abs(b-(.46f-1.4f*a+.16f*std::floor(4*a)));
        if(a>.31f&&a<.62f&&bolt<.04f)ink=2;
        if(square(a/.247f)+square((b-.046f)/.262f)<1 ||
           (b<0&&b>-.31f&&a<.185f+.17f*b)){
            ink=3;
            if(square((a-.115f)/.079f)+square((b+.034f-.41f*a)/.077f)<1||
               (b<-.04f&&b>-.126f&&a<(-b-.04f)*.48f)||
               (b<-.18f&&std::abs(phase(22*a))<.10f)||
               (a>.146f&&b<-.063f&&b>-.143f))ink=0;
        }
        if(b>.097f&&b<.36f&&a<.16f&&std::abs(b+.94f*a-.274f)<.022f)ink=1;
        if(!ink||wear<-.39f)return ground;
        float k=.78f+.26f*wear;
        if(ink==1)return {.59f*k,.039f*k,.028f*k,1,ground.height,.64f};
        if(ink==2)return {.95f*k,.44f*k,.065f*k,1,ground.height,.60f};
        return {.94f*k,.83f*k,.63f*k,1,ground.height,.68f};
    }
    static Yarn shirts(unsigned kind,unsigned x,unsigned y){
        float u=float(x)/BrumeWeave::repeat,v=float(y)/BrumeWeave::repeat;
        float fleck=Surfaces::noise(x,y),slub=Surfaces::noise(x/6,y/3);
        auto yarn=BrumeWeave::swatch(0,x,y);
        if(kind>=2){
            float k=.86f+.19f*fleck+.22f*slub+.11f*Surfaces::noise(x/24,y/24);
            Yarn jersey={.038f*k,.036f*k,.044f*k,1,yarn.height,.85f};
            if(kind==2)return jersey;
            if(v>.95f){
                float stitch=ridge(420*(v-.966f))*ridge(2*phase(36*u));
                jersey.r+=.049f*stitch;jersey.g+=.043f*stitch;
                jersey.b+=.041f*stitch;jersey.height+=.32f*stitch;
                return jersey;
            }
            return print(jersey,u,v,fleck+.48f*slub);
        }
        // Two cables per repeat; exchange which strand lies on top
        // every half twist. Smaller stocking stitches follow the strands.
        float s=phase(2*u),t=tau*v*2,turn=.18f*std::sin(t);
        float a=ridge((s-turn)*7),b=ridge((s+turn)*7);
        float cable=std::max(a,b)+.23f*std::cos(t)*(a-b);
        float rib=.5f+.5f*std::cos(20*tau*u);
        float loop=std::cos(tau*38*u+1.2f*std::sin(32*tau*v));
        float raised=kind==1?rib:(cable+.32f*float(std::abs(s)>.34f)*rib);
        float k=.78f+.17f*raised+.046f*loop+.09f*fleck;
        return {.98f*k,.856f*k,.666f*k,1,1.25f*raised+.16f*loop+.11f*fleck,.92f-.06f*raised};
    }
    static Yarn jeans(unsigned kind,unsigned x,unsigned y){
        float u=float(x)/BrumeWeave::repeat,v=float(y)/BrumeWeave::repeat;
        float fibre=Surfaces::noise(x,y);
        float slub=Surfaces::noise(x/3,y/17);
        if(kind==0){
            // Eight wales per inch over the four-inch cloth repeat.
            float rib=ridge(2.f*phase(32*u+.03f*slub));
            float k=.52f+.56f*std::sqrt(rib)+.19f*fibre+.09f*slub;
            return {.182f*k,.068f*k,.025f*k,1,1.28f*rib+.18f*fibre,.96f-.22f*std::sqrt(rib)};
        }
        if(kind==1){
            // Right-hand warp-faced twill. Bleached high points and pale
            // weft showing between the indigo floats.
            float diagonal=phase(56*u-28*v+.08f*slub);
            float weft=ridge(7*diagonal);
            float abrasion=Surfaces::noise(x/32,y/16)*.042f+.05f*std::cos(tau*(v*4+u));
            float k=weft*.23f+fibre*.14f+slub*.09f+abrasion;
            return {.235f+k,.405f+k,.594f+k,1,.28f*std::cos(tau*diagonal)+.22f*fibre,.82f};
        }
        if(kind==2){
            // Across the narrow tape, two rows of saddle stitches.
            // Its centre stripe doubles as the undyed yarn in torn hems.
            float h=std::abs(v-.5f);
            float stitch=ridge((h-.31f)*14)*ridge(2*phase(32*u));
            float k=.15f+.53f*stitch+.055f*fibre;
            if(h<.065f)return {.87f,.82f,.72f,1,fibre*.12f,.94f};
            return {k,.59f*k,.22f*k,1,stitch*.45f,.69f};
        }
        // Burnished brass. Concentric rings on the shank buttons.
        float d=std::hypot(u-.5f,v-.5f);
        float rim=ridge((d-.386f)*36)+ridge((d-.29f)*60);
        float k=.65f+.17f*std::sin((u+.3f*v)*tau)+rim*.29f+.14f*fibre;
        return {.69f*k,.38f*k,.116f*k,1,.22f*rim+.053f*fibre,.28f};
    }
};
}

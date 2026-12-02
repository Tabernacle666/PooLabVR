// VRShaderExplorer 0.0.1 - HLSL port of the USER'S V18.2.
// Do not edit original GLSL: this editable HLSL is an independent working copy.
// Parameter cbuffers are deliberately evaluated at runtime (no per-knob shader build).
cbuffer FrameData : register(b0) {
    float4 EyeTime;                // xyz world eye, w time
    float4 EyeRight;
    float4 EyeUp;
    float4 EyeForward;
    float4 EyeTangents;            // left, right, down, up
    float4 FrameInfo;              // width, height, panelActive, unused
    float4 PanelPosition;          // xyz, width
    float4 PanelRight;             // xyz, height
    float4 PanelUp;
    float4 Behaviour0;             // wave speed, undulation, fog density, fog rays
    float4 Behaviour1;             // exterior power, fog contrast, beam width, ambient fill
    float4 ColourData[10];         // each: RGB + share; opacity min,max, reserved,reserved
    float4 AimOrigin;              // xyz origin, w validity
    float4 AimDirection;           // xyz direction, w panel intersection validity
    float4 AimPanel;               // xy normalized hit position, z validity, w quit
};
Texture2D PanelTex : register(t0);
SamplerState PanelSampler : register(s0);
#define iTime EyeTime.w
#define VITESSE_ONDE Behaviour0.x
#define ONDULATION Behaviour0.y
#define FOG_DENSITE Behaviour0.z
#define FOG_RAYONS Behaviour0.w
#define EXT_PUISSANCE Behaviour1.x
#define FOG_CONTRASTE Behaviour1.y
#define FOG_BEAM_WIDTH Behaviour1.z
#define CIEL_DIFFUS Behaviour1.w
#define PART_BRUN ColourData[0].w
#define RGB_BRUN ColourData[0].xyz
#define BRUN_OPA_MIN ColourData[1].x
#define BRUN_OPA_MAX ColourData[1].y
#define PART_ROUGE ColourData[2].w
#define RGB_ROUGE ColourData[2].xyz
#define ROUGE_OPA_MIN ColourData[3].x
#define ROUGE_OPA_MAX ColourData[3].y
#define PART_ORANGE ColourData[4].w
#define RGB_ORANGE ColourData[4].xyz
#define ORANGE_OPA_MIN ColourData[5].x
#define ORANGE_OPA_MAX ColourData[5].y
#define PART_CYAN ColourData[6].w
#define RGB_CYAN ColourData[6].xyz
#define CYAN_OPA_MIN ColourData[7].x
#define CYAN_OPA_MAX ColourData[7].y
#define PART_VIOLET ColourData[8].w
#define RGB_VIOLET ColourData[8].xyz
#define VIOLET_OPA_MIN ColourData[9].x
#define VIOLET_OPA_MAX ColourData[9].y

#define CELLULES_TOUR 22.0
#define CELLULES_LONG 1.82
#define PROFONDEUR 0.080
#define COURBURE 1.42
#define MICRO_DENSITE 9.2
#define ELASTICITE 1.0
#define CAMERA_FOV 1.20
#define EXT_DIR float3(0.52,-0.60,0.61)
#define TRANSMISSION 0.88
#define IOR 1.24
#define FACETTES 0.76
#define CAUSTIQUE_GAIN 2.50
#define CAUSTIQUE_LARGEUR 0.67
#define REFLEXION_PAROI 0.52
#define FOG_STEPS 6
#define FOG_ANISOTROPIE 0.25
#define FOG_AMBIANCE 0.055
#define FOG_DEBUG 0
float glsl_mod(float a,float b){return a-b*floor(a/b);}
float2 glsl_mod(float2 a,float2 b){return a-b*floor(a/b);}
static const float PI=3.141592653589793;
static const float TAU=6.283185307179586;
float hash21(float2 p){return frac(sin(dot(p,float2(127.1,311.7)))*43758.5453123);}
float2 hash22(float2 p){return float2(hash21(p+float2(11.3,8.7)),hash21(p+float2(59.1,26.2)));}
float noise2(float2 p){
    float2 i=floor(p),f=frac(p);f=f*f*(3.0-2.0*f);
    return lerp(lerp(hash21(i),hash21(i+float2(1,0)),f.x),
               lerp(hash21(i+float2(0,1)),hash21(i+float2(1,1)),f.x),f.y);
}
float fbm(float2 p){float v=0.,w=0.5;for(int i=0;i<3;i++){
    v+=w*noise2(p);p=p*2.03+float2(13.7,9.2);w*=0.5;
}return v;}
float2x2 rot2(float a){float c=cos(a),s=sin(a);return float2x2(c,s,-s,c);}

float2 axeRepos(float z){return COURBURE*float2(
    2.35*sin(.112*z)+.78*sin(.32*z)+.24*cos(.66*z),
    1.65*cos(.105*z+.4)+.82*sin(.30*z)+.17*sin(.64*z));}
float phaseOnde(float z){return 1.38*z-VITESSE_ONDE*iTime;}
float2 axe(float z){float ph=phaseOnde(z);return axeRepos(z)+.17*float2(
    sin(.95*ph+.7*sin(.31*z)),cos(.83*ph+.5*cos(.27*z)));}
float2 axeDerive(float z){return (axe(z+.014)-axe(z-.014))/.028;}
float rayon(float z){float ph=phaseOnde(z),v=.5+.5*sin(ph);return 3.10
    +.22*sin(.18*z)+.10*cos(.39*z)+.05*sin(.71*z)-.28*v*v*v;}
float rayonDerive(float z){return (rayon(z+.014)-rayon(z-.014))/.028;}
float ondeParoi(float a,float z){float ph=phaseOnde(z);return ONDULATION*(
    .70*sin(4.*a+.22*z+.9*sin(ph))+.34*sin(8.*a-.31*z+.7*cos(ph))
    +.16*sin(13.*a+.18*z-1.2*sin(.7*ph)));}
float distanceTube(float3 p){float2 r=p.xy-axe(p.z);return length(r)-rayon(p.z)
    -ondeParoi(atan2(r.y,r.x),p.z);}
float rotationTube(float z){return .035*z+.17*sin(.125*z)+.08*sin(phaseOnde(z)*.6);}
float rotationDerive(float z){return .035+.17*.125*cos(.125*z)+.08*.6*1.38*cos(phaseOnde(z)*.6);}

float4 hexCell(float2 uv){
    float2 s=float2(1.,1.732050808),ia=floor(uv/s),ib=floor((uv-.5*s)/s);
    float2 a=uv-(ia+.5)*s,b=uv-(ib+1.)*s;
    return dot(a,a)<dot(b,b)?float4(a,2.*ia+1.):float4(b,2.*ib+2.);
}
float bordHex(float2 q){q=abs(q);return .5-max(q.x,.5*q.x+.866025404*q.y);}
float sortieHex(float2 q,float2 v){float outT=1e4;
    for(int j=0;j<6;j++){float a=float(j)*PI/3.;float2 n=float2(cos(a),sin(a));
        float d=dot(n,v);if(d>1e-6)outT=min(outT,(.5-dot(n,q))/d);}
    return max(outT,0.);
}
// Membrane stable : distribution morphante par cellule, teinte permanente.
void microVitrail(float2 q,float2 parent,float ph,float dist,
                  out float2 slope,out float trans,out float seam,out float3 tint){
    float strain=ELASTICITE*sin(ph+.035*parent.x);
    float2 elastic=mul(rot2(.17*strain),float2(q.x*(1.+.28*strain),q.y*(1.-.21*strain)));
    float2 warp=float2(
        fbm(q*3.+parent*.091+float2(.18*sin(ph),.13*cos(ph))),
        fbm(q*3.3-parent*.073+float2(.14*cos(ph),.17*sin(ph))))-.5;
    float2 x=MICRO_DENSITE*(elastic+.06*warp)+.14*float2(
        sin(5.*q.y+ph*.8),cos(5.*q.x-ph*.7));
    const float rh=.866025404;
    float2 n=floor(float2(x.x,x.y/rh));
    float d1=10.,d2=10.,v=.5;float2 nr=float2(.5,.5),offset=float2(0.,0.),pick=float2(1.,.5);
    for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){
        float2 label=n+float2(float(i),float(j));
        float2 h=hash22(label+parent*.173);
        float2 s=float2(label.x+.5*glsl_mod(label.y,2.),label.y*rh);
        s+=.44*(h-.5)+.085*sin(iTime*.38*float2(.63,.79)+TAU*h);
        float2 r=s-x;float d=dot(r,r);
        if(d<d1){d2=d1;d1=d;nr=h;offset=r;v=hash21(label+parent*.419);
            pick=float2(hash21(label+parent*.637+float2(12.34,45.67)),
                      hash21(label+parent*.813+float2(78.91,23.45)));}
        else if(d<d2)d2=d;
    }
    // Pas de derivee dans ce chemin : filtrage base sur la distance.
    float quality=1.-smoothstep(9.,23.,dist);
    slope=FACETTES*quality*(1.48*(nr-.5)-.21*offset);
    trans=.61+.39*v;
    seam=(1.-smoothstep(.035,.115,sqrt(d2)-sqrt(d1)))*quality;
    // Selection stable des 5 couleurs. Renormalisation automatique.
    // Meme identifiant pour la deformation, la projection, le fog.
    float total = max(
        PART_BRUN + PART_ROUGE + PART_ORANGE
        + PART_CYAN + PART_VIOLET, 0.00001
    );
    float choix = pick.x * total;
    float3 pigment;
    float opaMin;
    float opaMax;
    if(choix < PART_BRUN){
        pigment = RGB_BRUN;
        opaMin = BRUN_OPA_MIN;
        opaMax = BRUN_OPA_MAX;
    }else if(choix < PART_BRUN + PART_ROUGE){
        pigment = RGB_ROUGE;
        opaMin = ROUGE_OPA_MIN;
        opaMax = ROUGE_OPA_MAX;
    }else if(choix < PART_BRUN + PART_ROUGE + PART_ORANGE){
        pigment = RGB_ORANGE;
        opaMin = ORANGE_OPA_MIN;
        opaMax = ORANGE_OPA_MAX;
    }else if(choix < PART_BRUN + PART_ROUGE + PART_ORANGE + PART_CYAN){
        pigment = RGB_CYAN;
        opaMin = CYAN_OPA_MIN;
        opaMax = CYAN_OPA_MAX;
    }else{
        pigment = RGB_VIOLET;
        opaMin = VIOLET_OPA_MIN;
        opaMax = VIOLET_OPA_MAX;
    }
    float force = lerp(opaMin, opaMax, pick.y) * quality;
    tint = lerp(float3(1.0,1.0,1.0), clamp(pigment, float3(0.0,0.0,0.0), float3(1.0,1.0,1.0)),
               clamp(force, 0.0, 1.0));
}

float3 normaleTube(float3 p){
    float2 r=p.xy-axe(p.z);float a=atan2(r.y,r.x);float2 radial=normalize(r);
    float ph=phaseOnde(p.z);
    float dR=ONDULATION*(2.8*cos(4.*a+.22*p.z+.9*sin(ph))+
      2.72*cos(8.*a-.31*p.z+.7*cos(ph))+
      2.08*cos(13.*a+.18*p.z-1.2*sin(.7*ph)));
    float2 n2=normalize(radial-float2(-radial.y,radial.x)*dR/max(length(r),.1));
    return normalize(float3(n2,-dot(n2,axeDerive(p.z))-rayonDerive(p.z)));
}

// Fait entrer le rayon d'eclairage vers l'interieur et renvoie la lumiere
// susceptible d'atteindre un point recepteur x depuis une membrane source.
float3 contributionSource(float3 x,float3 src,float width){
    float2 rel=src.xy-axe(src.z);float a=atan2(rel.y,rel.x);
    float2 uv=float2((a+rotationTube(src.z))*CELLULES_TOUR/TAU,src.z*CELLULES_LONG);
    float4 h=hexCell(uv);float2 id=float2(glsl_mod(h.z,2.*CELLULES_TOUR),h.w);
    float2 slope;float tr,seam;float3 tint;
    microVitrail(h.xy,id,phaseOnde(src.z),length(src-x),slope,tr,seam,tint);
    float3 N=normaleTube(src);
    float2 rad=normalize(rel);
    float3 tangentA=float3(-rad.y,rad.x,0.);
    float3 tangentZ=normalize(float3(axeDerive(src.z),1.));
    float3 facetN=normalize(N+slope.x*tangentA+slope.y*tangentZ);
    float3 L=normalize(EXT_DIR);
    float incoming=max(dot(facetN,L),0.);
    // Direction entrante = -L ; normale = vers l'exterieur.
    float3 T=refract(-L,facetN,1./IOR);
    if(dot(T,T)<.0001)return float3(0.,0.,0.);
    float3 d=x-src;float projected=dot(d,T);
    if(projected<=0.)return float3(0.,0.,0.);
    float lateral=length(d-T*projected);
    float focal=exp(-.5*pow(lateral/max(width,.01),2.));
    float distanceLoss=1./(1.+.020*projected*projected);
    // transmission albedo fixe et joints : aucun eclairage de cellule fictif.
    return tint*tr*(1.-.24*seam)*incoming*focal*distanceLoss;
}

// Trace une droite depuis un point interieur vers la lumiere EXTERIEURE :
// elle trouve la fenetre source sur la paroi du tube.
float intersectionSource(float3 x,float3 L){
    float t=.05;
    for(int i=0;i<36;i++){
        float d=distanceTube(x+L*t);
        if(d>=0.)return t;
        t+=clamp(-d*.66,.06,1.3);
        if(t>17.)break;
    }
    return -1.;
}

// Integrateur simplifie de transport lumineux : l'entree se fait uniquement
// par la fenetre effectivement rencontree dans la direction de la source.
float3 lumiereTransmise(float3 x,bool multi,float largeur){
    float3 L=normalize(EXT_DIR);
    float t=intersectionSource(x,L);
    if(t<0.)return float3(0.,0.,0.);
    float3 s=x+L*t;
    float2 rel=s.xy-axe(s.z);float a=atan2(rel.y,rel.x);
    float2 tang=float2(-sin(a),cos(a));
    float r=rayon(s.z)+ondeParoi(a,s.z);
    float3 acc=contributionSource(x,s,largeur);
    if(multi){
        float za=s.z+.32,zb=s.z-.28;
        float2 ra=normalize(rel+.27*tang),rb=normalize(rel-.23*tang);
        float3 sa=float3(axe(za)+ra*(rayon(za)+ondeParoi(atan2(ra.y,ra.x),za)),za);
        float3 sb=float3(axe(zb)+rb*(rayon(zb)+ondeParoi(atan2(rb.y,rb.x),zb)),zb);
        acc+=.77*contributionSource(x,sa,largeur);
        acc+=.77*contributionSource(x,sb,largeur);
        acc/=2.54;
    }
    return EXT_PUISSANCE*TRANSMISSION*acc;
}

float3 surfaceVisible(float3 p,float3 rd,float t){
    float2 rel=p.xy-axe(p.z);float a=atan2(rel.y,rel.x);
    float2 uv=float2((a+rotationTube(p.z))*CELLULES_TOUR/TAU,p.z*CELLULES_LONG);
    float4 h=hexCell(uv);float2 id=float2(glsl_mod(h.z,2.*CELLULES_TOUR),h.w);
    float3 N=normaleTube(p);float2 radial=normalize(rel);
    float edge=bordHex(h.xy);
    float2 vrel=rd.xy-axeDerive(p.z)*rd.z;
    float da=(rel.x*vrel.y-rel.y*vrel.x)/max(dot(rel,rel),.1);
    float2 duv=float2((da+rotationDerive(p.z)*rd.z)*CELLULES_TOUR/TAU,
                  rd.z*CELLULES_LONG);
    float tFond=PROFONDEUR*(.82+.30*hash21(id+float2(31.4,7.2)))
              /max(dot(rd,N),.018);
    float tFlanc=sortieHex(h.xy,duv);
    float side=smoothstep(0.,.016+.002*t,tFond-tFlanc);
    float depth=clamp(tFlanc/max(tFond,.001),0.,1.);
    float cadre=1.-smoothstep(.005,.022,edge);
    float2 q=h.xy+duv*tFond;
    float2 slope;float tr,seam;float3 tint;
    microVitrail(q,id,phaseOnde(p.z),t,slope,tr,seam,tint);
    float3 tangA=float3(-radial.y,radial.x,0.);
    float3 tangZ=normalize(float3(axeDerive(p.z),1.));
    float3 face=normalize(N+slope.x*tangA+slope.y*tangZ);
    float incidence=max(dot(face,normalize(EXT_DIR)),0.);
    // Partie visible de la membrane : verre transmissif avec un ciel large.
    // Reste lisible sur la face ombragee, sans lampes locales.
    float base=(.39+CIEL_DIFFUS+.56*EXT_PUISSANCE*incidence);
    float3 membrane=tint*tr*(1.-.24*seam)*base;
    membrane*=1.-.17*(1.-smoothstep(.017,.23,bordHex(q)));
    // Les facettes ne deviennent pas toutes blanches en meme temps.
    membrane+=.045*pow(max(dot(reflect(-normalize(EXT_DIR),face),-rd),0.),24.);
    float wallBase=.32+.08*depth;
    float3 flanc=float3(wallBase,wallBase,wallBase);
    // Illumination de la paroi opposee : renvoie vraiment une fenetre source.
    float3 caustic=lumiereTransmise(p-N*.045,true,CAUSTIQUE_LARGEUR)*CAUSTIQUE_GAIN;
    flanc+=caustic*REFLEXION_PAROI;
    float3 c=lerp(membrane,flanc,side);
    // Un peu de projection visible aussi sur la matiere de membrane.
    c+=.09*caustic*(1.-side);
    c=lerp(c,float3(.32+.05*tr,.32+.05*tr,.32+.05*tr),cadre);
    return c;
}


struct VsOut { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };
VsOut VSMain(uint id : SV_VertexID) {
    VsOut o;
    float2 p = float2((id << 1) & 2, id & 2);
    o.uv = p;
    o.position=float4(p*float2(2,-2)+float2(-1,1),0,1);
    return o;
}
float4 PSMain(VsOut input) : SV_Target {
    // Per-eye headset world rays, instead of the original fixed Shadertoy camera.
    float2 xy = input.uv;
    float tx = lerp(EyeTangents.x,EyeTangents.y,xy.x);
    float ty = lerp(EyeTangents.w,EyeTangents.z,xy.y);
    float3 ro = EyeTime.xyz;
    float3 rd = normalize(EyeForward.xyz + EyeRight.xyz*tx + EyeUp.xyz*ty);
    float2 uv = float2(tx,ty);
    float t=0.,last=0.;bool hit=false;
    float3 col=float3(.045,.065,.082);
    if(FrameInfo.w > .5){
    [loop] for(int i=0;i<144;i++){
        float d=distanceTube(ro+rd*t);
        if(d>=-.0015){hit=true;break;}
        last=t;t+=clamp(-d*.55,.015,1.35);
        if(t>80.)break;
    }
    col=float3(.065,.076,.088);
    if(hit){
        float lo=last,hi=t;
        [unroll] for(int j=0;j<8;j++){
            float mid=.5*(lo+hi);
            if(distanceTube(ro+rd*mid)>=0.)hi=mid;else lo=mid;
        }
        t=.5*(lo+hi);
        col=surfaceVisible(ro+rd*t,rd,t);
    }
    if(FOG_DENSITE>0. && hit){
        float3 volume=float3(0.,0.,0.);
        float ds=t/float(FOG_STEPS),transmittance=1.0;
        float3 lightDir=normalize(-EXT_DIR);
        float viewAlignment=dot(lightDir,-rd);
        float phase=1.0+FOG_ANISOTROPIE*viewAlignment;
        [loop] for(int i=0;i<FOG_STEPS;i++){
            float s=(float(i)+.5)*ds;
            float3 x=ro+rd*s;
            float3 beam=lumiereTransmise(x,false,FOG_BEAM_WIDTH);
            float3 inscatter=float3(FOG_AMBIANCE*CIEL_DIFFUS,FOG_AMBIANCE*CIEL_DIFFUS,FOG_AMBIANCE*CIEL_DIFFUS)
              +FOG_RAYONS*max(phase,.15)*pow(max(beam,float3(0.,0.,0.)),float3(FOG_CONTRASTE,FOG_CONTRASTE,FOG_CONTRASTE));
            float segmentAlpha=1.-exp(-FOG_DENSITE*ds);
            volume+=transmittance*segmentAlpha*inscatter;
            transmittance*=1.-segmentAlpha;
        }
        col=col*lerp(1.0,transmittance,.55)+volume;
    }
    col*=1.-.035*smoothstep(.2,1.,length(uv));
    col=col/(1.+.32*col);
    col=pow(clamp(col,0.,1.),float3(.88,.88,.88));
    }
    // Spatial panel: world-anchored plane, not HUD, not head-locked.
    if(FrameInfo.z>.5){
       float3 pr=normalize(PanelRight.xyz),pu=normalize(PanelUp.xyz);
       float3 n=normalize(cross(pr,pu));
       float den=dot(rd,n);
       if(abs(den)>1e-5){
         float at=dot(PanelPosition.xyz-ro,n)/den;
         if(at>.03){
           float3 v=ro+rd*at-PanelPosition.xyz;
           float2 u=float2(dot(v,pr)/PanelPosition.w+.5,.5-dot(v,pu)/PanelRight.w);
           if(all(u>=float2(0.,0.))&&all(u<=float2(1.,1.))){
              float4 pix=PanelTex.SampleLevel(PanelSampler,u,0);
              col=lerp(col,pix.rgb,pix.a);
           }
         }
       }
    }
    // Hardware sRGB formats apply an extra gamma transform; compensate for
    // the original Shadertoy display transfer before writing the target.

    // Controller-right aiming line in world space (no head-locked HUD).
    // It is visible only while the interaction panel is open.
    if(FrameInfo.z>.5 && AimOrigin.w>.5){
        float3 handRay=normalize(AimDirection.xyz);
        float3 fromEye=AimOrigin.xyz-ro;
        float b=dot(rd,handRay);
        float u=dot(rd,fromEye);
        float v=dot(handRay,fromEye);
        float denom=1.0-b*b;
        if(denom>0.0002){
            float alongEye=(u-b*v)/denom;
            float alongHand=b*alongEye-v;
            if(alongEye>0.02 && alongHand>0.04 && alongHand<2.5){
                float3 between=(ro+alongEye*rd)-(AimOrigin.xyz+alongHand*handRay);
                float beam=exp(-dot(between,between)/(0.005*0.005));
                col=lerp(col,float3(0.11,0.76,0.89),0.42*beam);
            }
        }
        // Reticle is a true point on the fixed panel, seen from both eyes.
        if(AimPanel.z>.5){
            float3 pr=normalize(PanelRight.xyz),pu=normalize(PanelUp.xyz);
            float3 n=normalize(cross(pr,pu));float den=dot(rd,n);
            if(abs(den)>0.00001){
                float tAim=dot(PanelPosition.xyz-ro,n)/den;
                if(tAim>0.03){
                    float3 p=ro+rd*tAim-PanelPosition.xyz;
                    float2 panelUv=float2(dot(p,pr)/PanelPosition.w+0.5,0.5-dot(p,pu)/PanelRight.w);
                    float2 dp=(panelUv-AimPanel.xy)*float2(1024.,768.);
                    float radius=length(dp);
                    float ring=smoothstep(10.,12.0,radius)*(1.-smoothstep(15.,17.,radius));
                    float reticleCore=1.-smoothstep(0.7,3.,radius);
                    col=lerp(col,float3(0.39,1.,0.89),saturate(0.93*ring+0.9*reticleCore));
                }
            }
        }
    }
    if(EyeRight.w > .5)col=pow(saturate(col),float3(2.2,2.2,2.2));
    return float4(col,1);
}

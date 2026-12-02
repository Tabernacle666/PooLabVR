// V18.2 - Couleurs organiques sur base V18.1 acceptee.
// Un fragment conserve son identite, sa teinte et sa transmission.
// Le tube, sa peristalsie, les caustiques et le fog sont inchanges.
// Shadertoy / Image ; aucun canal externe ; camera fixe.

// ============================================================
// A PERSONNALISER - pourcentage, couleur RGB, force du pigment
// ============================================================
// La somme des 5 pourcentages vaut 100 par defaut.
// Si tu la modifies imparfaitement, le shader renormalise
// automatiquement les 5 valeurs pour conserver 100 %.
// OPACITE = force du filtre colore (0 = incolore, 1 = teinte RGB).
// L'eclairage continue de traverser chaque fragment et de bouger.

// MARRON - chair du cordon, relativement opaque
#define PART_BRUN           67.0
#define RGB_BRUN            vec3(0.56, 0.28, 0.19)
#define BRUN_OPA_MIN        0.64
#define BRUN_OPA_MAX        0.94

// ROUGE ECARLATE - plus transparent, sans emission artificielle
#define PART_ROUGE          6.0
#define RGB_ROUGE           vec3(0.96, 0.11, 0.085)
#define ROUGE_OPA_MIN       0.31
#define ROUGE_OPA_MAX       0.61

// ORANGE - transition marron / rouge
#define PART_ORANGE         9.0
#define RGB_ORANGE          vec3(1.00, 0.44, 0.12)
#define ORANGE_OPA_MIN      0.47
#define ORANGE_OPA_MAX      0.76

// CYAN - distribution d'opacite conservee de V18.1
#define PART_CYAN           4.0
#define RGB_CYAN            vec3(0.0, 1.0, 1.0)
#define CYAN_OPA_MIN        0.35
#define CYAN_OPA_MAX        0.80

// VIOLET - plus clair, toujours peu opaque
#define PART_VIOLET         14.0
#define RGB_VIOLET          vec3(0.77, 0.42, 1.0)
#define VIOLET_OPA_MIN      0.10
#define VIOLET_OPA_MAX      0.35

// ============================================================
// AJUSTEMENTS VISUELS : variables utiles sans refaire le tube
// Valeurs directement reprises de la V18.1 acceptee.
// ============================================================
#define EXT_PUISSANCE       1.55
#define CIEL_DIFFUS         0.40
#define FOG_DENSITE         0.052
#define FOG_RAYONS          3.8
#define FOG_BEAM_WIDTH      0.75
#define FOG_CONTRASTE       2.0
#define FOG_DEBUG           0

// ============================================================
// BASE ACCEPTEE V18.1 : parametres a ne pas modifier
// ============================================================
#define CELLULES_TOUR       22.0
#define CELLULES_LONG       1.82
#define PROFONDEUR          0.080
#define COURBURE            1.42
#define ONDULATION          0.18
#define VITESSE_ONDE        1.35
#define MICRO_DENSITE       9.2
#define ELASTICITE          1.00
#define CAMERA_FOV          1.20
#define EXT_DIR             vec3(0.52,-0.60,0.61)
#define TRANSMISSION        0.88
#define IOR                 1.24
#define FACETTES            0.76
#define CAUSTIQUE_GAIN      2.50
#define CAUSTIQUE_LARGEUR   0.67
#define REFLEXION_PAROI     0.52
#define FOG_STEPS           6
#define FOG_ANISOTROPIE     0.25
#define FOG_AMBIANCE        0.055

const float PI=3.141592653589793;
const float TAU=6.283185307179586;
float hash21(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453123);}
vec2 hash22(vec2 p){return vec2(hash21(p+vec2(11.3,8.7)),hash21(p+vec2(59.1,26.2)));}
float noise2(vec2 p){
    vec2 i=floor(p),f=fract(p);f=f*f*(3.0-2.0*f);
    return mix(mix(hash21(i),hash21(i+vec2(1,0)),f.x),
               mix(hash21(i+vec2(0,1)),hash21(i+vec2(1,1)),f.x),f.y);
}
float fbm(vec2 p){float v=0.,w=0.5;for(int i=0;i<3;i++){
    v+=w*noise2(p);p=p*2.03+vec2(13.7,9.2);w*=0.5;
}return v;}
mat2 rot2(float a){float c=cos(a),s=sin(a);return mat2(c,-s,s,c);}

vec2 axeRepos(float z){return COURBURE*vec2(
    2.35*sin(.112*z)+.78*sin(.32*z)+.24*cos(.66*z),
    1.65*cos(.105*z+.4)+.82*sin(.30*z)+.17*sin(.64*z));}
float phaseOnde(float z){return 1.38*z-VITESSE_ONDE*iTime;}
vec2 axe(float z){float ph=phaseOnde(z);return axeRepos(z)+.17*vec2(
    sin(.95*ph+.7*sin(.31*z)),cos(.83*ph+.5*cos(.27*z)));}
vec2 axeDerive(float z){return (axe(z+.014)-axe(z-.014))/.028;}
float rayon(float z){float ph=phaseOnde(z),v=.5+.5*sin(ph);return 3.10
    +.22*sin(.18*z)+.10*cos(.39*z)+.05*sin(.71*z)-.28*v*v*v;}
float rayonDerive(float z){return (rayon(z+.014)-rayon(z-.014))/.028;}
float ondeParoi(float a,float z){float ph=phaseOnde(z);return ONDULATION*(
    .70*sin(4.*a+.22*z+.9*sin(ph))+.34*sin(8.*a-.31*z+.7*cos(ph))
    +.16*sin(13.*a+.18*z-1.2*sin(.7*ph)));}
float distanceTube(vec3 p){vec2 r=p.xy-axe(p.z);return length(r)-rayon(p.z)
    -ondeParoi(atan(r.y,r.x),p.z);}
float rotationTube(float z){return .035*z+.17*sin(.125*z)+.08*sin(phaseOnde(z)*.6);}
float rotationDerive(float z){return .035+.17*.125*cos(.125*z)+.08*.6*1.38*cos(phaseOnde(z)*.6);}

vec4 hexCell(vec2 uv){
    vec2 s=vec2(1.,1.732050808),ia=floor(uv/s),ib=floor((uv-.5*s)/s);
    vec2 a=uv-(ia+.5)*s,b=uv-(ib+1.)*s;
    return dot(a,a)<dot(b,b)?vec4(a,2.*ia+1.):vec4(b,2.*ib+2.);
}
float bordHex(vec2 q){q=abs(q);return .5-max(q.x,.5*q.x+.866025404*q.y);}
float sortieHex(vec2 q,vec2 v){float outT=1e4;
    for(int j=0;j<6;j++){float a=float(j)*PI/3.;vec2 n=vec2(cos(a),sin(a));
        float d=dot(n,v);if(d>1e-6)outT=min(outT,(.5-dot(n,q))/d);}
    return max(outT,0.);
}
// Membrane stable : distribution morphante par cellule, teinte permanente.
void microVitrail(vec2 q,vec2 parent,float ph,float dist,
                  out vec2 slope,out float trans,out float seam,out vec3 tint){
    float strain=ELASTICITE*sin(ph+.035*parent.x);
    vec2 elastic=rot2(.17*strain)*vec2(q.x*(1.+.28*strain),q.y*(1.-.21*strain));
    vec2 warp=vec2(
        fbm(q*3.+parent*.091+vec2(.18*sin(ph),.13*cos(ph))),
        fbm(q*3.3-parent*.073+vec2(.14*cos(ph),.17*sin(ph))))-.5;
    vec2 x=MICRO_DENSITE*(elastic+.06*warp)+.14*vec2(
        sin(5.*q.y+ph*.8),cos(5.*q.x-ph*.7));
    const float rh=.866025404;
    vec2 n=floor(vec2(x.x,x.y/rh));
    float d1=10.,d2=10.,v=.5;vec2 nr=vec2(.5),offset=vec2(0.),pick=vec2(1.,.5);
    for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){
        vec2 label=n+vec2(float(i),float(j));
        vec2 h=hash22(label+parent*.173);
        vec2 s=vec2(label.x+.5*mod(label.y,2.),label.y*rh);
        s+=.44*(h-.5)+.085*sin(iTime*.38*vec2(.63,.79)+TAU*h);
        vec2 r=s-x;float d=dot(r,r);
        if(d<d1){d2=d1;d1=d;nr=h;offset=r;v=hash21(label+parent*.419);
            pick=vec2(hash21(label+parent*.637+vec2(12.34,45.67)),
                      hash21(label+parent*.813+vec2(78.91,23.45)));}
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
    vec3 pigment;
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
    float force = mix(opaMin, opaMax, pick.y) * quality;
    tint = mix(vec3(1.0), clamp(pigment, vec3(0.0), vec3(1.0)),
               clamp(force, 0.0, 1.0));
}

vec3 normaleTube(vec3 p){
    vec2 r=p.xy-axe(p.z);float a=atan(r.y,r.x);vec2 radial=normalize(r);
    float ph=phaseOnde(p.z);
    float dR=ONDULATION*(2.8*cos(4.*a+.22*p.z+.9*sin(ph))+
      2.72*cos(8.*a-.31*p.z+.7*cos(ph))+
      2.08*cos(13.*a+.18*p.z-1.2*sin(.7*ph)));
    vec2 n2=normalize(radial-vec2(-radial.y,radial.x)*dR/max(length(r),.1));
    return normalize(vec3(n2,-dot(n2,axeDerive(p.z))-rayonDerive(p.z)));
}

// Fait entrer le rayon d'eclairage vers l'interieur et renvoie la lumiere
// susceptible d'atteindre un point recepteur x depuis une membrane source.
vec3 contributionSource(vec3 x,vec3 src,float width){
    vec2 rel=src.xy-axe(src.z);float a=atan(rel.y,rel.x);
    vec2 uv=vec2((a+rotationTube(src.z))*CELLULES_TOUR/TAU,src.z*CELLULES_LONG);
    vec4 h=hexCell(uv);vec2 id=vec2(mod(h.z,2.*CELLULES_TOUR),h.w);
    vec2 slope;float tr,seam;vec3 tint;
    microVitrail(h.xy,id,phaseOnde(src.z),length(src-x),slope,tr,seam,tint);
    vec3 N=normaleTube(src);
    vec2 rad=normalize(rel);
    vec3 tangentA=vec3(-rad.y,rad.x,0.);
    vec3 tangentZ=normalize(vec3(axeDerive(src.z),1.));
    vec3 facetN=normalize(N+slope.x*tangentA+slope.y*tangentZ);
    vec3 L=normalize(EXT_DIR);
    float incoming=max(dot(facetN,L),0.);
    // Direction entrante = -L ; normale = vers l'exterieur.
    vec3 T=refract(-L,facetN,1./IOR);
    if(dot(T,T)<.0001)return vec3(0.);
    vec3 d=x-src;float projected=dot(d,T);
    if(projected<=0.)return vec3(0.);
    float lateral=length(d-T*projected);
    float focal=exp(-.5*pow(lateral/max(width,.01),2.));
    float distanceLoss=1./(1.+.020*projected*projected);
    // transmission albedo fixe et joints : aucun eclairage de cellule fictif.
    return tint*tr*(1.-.24*seam)*incoming*focal*distanceLoss;
}

// Trace une droite depuis un point interieur vers la lumiere EXTERIEURE :
// elle trouve la fenetre source sur la paroi du tube.
float intersectionSource(vec3 x,vec3 L){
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
vec3 lumiereTransmise(vec3 x,bool multi,float largeur){
    vec3 L=normalize(EXT_DIR);
    float t=intersectionSource(x,L);
    if(t<0.)return vec3(0.);
    vec3 s=x+L*t;
    vec2 rel=s.xy-axe(s.z);float a=atan(rel.y,rel.x);
    vec2 tang=vec2(-sin(a),cos(a));
    float r=rayon(s.z)+ondeParoi(a,s.z);
    vec3 acc=contributionSource(x,s,largeur);
    if(multi){
        float za=s.z+.32,zb=s.z-.28;
        vec2 ra=normalize(rel+.27*tang),rb=normalize(rel-.23*tang);
        vec3 sa=vec3(axe(za)+ra*(rayon(za)+ondeParoi(atan(ra.y,ra.x),za)),za);
        vec3 sb=vec3(axe(zb)+rb*(rayon(zb)+ondeParoi(atan(rb.y,rb.x),zb)),zb);
        acc+=.77*contributionSource(x,sa,largeur);
        acc+=.77*contributionSource(x,sb,largeur);
        acc/=2.54;
    }
    return EXT_PUISSANCE*TRANSMISSION*acc;
}

vec3 surfaceVisible(vec3 p,vec3 rd,float t){
    vec2 rel=p.xy-axe(p.z);float a=atan(rel.y,rel.x);
    vec2 uv=vec2((a+rotationTube(p.z))*CELLULES_TOUR/TAU,p.z*CELLULES_LONG);
    vec4 h=hexCell(uv);vec2 id=vec2(mod(h.z,2.*CELLULES_TOUR),h.w);
    vec3 N=normaleTube(p);vec2 radial=normalize(rel);
    float edge=bordHex(h.xy);
    vec2 vrel=rd.xy-axeDerive(p.z)*rd.z;
    float da=(rel.x*vrel.y-rel.y*vrel.x)/max(dot(rel,rel),.1);
    vec2 duv=vec2((da+rotationDerive(p.z)*rd.z)*CELLULES_TOUR/TAU,
                  rd.z*CELLULES_LONG);
    float tFond=PROFONDEUR*(.82+.30*hash21(id+vec2(31.4,7.2)))
              /max(dot(rd,N),.018);
    float tFlanc=sortieHex(h.xy,duv);
    float side=smoothstep(0.,.016+.002*t,tFond-tFlanc);
    float depth=clamp(tFlanc/max(tFond,.001),0.,1.);
    float cadre=1.-smoothstep(.005,.022,edge);
    vec2 q=h.xy+duv*tFond;
    vec2 slope;float tr,seam;vec3 tint;
    microVitrail(q,id,phaseOnde(p.z),t,slope,tr,seam,tint);
    vec3 tangA=vec3(-radial.y,radial.x,0.);
    vec3 tangZ=normalize(vec3(axeDerive(p.z),1.));
    vec3 face=normalize(N+slope.x*tangA+slope.y*tangZ);
    float incidence=max(dot(face,normalize(EXT_DIR)),0.);
    // Partie visible de la membrane : verre transmissif avec un ciel large.
    // Reste lisible sur la face ombragee, sans lampes locales.
    float base=(.39+CIEL_DIFFUS+.56*EXT_PUISSANCE*incidence);
    vec3 membrane=tint*tr*(1.-.24*seam)*base;
    membrane*=1.-.17*(1.-smoothstep(.017,.23,bordHex(q)));
    // Les facettes ne deviennent pas toutes blanches en meme temps.
    membrane+=.045*pow(max(dot(reflect(-normalize(EXT_DIR),face),-rd),0.),24.);
    float wallBase=.32+.08*depth;
    vec3 flanc=vec3(wallBase);
    // Illumination de la paroi opposee : renvoie vraiment une fenetre source.
    vec3 caustic=lumiereTransmise(p-N*.045,true,CAUSTIQUE_LARGEUR)*CAUSTIQUE_GAIN;
    flanc+=caustic*REFLEXION_PAROI;
    vec3 c=mix(membrane,flanc,side);
    // Un peu de projection visible aussi sur la matiere de membrane.
    c+=.09*caustic*(1.-side);
    c=mix(c,vec3(.32+.05*tr),cadre);
    return c;
}

void mainImage(out vec4 fragColor,in vec2 fragCoord){
    vec2 uv=(fragCoord-.5*iResolution.xy)/iResolution.y;
    // Camera fixe : elle ne suit pas les deformants du tube.
    float zCam=0.;vec3 ro=vec3(axeRepos(zCam),zCam);
    vec3 fw=normalize(vec3(axeRepos(zCam+3.)-axeRepos(zCam),3.));
    vec3 rt=normalize(cross(vec3(0.,1.,0.),fw));
    vec3 up=normalize(cross(fw,rt));
    if(iMouse.z>0.){
        vec2 m=iMouse.xy/iResolution.xy-.5;
        fw=normalize(fw+2.*m.x*rt+1.5*m.y*up);
        rt=normalize(cross(vec3(0.,1.,0.),fw));up=normalize(cross(fw,rt));
    }
    vec3 rd=normalize(CAMERA_FOV*fw+uv.x*rt+uv.y*up);
    float t=0.,last=0.;bool hit=false;
    for(int i=0;i<144;i++){
        float d=distanceTube(ro+rd*t);
        if(d>=-.0015){hit=true;break;}
        last=t;t+=clamp(-d*.55,.015,1.35);
        if(t>80.)break;
    }
    vec3 col=vec3(.36);
    if(hit){
        float lo=last,hi=t;
        for(int j=0;j<8;j++){
            float mid=.5*(lo+hi);
            if(distanceTube(ro+rd*mid)>=0.)hi=mid;else lo=mid;
        }
        t=.5*(lo+hi);
        col=surfaceVisible(ro+rd*t,rd,t);
    }
    // Brouillard volumetrique : lumiere incidente + accumulation dans l'air.
    // Une largeur de faisceau specifique evite la disparition du signal
    // sous l'effet de la refraction, sans inventer de lampes mobiles.
    if(FOG_DENSITE>0. && hit){
        vec3 volume=vec3(0.);
        float ds=t/float(FOG_STEPS);
        float transmittance=1.0;
        vec3 lightDir=normalize(-EXT_DIR);
        float viewAlignment=dot(lightDir,-rd);
        float phase=1.0+FOG_ANISOTROPIE*viewAlignment;
        // Fog sensible a l'eclairage transmis mais non uniformement blanc.
        for(int i=0;i<FOG_STEPS;i++){
            float s=(float(i)+.5)*ds;
            vec3 x=ro+rd*s;
            vec3 beam=lumiereTransmise(x,false,FOG_BEAM_WIDTH);
            vec3 inscatter=vec3(FOG_AMBIANCE*CIEL_DIFFUS)
                           +FOG_RAYONS*max(phase,0.15)*pow(max(beam,vec3(0.0)),vec3(FOG_CONTRASTE));
            // Integration analytique de l'opacite d'un segment.
            float segmentAlpha=1.0-exp(-FOG_DENSITE*ds);
            volume+=transmittance*segmentAlpha*inscatter;
            transmittance*=1.0-segmentAlpha;
        }
#if FOG_DEBUG == 1
        col=volume*3.0;
#else
        // Applique moins d'extinction que de scattering pour conserver
        // les vitraux lisibles en premiere iteration.
        col=col*mix(1.0,transmittance,0.55)+volume;
#endif
    }
    col*=1.-.035*smoothstep(.2,1.,length(uv));
    // Controle doux de l'exposition sans ecraser les alvéoles.
    col=col/(1.+.32*col);
    col=pow(clamp(col,0.,1.),vec3(.88));
    fragColor=vec4(col,1.);
}
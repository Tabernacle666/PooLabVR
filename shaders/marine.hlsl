// Native OpenXR projection, reversed depth. Keep this wave in sync with Dive::surface.
cbuffer Camera : register(b0) {
    row_major float4x4 vp;
    float3 eye; float clockS;
    float3 beam; float lamp;
    float2 invSize; float plunged; float emerged;
};
struct VSIn {float3 pos:POSITION; float3 normal:NORMAL; float3 tint:COLOR; float skin:TEXCOORD0;};
struct Vary {
    float4 clip:SV_Position;
    float3 p:TEXCOORD0;
    float3 n:TEXCOORD1;
    float3 c:COLOR;
    nointerpolation float skin:TEXCOORD2;
};
Vary MarineVS(VSIn v) {
    Vary o;
    o.p=v.pos;
    o.clip=mul(float4(o.p,1),vp);
    o.n=v.normal;o.c=v.tint;o.skin=v.skin;
    return o;
}
float hash2(float2 x){
    float3 p=frac(x.xyx*.1031);
    p+=dot(p,p.yzx+33.33);
    return frac((p.x+p.y)*p.z);
}
float wave(float2 x){
    return .095*sin(x.y*1.6+x.x*.55+clockS*1.7)+.055*sin(x.x*2.3-clockS*2.1);
}
float3 lens(float3 rgb,float2 uv,float age,bool under){
    float f=1-saturate(age/(under?1.05:2.35));
    if(f<=0)return rgb;
    uv*=under?18:8;
    uv.y+=under?age*12:-age*2;
    float seed=hash2(floor(uv));
    float2 q=frac(uv)-.32-.34*float2(seed,frac(31*seed));
    float d=length(q*float2(1,under?1:.73));
    float r=.048+.175*seed;
    float edge=saturate(1-abs(d-r)*46);
    float shine=saturate(1-length(q+float2(.31,.54)*r)*30);
    return rgb*(1-.25*edge*f)+float3(.72,.87,1)*f*(.37*edge+.52*shine)*step(.29,seed);
}
float4 MarinePS(Vary i):SV_Target {
    float3 p=i.p;
    float d=max(length(p-eye),.001);
    float3 ray=(p-eye)/d;
    float e=eye.y-wave(eye.xz),h=p.y-wave(p.xz);
    bool under=e<0;
    bool crosses=under!=(h<0);
    float u=0;
    if(crosses){
        u=saturate(e/(e-h));
        // Refine the crossing on the local wave, including grazing angles.
        [unroll]for(int j=0;j<2;j++){
            float w=wave(lerp(eye.xz,p.xz,u));
            if(abs(ray.y)>.0001)u=saturate((w-eye.y)/(ray.y*d));
        }
    }
    float water=d*(under?1-u:u);
    float depth=max(0,-eye.y);
    float sunlit=exp(-.026*depth);
    float3 fog=lerp(float3(.0012,.003,.009),float3(.014,.30,.365),sunlit);
    float3 sun=normalize(float3(-.42,.66,.50));
    float3 sky=lerp(float3(.81,.89,.89),float3(.055,.32,.70),saturate(ray.y*1.46));
    sky+=pow(saturate(dot(ray,sun)),380)*float3(3,2.6,1.8);
    float3 n=dot(i.n,ray)>0?-i.n:i.n;
    float3 albedo=i.c;
    float grain=hash2(floor(p.xz*310+p.y*71));
    if(i.skin==1){
        float ripple=sin(39*p.z+1.2*sin(p.x*4.7+p.z*3));
        albedo*=.78+.32*grain+.11*ripple;
        n=normalize(n+float3(.055*(grain-.5),0,.13*ripple));
    }
    if(i.skin==4)albedo=lerp(albedo,float3(.42,.104,.034),.59*step(.81,hash2(floor((p.xy+p.z)*19))));
    float caustic=0;
    if(h<0&&p.y>-38){
        float2 a=p.xz*4.6+p.y*.6;
        float v=sin(a.x+sin(a.y+clockS))+cos(a.y*1.4+sin(a.x-clockS*.8));
        caustic=pow(saturate(1-abs(v)*.9),7)*1.7*exp(.10*p.y);
    }
    float light=lamp*smoothstep(.58,.97,dot(ray,beam))*4/(1+d*d*.22);
    float3 rgb=albedo*(.022+exp(min(0,p.y*.038))*(.35+.58*saturate(dot(n,sun))+caustic)
        +light*(.36+.64*saturate(dot(n,-ray))));
    if(i.skin==4)rgb+=.44*pow(saturate(dot(reflect(ray,n),sun)),24)*sunlit;
    if(i.skin==2)rgb+=albedo*1.31;
    if(i.skin==3)rgb=sky;
    if(i.skin==6)rgb=lerp(fog,rgb,.45);
    float3 trans=exp(-float3(.30,.112,.079)*water);
    rgb=lerp(fog,rgb,trans);
    if(crosses){
        float2 hit=lerp(eye.xz,p.xz,u);
        float3 normal=normalize(float3(-.052*cos(hit.y*1.6+hit.x*.55+clockS*1.7)
            -.126*cos(hit.x*2.3-clockS*2.1),1,-.152*cos(hit.y*1.6+hit.x*.55+clockS*1.7)));
        float fresnel=pow(1-saturate(abs(dot(ray,normal))),4);
        float3 reflected=under?fog:sky;
        if(under)fresnel=max(fresnel,1-smoothstep(.62,.69,abs(dot(ray,normal))));
        rgb=lerp(rgb,reflected,(.055+.92*fresnel)*(under?exp(-.08*water):1));
        rgb+=sunlit*pow(saturate(dot(reflect(ray,normal),sun)),130)*.99;
    }
    if(!under)rgb=lerp(rgb,sky,saturate((d-water-14)/70)*.64);
    return float4(lens(rgb,i.clip.xy*invSize,under?plunged:emerged,under),1);
}

#version 450
layout(location=0) in vec4 pigment;
layout(location=1) in vec3 world;
layout(location=2) in vec3 surface;
layout(location=3) in vec3 toEye;
layout(location=4) flat in uint tint;
layout(location=0) out vec4 pixel;
layout(std430,binding=0) readonly buffer Display { vec4 row[16]; uint pixels[]; } board;
float sq(float x){return x*x;}
void main(){
    vec3 n=surface*inversesqrt(max(1e-9,dot(surface,surface)));
    vec3 v=normalize(toEye);
    if(dot(n,v)<0.) n=-n;
    vec3 light=normalize(vec3(-1.,.72,-.31));
    float time=board.row[1].w, eclipse=board.row[4].w;
    bool mine=board.row[11].x>0., interior=board.row[11].w==3.;
    int mat=int(pigment.a+.5);
    vec3 base=pigment.rgb;
    float rim=pow(1.-clamp(dot(n,v),0.,1.),3.);
    float alpha=1.;
    vec3 glow=vec3(0);
    vec3 cyan=vec3(.02,.84,1.), orange=vec3(1.,.18,.035);
    if(mat==11 || mat==7){
        float flow=sin(.021*world.x+.24*sin(world.z*.41))+cos(.033*world.z);
        float ridges=sin(world.y*1.8+flow*3.+world.x*.12);
        base=mix(vec3(.074,.045,.054),vec3(.34,.17,.1),.5+.24*flow);
        if(mat==11){
            base=mix(base,vec3(.047,.225,.20),smoothstep(-.25,1.3,flow));
            base=mix(base,vec3(.45,.39,.58),smoothstep(32.,65.,world.y));
            float water=board.row[3].w-world.y;
            base=mix(base,vec3(.018,.125,.24),smoothstep(-.08,.25,water));
            glow+=cyan*.32*exp(-abs(water)*2.8);
        }
        base*=.84+.16*ridges;
        glow+=vec3(.22,.065,.015)*exp(-42.*abs(ridges));
    }
    if(tint==1u || tint==2u || tint==3u || tint==11u){
        vec3 team=tint==1u?cyan:tint==3u?vec3(1.,.57,.06):orange;
        base=mix(base,team,.56);
        glow+=team*(.12+rim*.36);
    }
    if(tint==4u) base*=.35;
    if(tint>=5u && tint<=10u){
        base=tint==6u?orange:cyan;
        alpha=.10+.48*rim;
        if(tint==7u) alpha=.025+.43*rim+.13*pow(max(0.,cos(world.y*4.-time*5.)),11.);
        if(tint==8u){base=vec3(.34);alpha=.17;}
        glow+=base*.42;
    }else if(mat==9) alpha=.4+.44*rim;
    if(mat==4||mat==5||mat==10) glow+=base*(.68+.23*sin(time*3.+world.y));
    vec3 ambient=mix(vec3(.09,.07,.12),vec3(.38,.48,.63),.5+.5*n.y);
    vec3 key=vec3(1.45,1.05,.74)*(1.-.78*eclipse);
    if(mine){
        light=normalize(vec3(6.-world.x,10.-world.y,5.-10.*fract(world.z*.095)));
        key=mix(orange,cyan,.5+.5*sin(world.z*.124))*1.55;
        ambient*=.65;
    }
    if(interior){
        vec3 d=world-board.row[10].xyz;
        ambient=vec3(.15,.23,.33)+orange*(1.+sq(sin(length(d)*2.-time*4.)))/(1.+.16*dot(d,d));
        key=vec3(1.1,.86,.65);
    }
    float diffuse=max(0.,dot(n,light));
    float spec=pow(max(0.,dot(n,normalize(light+v))),mat==1?64.:32.);
    vec3 rgb=base*(ambient+key*diffuse)+glow+key*spec*(mat==11?.04:.32);
    if(!interior&&!mine) rgb=mix(rgb,vec3(.105,.19,.29),1.-exp(-length(toEye)*.0013));
    pixel=vec4(rgb,alpha);
}

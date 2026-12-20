#version 450
layout(location=0) in vec4 pigment;
layout(location=1) in vec3 world;
layout(location=2) in vec3 surface;
layout(location=3) in vec3 toEye;
layout(location=4) flat in uint tint;
layout(location=0) out vec4 pixel;
layout(std430,binding=0) readonly buffer Display { vec4 row[20]; uint pixels[]; } board;
float sq(float x){return x*x;}
float opacityAt(ivec2 p,int side){
    uint i=uint(p.y*side+p.x);
    uint offset=uint(board.row[18].x)*uint(board.row[18].y);
    return float((board.pixels[offset+(i>>2u)]>>((i&3u)*8u))&255u)/255.;
}
float shade(vec2 xz){
    vec4 map=board.row[19];
    vec2 p=(xz-map.xy)*map.z-.5;
    float edge=min(min(p.x,p.y),map.w-1.-max(p.x,p.y));
    if(edge<=0.) return 0.;
    int s=int(map.w);
    ivec2 i=ivec2(p);
    vec2 f=fract(p);
    return smoothstep(0.,8.,edge)*mix(
        mix(opacityAt(i,s),opacityAt(i+ivec2(1,0),s),f.x),
        mix(opacityAt(i+ivec2(0,1),s),opacityAt(i+ivec2(1,1),s),f.x),f.y);
}
void main(){
    vec3 n=surface*inversesqrt(max(1e-9,dot(surface,surface)));
    vec3 v=normalize(toEye);
    if(dot(n,v)<0.) n=-n;
    vec3 light=normalize(vec3(-1.,.72,-.31));
    float time=board.row[1].w, eclipse=board.row[4].w;
    bool mine=board.row[11].x>0., interior=board.row[11].w==3.;
    int mat=int(pigment.a+.5);
    vec4 opts=board.row[16];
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
            if(opts.z>0. && water>-.24 && !mine && !interior){
                vec2 p=world.xz;
                vec2 slope=sin(p*.85+p.yx*.36+vec2(time,-time*.72));
                if(opts.z>=2.) slope+=.46*cos(p.yx*3.3+p*.65+time*1.8);
                float wet=smoothstep(-.12,.22,water);
                n=normalize(mix(n,normalize(vec3(.12*slope.x,1.,.12*slope.y)),wet*.82));
                glow+=wet*vec3(.03,.14,.19)*(.6+.4*dot(n,v))*(1.-.6*eclipse);
                if(opts.z>=3.) glow+=vec3(.38,.62,.67)*exp(-14.*abs(water+.12*slope.x))*(.5+.5*slope.y);
                if(opts.z>=4. && water>0.){
                    float band=abs(sin(p.x*4.+1.4*slope.x)+cos(p.y*4.+1.6*slope.y));
                    glow+=vec3(.16,.62,.54)*exp(-10.*band-.38*water)*(1.-eclipse);
                }
            }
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
    if(mat==9 || tint==9u) alpha=clamp(alpha*(opts.w/6.),.02,1.);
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
    if(mat==11 && opts.x>0. && board.row[19].w>0.){
        float s=shade(world.xz);
        key*=1.-s;
        ambient*=1.-.55*s;
    }
    if(opts.y>0. && (mat==1 || mat==2 || mat==3 || mat==6 || mat==9)){
        vec3 r=reflect(-v,n);
        vec3 sky=mix(vec3(.075,.05,.04),vec3(.23,.56,.88),smoothstep(-.18,.58,r.y));
        if(opts.y>=2.) sky+=key*pow(max(dot(r,light),0.),96.)*1.6;
        if(opts.y>=3.) sky+=vec3(.69,.46,.28)*exp(-16.*abs(r.y));
        if(opts.y>=4. && r.y>0.){
            vec2 p=r.xz/(r.y+.18)*3.;
            float clouds=smoothstep(.35,1.7,sin(p.x+.03*time+sin(p.y))+cos(p.y*.84));
            sky=mix(sky,vec3(.93,.81,.71),clouds*smoothstep(0.,.25,r.y));
        }
        if(mine || interior) sky*=vec3(.21,.37,.45);
        glow+=sky*(.12+.46*rim)*(1.-.62*eclipse);
    }
    float diffuse=max(0.,dot(n,light));
    float spec=pow(max(0.,dot(n,normalize(light+v))),mat==1?64.:32.);
    vec3 rgb=base*(ambient+key*diffuse)+glow+key*spec*(mat==11?.04:.32);
    if(!interior&&!mine) rgb=mix(rgb,vec3(.105,.19,.29),1.-exp(-length(toEye)*.0013));
    pixel=vec4(rgb,alpha);
}

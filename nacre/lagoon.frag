#version 450
layout(location=0) in vec3 ray;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 world;
layout(location=3) flat in vec4 paint;
layout(location=0) out vec4 pixel;
layout(std430,binding=0) readonly buffer Display {vec4 row[20];uint pixels[];} board;
layout(binding=1) uniform sampler2D atlas;
vec3 deep,body,bright,fire;
vec3 sky(vec3 r){
    float a=atan(r.x,-r.z);
    float x=(sqrt(1.+8.5663706*abs(a))-1.)*.233471*sign(a);
    float y=asin(clamp(r.y,-1.,1.));
    vec4 c=textureLod(atlas,vec2(.5+.5*x,clamp(.15+.375*y,.001,.749)),0.);
    c*=4.*c;
    return deep*c.x+body*c.y+bright*c.z+fire*c.w;
}
void main(){
    deep=vec3(.004,.012,.037);body=vec3(.008,.156,.208);bright=vec3(.15,1.,.82);fire=vec3(1.,.45,.165);
    int pal=int(board.row[6].w);
    if(pal==1){deep=vec3(.027,.006,.022);body=vec3(.36,.065,.037);bright=vec3(1.,.68,.22);fire=vec3(1.,.83,.56);}
    if(pal==2){deep=vec3(.013,.004,.043);body=vec3(.16,.04,.34);bright=vec3(.16,.85,1.);fire=vec3(1.,.23,.47);}
    vec3 v=normalize(ray),n=normalize(normal),r=reflect(v,n);
    vec3 sun=normalize(vec3(-.235,.045,-1.));
    vec3 c;
    if(paint.x< -1.5)c=sky(v);
    else if(paint.x>=0.){
        float diff=max(0.,dot(n,normalize(vec3(-.62,.74,.37))));
        float gloss=1.-paint.a;
        c=paint.rgb*(vec3(.32,.39,.49)+diff*vec3(1.18,.89,.65)+max(n.y,0.)*.33);
        c+=sky(r)*(.04+.36*gloss*gloss)+fire*pow(max(dot(r,sun),0.),85.);
    }else{
        int style=int(board.row[10].z);
        c=body*.46;
        if(style==1)c*=.18+2.48*max(0.,dot(n,normalize(vec3(-.73,.29,-.46))));
        if(style>=2){
            vec3 reflected=sky(r)*board.row[5].z;
            c=reflected;
            if(style==3){
                vec3 bent=refract(v,n,1./1.335);
                float dist=(.68+world.y)/max(.15,-bent.y);
                vec2 bed=world.xz+board.row[10].xy+dist*bent.xz*board.row[5].w;
                vec2 coord=fract(bed/vec2(32,8));
                vec3 f=textureLod(atlas,vec2(coord.x,.7503+.2494*coord.y),0.).rgb;
                float range=1.-smoothstep(5.,20.,length(ray));
                vec3 inside=deep+body*.11+bright*(.22*f.x*f.x*f.x);
                inside+=(bright*.44*f.y+fire*1.36*f.z)*board.row[6].x*range;
                float fresnel=.15+.85*pow(1.-clamp(dot(-v,n),0.,1.),5.);
                c=mix(mix(inside,body*.62,1.-exp(-.32*dist)),reflected,fresnel);
            }
            c+=fire*pow(max(dot(r,sun),0.),370.)*board.row[5].z;
        }
        vec2 local=vec2(dot(world.xz,board.row[9].yz),dot(world.xz,board.row[9].zy*vec2(-1,1)));
        c*=.28+.72*smoothstep(.25,1.2,length(local*vec2(1.6,.93)));
        c+=(bright*max(world.w,0.)*39.+fire*max(-world.w-.026,0.)*23.)*board.row[6].y;
        c=mix(c,body*.52,smoothstep(23.,160.,length(ray)));
    }
    pixel=vec4(c/(.86+c*.62),1.);
}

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
vec3 mineral(vec2 p){
    return textureLod(atlas,vec2(fract(p.x),.7504+.2492*fract(p.y)),0.).rgb;
}
vec3 planetColor(vec3 radial,vec3 n,vec3 v,float height){
    vec3 e=board.row[13].xyz,s=board.row[14].xyz;
    mat3 basis=mat3(e,cross(s,e),s);
    vec3 q=basis*radial;
    vec3 sun=normalize(vec3(-.71,.43,-.56));
    float light=max(0.,dot(basis*n,sun));
    float rim=1.-min(1.,abs(dot(v,radial)));
    // Triplanar coordinates avoid collapsing longitudes into streaks at the poles.
    vec3 w=q*q;w*=w;w/=w.x+w.y+w.z;
    vec3 flow=q*.76+vec3(.002*board.row[5].x,.018*sin(q.x*11.+q.z*7.),.027*cos(q.x*12.+q.y*4.));
    vec3 storm=w.x*mineral(flow.zy*vec2(.68,2.4))+w.y*mineral(flow.xz*vec2(.68,2.4))
              +w.z*mineral(flow.xy*vec2(.68,2.4));
    vec3 ore=w.x*mineral(q.zy*vec2(1.3,4.8))+w.y*mineral(q.xz*vec2(1.3,4.8))
            +w.z*mineral(q.xy*vec2(1.3,4.8));
    float slope=1.-clamp(dot(radial,n),0.,1.);
    float coast=smoothstep(-.4,.5,height);
    vec3 mountains=mix(body*.56+bright*.19,fire*.78,smoothstep(.003,.071,slope));
    mountains*=.55+ore.x;
    vec3 ocean=mix(deep,body,.17+.38*storm.x)+bright*.13*smoothstep(-.8,-.13,height);
    vec3 c=mix(ocean,mountains,coast);
    c+=bright*exp(-abs(height)*11.)*.19;
    c+=bright*ore.y*.1*coast;
    c=mix(c,vec3(.79,.98,1.),.63*smoothstep(.53,.81,storm.x+.07*ore.x));
    c*=.105+1.27*light;
    c+=fire*pow(max(0.,dot(reflect(basis*v,q),sun)),90.)*(1.-coast)*.95;
    c+=bright*(.08+.92*light)*pow(rim,3.);
    return c;
}
void main(){
    deep=vec3(.004,.012,.037);body=vec3(.008,.156,.208);bright=vec3(.15,1.,.82);fire=vec3(1.,.45,.165);
    int pal=int(board.row[6].w);
    if(pal==1){deep=vec3(.027,.006,.022);body=vec3(.36,.065,.037);bright=vec3(1.,.68,.22);fire=vec3(1.,.83,.56);}
    if(pal==2){deep=vec3(.013,.004,.043);body=vec3(.16,.04,.34);bright=vec3(.16,.85,1.);fire=vec3(1.,.23,.47);}
    vec3 v=normalize(ray),n=normalize(normal),r=reflect(v,n);
    vec3 sun=normalize(vec3(-.235,.045,-1.));
    vec3 c;
    float altitude=board.row[19].z;
    float space=smoothstep(18.,340.,altitude);
    float distance=length(ray);
    if(paint.x< -1.5){
        c=sky(v);
        vec3 cell=floor(v*570.);
        float star=fract(sin(dot(cell,vec3(32.1,17.4,111.7)))*819.17);
        vec3 night=deep*.17+bright*smoothstep(.9993,1.,star);
        vec3 origin=board.row[3].xyz+vec3(0,1024.,0);
        float gap=max(0.,length(cross(origin,v))-1024.);
        if(dot(origin,v)<0.)night+=bright*.25*exp(-gap*.042);
        c=mix(c,night,space);
    }else if(paint.a<0.&&paint.x>0.){
        float rim=pow(1.-abs(dot(n,v)),2.);
        float light=.32+.68*abs(dot(n,normalize(vec3(-.5,.83,-.25))));
        float pigment=sin(world.w*1.7+world.x*.77+world.z*.62);
        if(paint.x<1.5)c=mix(deep,body,.34+.25*pigment)*light+bright*.19*rim;
        else if(paint.x<3.5){
            vec3 hue=paint.x<2.5?mix(body,bright,.42+.32*pigment):mix(vec3(.48,.045,.25),fire,.49+.27*pigment);
            c=hue*(.33+.94*light)+bright*.24*rim+fire*.13*pow(max(r.y,0.),15.);
        }else if(paint.x<4.5)c=bright*(1.0+.38*pigment);
        else if(paint.x<5.5)c=fire*2.5+bright*.2;
        else if(paint.x<6.5){
            float tip=clamp(world.w*2.3,0.,1.);
            c=mix(deep,body*.83+bright*.14,tip)*light+bright*.29*tip*tip;
        }else c=(paint.x<7.5?bright:fire)*1.65;
        c=mix(c,body*.56,smoothstep(15.,108.,distance)*.86);
    }else if(paint.x>=0.){
        float diff=max(0.,dot(n,normalize(vec3(-.62,.74,.37))));
        float gloss=1.-paint.a;
        vec3 env=sky(r);
        c=paint.rgb*(vec3(.32,.39,.49)+diff*vec3(1.18,.89,.65)+max(n.y,0.)*.33);
        c+=env*(.04+.36*gloss*gloss)+fire*pow(max(dot(r,sun),0.),85.);
        float grazing=1.-abs(dot(n,v));
        float iridescence=.5+.5*sin(11.*grazing+world.w*8.);
        float shell=smoothstep(.06,.34,paint.r-max(paint.g,paint.b));
        float metal=smoothstep(.055,.39,max(paint.b,paint.g));
        vec3 fluid=mix(body*.16+deep,bright,iridescence*.31+grazing*.36);
        vec3 carmine=mix(vec3(.83,.014,.105),fire,.21+.16*iridescence);
        vec3 alien=mix(fluid*(.14+.68*metal),carmine,shell)*(.58+.73*diff);
        alien+=env*(.09+.42*metal+.24*shell+grazing*.35)*board.row[5].z;
        alien+=mix(bright,fire,shell)*pow(grazing,3.)*.78;
        alien+=bright*pow(.5+.5*cos(117.*world.w+12.*grazing),12.)*(.18+.33*shell);
        c=mix(c,alien,board.row[16].x);
    }else{
        float height=length(normal)-2.;
        vec3 face=normalize(cross(dFdx(world.xyz),dFdy(world.xyz)));
        if(dot(face,n)<0.)face=-face;
        vec3 radial=n;
        n=normalize(mix(face,radial,.047));
        r=reflect(v,n);
        if(space<1.){
        int style=int(board.row[10].z);
        c=body*.46;
        if(style==1)c*=.18+2.48*max(0.,dot(n,normalize(vec3(-.73,.29,-.46))));
        if(style>=2&&height<.036){
            vec3 reflected=sky(r)*board.row[5].z;
            c=reflected;
            if(style==3){
                vec3 bent=refract(v,n,1./1.335);
                float dist=(.68+max(0.,-height))/max(.15,-bent.y);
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
        float shore=1.-smoothstep(.015,.17,abs(height));
        c+=bright*.41*shore;
        if(height>-.014){
        vec2 uv=fract((world.xz+board.row[10].xy)/vec2(16,8));
        vec3 geode=textureLod(atlas,vec2(uv.x,.7503+.2494*uv.y),0.).rgb;
        float light=.25+.75*max(0.,dot(n,normalize(vec3(-.4,.67,-.58))));
        vec3 land=mix(mix(deep,body,.34),body*.55+bright*.14,geode.x)*light;
        land+=fire*.15*geode.z+bright*.09*geode.y;
        land+=sky(r)*(.11+.24*pow(1.-abs(dot(n,v)),3.))*board.row[5].z;
        land=mix(land,fire*.76+bright*.34,shore);
        c=mix(c,land,smoothstep(-.014,.036,height));
        }
        vec2 local=vec2(dot(world.xz,board.row[9].yz),dot(world.xz,board.row[9].zy*vec2(-1,1)));
        c*=.28+.72*smoothstep(.25,1.2,length(local*vec2(1.6,.93)));
        c+=(bright*max(world.w,0.)*39.+fire*max(-world.w-.026,0.)*23.)*board.row[6].y;
        c=mix(c,body*.52,smoothstep(25.,176.,distance)*.8*(1.-space));
        }else c=vec3(0);
        if(space>0.)c=mix(c,planetColor(radial,n,v,height),space);
    }
    pixel=vec4(c/(.86+c*.62),1.);
}

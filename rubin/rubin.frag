#version 450
layout(location=0) in vec3 ray;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) flat in vec2 id;
layout(location=0) out vec4 pixel;
layout(std430,binding=0) readonly buffer Display { vec4 row[20]; } board;
float stripe(float d,float w){return 1.-smoothstep(w,w+max(.012,fwidth(d)),abs(d));}
void main(){
    vec3 a=board.row[4].xyz,b=board.row[5].xyz;
    float t=board.row[4].w,sky=board.row[5].w;
    vec3 v=normalize(ray);
    vec3 ink=vec3(.007,.003,.024);
    if(id.x==0.){
        vec3 d=v;
        float band=exp(-5.*abs(d.y+.045));
        vec3 color=ink+band*(a*.08+b*.035);
        if(sky>.5){
            vec2 p=d.xy+vec2(.55*d.z,.18)+.34*board.row[6].xz;
            float wave=sin(5.*p.x+2.*sin(4.*p.y+t*.45)+t*.22);
            float k=sin(8.*p.y+wave*1.8+t*.32);
            float f=.5+.5*k;
            color+=mix(a,b,.5+.5*wave)*(.028+.23*f*f+.16*pow(f,18.));
            if(sky>1.5){
                vec2 z=vec2(d.x,d.y-.21)+.28*board.row[6].xz;
                float h=atan(z.y,z.x+1e-6);
                float r=length(z)+.12*sin(h*6.+t*.4);
                for(int i=1;i<=4;i++){
                    float curl=sin(r*(12.+float(i)*4.)+.9*sin(h*8.-t*.6)+t*.5+float(i));
                    color+=mix(a,b,.5+.5*cos(h*6.+r*7.))*(.04+.19*pow(max(0.,curl),14.));
                }
            }
        }
        float sun=length(d-vec3(.29,.255,-.922));
        color+=mix(a,vec3(1.,.73,.5),.55)*(.18*exp(-sun*6.)+.8*stripe(sun-.145,.003));
        // A sparse rotating field of sugar stars, attenuated behind the track.
        vec2 st=(d.xy+.25*board.row[6].xz)*53.;
        float seed=fract(sin(dot(floor(st),vec2(137.5,43.7)))*234.78);
        color+=smoothstep(.915,1.,seed)*(.53+.2*sin(t*2.+seed*51.))*
               (1.-smoothstep(.015,.115,length(fract(st)-.5)));
        pixel=vec4(color,1);return;
    }
    float type=id.x;
    vec3 dye=mix(a,b,clamp(id.y,0.,1.));
    float depth=length(ray);
    if(type>=8.){
        vec3 n=normalize(normal);
        vec3 r=reflect(v,n);
        float fresnel=pow(1.-min(1.,abs(dot(n,v))),3.);
        float ribbon=exp(-28.*abs(r.y-.38+.21*r.x));
        float trim=exp(-52.*abs(r.x+.24*sin(r.z*6.+t)));
        vec3 coat=mix(dye*.46,vec3(.92,.82,.72),.25+.22*r.z);
        if(type==9.)coat=vec3(.008,.016,.054)+b*.11;
        if(type==10.)coat=vec3(.046,.034,.067);
        vec3 light=coat*(.22+.88*max(n.y,-.22*n.y))+.24*fresnel*b;
        light+=ribbon*vec3(.92,.91,1.)+trim*(.28+.25*b);
        light+=.27*a*pow(max(0.,-r.y),4.);
        pixel=vec4(light,1.);
    }else if(type<=2.){
        vec3 n=normalize(normal);
        float rim=pow(max(0.,1.-abs(dot(n,v))),3.);
        vec3 r=reflect(v,n);
        float spec=pow(max(0.,1.-abs(r.y-.42)),14.);
        vec3 c=mix(dye,dye.bgr,.26+.25*r.x)*(.17+.62*abs(n.y));
        if(type==2.)c=ink+b*.095;
        pixel=vec4(c+rim*b*.35+spec*vec3(1.,.93,1.)*.9,1.);
    }else if(type<=4.){
        float pulse=.8+.2*sin(t*5.);
        if(type==4.)dye=mix(vec3(.03,.31,1.),vec3(.53,1.,1.),id.y);
        pixel=vec4(mix(dye,vec3(1),type==3.?.30:.24)*pulse,type==3.?1.:.83);
    }else if(type==5.){
        float x=uv.x,s=uv.y;
        float edge=abs(x)/16.;
        float grain=sin(x*1.13+sin(s*.23+t*.53)+t*.34);
        float gleam=pow(max(0.,grain),16.);
        vec3 c=mix(a,b,.5+.46*sin(.007*s+.13*x+t*.23))*(.28+.18*edge+.12*grain);
        c+=gleam*.18+pow(edge,12.)*.24;
        float dash=1.-smoothstep(5.,6.,abs(mod(s,24.)-12.));
        c+=vec3(.64,.84,1.)*(stripe(abs(x)-5.35,.055)*dash+stripe(abs(x)-14.8,.115));
        c+=.08*stripe(mod(s,12.)-6.,.1);
        float alpha=.59+.2*edge;
        if(abs(x-id.y)<4.6){
            float chevron=1.-smoothstep(1.4,1.75,abs(mod(s+abs(x-id.y)*.85,10.)-5.));
            c=mix(vec3(1.,.29,.018),vec3(1.,1.,.55),chevron);
            alpha=.98;
        }
        if(mod(s,12000.)<4.){
            c=mix(ink,vec3(.65,.9,1.),mod(floor(s*.5)+floor(x*.5),2.));alpha=.78;
        }
        // Refractive edge bands, embedded beads, and the shadow of the hull.
        float rail=abs(x)-13.;
        float bead=length(vec2(rail,mod(s,8.)-4.));
        c+=mix(a,b,step(0.,x))*(.54*stripe(bead-.37,.09)+.36*stripe(rail,.04));
        c+=.16*pow(max(0.,sin(x*3.2+sin(s*.46-t))),10.)*smoothstep(9.,15.,abs(x));
        vec2 under=vec2(x-board.row[8].y,s-board.row[8].z);
        float shadow=exp(-dot(under*vec2(.53,.31),under*vec2(.53,.31)));
        float wash=length(vec2(abs(under.x)-.97,(under.y+3.3)*.4));
        c=c*(1.-.82*shadow)+b*exp(-wash*2.)*(.22+.6*min(1.,board.row[6].w*4.));
        pixel=vec4(c,max(alpha,.93*shadow));
    }else if(type==6.){
        float f=.5+.5*sin(uv.x+sin(.28*uv.y+t)+t+id.y*8.);
        pixel=vec4(mix(a,b,f)*f,.28);
    }else{
        pixel=vec4(mix(dye,vec3(1.,.14,.005),board.row[8].x*2.5)*(.55+.45*sin(.65*uv.y)),.85);
    }
    pixel.rgb=mix(pixel.rgb,ink,smoothstep(750.,1510.,depth));
}

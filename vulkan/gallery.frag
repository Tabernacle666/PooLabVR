#version 450
layout(location=0) in vec3 local;
layout(location=1) in vec3 norm;
layout(location=2) in vec3 eye;
layout(location=3) flat in vec4 paint;
layout(location=4) flat in float seed;
layout(location=0) out vec4 pixel;
layout(std430,binding=0) readonly buffer Display { vec4 row[20]; uint pixels[]; } board;
const vec3 brass=vec3(1.,.51,.12);
float stripe(float x,float w){return 1.-smoothstep(w,w+max(.0003,fwidth(x)),abs(x));}
float hash(vec2 p){vec3 q=fract(vec3(p.xyx)*.1031);q+=dot(q,q.yzx+33.33);return fract((q.x+q.y)*q.z);}
vec3 hall(vec3 d,float time,int room){
    vec3 accent=room==1?vec3(.06,.7,.52):room==2?vec3(.3,.16,.78):room==3?vec3(.85,.17,.03):
                room==4?vec3(.9,.07,.12):room==5?vec3(.72,.25,.06):room==6?vec3(.22,.09,.79):
                room==7?vec3(.02,.56,.33):room==8?vec3(.77,.18,.04):room==9?vec3(.66,.09,.61):vec3(.06,.38,.65);
    float a=atan(d.x,-d.z), y=d.y;
    vec2 uv=vec2(a,asin(clamp(y,-1.,1.)));
    vec3 sky=vec3(.003,.008,.025)+accent*(.04+.17*exp(-abs(y)*4.));
    vec2 stars=uv*55.;
    vec2 f=fract(stars)-.5;
    float s=hash(floor(stars));
    sky+=vec3(.85,.81,.67)*smoothstep(.84,1.,s)*exp(-130.*dot(f,f))*(.72+.28*sin(time+s*62.));
    float bay=abs(fract(a*2.54648+.5)-.5);
    float arch=length(vec2(bay*1.9,max(0.,y-.17)*2.));
    sky+=brass*(stripe(arch-.87,.005)+.55*stripe(arch-.81,.003))*.48;
    sky+=accent*.18*exp(-abs(arch-.835)*20.);
    float radius=length(vec2(d.x,d.y));
    float az=atan(y,d.x);
    sky+=brass*(.55*stripe(radius-.355,.002)+.34*stripe(radius-.337,.001));
    sky+=brass*.53*stripe(radius-.383,.011)*smoothstep(.96,1.,cos(az*72.));
    sky+=accent*.25*exp(-abs(radius-.355)*9.);
    if(y<-.14){
        vec2 p=d.xz/(-y);
        float r=length(p);
        float tile=abs(fract(r*1.8)-.5);
        float line=abs(fract(a*7.6394)-.5);
        sky=mix(sky,vec3(.006,.012,.025)+.04*accent+brass*.17*(stripe(tile,.008)+stripe(line,.006))+
             accent*.24*exp(-13.*abs(r-3.8)),smoothstep(.14,.26,-y));
    }
    return sky;
}
void main(){
    int room=int(board.row[0].x),role=int(paint.a);
    float t=board.row[0].y;
    vec3 v=normalize(eye);
    vec3 col=paint.rgb;
    float alpha=1.;
    if(role==0)col=hall(v,t,room);
    if(role==3)alpha=.965;
    if(role==1){
        vec3 n=normalize(norm);
        if(dot(n,v)<0.)n=-n;
        float rim=pow(1.-clamp(dot(n,v),0.,1.),3.);
        vec3 l=normalize(vec3(-.67,.91,.55));
        float shine=pow(max(0.,dot(n,normalize(l+v))),37.);
        vec3 r=reflect(-v,n);
        col*=vec3(.13,.15,.24)+max(0.,dot(n,l))*vec3(1.28,1.12,.83);
        col+=brass*shine+vec3(.13,.63,.86)*rim+.28*vec3(.98,.6,.36)*pow(1.-abs(r.y),16.);
        if(room==0 && paint.b>.4){
            float motif=sin(atan(local.z,local.x)*16.+.13*sin(58.*local.y));
            float line=abs(local.y-.084*motif);
            col=mix(col,vec3(.025,.11,.24),1.-smoothstep(.071,.081,line));
            col+=brass*stripe(line-.085,.006);
        }
        if(room==1)col+=paint.rgb*(.4+.39*cos(28.*local.y+cos(t)+seed*16.));
        if(room==2){
            float veins=.5+.5*sin(24.*atan(local.x,local.z)+t+12.*local.y);
            float wave=sin(32.*local.y+t*2.+veins);
            col+=paint.rgb*(.23+veins*.38)+vec3(.81,.14,.47)*(.25+.23*wave);
            alpha=.105+.35*rim+.10*veins;
        }
        if(room==3)col+=brass*(.5+.5*sin(t*3.14+seed*26.))*smoothstep(.0,.4,local.y);
    }
    if(role==11){
        float x=abs(local.x)-2.1;
        col=mix(vec3(.005,.036,.023),vec3(.05,.27,.17),.5+.5*cos(33.*x));
        col+=brass*(.32*stripe(x-.12,.008)+.81*stripe(x-.024,.012));
        col+=vec3(.24,.61,.39)*exp(-18.*abs(x-.3-.12*cos(local.y*5.+t)));
    }
    if(role==12){
        vec2 p=local.xy;
        float y=abs(p.y);
        float body=min(length((p-vec2(-.41,0.))*vec2(.83,1.1)),length((p-vec2(.41,0.))*vec2(.98,1.3)));
        float legs=abs(cos(p.x*6.1+2.*y+.48*sin(t*22.+seed*6.)));
        if(body>.38 && !(abs(p.x)<.69 && y<.82 && legs<.28) && length(p)>.26)discard;
        col=mix(vec3(.04,.006,.003),vec3(1.,.43,.065),seed)*(.5+1.35*exp(-4.*body));
    }
    if(role==14){
        vec3 n=normalize(norm);
        col=paint.rgb*(.45+max(0.,dot(n,normalize(vec3(-.5,.91,.77)))));
        col+=brass*(pow(abs(n.z),17.)+.8*pow(1.-abs(dot(n,v)),3.));
    }
    if(role==13){
        vec2 p=local.xy;float r=length(p),a=atan(p.y,p.x);
        if(r>1.)discard;
        float petals=cos(12.*a+t*.38);
        float flare=.5+.5*sin(2.31*t+seed*20.+r*9.);
        vec3 gem=mix(vec3(.016,.63,.86),vec3(.84,.012,.19),.5+.5*cos(a*6.+r*4.+t*.23));
        float trim=stripe(r-.91,.024)+stripe(r-.43-.28*petals,.014)+stripe(r-.69+.16*petals,.012);
        col=gem*(.24+.64*flare)*(.4+.6*abs(petals))+brass*(trim+exp(-14.*abs(r-.94)));
        col+=vec3(1.,.92,.61)*exp(-r*7.)*3.;
    }
    if(role==5){
        vec2 p=local.xy;
        float radius=length(p);
        if(radius>1.)discard;
        float a=atan(p.y,p.x);
        float fire=0.;
        vec2 z=p;
        int count=clamp(int(board.row[0].z),1,704);
        for(int i=0;i<count;i++){
            float k=float(i);
            z=.71*sin(z.yx*2.3+t*.23+k*.135)+.64*p;
            fire+=sin(6.*z.x+3.*z.y+k*.37)/(.88+k*.105);
        }
        float edge=.654+.028*sin(a*9.+t)+.012*fire;
        float corona=exp(-12.*abs(radius-edge));
        col=vec3(1.,.21,.022)*corona*2.4+vec3(1.,.68,.18)*exp(-65.*abs(radius-edge));
        col+=vec3(.75,.065,.018)*(.52+.48*cos(18.*radius+fire*1.24))*(1.-smoothstep(.3,.76,radius));
        col+=vec3(.21,.04,.49)*(.5+.5*sin(a*12.+fire*1.1))*corona;
        alpha=1.-smoothstep(.8,1.,radius);
    }
    pixel=vec4(col*board.row[3].x,alpha);
}

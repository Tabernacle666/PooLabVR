#version 450
layout(location=0) in vec2 uv;
layout(location=1) flat in vec3 frame;
layout(location=0) out vec4 pixel;
const vec3 gold=vec3(1.,.53,.11);
float hash(vec2 p){ vec3 q=fract(p.xyx*.1031);q+=dot(q,q.yzx+31.32);return fract((q.x+q.y)*q.z); }
float shine(float x,float s){return exp(-abs(x)*s);}
vec3 manuscript(vec2 p){
    vec2 cell=floor(p*4.);
    float seed=hash(cell);
    vec2 v=fract(4.*p)*2.-1.;
    float edge=max(abs(v.x),abs(v.y));
    vec3 col=mix(vec3(.14,.013,.025),vec3(.007,.091,.21),seed);
    float r=length(v),a=atan(v.y,v.x);
    float petals=cos(a*8.+seed*6.);
    col+=gold*(shine(edge-.91,85.)+shine(edge-.87,180.)+shine(r-.63,100.));
    col+=vec3(.56,.82,.65)*shine(r-.37-.22*petals,65.);
    col+=gold*.85*shine(r-.27+.17*petals,78.);
    col+=vec3(.13,.68,.87)*shine(r-.15,90.);
    col+=gold*.4*step(.93,cos(a*36.))*shine(r-.73,24.);
    col+=vec3(.09,.06,.03)*hash(floor(p*2048.));
    return col;
}
// A camera orbiting a polished orrery in a vaulted hall. Each atlas tile gets
// its own angle. The reflecting spheres see the alcoves and the star lanterns.
vec3 environment(vec3 d,float t){
    float a=atan(d.z,d.x);
    float arch=length(vec2(fract(a*1.91+.5)-.5,max(d.y-.12,0.)*1.25));
    vec3 c=mix(vec3(.017,.045,.12),vec3(.31,.018,.16),.5+.5*sin(a*3.+t));
    c+=gold*(shine(arch-.43,63.)+shine(arch-.387,120.));
    c+=vec3(.12,.5,.84)*shine(d.y+.23,13.);
    c+=gold*pow(max(0.,dot(d,normalize(vec3(.6,.8,.42)))),34.);
    return c;
}
vec3 orrery(float offset){
    float t=frame.x*.71,phi=frame.y*2.39996+t*.41+offset;
    vec3 forward=normalize(vec3(cos(phi),.28*sin(phi*3.),sin(phi)));
    vec3 right=normalize(cross(forward,vec3(0,1,0)));
    vec2 p=uv*2.-1.;
    vec3 ro=-3.1*forward;
    vec3 d=normalize(forward+.68*(-right*p.x+cross(right,forward)*p.y));
    vec3 col=environment(d,t);
    float nearest=100.;
    for(int j=0;j<13;j++){
        float a=float(j)*.523599+t;
        vec3 center=j==0?vec3(0.):1.28*vec3(sin(a),.5*sin(2.*a+t),cos(a));
        float r=j==0?.79:.16;
        vec3 q=ro-center;
        float b=dot(q,d),h=b*b-dot(q,q)+r*r;
        if(h<0.)continue;
        float z=-b-sqrt(h);
        if(z>=nearest)continue;
        nearest=z;
        vec3 n=normalize(q+d*z);
        vec3 env=environment(reflect(d,n),t);
        col=env*(j==0?vec3(.72,1.,1.):gold)+gold*pow(1.-clamp(-dot(d,n),0.,1.),2.);
        col+=.7*gold*shine(n.y+.36*sin(n.x*4.+t),58.);
    }
    return col;
}
void main(){
    if(frame.z>.5){pixel=vec4(manuscript(uv),1.);return;}
    int n=clamp(int(-frame.z),1,5);
    vec3 integrated=vec3(0.);
    for(int j=0;j<n;j++)integrated+=orrery((float(j)-.5*float(n-1))*.044);
    pixel=vec4(integrated/float(n),1.);
}

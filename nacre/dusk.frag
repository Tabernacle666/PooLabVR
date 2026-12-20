#version 450
// Bake the Nacre sky once in a four-colour basis so palette edits are instant.
layout(location=0) in vec2 uv;
layout(location=0) out vec4 pixel;
const vec4 deep=vec4(1,0,0,0),body=vec4(0,1,0,0),bright=vec4(0,0,1,0),fire=vec4(0,0,0,1);
float hash(vec2 x){vec3 q=fract(x.xyx*vec3(.1031,.11369,.13787));q+=dot(q,q.yzx+19.19);return fract((q.x+q.y)*q.z);}
float noise(vec2 p){vec2 a=floor(p),b=fract(p);b=b*b*(3.-2.*b);
return mix(mix(hash(a),hash(a+vec2(1,0)),b.x),mix(hash(a+vec2(0,1)),hash(a+1.),b.x),b.y);}
float fb(vec2 p){float v=0.,a=.52;for(int i=0;i<5;i++){v+=a*noise(p);p=mat2(1.69,1.22,-1.22,1.69)*p+2.8;a*=.49;}return v;}
float ribbon(float x,float w){return exp(-abs(x)*w);}
mat2 rot(float a){return mat2(cos(a),sin(a),-sin(a),cos(a));}
vec4 skyColor(vec2 a){

 float y=a.y;
 vec4 c=mix(deep,body,.97*exp(-5.*abs(y)))+bright*.16*exp(-15.*abs(y));
 float mist=fb(a*vec2(3.,13.)+vec2(4.,3.));
 c+=bright*.27*pow(mist,3.)+fire*.21*smoothstep(.45,.83,mist)*exp(-4.*abs(y-.10));
 vec2 star=a*365.,id=floor(star);
 c+=smoothstep(.988,1.,hash(id))*exp(-17.*dot(fract(star)-.5,fract(star)-.5))*(bright+fire)*.58;
 vec2 pos=a-vec2(.162,.181);
 float rad=.134,d=length(pos),l=abs(d-rad);
 vec2 ring=rot(-.27)*pos;
 ring.y*=5.;
 float rr=length(ring);
 float arc=smoothstep(.149,.168,rr)*(1.-smoothstep(.22,.318,rr));
 vec4 rings=fire*(.32+.20*sin(rr*980.)+.14*cos(rr*247.))*arc+fire*(ribbon(rr-.195,570.)+.75*ribbon(rr-.263,780.));
 c+=fire*.32*exp(-6.*d)+bright*.32*exp(-l*31.);
 if(d<rad){
   vec3 n=vec3(pos/rad,sqrt(max(0.,1.-d*d/(rad*rad))));
   float light=dot(n,normalize(vec3(-.74,.58,-.31)));
   vec2 p=rot(-.27)*n.xy;
   float bands=fb(vec2(p.x*3.,(p.y+.10*n.z)*19.)+fb(4.*p));
   c=mix(deep*.9,body*.54,bands)+mix(body,fire,bands)*smoothstep(-.16,.6,light)*1.28;
   c+=bright*.45*pow(1.-n.z,2.)+fire*.6*pow(max(0.,light),3.);
 }
 c+=mix(bright,fire,.54)*ribbon(d-rad,565.)*1.75;
 if(d>rad||ring.y<0.)c+=rings;
 float sun=length(a-vec2(-.235,.045));
 c+=fire*(.19*exp(-sun*4.)+1.9*exp(-sun*34.)+3.5*(1.-smoothstep(.018,.019,sun)));
 c+=fire*.52*ribbon(y-.046,180.)*exp(-abs(a.x+.235)*6.);
 for(int i=0;i<3;i++){
   float k=float(i);
   float x=a.x+11.*k;
   float peaks=fb(vec2(x*10.,1.+k));
   float mx=.038+(.14+.28*smoothstep(.18,.8,abs(a.x)))*pow(peaks,1.8)-.028*k;
   mx*=.21+.79*smoothstep(.045,.26,abs(a.x+.235));
   vec4 rock=mix(body,deep,.38+.27*k);
   rock+=fire*.12*pow(peaks,4.)+bright*.09*exp(-abs(y-mx)*80.);
   c=mix(c,rock,1.-smoothstep(mx-.001,mx+.001,y));
 }
 return c;
}

void main(){
    if(uv.y<.75){
        float x=uv.x*2.-1.;
        vec2 a=vec2(x*(1.+2.14159265*abs(x)),(uv.y/.75-.20)*2.);
        pixel=sqrt(clamp(skyColor(a)*.25,0.,1.));
    }else{
        vec2 t=uv*vec2(1.,4.);
        vec2 p=vec2(t.x,t.y-3.)*vec2(38.,9.5);
        // Periodic blend across the mineral bed seams.
        vec2 h=smoothstep(vec2(.78),vec2(1.),vec2(t.x,t.y-3.));
        float f=mix(mix(fb(p),fb(p-vec2(38,0)),h.x),
                    mix(fb(p-vec2(0,9.5)),fb(p-vec2(38,9.5)),h.x),h.y);
        pixel=vec4(f,ribbon(f-.49,83.),ribbon(f-.41,105.),1.);
    }
}

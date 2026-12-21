// World-anchored terrain, identical to Terra::height in metres.
const float R=1024.;
mat3 frame(){
    vec3 east=board.row[13].xyz,south=board.row[14].xyz;
    return mat3(east,cross(south,east),south);
}
float heightAt(vec3 p){
    float a=sin(.009*p.x+.008*p.y-8.192)*cos(.012*p.z-.006*(p.y-R));
    float b=sin(.019*p.z+.004*p.x)*cos(.017*p.x-.01*(p.y-R));
    float c=sin(.073*p.x+.019*p.z)*sin(.047*p.z+.026*p.y);
    vec3 r=p-vec3(0,R,0),d=p-vec3(5,R,-24);
    float home=1.-smoothstep(0.,8100.,dot(r,r));
    float ridge=max(0.,a+b*.42);
    return mix(13.*a+6.*b+1.4*c+27.*ridge*ridge*ridge-1.,
               1.17+.34*c+1.6*b*b-3.4*exp(-dot(d,d)/222.),home);
}
float mm(ivec2 p,int size,int start){
    p=clamp(p,ivec2(0),ivec2(size-1));
    int i=p.y*size+p.x;
    return float(bitfieldExtract(int(board.pixels[start+i/4]),(i&3)*8,8))*.001;
}
float layer(vec2 p,int size,int start){
    ivec2 q=ivec2(floor(p));vec2 f=fract(p);
    return mix(mix(mm(q,size,start),mm(q+ivec2(1,0),size,start),f.x),
               mix(mm(q+ivec2(0,1),size,start),mm(q+1,size,start),f.x),f.y);
}
float imprint(vec2 dx){
    vec4 j=board.row[15];
    vec2 rel=vec2(dot(j.xy,dx),dot(j.zw,dx));
    rel/=1.+dot(dx,board.row[19].xy);
    float distance=max(abs(rel.x),abs(rel.y));
    if(distance>=17.)return 0.;
    vec2 uv=(rel-board.row[4].xy)*25.+board.row[4].zw;
    float a=distance<7.2?layer(uv,512,272160):0.;
    float b=distance>5.?layer((uv-1.5)*.25+64.,256,337696):0.;
    return mix(a,b,smoothstep(5.,7.2,distance))*(1.-smoothstep(14.,17.,distance));
}

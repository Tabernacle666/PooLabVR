struct Eye { vec4 origin; vec4 x; vec4 y; vec4 forward; };
layout(push_constant) uniform Camera { Eye eyes[2]; } cam;
layout(std430,binding=0) readonly buffer Display { vec4 row[20]; uint pixels[]; } board;
vec4 projectPoint(vec3 world){
    Eye eye=cam.eyes[gl_ViewIndex];
    vec3 p=world-eye.origin.xyz;
    float z=dot(eye.forward.xyz,p);
    return vec4(dot(p,eye.x.xyz)+z*eye.x.w,dot(p,eye.y.xyz)+z*eye.y.w,eye.forward.w,z);
}

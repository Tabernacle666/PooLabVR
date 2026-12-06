const uint MarkCapacity = 4096u;
const uint SmokeCapacity = 24u;
struct SurfaceHit { vec4 point; vec4 normal; };
struct Mark {
    vec4 a, b;         // body-local metres, activation time in a.w
    vec4 normal, pose; // pose = world origin and local Y rotation
    uvec4 owner;       // logical body and presence mask
};
#ifndef BASALT_SET
#define BASALT_SET 0
#endif
#ifndef ENGRAVING_ACCESS
#define ENGRAVING_ACCESS
#endif
struct Puff { vec4 point; uvec4 owner; };
layout(set=BASALT_SET,binding=0,std430) ENGRAVING_ACCESS buffer Engraving {
    uvec4 drawMarks;  // VkDrawIndirectCommand
    uvec4 previous;   // body, frame, tracking revision, valid faces
    SurfaceHit front, back;
    vec4 beamStart, beamEnd;
    uvec4 cursors;    // mark and smoke ring heads
    Mark marks[MarkCapacity];
    Puff smoke[SmokeCapacity]; // world position, timestamp and presence mask
} engraving;

vec3 turnY(vec3 p,float yaw){
    float c=cos(yaw),s=sin(yaw);
    return vec3(p.x*c+p.z*s,p.y,p.z*c-p.x*s);
}

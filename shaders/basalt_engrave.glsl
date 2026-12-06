const uint MarkCapacity = 4096u;
const uint SmokeCapacity = 24u;
const uint ContourCapacity = 256u;
const uint CutVolume = 1u, CutSlice = 2u;
const uint CutCapacity = 512u;
struct CutCandidate {
    uvec4 mesh;      // logical target, presence, vertex count, index count
    vec4 pose;
    uvec4 operation; // kind, sequence, tracking revision, reserved
    vec4 vertices[2u*ContourCapacity+2u];
    uint indices[12u*ContourCapacity];
};
struct RimPoint { vec4 front,back,frontNormal,backNormal; };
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
#ifndef BASALT_BINDING
#define BASALT_BINDING 0
#endif
layout(set=BASALT_SET,binding=BASALT_BINDING,std430) ENGRAVING_ACCESS buffer Engraving {
    uvec4 drawMarks;  // VkDrawIndirectCommand
    uvec4 previous;   // body, frame, tracking revision, valid faces
    SurfaceHit front, back;
    vec4 beamStart, beamEnd;
    uvec4 cursors;    // mark and smoke ring heads
    Mark marks[MarkCapacity];
    Puff smoke[SmokeCapacity]; // world position, timestamp and presence mask
    uvec4 contour;       // count, body, tracking revision, closed this stroke
    uvec4 contourMeta;   // reversed, paired count, first pair, last pair
    vec4 contourLengths; // front length, measured back length, interpolated gaps
    RimPoint rim[ContourCapacity];
    vec4 yardCut[2]; // section height, body-local center X/Z, reserved
    uvec4 yardSlots; // candidate sequence + 1, indexed by yard target
    vec4 treeCut; // source body-local cut height, center X/Z, cap index count
    vec4 treeInfo; // source world X/Z, scale, yaw
    uvec4 treeSlot; // candidate sequence + 1, original PTLAS slot, logical owner
    uvec4 cutQueue; // published sequence, retired sequence, reserved, reserved
    CutCandidate cuts[CutCapacity];
} engraving;

vec3 turnY(vec3 p,float yaw){
    float c=cos(yaw),s=sin(yaw);
    return vec3(p.x*c+p.z*s,p.y,p.z*c-p.x*s);
}

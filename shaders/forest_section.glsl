// Native PTLAS source slot and the pose of its independently movable half.
layout(set=0,binding=27,std430) buffer SectionState {
    uvec4 source;
    vec4 rows[3];
    uvec4 published;
} section;

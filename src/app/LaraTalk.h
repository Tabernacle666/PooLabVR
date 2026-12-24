#pragma once
#include "LaraPhysics.h"
namespace OASIS::Social::Review {
// Upper body from 013504_262Z_31660_3, metres, quaternion XYZW.
struct Talk {
    bool active=false,latched=false;
    float elapsed=0,speed=0;
    Tr from[countBones];
    inline static constexpr float original[7]={-0.873177946f,1.859559536f,5.676692009f,0.080929458f,0.744250476f,-0.104768053f,0.654648960f};
    inline static constexpr float capture[][7]={
        {-0.427835941f,1.263222694f,5.623844147f,-0.132299483f,0.660795271f,0.260311067f,0.691436589f}, // pelvis
        {-0.504306793f,1.381361961f,5.645959854f,-0.158545271f,0.744694471f,0.148327261f,0.631104350f}, // chest
        {-0.653051376f,1.683420300f,5.652071476f,-0.006565619f,0.807532012f,0.063128285f,0.586399019f}, // neck
        {-0.699498653f,1.784750938f,5.673297882f,0.056575309f,0.726734400f,-0.098128833f,0.677515268f}, // head
        {-0.427945137f,1.225637794f,5.688225269f,-0.029773915f,0.694509983f,0.082048178f,0.714168966f}, // thigh.L
        {-0.431631088f,0.855365992f,5.671661377f,-0.075727507f,0.679667473f,0.105111346f,0.721989691f}, // shin.L
        {-0.269033432f,0.446682692f,5.669787407f,-0.105235651f,0.448219955f,0.302064538f,0.834734321f}, // foot.L
        {-0.616652966f,1.608313680f,5.772697449f,0.000125880f,0.880004287f,-0.124127530f,0.458459258f}, // arm.L
        {-0.608915806f,1.402499914f,5.859645844f,0.211750060f,0.662078202f,-0.367280006f,0.617996573f}, // forearm.L
        {-0.800466061f,1.347723484f,5.911300659f,0.217917114f,0.755626619f,-0.330116540f,0.522076368f}, // hand.L
        {-0.429184437f,1.251638889f,5.550212383f,-0.033467676f,0.507343829f,0.065287896f,0.858614862f}, // thigh.R
        {-0.424147606f,0.883564174f,5.506796360f,-0.032327440f,0.510947585f,0.059467044f,0.856942952f}, // shin.R
        {-0.313970566f,0.458008766f,5.521857262f,-0.179119349f,0.278700292f,0.215997204f,0.918470204f}, // foot.R
        {-0.652850151f,1.595353365f,5.537161827f,0.045858547f,0.826034904f,0.043480784f,0.560065091f}, // arm.R
        {-0.674236774f,1.385992050f,5.461796761f,0.308628172f,0.687788963f,-0.364538252f,0.546632290f}, // forearm.R
        {-0.875534058f,1.355123520f,5.491595268f,0.305313528f,0.689193845f,-0.402246833f,0.519608498f}, // hand.R
        {-0.568925381f,1.728579164f,5.666250229f,0.072577290f,0.704392672f,0.321099430f,0.628854930f}, // braid1
        {-0.528329611f,1.665445805f,5.618580341f,-0.160012215f,0.566367388f,0.416079760f,0.693182349f}, // braid2
        {-0.452005506f,1.623191833f,5.601393700f,-0.326355368f,0.550947487f,0.465388775f,0.611033738f}, // braid3
        {-0.365058541f,1.606050491f,5.594141006f,-0.422503859f,0.571176350f,0.567471504f,0.416201979f}, // braid4
        {-0.281455278f,1.621339798f,5.568017006f,-0.461087257f,0.359431207f,0.704582572f,0.402207881f}, // braid5
    };
    static Tr decode(const float* a){
        return Tr(btQuaternion(a[3],a[4],a[5],a[6]).normalized(),Vec(a[0],a[1],a[2]));
    }
    void begin(Puppet& rig,float amount){
        rig.releaseHands();
        for(int i=0;i<countBones;i++)from[i]=rig.delta(i);
        rig.freeze(false);
        active=true;elapsed=0;speed=.64f+amount*.78f;
    }
    void update(Puppet& rig,const Tr& head,int pose,float dt){
        elapsed=std::min(1.f,elapsed+dt*speed);
        float u=elapsed*elapsed*(3-2*elapsed);
        const Tr map=head*decode(original).inverse();
        Tr target[countBones];
        for(int i=0;i<countBones;i++){
            if(!Puppet::talkUpper(i))continue;
            Tr goal=map*decode(capture[i]);
            Vec anchor=base(pose)+anchors[pose][i];
            auto q=from[i].getRotation().slerp(goal.getRotation(),u).normalized();
            Vec point=(from[i]*anchor).lerp(goal.getOrigin(),u);
            if(i){
                Vec offset=goal.getOrigin()-(map*decode(capture[parent[i]])*at(-base(pose)-anchors[pose][parent[i]]))*anchor;
                point=target[parent[i]]*anchor+offset*u;
            }
            target[i]=at(point)*Tr(q)*at(-anchor);
        }
        rig.talkStep(dt,target);
        if(elapsed>=1){active=false;rig.freeze(true);}
    }
};
}

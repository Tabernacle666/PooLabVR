#pragma once
#include "ForestCanopy.h"
#include "Fireflies.h"

namespace OASIS {
// Main's world-space flight steering and independent flashes. Contacts
// come from the same wood recipe used for rendering and climbing.
class ForestFireflies {
    const Forest::CanopyLibrary& canopy_;
    struct FlyTrack {
        bool initialized{},contact{};
        XMFLOAT3 position{},target{},surface{},grazing{},velocity{};
        double retargetAt{-1.};
        uint32_t generation{};
    };
    std::array<FlyTrack,Fireflies::Count> flyTracks_{};
    bool curved_{};
    double flyTime_{-1.},flyContactTime_{-1.};
    std::optional<Forest::Cell> flyCell_;
    XMFLOAT3 flyPreviousHead_{},flyViewerVelocity_{};
    std::vector<XMFLOAT3> flyContacts_;
public:
    explicit ForestFireflies(const Forest::CanopyLibrary& canopy):canopy_(canopy){}
    std::array<XMFLOAT4,Fireflies::Count> Update(const Pose& viewer,double now,bool curved){
        std::array<XMFLOAT4,Fireflies::Count> result{};
        const auto head=viewer.p;
        const auto cell=Forest::Locate(head.x,head.z);
        const float height=head.y-Campus::GroundY(head.x,head.z,curved);
        if(height<0.f||height>4.f||!cell||!std::isfinite(now)){
            flyTracks_={};flyCell_.reset();flyTime_=flyContactTime_=-1.;flyViewerVelocity_={};return result;
        }
        const bool discontinuity=curved_!=curved||flyTime_<0.||now<flyTime_||now-flyTime_>.5||
            Length(Sub(head,flyPreviousHead_))>12.f;
        curved_=curved;
        const float dt=discontinuity?0.f:float(std::clamp(now-flyTime_,0.,.10));
        if(discontinuity){flyTracks_={};flyContactTime_=-1.;flyViewerVelocity_={};}
        else if(dt>.0001f){
            const auto measured=Scale(Sub(head,flyPreviousHead_),1.f/dt);
            flyViewerVelocity_=Add(flyViewerVelocity_,Scale(Sub(measured,flyViewerVelocity_),1.f-std::exp(-dt*5.f)));
        }
        flyPreviousHead_=head;flyTime_=now;
        const bool changed=!flyCell_||*flyCell_!=*cell;
        if(changed){flyCell_=cell;flyContactTime_=-1.;}
        if(flyContactTime_<0.||now-flyContactTime_>=.25){
            flyContacts_.clear();
            Forest::VisitTrees(*cell,1,[&](const Forest::Instance& tree){
                const auto pose=Forest::TreePose(tree,curved);
                const auto& model=canopy_.assemblies[tree.species];
                for(const auto point:model.fireflyContacts)
                    flyContacts_.push_back(Transform(Scale(point,tree.scale),pose));
            });
            flyContactTime_=now;
            // Loss of a vegetation sample triggers steering, not disappearance.
            for(auto& track:flyTracks_)if(track.contact){
                const bool exists=std::any_of(flyContacts_.begin(),flyContacts_.end(),[&](XMFLOAT3 p){
                    const auto d=Sub(p,track.surface);return Dot(d,d)<.035f*.035f;
                });
                if(!exists){track.contact=false;track.retargetAt=now;}
            }
        }
        const auto basis=Matrix(viewer);
        const auto forward=Unit(TransformDirection({0,0,1},basis));
        const auto right=Unit(TransformDirection({1,0,0},basis));
        const auto up=Unit(TransformDirection({0,1,0},basis));
        const auto visibility=[&](XMFLOAT3 p){
            const auto delta=Sub(p,head);const float r=Length(delta),z=Dot(delta,forward);
            if(p.y<Campus::GroundY(p.x,p.z,curved)+.12f||r<=1.2f||r>=8.5f||z<=0.f)return 0.f;
            const float view=(1.f-Fireflies::Smooth(.60f,.85f,std::abs(Dot(delta,right))/std::max(.01f,z)))*
                (1.f-Fireflies::Smooth(.48f,.72f,std::abs(Dot(delta,up))/std::max(.01f,z)));
            return Fireflies::Smooth(1.2f,2.f,r)*(1.f-Fireflies::Smooth(7.f,8.5f,r))*view;
        };
        // Predict where the incoming cohort will be useful; the positions
        // themselves remain world-space and are never translated with the head.
        auto lead=flyViewerVelocity_;lead.y=0.f;
        const float leadSpeed=Length(lead);
        if(leadSpeed>7.f)lead=Scale(lead,7.f/leadSpeed);
        for(unsigned i=0;i<Fireflies::Count;++i){
            auto& track=flyTracks_[i];
            const unsigned group=i/Fireflies::GroupSize;
            const auto relative=Sub(track.position,head);
            if(track.initialized&&(Length(relative)>8.5f||Dot(relative,forward)<-1.5f)){
                // Reuse only a retired, out-of-view world track.
                const uint32_t generation=track.generation+1u;
                track={};track.generation=generation;
            }
            if(group&&!track.initialized&&leadSpeed<.8f)continue;
            const unsigned identity=i+track.generation*Fireflies::Count;
            const float pulse=Fireflies::Flash(identity,now,.15f);
            if(now>=track.retargetAt&&(!track.initialized||!track.contact||
                visibility(track.target)<.12f||Length(Sub(track.target,track.position))<.16f)){
                track.retargetAt=now+.20+.10*Fireflies::Unit(identity^0xa2u);
                float best=1.e20f;XMFLOAT3 target{},surface{};
                const auto prediction=Add(head,Scale(lead,group?.55f:.12f));
                for(const auto anchor:flyContacts_){
                    const auto toward=Sub(head,anchor);const float distance=Length(toward);
                    if(distance<2.f||distance>7.1f)continue;
                    const auto p=Add(anchor,Scale(toward,(.20f+.42f*Fireflies::Unit(identity^17u))/distance));
                    const float visible=visibility(p);
                    if(visible<=.05f)continue;
                    const auto delta=Sub(anchor,head);
                    const float preferred=(group?4.6f:2.7f)+1.7f*Fireflies::Unit(identity*73u+17u);
                    const float lateral=Dot(delta,right)/distance;
                    const float band=.55f*std::sin(float(identity)*2.399963f);
                    float score=std::abs(distance-preferred)+(1.f-visible)*2.f+
                        (1.6f*std::abs(lateral-band)+.25f*Length(Sub(p,prediction)));
                    // Keep different individuals distributed without forbidding
                    // natural overlap between the two cohorts.
                    for(unsigned j=group*Fireflies::GroupSize;j<(group+1u)*Fireflies::GroupSize;++j){
                        if(j==i||!flyTracks_[j].contact)continue;
                        const auto gap=Sub(anchor,flyTracks_[j].surface);
                        if(Dot(gap,gap)<.24f*.24f)score+=2.f;
                    }
                    if(track.initialized)score+=.12f*Length(Sub(track.position,p));
                    if(score<best){best=score;target=p;surface=anchor;}
                }
                if(best<1.e19f){
                    track.target=target;track.surface=surface;track.contact=true;
                    track.grazing={};
                    float nearest=.30f*.30f;
                    for(const auto neighbour:flyContacts_){
                        const auto offset=Sub(neighbour,surface);const float d2=Dot(offset,offset);
                        if(d2>.035f*.035f&&d2<nearest){nearest=d2;track.grazing=Scale(offset,.65f);}
                    }
                    // A newly admitted track starts only while dark. No pop
                    // into a flash; its independent biological clock continues.
                    if(!track.initialized&&std::abs(pulse)<.0001f){
                        track.position=target;track.initialized=true;
                    }
                }
            }
            if(!track.initialized)continue;
            if(track.contact){
                const auto drift=Scale(right,.10f*float(std::sin(now*2.7+identity*1.31)));
                const auto goal=Add(Add(track.target,drift),Scale(track.grazing,.5f+.5f*float(std::sin(now*3.1+identity*1.7))));
                const auto delta=Sub(goal,track.position);const float r=Length(delta);
                const auto desired=r>.0001f?Scale(delta,std::min(Fireflies::MaxFlightSpeed,5.f*r)/r):XMFLOAT3{};
                track.velocity=Add(track.velocity,Scale(Sub(desired,track.velocity),1.f-std::exp(-dt*9.f)));
            }
            track.position=Add(track.position,Scale(track.velocity,dt));
            const float visible=visibility(track.position);
            // The lantern can flash in flight. Vegetation is an attraction,
            // not a contact-dependent switch. The optical directionality is
            // approximate and bounded, with no residual light after extinction.
            const float speed=Length(track.velocity);
            const auto toViewer=Unit(Sub(head,track.position));
            const float aspect=speed>.05f?.70f+.30f*std::abs(Dot(Scale(track.velocity,1.f/speed),toViewer)):1.f;
            const float strength=pulse*visible*aspect;
            result[i]={track.position.x,track.position.y,track.position.z,strength};
        }
        return result;
    }
};
}

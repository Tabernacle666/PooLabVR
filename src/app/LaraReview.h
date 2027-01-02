#pragma once
#include "Assets.h"
#include "../core/HairScene.h"
#include "LaraWalk.h"
#include "LaraPad.h"
#include "HairPreferences.h"
#include "LaraSurface.h"
#include "LaraBreath.h"
#include <nlohmann/json.hpp>
#include <chrono>
#include <cstring>
#include <fstream>
#include <cmath>
#include <numbers>

namespace OASIS::Social::Review {
struct Part { uint32_t mesh,material,group; };
// Published once by BuildStreet before the render thread starts.
inline std::vector<Part> parts;
inline std::vector<SceneNode> live;
inline Vec lidCenter(){return metric*Vec(0,1.69385f,-.129f);}
inline void Load(SceneData& s,const std::filesystem::path& path){
    parts.clear();
    Walk::beginSkin();
    auto hair=std::make_shared<Hair02::Layout>();
    hair->character.source=path;hair->character.metric=metric;
    Hair02::GroomBuilder groom;
    for(float mass:segmentMass)hair->mass+=mass;
    hair->chestOmega=Jump::Chest::omega;
    Hair02::dismiss();

    std::ifstream file(path,std::ios::binary);
    auto read=[&](void* p,size_t bytes){
        if(!file.read(static_cast<char*>(p),std::streamsize(bytes)))throw AssetImportError("Missing or truncated Lara17.bin");
    };
    auto word=[&](){uint32_t x;read(&x,4);return x;};
    auto check=[](bool ok){if(!ok)throw AssetImportError("Invalid Lara17.bin");};
    check(word()==0x4137314cu);
    auto rigFile=path;rigFile.replace_extension(".rig");
    std::ifstream rig(rigFile,std::ios::binary);
    auto take=[&](void* data,size_t n){check(bool(rig.read(static_cast<char*>(data),std::streamsize(n))));};
    uint32_t magic;take(&magic,4);check(magic==0x41373152u);
    for(auto& row:anchors)for(auto& a:row){
        float v[3];take(v,sizeof(v));a=metric*Vec(v[0],v[1],v[2]);
    }
    check(s.nodes.empty()&&s.bones.empty());
    auto extend=[&](unsigned count){
        unsigned start=unsigned(s.nodes.size());
        s.nodes.resize(start+count);
        for(uint32_t j=start;j<s.nodes.size();++j){
            s.nodeOrder.push_back(j);
            if(j){BoneBinding bone{};bone.node=j;XMStoreFloat4x4(&bone.inverseBind,XMMatrixIdentity());s.bones.push_back(bone);}
        }
    };
    extend(1+2*channels);
    Surfaces surfaces;
    auto& m=s.meshes;
    m.skin.resize(m.vertices.size());
    Hair02::Layout::SkinIndex skinIndex;
    bool facial=false;
    for(;;){
        uint8_t group;read(&group,1);
        if(group==254){
            check(!facial);facial=true;
            auto side=path;side.replace_extension(".face");
            file.close();file.open(side,std::ios::binary);
            check(word()==0x41373146u);
            continue;
        }
        if(group==255){check(facial);break;}
        const unsigned kit=group>>2;group&=3;
        check((!kit||(kit<=2&&group<2))&&parts.size()<256);
        uint8_t color[4];read(color,4);
        const auto nv=word(),ni=word();
        check(nv && nv<=65535 && ni && ni<=600000 && ni%3==0);
        // Skip the embedded skinned outfits in both streams before allocating
        // mesh, material or skin data. Hair02 never allocates the retired layers.
        if(kit){
            uint32_t count;take(&count,4);check(count==nv);
            rig.ignore(std::streamsize(nv)*8);
            file.ignore(std::streamsize(ni)*2+std::streamsize(nv)*9*(group==1?9:1));
            check(bool(file)&&bool(rig));
            continue;
        }
        std::vector<uint16_t> idx(ni);read(idx.data(),ni*2);
        for(auto i:idx)check(i<nv);
        parts.push_back({uint32_t(m.ranges.size()),uint32_t(s.materials.size()),group});
        AssetMaterial material{};
        auto linear=[](uint8_t c){return std::pow(float(c)/255.f,2.2f);};
        material.colorRoughness={linear(color[0]),linear(color[1]),linear(color[2]),color[3]?.34f:.71f};
        material.emissionMetallic.w=color[3]?.9f:0.f;
        material.doubleSided=1;
        const int fabric=surfaces.apply(s,material,color);
        uint32_t count;take(&count,4);check(count==nv);
        std::vector<SkinVertex> skin(nv);
        for(auto& v:skin){
            unsigned char w[8];take(w,8);
            for(int a=0;a<4;a++)check(w[a]<channels);
            float sum=float(w[4]+w[5]+w[6]+w[7]);check(sum>0);
            v.joints={w[0],w[1],w[2],w[3]};
            v.weights={w[4]/sum,w[5]/sum,w[6]/sum,w[7]/sum};
        }
        const auto first=m.vertices.size();
        const auto rgb=(unsigned(color[0])<<16)|(unsigned(color[1])<<8)|color[2];
        const unsigned joint0=skin.front().joints.x;
        // tools/social/export.py gives the two brows exclusive channels
        // 25/26. Only keep their projected stencil. Retire both old lash
        // ribbons too, leaving the four animated eyelid shells intact.
        const bool stencil=!group&&rgb==0x301911&&(joint0==25||joint0==26);
        const bool ribbon=!group&&rgb==0x281814&&joint0==27;
        const bool lid=!group&&rgb==0xbd835f&&(joint0==27||joint0==28);
        bool retired=false;
        if(!group){
            retired=stencil||ribbon||(rgb==0x301911&&(nv==28226||nv==52480||nv==54388||nv==5040))||
                    (rgb==0x1d100e&&(nv==13504||nv==376||nv==1216))||
                    (rgb==0x532e1d&&(nv==8928||nv==8736))||nv==34428;
        }
        const unsigned boneStart=group==3?unsigned(channels):0u;
        if(!stencil&&!ribbon){
            s.materials.push_back(material);s.materialNames.emplace_back("Social / Lara 09");
        }
        std::vector<unsigned char> data(nv*9);
        const unsigned samples=group==1?9u:group==2?21u:1u;
        if(retired)parts.pop_back();
        const bool eye=!group&&(lid||rgb==0xe0dad0||rgb==0xbc7070||rgb==0xd8bdb0);
        const bool oral=(group==2&&(rgb==0xb86061||rgb==0xebe1cc||rgb==0x983237))||
                        (!group&&(rgb==0xad484f||rgb==0xb5585c));
        const bool sculpt=!retired&&(eye||oral||(rgb==0xb87956&&group<3));
        if(sculpt)hair->character.begin(facial,file.tellg(),unsigned(m.ranges.size()),samples,idx,skin,eye?3:oral?4:group);
        for(unsigned j=0;j<samples;++j){
            read(data.data(),data.size());
            if(sculpt)hair->character.append(j,data.data());
            if(!j&&(stencil||lid||(retired&&(nv==28226||nv==54388))||rgb==0xb87956)){
                std::vector<Hair02::V> points(nv);
                for(unsigned k=0;k<nv;k++){
                    int16_t v[3];std::memcpy(v,data.data()+9*k,6);
                    points[k]={v[0]*metric/16000.f,v[1]*metric/16000.f,v[2]*metric/16000.f};
                }
                if(stencil){
                    groom.brows.p=std::move(points);groom.brows.ids=idx;
                }else if(lid){
                    // The diagonal of the first exported quad is [0,row+1].
                    const unsigned row=std::max({idx[0],idx[1],idx[2]})-1u;
                    check(row>=2&&nv>=2*row&&nv%row==0);
                    groom.lids.push_back({std::move(points),unsigned(first),row,joint0==27});
                }else if(retired){
                    if(nv==28226)hair->hair.crown(points);
                    else hair->hair.tip=std::min_element(points.begin(),points.end(),
                        [](auto a,auto b){return a.y<b.y;})->y;
                }else if(group<3){
                    hair->body[group]={uint32_t(m.ranges.size()),samples};
                    hair->add(skinIndex,group,points,idx);
                    auto& region=groom.skin[group];
                    region.p=points;region.ids=idx;
                    for(auto& sample:skin)region.joint.push_back(sample.joints.x);
                    if(group==0||group==2)
                        hair->hair.addHeadPatch(points,idx,[&](unsigned k){return skin[k].joints.x;},false);
                    // Feet and palms are mirrored. Retain one side in joint space.
                    if(group<2)for(unsigned k=0;k<nv;++k){
                        const auto& w=skin[k].weights;
                        const auto& joints=skin[k].joints;
                        if(w.x<std::max({w.y,w.z,w.w}))continue;
                        float thigh=joints.x==4?w.x:joints.y==4?w.y:joints.z==4?w.z:joints.w==4?w.w:0.f;
                        auto v=points[k];
                        Walk::sampleSkin({float(v.x),float(v.y),float(v.z)},joints.x,thigh);
                    }
                    if(!group){
                        hair->hair.measure(points,idx,uint32_t(first));
                        auto roots=path;
                        roots.replace_extension(".roots");
                        hair->hair.populate(points,uint32_t(first),roots,nullptr,false);
                        hair->bank.load(path,uint32_t(first),hair->clips);
                    }
                }
            }
            if(!j&&!retired&&group<3&&rgb==0xb87956){
                auto& sites=hair->chest[group];
                for(unsigned k=0;k<nv;k++){
                    const auto& w=skin[k].weights;
                    const auto& joint=skin[k].joints;
                    float influence=(joint.x==23?w.x:0)+(joint.y==23?w.y:0)+
                                    (joint.z==23?w.z:0)+(joint.w==23?w.w:0);
                    if(influence<=0)continue;
                    int16_t x;std::memcpy(&x,data.data()+9*k,sizeof x);
                    sites.push_back({k,x*metric/16000.f,influence});
                }
            }
            // Include the eye meshes as well as the skin. Ignore the inside
            // of the mouth, old hairstyles, and clothing when enclosing the head.
            if(!j&&(rgb==0xe0dad0||((group==0||group==2)&&rgb==0xb87956))){
                for(unsigned k=0;k<nv;k++){
                    if(rgb!=0xe0dad0&&skin[k].joints.x!=3)continue;
                    int16_t v[3];std::memcpy(v,data.data()+9*k,6);
                    auto& cloud=rgb==0xe0dad0?hair->hair.eyePoints:hair->hair.headPoints;
                    cloud.push_back({v[0]*metric/16000.f,v[1]*metric/16000.f,v[2]*metric/16000.f});
                }
            }
            if(retired)continue;
            MeshRange r{};
            r.firstVertex=uint32_t(m.vertices.size());r.firstIndex=uint32_t(m.indices.size());
            r.firstMeshlet=uint32_t(m.meshlets.size());
            for(size_t k=0;k<data.size();k+=9){
                int16_t p[3];int8_t n[3];
                std::memcpy(p,data.data()+k,6);std::memcpy(n,data.data()+k+6,3);
                Vertex v{};
                v.position={p[0]/16000.f,p[1]/16000.f,p[2]/16000.f};
                v.normal={n[0]/127.f,n[1]/127.f,n[2]/127.f};
                v.uv=j?m.vertices[first+k/9].uv:Surfaces::uv(fabric,v.position);
                auto rest=v.position;
                if(j){auto r0=m.vertices[first+k/9].position;rest={r0.x/metric,r0.y/metric,r0.z/metric};}
                if(material.unlit==62u)v.uv1={rest.x*1000.f,rest.z<-.13f?(rest.y-1.629f)*1000.f:100.f};
                v.position={p[0]*metric/16000.f,p[1]*metric/16000.f,p[2]*metric/16000.f};
                auto input=skin[k/9];
                m.vertices.push_back(v);m.skin.push_back(input);
            }
            for(auto i:idx)m.indices.push_back(r.firstVertex+i);
            FinishRange(m,r);
            m.ranges.push_back(r);m.motions.push_back({0u,boneStart,uint32_t(channels)});m.deformations.emplace_back();
        }
    }
    if(rig.peek()!=std::char_traits<char>::eof()){
        take(&magic,4);check(magic==0x41373143u);
        for(unsigned i=0;i<2;i++){
            uint32_t n;take(&n,4);rig.ignore(std::streamsize(n)*2);check(bool(rig));
        }
    }
    live=s.nodes;s.liveNodePoses=&live;
    check(rig.peek()==std::char_traits<char>::eof());
    check(!parts.empty());m.skin.resize(m.vertices.size());
    for(auto region:hair->body)check(region.variants>0);
    check(!hair->bank.sets[Hair02::GuideBank::middle].guides.empty());
    hair->hair.splitHead();
    hair->character.readTargets();
    hair->character.head(hair->hair);
    hair->hair.buildHead();
    auto point=[](const Vec& v){return Hair02::V{v.x(),v.y(),v.z()};};
    hair->groom=groom.build([&](unsigned k){return point(anchors[0][k]);},point(lidCenter()));
    // Freeze the old short-fibre calibration at the selectable cut nearest 25 cm.
    const auto& scalp=hair->hair;
    const int notch=int(std::lround((.25-scalp.reference())/Hair02::Scalp::cutStep));
    const float factor=std::sqrt(float(scalp.cut(notch)/scalp.reference()));
    for(auto& strand:hair->groom.roots)strand.length*=factor;
    Hair02::model=std::move(hair);
}

struct Controls {
    std::unique_ptr<Puppet> puppet;
    Hair02::FrameClock frameClock;
    double phase=0;
    Vec shift{0,0,0};
    int pose=0,target=0;
    unsigned mouth=0,locked=0;
    int brow=0;
    bool limits=true;
    bool walking=false;
    Walk walk;
    Tr lastBody[countBones];
    std::unique_ptr<HairPreferences> preferences;
    void restorePreferences(){
        if(preferences||!Hair02::model)return;
        preferences=std::make_unique<HairPreferences>();
        preferences->restore(locked,brow,sound.profile,limits,int(std::size(anchors)),BreathSound::profiles);
        pose=target=preferences->pose;gamepad.page=gamepad.hairPage=preferences->row;
        gamepad.personPage=preferences->personRow;
        gamepad.facePage=preferences->faceRow;
        mouth=locked;
    }
    Controls(){
        for(auto& d:lastBody)d.setIdentity();
        restorePreferences();
    }
    // A reference pose can replace the leg mesh. Express the last visible
    // skeleton in the new bind frame before easing toward the new pose.
    Tr departure[countBones];
    float blendProgress=1,blendDuration=Walk::transition;
    void transitionTo(int nextPose,float seconds){
        for(int i=0;i<countBones;i++){
            auto rotation=lastBody[i].getRotation();
            if(pose!=nextPose&&(i==4||i==5||i==10||i==11)){
                auto link=[&](int p){return (anchors[p][i+1]-anchors[p][i]).normalized();};
                rotation*=shortestArcQuat(link(nextPose),link(pose));
            }
            departure[i]=Tr(rotation,lastBody[i]*(base(pose)+anchors[pose][i]));
        }
        pose=nextPose;blendProgress=0;blendDuration=seconds;
    }
    void blend(Tr* body,float dt){
        if(blendProgress>=1)return;
        blendProgress=std::min(1.f,blendProgress+dt/blendDuration);
        if(blendProgress==1)return;
        const float amount=Walk::ease(blendProgress);
        for(int i=0;i<countBones;i++){
            const Vec pivot=base(pose)+anchors[pose][i];
            const Vec joint=i?body[parent[i]]*pivot:departure[i].getOrigin().lerp(body[i]*pivot,amount);
            auto rotation=departure[i].getRotation().slerp(body[i].getRotation(),amount).normalized();
            body[i]=Tr(rotation,joint)*at(-pivot);
        }
    }
    void startWalk(float seconds=Walk::transition){
        if(puppet){
            auto here=puppet->transform(0).getOrigin()-base(0);
            walk.location={here.x(),0,here.z()};
        }
        transitionTo(0,seconds);
        puppet.reset();target=0;walking=true;
        walk.velocity.setZero();walk.acceleration.setZero();walk.weight=0;
        walk.turnSpeed=walk.steerTime=walk.hold=0;
        walk.edge=walk.steerEdge=0;walk.toePivot=false;
        for(auto& c:walk.feet)c=Walk::Contact{};
        for(auto& c:walk.knees)c=Walk::Contact{};
        for(auto& c:walk.hands)c=Walk::Contact{};
        walk.supportLift=0;
    }
    void setMode(int m){
        if(m==2){startWalk();return;}
        walk.jump={};
        target=pose;
        if(!puppet){
            puppet=std::make_unique<Puppet>(pose);
            puppet->adopt(lastBody);
        }
        blendProgress=1;
        walking=false;
        puppet->setLimits(limits);puppet->freeze(m==1);
        if(!m)puppet->drop();
    }
    struct Pinch {int part=-1;Vec start{0,0,0};};
    Pinch pinch[2];
    Vec stretch[6]{{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0}};
    float jaw=0,eyeTouch=-2.f;
    Vec lockOffset[6]{{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0}},lockSpeed[6]{{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0}},previousHead{0,0,0};
    bool hadHead=false;
    BreathSound sound;
    float cycle=0,duration=4.65f,swallowAt=6.f,strength=.85f;
    float yaw[2]{},pitch[2]{};
    unsigned seed=0x4c415241u;
    float blinkAt=1.65f,browAt=3.f,browMotion=.002f;
    float random01(){seed=1664525u*seed+1013904223u;return float(seed>>8)/16777216.f;}
    LaraPad gamepad;
    double next=0,hideAt=-1;
    static double noticeDuration(){
        // Respect the user's Windows notification accessibility setting.
        UINT seconds=0;
        if(SystemParametersInfoW(SPI_GETMESSAGEDURATION,0,&seconds,0)&&seconds)return double(seconds);
        return double(GetDoubleClickTime())/1000.;
    }
    // One definition supplies both the value being edited and its HUD range.
    void slider(int step){
        using namespace Hair02;
        using C=HairColour;
        using S=HairStyle;
        auto page=gamepad.page;
        auto set=[&](int old,int last,bool wrap=false,bool reverse=false){
            int d=reverse?-step:step;
            int v=wrap?LaraPad::cycle(old,d,last+1):std::clamp(old+d,0,last);
            notice.store({page,uint8_t(v),uint8_t(reverse?last-v:v),uint8_t(last)});
            return v;
        };
        auto adjust=[&](std::atomic_uint& value,int last,bool wrap=false,bool reverse=false){
            int v=set(int(value.load()),last,wrap,reverse);
            if(step)value=unsigned(v);
        };
        auto toggle=[&](std::atomic_bool& value){
            int v=set(value.load(),1);
            if(step)value=v!=0;
        };
        if(page>=Page::Generate&&page<Page::Count){
            auto& r=preferences->recipe;
            auto& faces=preferences->faces;
            switch(page){
            case Page::Generate:
                faces.generate(r,step);
                notice.store({page,uint8_t(faces.previous.has_value())});break;
            case Page::Faces:{
                faces.browse(r,step);
                int id=faces.matching(r);
                auto rank=id<0?0:std::distance(faces.entries.begin(),faces.entries.find(id));
                notice.store({page,uint8_t(id<0?255:id),uint8_t(rank),uint8_t(faces.entries.size()-1)});
                break;
            }
            case Page::Iris:r.look.iris=set(r.look.iris,FaceLook::lastEye,true);break;
            case Page::LipColour:r.look.lips=set(r.look.lips,FaceLook::lastLip,true);break;
            case Page::Complexion:r.look.skin=set(r.look.skin,FaceLook::lastSkin,true);break;
            case Page::Elf:r.look.elf=set(r.look.elf,100);break;
            case Page::SaveFace:case Page::DeleteFace:{
                if(step<0)faces.cancel();
                if(step>0){
                    if(page==Page::SaveFace)faces.save(r);
                    else faces.remove(r);
                }
                int slot=faces.status==FaceStatus::Idle?std::max(0,faces.matching(r)):faces.actionSlot;
                notice.store({page,uint8_t(slot),uint8_t(faces.status)});
                break;
            }
            default:break;
            }
            return;
        }
        if(page>=Page::Shape&&page<Page::Export){
            int k=int(page)-int(Page::Shape);
            auto& v=preferences->recipe.values[k];
            int lo=CharacterRecipe::low(k);
            v=lo+set(v-lo,CharacterRecipe::high(k)-lo);
            return;
        }
        switch(page){
        case Page::Details:toggle(showDetails);break;
        case Page::Export:
            if(step>0)preferences->exportCharacter();
            notice.store({page});break;
        case Page::Library:
            selectedCharacter=preferences->library.adjacent(selectedCharacter.load(),step);
            notice.store({page});break;
        case Page::Apply:
            if(step>0)preferences->recipe=preferences->library.entries.at(selectedCharacter.load());
            notice.store({page,uint8_t(step>0)});break;
        case Page::Style:adjust(hairstyle,S::FitCount-1,true);break;
        case Page::Puff:adjust(puff,S::steps);break;
        case Page::Lift:adjust(relief,S::steps);break;
        case Page::Chaos:adjust(chaos,S::Storm2);break;
        case Page::CurlCorrection:adjust(curlCorrection,S::steps);break;
        case Page::Guides:adjust(guideLevel,GuideBank::levels-1);break;
        case Page::Density:adjust(density,Scalp::levels-1);break;
        case Page::Length:{
            int n=model->hair.cutRange();
            int value=set(lengthMode.load()+n,2*n);
            if(step)lengthMode=value-n;
            break;
        }
        case Page::Segment:adjust(resolution,int(std::size(Scalp::grids))-1,false,true);break;
        case Page::Gauge:adjust(gauge,int(std::size(Scalp::gauges))-1);break;
        case Page::Colour:adjust(colour.hue,int(std::size(C::ramps))-1,true);break;
        case Page::Shade:adjust(colour.shade,C::steps);break;
        case Page::Variation:adjust(colour.variation,C::steps);break;
        case Page::Pattern:adjust(colour.coherence,C::steps);break;
        case Page::Gloss:adjust(colour.gloss,C::steps);break;
        case Page::Exposure:adjust(colour.exposure,2*C::zeroEV);break;
        case Page::Mouth:locked=set(locked,13,true);break;
        case Page::Brow:brow=set(brow,4,true);break;
        case Page::Breath:sound.profile=set(sound.profile,BreathSound::profiles,true);break;
        case Page::Pose:{
            int value=set(target,int(std::size(anchors))-1,true);
            if(step){puppet.reset();walking=false;walk=Walk{};target=value;}
            break;
        }
        case Page::Limits:
            limits=set(limits,1)!=0;
            if(step&&puppet)puppet->setLimits(limits);
            break;
        case Page::Wind:toggle(wind);break;
        case Page::Rain:toggle(rain);break;
        case Page::Candles:case Page::Light:{
            auto light=candleSettings.load();
            if(page==Page::Candles)light.mode=uint8_t(set(light.mode,CandleSettings::Count-1,true));
            else light.level=uint8_t(set(light.level,2*CandleSettings::neutral));
            if(step)candleSettings.store(light);
            break;
        }
        default:break;
        }
    }
    void sample(const XINPUT_GAMEPAD& pad,double now){
        using Hair02::Page;
        auto oldPage=gamepad.page;
        const auto e=gamepad.read(pad.wButtons,now);
        if(preferences&&(oldPage!=gamepad.page||!gamepad.open||e.reset||e.wind||e.rain))
            preferences->faces.cancel();
        if(e.telemetry)++Hair02::telemetryEdges;
        if(e.reset){
            puppet.reset();walking=false;walk=Walk{};locked=0;target=pose=0;brow=0;
            blendProgress=1;next=0;
            for(auto& d:lastBody)d.setIdentity();
            Hair02::reset=true;
        }
        if(e.wind)Hair02::wind=!Hair02::wind.load();
        if(e.rain)Hair02::rain=!Hair02::rain.load();
        const bool leavingMotion=walking||puppet;
        if(e.refresh){
            hideAt=-1;
            if(gamepad.open)slider(e.step);
            else Hair02::dismiss();
        }
        bool moved=e.step&&gamepad.page==Page::Pose;
        if(preferences&&e.refresh){
            if(e.reset||moved)preferences->pose=target;
            preferences->row=gamepad.hairPage;preferences->personRow=gamepad.personPage;
            preferences->faceRow=gamepad.facePage;
            preferences->save(locked,brow,sound.profile,limits);
        }
        if(moved&&leavingMotion&&pose==target)transitionTo(pose,Walk::transition);
        if(pose!=target&&(now>=next||moved)){
            constexpr float poseInterval=.095f;
            transitionTo(pose+(target>pose?1:-1),leavingMotion?Walk::transition:poseInterval);
            next=now+blendDuration;
        }
        if(e.mode||e.drop){
            setMode(e.drop?0:walking?1:puppet&&!puppet->frozen?2:0);
            if(!gamepad.open){
                Hair02::notice.store({Page::Mode,uint8_t(walking?2:puppet&&puppet->frozen?1:0)});
                hideAt=now+noticeDuration();
            }
        }else if(e.jump){
            if(!walking)startWalk(Jump::entry);
            walk.requestJump();
        }
        if(gamepad.open&&(e.jump||e.mode||e.drop))slider(0);
        mouth=locked;
    }
    void update(const FrameInput& input,const Grip* hands,double stepSeconds){
        restorePreferences();
        if(preferences){
            preferences->collectCharacter();
            if(preferences->faces.collect(preferences->recipe)){
                if(preferences->faces.status==Hair02::FaceStatus::Removed)
                    preferences->save(locked,brow,sound.profile,limits);
                if(gamepad.open&&gamepad.page>=Hair02::Page::Generate)slider(0);
            }
        }
        const double now=input.time; // UI deadlines stay on the real clock.
        const double dt=frameClock.advance(input.frameId,stepSeconds);
        XINPUT_STATE state{};bool found=false;
        if(input.focused)for(DWORD i=0;i<XUSER_MAX_COUNT;i++)
            if(XInputGetState(i,&state)==ERROR_SUCCESS){found=true;break;}
        if(hideAt>=0&&now>=hideAt){Hair02::dismiss();hideAt=-1;}
        if(found)sample(state.Gamepad,now);
        else {if(preferences)preferences->faces.cancel();gamepad.disconnect();Hair02::dismiss();mouth=locked;target=pose;}
        Grip rigid[2]={hands[0],hands[1]};
        const bool frozen=puppet&&puppet->frozen;
        if(walking&&!mouth)mouth=20;
        // Latch a single worker result for the eye pivots and skinning.
        auto& character=Hair02::model->character;
        auto shape=character.ready.load();
        if(shape!=character.live.load())character.live.store(shape);
        const auto recipe=shape?shape->recipe:Hair02::CharacterRecipe{};
        auto eyeCenter=[&](int side){
            auto c=recipe.eyeCenter(side);
            return Vec(float(c.x/1000),float(c.y/1000),float(c.z/1000));
        };
        const Vec centre=metric*eyeCenter(0);
        const Vec facePoints[9]={{-.071f,1.653f,-.051f},{.071f,1.653f,-.051f},
            {-.042f,1.65f,-.119f},{.042f,1.65f,-.119f},{0,1.601f,-.139f},
            {-.074f,1.698f,-.049f},{.074f,1.698f,-.049f},
            eyeCenter(-1)+Vec(0,0,-.014f),eyeCenter(1)+Vec(0,0,-.014f)};
        const Tr headBefore=lastBody[3];
        for(int h=0;h<2;h++){
            auto& pin=pinch[h];
            if(!(hands[h].pressure>0)){pin.part=-1;continue;}
            if(pin.part<0){
                Vec localPoint=headBefore.invXform(hands[h].p)-base(pose);
                float best=.075f;
                for(int k=0;k<9;k++){
                    float d=(localPoint-metric*facePoints[k]).length();
                    if(d<best){best=d;pin={k,localPoint};}
                }
                if(pin.part>=7){eyeTouch=float(phase);blinkAt=eyeTouch+1.8f+random01()*2.f;}
            }

        }
        if(puppet)puppet->step(input.focused?float(dt):0.f,rigid);
        if(input.focused)phase+=dt;
        const float t=float(phase);
        const Vec root=base(pose);
        shift=puppet?puppet->transform(0).getOrigin()-root-metric*Vec(0,.985f,0):Vec(0,0,0);
        cycle+=input.focused?float(dt)/duration:0.f;
        if(cycle>=1.f){cycle-=1.f;duration=4.05f+1.24f*random01();strength=.71f+.29f*random01();}
        const bool inhale=cycle<.39f;
        const float progress=inhale?cycle/.39f:std::min(1.f,(cycle-.39f)/.53f);
        const float flow=std::max(0.f,std::sin(3.14159265f*progress))*strength;
        const float breath=(.5f+(inhale?-.5f:.5f)*std::cos(3.14159265f*progress))*strength;
        if(t>swallowAt+.84f)swallowAt=t+8.f+random01()*17.f;
        Tr delta[channels];
        for(int i=0;i<countBones;i++)delta[i]=puppet?puppet->delta(i):Tr::getIdentity();
        if(walking){
            walk.animate(found?state.Gamepad:XINPUT_GAMEPAD{},input.focused?float(dt):0.f,delta);
            shift=walk.location;
        }else if(!puppet){
            const Vec pivot=root+anchors[pose][2];
            Tr nod=at(pivot)*Tr(btQuaternion(Vec(1,0,0),.014f*(breath-.5f)))*at(-pivot);
            delta[2]=delta[3]=nod;
        }
        blend(delta,input.focused?float(dt):0.f);
        for(int i=0;i<countBones;i++)lastBody[i]=delta[i];
        const Vec viewer(input.head.p.x,input.head.p.y,input.head.p.z);
        const Vec local=delta[3].invXform(viewer)-root-centre;
        const float distance=local.length();
        auto listener=input.head.q;
        btQuaternion facing(listener.x,listener.y,listener.z,listener.w);
        Vec source=delta[3]*(root+metric*Vec(0,1.63f,-.155f))-viewer;
        float pan=facing.length2()>.1f?source.dot(quatRotate(facing.normalized(),Vec(1,0,0)))/std::max(.28f,source.length()):0.f;
        sound.play(!sound.profile||!input.focused?0.f:flow*(inhale?.79f:1.f)/(1.f+source.length2()*1.65f),inhale,pan);
        const float focus=std::clamp((-local.z()/std::max(.10f,distance)-.30f)*3.f,0.f,1.f);
        for(int i=0;i<2;i++){
            const Vec eye=eyeCenter(i?1:-1);
            const float x=eye.x();
            const Vec c=root+metric*eye;
            const float depth=std::max(.22f,-local.z());
            const float follow=1.f-std::exp(-float(dt)*11.f);
            yaw[i]+=follow*(focus*std::clamp(std::atan2(metric*x-local.x(),depth),-.445f,.445f)-yaw[i]);
            pitch[i]+=follow*(focus*std::clamp(std::atan2(local.y(),depth),-.29f,.31f)-pitch[i]);
            delta[21+i]=delta[3]*at(c)*Tr(btQuaternion(Vec(0,1,0),yaw[i])*btQuaternion(Vec(1,0,0),pitch[i]))*at(-c);
            delta[29+i]=delta[3]*at({(i?-.00132f:.00132f)*(inhale?flow:0.f),0,inhale?.00092f*flow:0.f});
            float a=std::clamp((t-swallowAt-(i?0.f:.19f))/.58f,0.f,1.f);
            float wave=std::sin(3.14159265f*a);
            delta[32+i]=delta[2]*at({0,.007f*wave*wave,-.0058f*wave*wave});
        }
        delta[31]=delta[3]*at({0,!mouth&&!inhale?-.0028f*flow:0.f,0});
        for(int k=0;k<4;k++){
            int child=k<2?8+6*k:5+6*(k-2);
            float bend=delta[child].getRotation().angleShortestPath(delta[parent[child]].getRotation());
            if(k>=2)bend+=.18f*pose;
            delta[34+k]=delta[child]*at({0,0,(k<2?.002f:-.0025f)*std::min(1.f,bend)});
        }
        // Keep the R17A channel numbering without simulating the retired braid.
        for(int i=countBones;i<rigBones;i++)delta[i]=delta[3];
        if(t>blinkAt+.205f)blinkAt=t+1.25f+random01()*4.7f;
        if(t>browAt+.76f){browAt=t+2.f+random01()*6.f;browMotion=(random01()-.33f)*.004f;}
        float blink=std::clamp(std::min((t-blinkAt)/.075f,(blinkAt+.205f-t)/.13f),0.f,1.f);
        const float contact=t-eyeTouch;
        if(contact>=0&&contact<.53f){
            float beat=contact<.255f?contact:contact-.255f;
            blink=std::clamp(std::min(beat/.061f,(.207f-beat)/.146f),0.f,1.f);
        }
        blink=blink*blink*(3-2*blink);
        Hair02::lidClosure=blink;
        const float lift=std::sin(3.14159f*std::clamp((t-browAt)/.76f,0.f,1.f));
        for(int i=0;i<2;i++){
            const float offset=brow==1?.0045f:brow==2?-.003f:brow==3&&!i?.005f:brow==4&&i?.005f:0.f;
            float curious=walking?(i?.0006f:.0024f):0.f;
            const float travel=offset+(brow==0?curious+lift*lift*browMotion:0.f);
            Hair02::browTravel[i]=travel;
            delta[25+i]=delta[3]*at({0,travel,0});
            Vec center=root+centre;
            delta[27+i]=delta[3]*at(center)*Tr(btQuaternion(Vec(1,0,0),blink*(i?.25f:-.63f)))*at(-center);
        }
        // The skinned thorax drives both masses, including during a jump.
        delta[23]=delta[1]*at({0,.0047f*breath,-.007f*breath});
        delta[24]=delta[3]*at({0,mouth==3?.0025f:0.f,mouth?-.001f:0.f});
        Vec goal[6]={{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0}};
        if(frozen)for(int k=0;k<6;k++)goal[k]=stretch[k];
        float opening=frozen?jaw:0.f;
        for(int h=0;h<2;h++){
            auto& pin=pinch[h];int k=pin.part;
            if(k<0)continue;
            Vec pull=delta[3].invXform(hands[h].p)-root-pin.start;
            if(k>=7)continue;
            if(k==4)opening=hands[h].pressure*std::clamp(-pull.y()*11.f,0.f,.425f);
            else{
                if(k>4)--k;
                float cap=k>=4?Hair02::Scalp::upperEarTravel:k<2?Hair02::Scalp::lowerEarTravel:.021f;
                goal[k]=pull*(hands[h].pressure*cap/std::sqrt(cap*cap+pull.length2()));
            }
        }
        float damping=1.f-std::exp(-float(dt)*27.f);
        for(int k=0;k<6;k++){
            stretch[k]+=(goal[k]-stretch[k])*damping;
            delta[k<4?38+k:39+k]=delta[3]*at(stretch[k]);
        }
        jaw+=(opening-jaw)*damping;
        if(jaw>.006f||pinch[0].part==4||pinch[1].part==4){
            int level=std::clamp(int(jaw*7.f/.425f+.5f),0,7);
            mouth=level==0?0u:level==7?12u:unsigned(13+level);
            delta[24]=delta[31]=delta[3];
        }
        Vec hinge=root+metric*Vec(0,1.66f,-.057f);
        delta[42]=delta[3]*at(hinge)*Tr(btQuaternion(Vec(1,0,0),-(!mouth&&!inhale?.013f*flow:0.f)))*at(-hinge);
        // The old panel channels are unused in the packed body rig.
        for(int i=45;i<249;i++)delta[i].setIdentity();
        const Vec head=delta[3]*(root+anchors[pose][3]);
        Vec move=hadHead?head-previousHead:Vec(0,0,0);
        previousHead=head;hadHead=true;
        for(int k=0;k<6;k++){
            const float h=input.focused?float(dt):0.f;
            if(h>0){
                if(move.length2()<.01f)lockOffset[k]-=move*(.52f+.12f*(k%3));
                else lockOffset[k].setZero();
                Vec gravity=Vec(0,-1,0)-delta[3].getBasis()*Vec(0,-1,0);
                lockSpeed[k]+=(gravity*3.2f-lockOffset[k]*(180.f+35.f*(k%3)))*h;
                lockSpeed[k]*=std::exp(-12.f*h);
                lockOffset[k]+=lockSpeed[k]*h;
                if(lockOffset[k].length2()>.0004f)lockOffset[k]=lockOffset[k].normalized()*.02f;
            }
            delta[249+k]=at(lockOffset[k])*delta[3];
        }
        for(int bank=0;bank<2;bank++){
            Vec p=base(bank?0:pose);
            for(int i=0;i<channels;i++){
                Tr d=at(-p-shift)*delta[i]*at(p);
                auto q=d.getRotation();auto v=d.getOrigin();
                // SceneAnimation mirrors glTF Z on both sides of each bone matrix.
                auto& node=live[1+bank*channels+i];
                node.pose.p={v.x(),v.y(),-v.z()};node.pose.q={-q.x(),-q.y(),q.z(),q.w()};
            }
        }
    }
    nlohmann::json snapshot(const FrameInput& in)const{
        using J=nlohmann::json;
        auto poseJson=[](const Pose& a){return J::array({a.p.x,a.p.y,a.p.z,a.q.x,a.q.y,a.q.z,a.q.w});};
        J j={{"asset","Lara17"},{"breathProfile",sound.profile},{"padPage",unsigned(gamepad.page)},{"frame",in.frameId},{"time",in.time},{"phase",phase},
             {"stance",walk.stance},{"jump",walk.jump.active},{"jumpTime",walk.jump.time},{"heightBlend",walk.level},{"toes",walk.toes},{"turnSpeed",walk.turnSpeed},
             {"look",walk.look},{"tilt",walk.tilt},{"heading",walk.heading},{"stride",walk.stride},{"outfit","none"},{"brow",brow},{"limits",limits},{"sample",pose},{"viseme",mouth},{"head",poseJson(in.head)},{"layout","metres xyz quaternion xyzw"},
             {"mode",walking?"walk":!puppet?"pose":puppet->frozen?"freeze":"ragdoll"},
             {"rootShift",{shift.x(),shift.y(),shift.z()}}};
        if(auto h=Hair02::model){
            unsigned level=Hair02::density.load(),lift=Hair02::relief.load();
            j["hair02"]={{"level",level},{"roots",h->hair.drawCount(level)},
                {"chaos",Hair02::chaos.load()},{"curlCorrection",Hair02::curlCorrection.load()},
                {"relief",lift},{"reliefScale",Hair02::HairStyle::reliefScale(lift)},{"puff",Hair02::puff.load()},
                {"referenceMetres",h->hair.cut(Hair02::lengthMode.load())},
                {"segments",Hair02::Scalp::grids[Hair02::resolution.load()]-1},
                {"nominalMicrons",Hair02::Scalp::gauges[Hair02::gauge.load()]},
                {"hue",Hair02::colour.hue.load()},{"shade",Hair02::colour.shade.load()},
                {"variation",Hair02::colour.variation.load()},{"pattern",Hair02::colour.coherence.load()},
                {"gloss",Hair02::colour.gloss.load()},{"exposure",Hair02::colour.exposure.load()},
                {"guides",Hair02::GuideBank::sizes[Hair02::guideLevel.load()]},{"clip",Hair02::HairStyle::choices[Hair02::hairstyle.load()].key},{"length",Hair02::lengthMode.load()},
                {"wind",Hair02::wind.load()},{"wet",Hair02::rain.load()}};
        }
        for(size_t i=1;i<live.size();i++)j["skinLocalMirrorZ"].push_back(poseJson(live[i].pose));
        for(int i=0;i<countBones;i++){
            Vec v=base(pose)+anchors[pose][i];auto q=btQuaternion::getIdentity();
            if(puppet||walking||blendProgress<1){auto d=lastBody[i];v=d*v;q=d.getRotation();}
            j["worldJointDeltaRotation"][names[i]]={v.x(),v.y(),v.z(),q.x(),q.y(),q.z(),q.w()};
        }
        return j;
    }
    void append(RenderScene& scene)const{
        for(const auto& part:parts){
            RenderObject o{};
            o.mesh=part.mesh+(part.group==1?unsigned(pose):part.group==2?mouth:0u);
            o.material=part.material;o.flags=DynamicObject|NoCollision|DeformedObject;
            o.id=0x4c090000u+uint32_t(&part-parts.data());
            auto p=base(part.group==3?0:pose)+shift;
            o.current.p={p.x(),p.y(),p.z()};
            o.previous=o.current;scene.objects.push_back(o);
        }
        scene.count=uint32_t(scene.objects.size());
    }
};
}

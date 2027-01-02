#pragma once
#include "Assets.h"
#include "../core/HairScene.h"
#include "../core/GarmentFit.h"
#include "LaraWalk.h"
#include "LaraPad.h"
#include "LaraSurface.h"
#include "StreetWeave.h"
#include "LaraBreath.h"
#include <nlohmann/json.hpp>
#include <chrono>
#include <cstring>
#include <fstream>
#include <cmath>
#include <numbers>

namespace OASIS::Social::Review {
struct Part { uint32_t mesh,material,group,kit,mesh18=0; };
// Published once by BuildStreet before the render thread starts.
inline std::vector<Part> parts;
inline bool hasLara18=false;
inline std::vector<SceneNode> live;
inline void Load(SceneData& s,const std::filesystem::path& path,const std::filesystem::path& local={}){
    // Hair02 exports copies of the original streams with only packed vertices
    // replaced. Keep the original rig, indices, skin bindings and outfit IDs.
    auto exported=local/L"OASIS"/L"Hair02"/L"Characters"/L"Lara18"/L"Lara18";
    std::vector<unsigned char> alternate;
    auto loadExport=[&](const std::filesystem::path& source){
        std::error_code error;
        auto size=std::filesystem::file_size(source,error);
        if(error||!size)return false;
        exported.replace_extension(source.extension());
        if(std::filesystem::file_size(exported,error)!=size||error)return false;
        std::ifstream in(exported,std::ios::binary);
        alternate.resize(size_t(size));
        return bool(in.read(reinterpret_cast<char*>(alternate.data()),std::streamsize(size)));
    };
    auto rigFile=path;rigFile.replace_extension(".rig");
    hasLara18=!local.empty()&&loadExport(rigFile);
    if(hasLara18){
        std::ifstream original(rigFile,std::ios::binary);
        std::vector<unsigned char> bytes(alternate.size());
        hasLara18=original.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(bytes.size()))
                  &&bytes==alternate&&loadExport(path);
    }
    parts.clear();
    Walk::beginSkin();
    auto hair=std::make_shared<Hair02::Layout>();
    for(float mass:segmentMass)hair->mass+=mass;
    hair->chestOmega=Jump::Chest::omega;
    Hair02::dismiss();
    std::ifstream file(path,std::ios::binary);
    auto read=[&](void* p,size_t bytes,bool vertices=false)->const unsigned char*{
        if(!file.read(static_cast<char*>(p),std::streamsize(bytes)))throw AssetImportError("Missing or truncated Lara17.bin");
        if(!hasLara18)return nullptr;
        const auto end=size_t(file.tellg());
        if(end<bytes||end>alternate.size()){hasLara18=false;return nullptr;}
        const auto other=alternate.data()+end-bytes;
        if(!std::memcmp(p,other,bytes))return nullptr;
        // A different header or index buffer invalidates the entire export.
        if(!vertices){hasLara18=false;return nullptr;}
        return other;
    };
    auto word=[&](){uint32_t x;read(&x,4);return x;};
    auto check=[](bool ok){if(!ok)throw AssetImportError("Invalid Lara17.bin");};
    check(word()==0x4137314cu);
    std::ifstream rig(rigFile,std::ios::binary);
    auto take=[&](void* data,size_t n){check(bool(rig.read(static_cast<char*>(data),std::streamsize(n))));};
    uint32_t magic;take(&magic,4);check(magic==0x41373152u);
    for(auto& row:anchors){
        for(auto& a:row){
            float v[3];take(v,sizeof(v));a=metric*Vec(v[0],v[1],v[2]);
        }
        rig.seekg(std::streamoff(rigBones-countBones)*3*sizeof(float),std::ios::cur);
        check(bool(rig));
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
    Hair02::Fit::Mannequin fit;
    bool facial=false;
    for(;;){
        uint8_t group;read(&group,1);
        if(group==254){
            check(!facial);facial=true;
            auto side=path;side.replace_extension(".face");
            file.close();file.open(side,std::ios::binary);
            if(hasLara18)hasLara18=loadExport(side);
            check(word()==0x41373146u);
            continue;
        }
        if(group==255){check(facial);break;}
        const unsigned kit=group>>2;group&=3;
        check((!kit||(kit<=2&&group<2))&&parts.size()<256);
        uint8_t color[4];read(color,4);
        const auto nv=word(),ni=word();
        check(nv && nv<=65535 && ni && ni<=600000 && ni%3==0);
        // The old groom and the baked outfits are embedded in both streams.
        // Seek past their payloads before decoding indices, skin or materials.
        const auto rgb=(unsigned(color[0])<<16)|(unsigned(color[1])<<8)|color[2];
        const bool retired=!group&&(
            (rgb==0x301911&&(nv==28226||nv==52480||nv==54388||nv==5040))||
            (rgb==0x1d100e&&(nv==13504||nv==376||nv==1216))||
            (rgb==0x532e1d&&(nv==8928||nv==8736))||nv==34428);
        if(kit||retired){
            uint32_t count;take(&count,4);check(count==nv);
            rig.seekg(std::streamoff(nv)*8,std::ios::cur);
            file.seekg(std::streamoff(ni)*2+std::streamoff(nv)*9*(group==1?9:1),std::ios::cur);
            check(bool(file)&&bool(rig));
            continue;
        }
        std::vector<uint16_t> idx(ni);read(idx.data(),ni*2);
        for(auto i:idx)check(i<nv);
        parts.push_back({uint32_t(m.ranges.size()),uint32_t(s.materials.size()),group,kit});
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
        const unsigned boneStart=group==3?unsigned(channels):0u;
        s.materials.push_back(material);s.materialNames.emplace_back("Social / Lara 09");
        const unsigned samples=group==1?9u:group==2?21u:1u;
        const size_t stride=size_t(nv)*9;
        std::vector<unsigned char> packed(stride*samples);
        const auto other=read(packed.data(),packed.size(),true);
        // Keep each set of pose/viseme samples contiguous. Only changed
        // blocks need a second set of mesh ranges.
        const unsigned variants=other?2*samples:samples;
        size_t first=m.vertices.size();
        for(unsigned variant=0;variant<variants;++variant){
            if(variant==samples){
                parts.back().mesh18=uint32_t(m.ranges.size());
                first=m.vertices.size();
            }
            const unsigned j=variant%samples;
            const auto data=(variant<samples?packed.data():other)+j*stride;
            if(!variant&&group<3&&rgb==0xb87956){
                auto decode=[&](const unsigned char* sample){
                    std::vector<Hair02::V> points(nv);
                    for(unsigned k=0;k<nv;k++){
                        int16_t v[3];std::memcpy(v,sample+9*k,6);
                        points[k]={v[0]*metric/16000.f,v[1]*metric/16000.f,v[2]*metric/16000.f};
                    }
                    return points;
                };
                auto& points=fit.skin[group];
                points=decode(data);
                if(group==0){
                    if(other)fit.alternate=decode(other);
                    for(const auto& v:skin){
                        unsigned bone=v.joints.x;
                        fit.joint.push_back(bone);
                        hair->distalArm.push_back(bone==8||bone==9||bone==14||bone==15);
                    }
                }
                hair->body[group]={uint32_t(m.ranges.size()),variants,samples};
                hair->add(skinIndex,group,points,idx);
                // Feet and palms are mirrored. Retain one side in joint space.
                if(group<2)for(unsigned k=0;k<nv;++k){
                    const auto& w=skin[k].weights;
                    const auto& joints=skin[k].joints;
                    if(w.x<std::max({w.y,w.z,w.w}))continue;
                    float thigh=joints.x==4?w.x:joints.y==4?w.y:joints.z==4?w.z:joints.w==4?w.w:0.f;
                    auto v=points[k];
                    Walk::sampleSkin({float(v.x),float(v.y),float(v.z)},joints.x,thigh);
                }
                auto& sites=hair->chest[group];
                for(unsigned k=0;k<nv;k++){
                    const auto& w=skin[k].weights;
                    const auto& joint=skin[k].joints;
                    float influence=(joint.x==23?w.x:0)+(joint.y==23?w.y:0)+
                                    (joint.z==23?w.z:0)+(joint.w==23?w.w:0);
                    if(influence<=0)continue;
                    int16_t x;std::memcpy(&x,data+9*k,sizeof x);
                    sites.push_back({k,x*metric/16000.f,influence});
                }
            }
            MeshRange r{};
            r.firstVertex=uint32_t(m.vertices.size());r.firstIndex=uint32_t(m.indices.size());
            r.firstMeshlet=uint32_t(m.meshlets.size());
            for(size_t k=0;k<stride;k+=9){
                int16_t p[3];int8_t n[3];
                std::memcpy(p,data+k,6);std::memcpy(n,data+k+6,3);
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
    auto& wardrobe=hair->wardrobe;
    wardrobe.read(path,hair->sizes);
    wardrobe.firstMesh=unsigned(m.ranges.size());
    BrumeWeave weave,ribbed;
    ribbed.ribbed=true;
    BrumeWeave shirts,jeans;
    shirts.collection=StreetWeave::shirts;
    jeans.collection=StreetWeave::jeans;
    auto materialPath=path;materialPath.replace_extension(".materials.json");
    std::ifstream settings(materialPath);
    nlohmann::json tuning;
    if(settings)settings>>tuning;
    const nlohmann::json defaults={{"compliance",1.f},{"breakWorkJm2",nullptr}};
    for(auto& outfit:wardrobe.outfits){
        if(!tuning.is_null()){
            outfit.tapeModulus/=tuning.value("elasticTapeCompliance",1.f);
            check(std::isfinite(outfit.tapeModulus)&&outfit.tapeModulus>0);
        }
        for(unsigned part=0;part<2;part++){
            auto& swatch=outfit.swatch[part];
            if(part&&outfit.split==outfit.vertices.size())continue;
            if(!tuning.is_null()){
                const auto& materials=tuning.at("materials");
                // New swatches also work with an earlier local settings file.
                const auto& name=swatch.name;
                const bool street=name=="denim"||name=="cord"||name=="cable";
                const auto& cloth=street&&!materials.contains(name)?defaults:
                    materials.at(name=="stretch"&&!materials.contains(name)?"rib":name);
                float flexibility=tuning.at("compliance").get<float>()*cloth.at("compliance").get<float>();
                check(std::isfinite(flexibility)&&flexibility>0);
                for(auto& c:swatch.tensor)c/=flexibility;
                if(!cloth.at("breakWorkJm2").is_null()){
                    swatch.breakWork=cloth.at("breakWorkJm2").get<float>();
                    check(swatch.breakWork>0&&std::isfinite(swatch.breakWork));
                }
            }
        }
    }
    fit.apply(*hair,hasLara18);
    // The detailed meshes are shared by all combinations. Tops precede
    // bottoms so every draw address is relative to the selected top.
    for(unsigned slot=0;slot<wardrobe.firstVertex.size();slot++){
        const unsigned part=unsigned(slot>=Hair02::topCount);
        const unsigned source=part?Hair02::bottomSource[slot-Hair02::topCount]:slot;
        const auto& outfit=wardrobe.outfits[source];
        const auto& design=Hair02::tops[source];
        MeshRange r{};
        r.firstVertex=uint32_t(m.vertices.size());r.firstIndex=uint32_t(m.indices.size());
        r.firstMeshlet=uint32_t(m.meshlets.size());
        wardrobe.firstVertex[slot]=r.firstVertex;
        parts.push_back({uint32_t(m.ranges.size()),uint32_t(s.materials.size()),0,slot+1});
        AssetMaterial material{};
        material.doubleSided=1;
        const bool ribs=source==3||source==5||source==7||design.topOnly;
        if(design.street)(part?jeans:shirts).bind(s,material);
        else (ribs?ribbed:weave).bind(s,material);
        auto channel=[&](unsigned bit){return std::pow(float((design.color>>bit)&255)/255.f,2.2f);};
        material.colorRoughness={channel(16),channel(8),channel(0),material.colorRoughness.w};
        s.materials.push_back(material);s.materialNames.emplace_back(design.label);
        // Keep the same pattern order as FabricData, including the
        // intermediate sections along rounded free edges.
        auto begin=part?outfit.firstFaces:0u;
        auto end=part?unsigned(outfit.indices.size()/3):outfit.firstFaces;
        for(unsigned i=begin;i<end;i++){
            const auto first=uint32_t(m.vertices.size());
            for(unsigned j=0;j<6;j++){
                auto a=outfit.vertices[outfit.indices[3*i+j%3]].start;
                Vertex v{};v.position={a[0],a[1],a[2]};
                auto uv=outfit.yarnUV[3*i+j%3];
                v.normal={0,1,0};v.uv={uv[0],uv[1]};
                m.vertices.push_back(v);m.skin.emplace_back();
            }
            for(unsigned k:{0u,1u,2u,3u,5u,4u})m.indices.push_back(first+k);
            for(unsigned k=0;k<3;k++)if(outfit.rim[i]&(1u<<k)){
                unsigned a=first+k,b=first+(k+1)%3;
                auto wall=[&](unsigned u,unsigned v,unsigned x,unsigned y){
                    for(auto id:{u,x,y,u,y,v})m.indices.push_back(id);
                };
                unsigned u=a,v=b;
                {
                    // Continue the knit across each quarter-circle and
                    // mirror at the equator, where the two skins meet.
                    const auto A=m.vertices[a].uv,B=m.vertices[b].uv,C=m.vertices[first+(k+2)%3].uv;
                    float dx=B.y-A.y,dy=A.x-B.x;
                    float len=std::hypot(dx,dy);
                    if(dx*(C.x-A.x)+dy*(C.y-A.y)>0){dx=-dx;dy=-dy;}
                    constexpr unsigned sections=Hair02::Outfit::rimSections;
                    for(unsigned j=0;j<sections;j++){
                        unsigned x=uint32_t(m.vertices.size());
                        for(unsigned base:{a,b}){
                            Vertex rail=m.vertices[base];
                            auto id=outfit.indices[3*i+base-first];
                            float angle=std::numbers::pi_v<float>*std::min(j+1,sections-j)/(sections+1);
                            // Same nine repeats per metre as the knit in Cut.
                            float repeat=BrumeWeave::repeatsPerMetre;
                            float scale=len>0?angle*outfit.vertices[id].radius*repeat/len:0;
                            rail.uv.x+=dx*scale;rail.uv.y+=dy*scale;
                            m.vertices.push_back(rail);m.skin.emplace_back();
                        }
                        wall(u,v,x,x+1);
                        u=x;v=x+1;
                    }
                }
                wall(u,v,a+3,b+3);
            }
        }
        FinishRange(m,r);
        m.ranges.push_back(r);m.motions.push_back({0u,0u,uint32_t(channels)});m.deformations.emplace_back();
    }
    live=s.nodes;s.liveNodePoses=&live;
    check(rig.peek()==std::char_traits<char>::eof());
    check(!parts.empty());m.skin.resize(m.vertices.size());
    for(auto region:hair->body)check(region.variants>0);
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
    unsigned look=0;
    bool visible(unsigned layer)const{
        return !layer||layer==1+look%Hair02::topCount||
               layer==1+Hair02::topCount+look/Hair02::topCount;
    }
    bool walking=false;
    Walk walk;
    Tr lastBody[countBones];
    Controls(){for(auto& d:lastBody)d.setIdentity();}
    // A reference pose can replace the leg mesh. Express the last visible
    // skeleton in the new bind frame before easing toward the new pose.
    Tr departure[countBones];
    float blendProgress=1,blendDuration=Walk::transition;
    void transitionTo(int nextPose,float duration){
        for(int i=0;i<countBones;i++){
            auto rotation=lastBody[i].getRotation();
            if(pose!=nextPose&&(i==4||i==5||i==10||i==11)){
                auto link=[&](int p){return (anchors[p][i+1]-anchors[p][i]).normalized();};
                rotation*=shortestArcQuat(link(nextPose),link(pose));
            }
            departure[i]=Tr(rotation,lastBody[i]*(base(pose)+anchors[pose][i]));
        }
        pose=nextPose;blendProgress=0;blendDuration=duration;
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
    void startWalk(float duration=Walk::transition){
        if(puppet){
            auto here=puppet->transform(0).getOrigin()-base(0);
            walk.location={here.x(),0,here.z()};
        }
        transitionTo(0,duration);
        puppet.reset();target=0;walking=true;
        walk.velocity.setZero();walk.acceleration.setZero();walk.weight=0;
        walk.turnSpeed=walk.steerTime=walk.hold=0;
        walk.edge=walk.steerEdge=0;walk.toePivot=false;
        for(auto& c:walk.feet)c=Walk::Contact{};
        for(auto& c:walk.knees)c=Walk::Contact{};
        for(auto& c:walk.hands)c=Walk::Contact{};
        walk.supportLift=0;
    }
    void freeze(){
        puppet=std::make_unique<Puppet>(pose);
        puppet->adopt(lastBody);
        puppet->setLimits(limits);
        blendProgress=1;walking=false;
    }
    bool redress=false,lara18=false;
    struct Pinch {int part=-1;Vec start{0,0,0};};
    Pinch pinch[2];
    Vec stretch[6]{{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0}};
    float jaw=0,eyeTouch=-2.f;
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
    void notify(Hair02::Page page,Hair02::Axis axis,double now,bool unavailable=false){
        using Hair02::Page;
        unsigned h=0,v=0;
        switch(page){
        case Page::Style:h=look%Hair02::topCount;v=look/Hair02::topCount;break;
        case Page::Breath:v=sound.profile;break;
        case Page::Face:h=locked;v=brow;break;
        case Page::Weather:h=Hair02::wind.load();v=Hair02::rain.load();break;
        case Page::Posture:h=target;v=limits;break;
        case Page::Character:h=lara18;v=unavailable;break;
        case Page::Mode:h=walking;break;
        default:return;
        }
        Hair02::notice.store({page,axis,uint8_t(h),uint8_t(v)});
        hideAt=now+noticeDuration();
    }
    void sample(const XINPUT_GAMEPAD& pad,double now){
        using Hair02::Page;
        using Hair02::Axis;
        const auto shown=Hair02::notice.load().page;
        const auto e=gamepad.read(pad.wButtons,shown<Page::Count);
        if(e.telemetry)++Hair02::telemetryEdges;
        if(e.reset){
            puppet.reset();walking=false;walk=Walk{};locked=0;target=pose=0;brow=0;
            blendProgress=1;mouth=0;next=0;
            for(auto& pin:pinch)pin=Pinch{};
            for(auto& d:lastBody)d.setIdentity();
            redress=true;
            notify(Page::Style,Axis::Both,now);
            return;
        }
        const bool leavingMotion=walking||puppet;
        if(e.lr||e.ud)switch(e.page){
        case Page::Character:
            if(hasLara18&&lara18!=(e.lr>0)){
                lara18=e.lr>0;
                redress=true;
            }
            break;
        case Page::Style:
            look=Hair02::pairIndex(LaraPad::cycle(look%Hair02::topCount,e.lr,Hair02::topCount),
                                   LaraPad::cycle(look/Hair02::topCount,e.ud,Hair02::bottomCount));
            break;
        case Page::Breath:
            sound.profile=LaraPad::cycle(sound.profile,e.ud,BreathSound::profiles+1);
            break;
        case Page::Face:
            locked=LaraPad::cycle(locked,e.lr,14);
            brow=LaraPad::cycle(brow,e.ud,5);
            break;
        case Page::Weather:
            if(e.lr)Hair02::wind=e.lr>0;
            if(e.ud)Hair02::rain=e.ud>0;
            break;
        case Page::Posture:
            if(e.lr){
                puppet.reset();walking=false;walk=Walk{};
                target=LaraPad::cycle(target,e.lr,int(std::size(anchors)));
            }
            if(e.ud){limits=e.ud>0;if(puppet)puppet->setLimits(limits);}
            break;
        default:break;
        }
        if(pose!=target&&(now>=next||(e.lr&&e.page!=Page::Character))){
            constexpr float poseInterval=.095f;
            transitionTo(pose+(target>pose?1:-1),leavingMotion?Walk::transition:poseInterval);
            next=now+blendDuration;
        }
        if(e.show){
            const bool h=e.lr!=0,v=e.ud!=0;
            notify(e.page,h==v?Axis::Both:h?Axis::Horizontal:Axis::Vertical,now,
                   e.page==Page::Character&&e.lr>0&&!hasLara18);
        }
        if(e.mode){
            if(walking)freeze();else startWalk();
            notify(Page::Mode,Axis::Both,now);
        }else if(e.jump){
            if(!walking)startWalk(Jump::entry);
            walk.requestJump();
        }
        mouth=locked;
    }
    void update(const FrameInput& input,const Grip* hands,double stepSeconds){
        const double now=input.time; // UI deadlines stay on the real clock.
        const double dt=frameClock.advance(input.frameId,stepSeconds);
        XINPUT_STATE state{};bool found=false;
        if(input.focused)for(DWORD i=0;i<XUSER_MAX_COUNT;i++)
            if(XInputGetState(i,&state)==ERROR_SUCCESS){found=true;break;}
        if(hideAt>=0&&now>=hideAt){Hair02::dismiss();hideAt=-1;}
        if(found)sample(state.Gamepad,now);
        else {gamepad.disconnect();Hair02::dismiss();mouth=locked;target=pose;}
        Grip rigid[2]={hands[0],hands[1]};
        const bool frozen=bool(puppet);
        if(walking&&!mouth)mouth=20;
        const Vec facePoints[9]={{-.071f,1.653f,-.051f},{.071f,1.653f,-.051f},
            {-.042f,1.65f,-.119f},{.042f,1.65f,-.119f},{0,1.601f,-.139f},
            {-.074f,1.698f,-.049f},{.074f,1.698f,-.049f},
            {-.031f,1.694f,-.143f},{.031f,1.694f,-.143f}};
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
        const Vec local=delta[3].invXform(viewer)-root-metric*Vec(0,1.69385f,-.129f);
        const float distance=local.length();
        auto listener=input.head.q;
        btQuaternion facing(listener.x,listener.y,listener.z,listener.w);
        Vec source=delta[3]*(root+metric*Vec(0,1.63f,-.155f))-viewer;
        float pan=facing.length2()>.1f?source.dot(quatRotate(facing.normalized(),Vec(1,0,0)))/std::max(.28f,source.length()):0.f;
        sound.play(!sound.profile||!input.focused?0.f:flow*(inhale?.79f:1.f)/(1.f+source.length2()*1.65f),inhale,pan);
        const float focus=std::clamp((-local.z()/std::max(.10f,distance)-.30f)*3.f,0.f,1.f);
        for(int i=0;i<2;i++){
            const float x=i?.031f:-.031f;
            const Vec c=root+metric*Vec(x,1.69385f,-.129f);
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
        if(t>blinkAt+.205f)blinkAt=t+1.25f+random01()*4.7f;
        if(t>browAt+.76f){browAt=t+2.f+random01()*6.f;browMotion=(random01()-.33f)*.004f;}
        float blink=std::clamp(std::min((t-blinkAt)/.075f,(blinkAt+.205f-t)/.13f),0.f,1.f);
        const float contact=t-eyeTouch;
        if(contact>=0&&contact<.53f){
            float beat=contact<.255f?contact:contact-.255f;
            blink=std::clamp(std::min(beat/.061f,(.207f-beat)/.146f),0.f,1.f);
        }
        blink=blink*blink*(3-2*blink);
        const float lift=std::sin(3.14159f*std::clamp((t-browAt)/.76f,0.f,1.f));
        for(int i=0;i<2;i++){
            const float offset=brow==1?.0045f:brow==2?-.003f:brow==3&&!i?.005f:brow==4&&i?.005f:0.f;
            float curious=walking?(i?.0006f:.0024f):0.f;
            delta[25+i]=delta[3]*at({0,offset+(brow==0?curious+lift*lift*browMotion:0.f),0});
            Vec center=root+metric*Vec(0,1.69385f,-.129f);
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
                float cap=k>=4?.012f:k<2?.017f:.021f;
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
        for(int bank=0;bank<2;bank++){
            Vec p=base(bank?0:pose);
            // Preserve R17A skin indices. Channel 44 ends the facial rig.
            // Leave the retired braid, panels and temple locks untouched.
            for(int i=0;i<=44;i++){
                if(i>=countBones&&i<rigBones)continue;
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
        J j={{"asset",lara18?"Lara18":"Lara17"},{"breathProfile",sound.profile},{"padPage",unsigned(gamepad.page)},{"frame",in.frameId},{"time",in.time},{"phase",phase},
             {"stance",walk.stance},{"jump",walk.jump.active},{"jumpTime",walk.jump.time},{"heightBlend",walk.level},{"toes",walk.toes},{"turnSpeed",walk.turnSpeed},
             {"look",walk.look},{"tilt",walk.tilt},{"heading",walk.heading},{"stride",walk.stride},{"outfit",Hair02::looks[look].id},{"brow",brow},{"limits",limits},{"sample",pose},{"viseme",mouth},{"head",poseJson(in.head)},{"layout","metres xyz quaternion xyzw"},
             {"mode",walking?"walk":puppet?"freeze":"pose"},
             {"rootShift",{shift.x(),shift.y(),shift.z()}}};
        for(size_t i=1;i<live.size();i++)j["skinLocalMirrorZ"].push_back(poseJson(live[i].pose));
        for(int i=0;i<countBones;i++){
            Vec v=base(pose)+anchors[pose][i];auto q=btQuaternion::getIdentity();
            auto d=lastBody[i];v=d*v;q=d.getRotation();
            j["worldJointDeltaRotation"][names[i]]={v.x(),v.y(),v.z(),q.x(),q.y(),q.z(),q.w()};
        }
        return j;
    }
    void append(RenderScene& scene){
        unsigned garments=0;
        for(const auto& part:parts){
            if(!visible(part.kit))continue;
            if(part.kit)++garments;
            RenderObject o{};
            const auto mesh=lara18&&part.mesh18?part.mesh18:part.mesh;
            o.mesh=mesh+(part.group==1?unsigned(pose):part.group==2?mouth:0u);
            o.material=part.material;o.flags=DynamicObject|NoCollision|DeformedObject;
            o.id=0x4c090000u+uint32_t(&part-parts.data());
            auto p=base(part.group==3?0:pose)+shift;
            o.current.p={p.x(),p.y(),p.z()};
            o.previous=o.current;scene.objects.push_back(o);
        }
        scene.count=uint32_t(scene.objects.size());
        // A fallen piece still has the right mesh ID. Force a fresh donning
        // once the reset pose and both parts of the selected look are submitted.
        if(redress&&garments==2){
            Hair02::reset=true;
            redress=false;
        }
    }
};
}

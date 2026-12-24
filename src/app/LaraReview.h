#pragma once
#include "Assets.h"
#include "LaraCloth.h"
#include "LaraWalk.h"
#include "LaraTalk.h"
#include "LaraSurface.h"
#include "LaraBreath.h"
#include <nlohmann/json.hpp>
#include <cstring>
#include <fstream>
#include <cmath>
#include "LaraGroom.h"
#include "LaraTextile.h"

namespace OASIS::Social::Review {
struct Part { uint32_t mesh,material,group,kit; };
// Published once by BuildStreet before the render thread starts.
inline std::vector<Part> parts;
inline std::vector<SceneNode> live;
inline void Load(SceneData& s,const std::filesystem::path& path){
    parts.clear();groom.reset();
    std::ifstream file(path,std::ios::binary);
    auto read=[&](void* p,size_t bytes){
        if(!file.read(static_cast<char*>(p),std::streamsize(bytes)))throw AssetImportError("Missing or truncated Lara20.bin");
    };
    auto word=[&](){uint32_t x;read(&x,4);return x;};
    auto check=[](bool ok){if(!ok)throw AssetImportError("Invalid Lara20.bin");};
    check(word()==0x4130324cu);
    auto rigFile=path;rigFile.replace_extension(".rig");
    std::ifstream rig(rigFile,std::ios::binary);
    auto take=[&](void* data,size_t n){check(bool(rig.read(static_cast<char*>(data),std::streamsize(n))));};
    uint32_t magic;take(&magic,4);check(magic==0x41303252u);
    for(auto& row:anchors)for(auto& a:row){
        float v[3];take(v,sizeof(v));a=metric*Vec(v[0],v[1],v[2]);
    }
    check(s.nodes.empty()&&s.bones.empty());
    std::array<uint16_t,15696> trim{};
    std::ifstream map(path.parent_path()/"Textile22.map",std::ios::binary);
    bool bindings=bool(map.read(reinterpret_cast<char*>(trim.data()),sizeof trim));
    for(auto n:trim)if(n>=11858)bindings=false;
    unsigned sleeve=0;
    s.nodes.resize(1+2*channels+(bindings?Textile::capacity:0));
    for(uint32_t j=0;j<s.nodes.size();++j){
        s.nodeOrder.push_back(j);
        if(j){BoneBinding bone{};bone.node=j;XMStoreFloat4x4(&bone.inverseBind,XMMatrixIdentity());s.bones.push_back(bone);}
    }
    live=s.nodes;s.liveNodePoses=&live;
    Surfaces surfaces;
    auto& m=s.meshes;
    m.skin.resize(m.vertices.size());
    struct PanelSource {unsigned first,count,group;std::vector<uint16_t> triangles;};
    std::vector<PanelSource> panels;
    bool facial=false;
    for(;;){
        uint8_t group;read(&group,1);
        if(group==254){
            check(!facial);facial=true;
            auto side=path;side.replace_extension(".face");
            file.close();file.open(side,std::ios::binary);
            check(word()==0x41303246u);
            continue;
        }
        if(group==255){check(facial);break;}
        const unsigned kit=group>>2;group&=3;
        check(kit<=9&&group<4 && parts.size()<256);
        uint8_t color[4];read(color,4);
        const auto nv=word(),ni=word();
        check(nv && nv<=65535 && ni && ni<=600000 && ni%3==0);
        std::vector<uint16_t> idx(ni);read(idx.data(),ni*2);
        for(auto i:idx)check(i<nv);
        parts.push_back({uint32_t(m.ranges.size()),uint32_t(s.materials.size()),group,kit});
        AssetMaterial material{};
        auto linear=[](uint8_t c){return std::pow(float(c)/255.f,2.2f);};
        material.colorRoughness={linear(color[0]),linear(color[1]),linear(color[2]),color[3]?.34f:.71f};
        material.emissionMetallic.w=color[3]?.9f:0.f;
        material.doubleSided=1;
        const unsigned code=(unsigned(color[0])<<16)|(unsigned(color[1])<<8)|color[2];
        // Restore skin at the ear rim and recess the first dark band.
        bool ear=group==2&&nv==36;
        if(ear&&(code==0x985844||code==0x733b32)){
            color[0]=0xbd;color[1]=0x83;color[2]=0x5f;
            material.colorRoughness={.57f,.29f,.20f,.51f};
        }
        const int fabric=surfaces.apply(s,material,color);
        uint32_t count;take(&count,4);check(count==nv);
        std::vector<SkinVertex> skin(nv);
        std::vector<unsigned char> raw(nv*8);size_t offset=0;
        for(auto& v:skin){
            unsigned char w[8];take(w,8);std::memcpy(raw.data()+offset,w,8);offset+=8;
            for(int a=0;a<4;a++)check(w[a]<channels);
            float sum=float(w[4]+w[5]+w[6]+w[7]);check(sum>0);
            v.joints={w[0],w[1],w[2],w[3]};
            v.weights={w[4]/sum,w[5]/sum,w[6]/sum,w[7]/sum};
        }
        bool simulated=bindings&&(((kit==2||kit==3)&&(nv==23716||nv==15696))||
            (kit==3&&nv==5879)||(kit==9&&(nv==8970||nv==4743)));
        if(simulated){
            unsigned start=nv==4743?2990+(sleeve++/2)*1581:0;
            for(unsigned i=0;i<nv;i++){
                unsigned id=kit==9?start+i/3:nv==5879?11858+i:nv==15696?trim[i]:i%11858;
                check(id<Textile::capacity);
                skin[i].joints1={0,0,0,Textile::first+id};
                skin[i].weights1={0,0,0,-22.f};
            }
        }
        const auto first=m.vertices.size();
        s.materials.push_back(material);s.materialNames.emplace_back("Social / Lara 09");
        std::vector<unsigned char> data(nv*9);
        const unsigned samples=group==1?9u:group==2?21u:1u;
        for(unsigned j=0;j<samples;++j){
            read(data.data(),data.size());
            unsigned rgb=(unsigned(color[0])<<16)|(unsigned(color[1])<<8)|color[2];
            if(!kit&&!j&&(code==0xb87956||ear))
                groom.captureAnatomy(data.data(),raw.data(),idx);
            if(!kit&&!j&&code==0xb87956)groom.sampleSkin(data.data(),idx);
            if(!kit&&!group&&groom.read(rgb,nv,data.data(),raw.data())){
                parts.pop_back();s.materials.pop_back();s.materialNames.pop_back();break;
            }
            MeshRange r{};
            r.firstVertex=uint32_t(m.vertices.size());r.firstIndex=uint32_t(m.indices.size());
            r.firstMeshlet=uint32_t(m.meshlets.size());
            for(size_t k=0;k<data.size();k+=9){
                int16_t p[3];int8_t n[3];
                std::memcpy(p,data.data()+k,6);std::memcpy(n,data.data()+k+6,3);
                Vertex v{};
                v.position={p[0]/16000.f,p[1]/16000.f,p[2]/16000.f};
                auto& a=v.position;
                if(group==2&&(code==0x983237||(code==0x501820&&nv==49))){
                    // A descending tongue bed with a shallow central groove.
                    float back=std::clamp((a.z+.143f)/.069f,0.f,1.f);
                    float mid=std::exp(-a.x*a.x/.000091f);
                    a.y-=.004f+back*.008f+mid*.0025f;
                    a.y=std::min(a.y,1.628f-back*.019f-mid*.002f);
                }
                if(group==2&&(code==0xb86061||(code==0x501820&&nv==40))){
                    if(a.y<1.624f&&a.z>-.135f)
                        a.y-=.009f*std::clamp((a.z+.135f)/.033f,0.f,1.f);
                }
                if(group==0&&nv==80&&(code==0xbd6668||code==0xaf555c)){
                    float floor=std::clamp((1.622f-a.y)/.017f,0.f,1.f);
                    a.y-=.007f*floor*std::clamp((-a.z-.048f)/.032f,0.f,1.f);
                }
                if(ear&&code!=0xbd835f){
                    float depth=std::clamp((.081f-std::abs(a.x))/.012f,0.f,1.f);
                    a.x-=std::copysign(.002f*depth,a.x);
                }
                if(code==0x4e3123&&std::abs(a.x)>.04f)a.x-=std::copysign(.004f,a.x);
                v.normal={n[0]/127.f,n[1]/127.f,n[2]/127.f};
                v.uv=j?m.vertices[first+k/9].uv:Surfaces::uv(fabric,v.position);
                auto rest=v.position;
                if(j){auto r0=m.vertices[first+k/9].position;rest={r0.x/metric,r0.y/metric,r0.z/metric};}
                if(material.unlit==62u)v.uv1={rest.x*1000.f,rest.z<-.13f?(rest.y-1.629f)*1000.f:100.f};
                v.position={a.x*metric,a.y*metric,a.z*metric};
                m.vertices.push_back(v);m.skin.push_back(skin[k/9]);
            }
            if(!j&&group==2&&code==0xb87956){
                // Remove the blind end of the old oral pocket where it crosses the pharynx.
                // Test in neutral space once, keeping the same topology for every viseme.
                size_t written=0;
                for(size_t k=0;k<idx.size();k+=3){
                    Vec mid(0,0,0);
                    for(int t=0;t<3;t++){
                        auto v=m.vertices[first+idx[k+t]].position;mid+=Vec(v.x,v.y,v.z);
                    }
                    mid/=3*metric;
                    Vec a(0,1.618f,-.075f),axis(0,-.013f,.028f);
                    float u=std::clamp((mid-a).dot(axis)/axis.length2(),0.f,1.f);
                    float clearance=.0155f-.0025f*u;
                    if((mid-a-axis*u).length2()<clearance*clearance)continue;
                    for(int t=0;t<3;t++)idx[written++]=idx[k+t];
                }
                idx.resize(written);
            }
            if(!kit&&code==0xb87956&&(group!=2||!j))
                panels.push_back({r.firstVertex,nv,group==2?0u:unsigned(group),idx});
            for(auto i:idx)m.indices.push_back(r.firstVertex+i);
            FinishRange(m,r);m.ranges.push_back(r);m.motions.push_back({0u,group==3?uint32_t(channels):0u,simulated?Textile::first+Textile::capacity:uint32_t(channels)});m.deformations.emplace_back();
        }
    }
    // Separate stretch shell. Cut in the bind pose and retain skin weights on every pose.
    AssetMaterial weave{};weave.doubleSided=1;
    const uint8_t charcoal[]={22,24,30,0};
    int twill=surfaces.apply(s,weave,charcoal);
    unsigned suitMat=unsigned(s.materials.size());
    s.materials.push_back(weave);s.materialNames.emplace_back("Social / Midnight twill");
    auto beginPiece=[&](){
        MeshRange range{};
        range.firstVertex=uint32_t(m.vertices.size());range.firstIndex=uint32_t(m.indices.size());
        range.firstMeshlet=uint32_t(m.meshlets.size());return range;
    };
    auto finishPiece=[&](MeshRange& range,unsigned group){
        FinishRange(m,range);m.ranges.push_back(range);
        m.motions.push_back({0u,group==3?uint32_t(channels):0u,uint32_t(channels)});
        m.deformations.emplace_back();
    };
    auto xyz=[](XMFLOAT3 v){return Vec(v.x,v.y,v.z);};
    for(size_t a=0;a<panels.size();){
        auto& neutral=panels[a];
        unsigned samples=neutral.group==1?9:1;
        check(a+samples<=panels.size());
        std::vector<unsigned> cut;
        for(size_t k=0;k<neutral.triangles.size();k+=3){
            Vec c(0,0,0);
            for(unsigned j=0;j<3;j++)c+=xyz(m.vertices[neutral.first+neutral.triangles[k+j]].position);
            c/=3*metric;
            if(c.y()>1.565f||c.y()<.101f)continue;
            for(unsigned j=0;j<3;j++)cut.push_back(neutral.triangles[k+j]);
        }
        if(!cut.empty()){
            parts.push_back({uint32_t(m.ranges.size()),suitMat,neutral.group,13});
            for(unsigned sample=0;sample<samples;sample++){
                auto& src=panels[a+sample];check(src.count==neutral.count);
                auto range=beginPiece();
                std::vector<unsigned> remap(src.count,~0u),degree(src.count);
                std::vector<Vec> sum(src.count,Vec(0,0,0));
                for(size_t k=0;k<cut.size();k+=3)for(unsigned j=0;j<3;j++){
                    unsigned id=cut[k+j];
                    for(unsigned t=1;t<3;t++){
                        sum[id]+=xyz(m.vertices[src.first+cut[k+(j+t)%3]].position);degree[id]++;
                    }
                }
                for(unsigned id:cut){
                    if(remap[id]==~0u){
                        auto v=m.vertices[src.first+id];auto sk=m.skin[src.first+id];
                        if(bindings&&((src.group==0&&src.count==30580)||(src.group==1&&src.count==15362))){
                            unsigned particle=(src.group?30580u:0u)+id;
                            sk.joints1={0,0,0,Textile::first+particle};
                            sk.weights1={0,0,0,-22.f};
                        }
                        Vec p=xyz(v.position),normal=xyz(v.normal);
                        // Bridge concavities under tension, never relax into the body.
                        Vec relax=sum[id]/float(degree[id])-p;
                        float clearance=.002f+std::max(0.f,normal.dot(relax));
                        p+=normal*clearance;
                        v.position={p.x(),p.y(),p.z()};v.uv=Surfaces::uv(twill,m.vertices[neutral.first+id].position);
                        remap[id]=unsigned(m.vertices.size());m.vertices.push_back(v);m.skin.push_back(sk);
                    }
                    m.indices.push_back(remap[id]);
                }
                finishPiece(range,src.group);
                if(bindings)m.motions.back()={0u,src.group==3?uint32_t(channels):0u,Textile::first+Textile::capacity};
            }
        }
        a+=samples;
    }
    // Head-local band and tapered ear shells use the same dimensions as bodyG.
    parts.push_back({uint32_t(m.ranges.size()),suitMat,0,13});
    auto band=beginPiece();
    auto addHead=[&](Vec p,Vec normal){
        Vertex v{};SkinVertex sk{};sk.joints={3,0,0,0};sk.weights={1,0,0,0};
        p+=metric*Vec(0,1.688f,-.048f);
        v.position={p.x(),p.y(),p.z()};v.normal={normal.x(),normal.y(),normal.z()};
        v.uv=Surfaces::uv(twill,v.position);m.vertices.push_back(v);m.skin.push_back(sk);
    };
    auto rings=[&](unsigned rows,unsigned cols,auto vertex){
        unsigned start=unsigned(m.vertices.size());
        for(unsigned i=0;i<=rows;i++)for(unsigned j=0;j<cols;j++){
            vertex(float(i)/rows,6.2831853f*j/cols);
            if(i){
                unsigned x=start+(i-1)*cols+j,y=start+(i-1)*cols+(j+1)%cols;
                for(unsigned id:{x,y,x+cols,y,y+cols,x+cols})m.indices.push_back(id);
            }
        }
    };
    rings(48,12,[&](float u,float a){
        float t=3.14159265f*u;
        Vec n(std::cos(t),std::sin(t),0);
        Vec radial=n*std::cos(a)+Vec(0,0,std::sin(a));
        addHead(n*Vec(.089f,.119f,0)*metric+radial*.006f,radial);
    });
    for(float side:{-1.f,1.f})rings(16,24,[&](float t,float a){
        Vec center(side*(.052f+.016f*t),.081f+.060f*t,0);
        Vec radial(std::cos(a),0,.38f*std::sin(a));
        addHead(center+radial*(.026f*(1-t)),Vec(std::cos(a),.38f,std::sin(a)/.38f).normalized());
    });
    finishPiece(band,0);
    groom.build();
    for(auto& pattern:patterns)pattern.read(take);
    check(!parts.empty());m.skin.resize(m.vertices.size());
}

struct Controls {
    std::unique_ptr<Puppet> puppet;
    double last=-1,phase=0;
    Vec shift{0,0,0};
    int pose=0,target=0;
    unsigned mouth=0,locked=0;
    int brow=0;
    bool limits=true,muted=false;
    unsigned kit=1;
    void cycleKit(int dir){
        constexpr unsigned cycle[]={1,2,3,4,5,7,8,11,12,13};
        constexpr int n=int(sizeof cycle/sizeof *cycle);
        for(int i=0;i<n;i++)if(kit==cycle[i]){kit=cycle[(i+n+dir)%n];return;}
        kit=1;
    }
    unsigned original()const{return kit==10?9:kit==11?3:kit==12?2:kit;}
    bool visible(unsigned layer)const{return !layer||layer==original();}
    bool walking=false,rbChord=false;
    Walk walk;
    Talk talk;
    Tr lastBody[countBones];
    Controls(){for(auto& d:lastBody)d.setIdentity();}
    void setMode(int m){
        talk.active=false;walk.approach=false;
        if(m==2){
            if(puppet){
                auto here=puppet->transform(0).getOrigin()-base(0);
                walk.location={here.x(),0,here.z()};
            }
            puppet.reset();pose=target=0;walking=true;
            walk.velocity.setZero();walk.weight=0;
            for(auto& c:walk.feet)c=Walk::Contact{};
            for(auto& c:walk.knees)c=Walk::Contact{};
            for(auto& c:walk.hands)c=Walk::Contact{};
            walk.supportOffset.setZero();
            return;
        }
        target=pose;
        if(!puppet){
            puppet=std::make_unique<Puppet>(pose);
            if(walking)puppet->adopt(lastBody);
            else if(m==1&&pose==0){
                Walk upright;upright.animate(XINPUT_GAMEPAD{},0,lastBody);puppet->adopt(lastBody);
            }
        }
        walking=false;
        puppet->setLimits(limits);puppet->freeze(m==1);
        if(!m)puppet->drop();
    }
    struct Pinch {int part=-1;Vec start{0,0,0};};
    Pinch pinch[2];
    Vec stretch[6]{{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0}};
    float jaw=0,eyeTouch=-2.f;
    ClothPanel cloth[4];
    Vec lockOffset[6]{{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0}},lockSpeed[6]{{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0}},previousHead{0,0,0};
    bool hadHead=false;
    BreathSound sound;
    bool inhaleSnapshot=false;
    float cycle=0,duration=4.65f,swallowAt=6.f,strength=.85f;
    float yaw[2]{},pitch[2]{};
    unsigned seed=0x4c415241u;
    float blinkAt=1.65f,browAt=3.f,browMotion=.002f;
    float random01(){seed=1664525u*seed+1013904223u;return float(seed>>8)/16777216.f;}
    unsigned padPage=0;
    Vec bustOffset{0,0,0},bustSpeed{0,0,0},prevChest{0,0,0},prevSpeed{0,0,0};
    bool chestReady=false;
    WORD prev=0;
    double next=0;
    void sample(const XINPUT_GAMEPAD& pad,double now){
        const WORD buttons=pad.wButtons;
        const auto pressed=buttons&~prev;
        const auto released=prev&~buttons;prev=buttons;
        const bool modifier=(buttons&XINPUT_GAMEPAD_RIGHT_SHOULDER)!=0;
        if((pressed&XINPUT_GAMEPAD_BACK)&&modifier){
            limits=!limits;
            if(puppet)puppet->setLimits(limits);
        }
        if(!modifier&&(pressed&XINPUT_GAMEPAD_BACK))padPage=(padPage+3)%4;
        if(pressed&XINPUT_GAMEPAD_START)padPage=(padPage+1)%4;
        const bool poses=modifier||padPage==1;
        if(modifier&&(buttons&(15|XINPUT_GAMEPAD_BACK|XINPUT_GAMEPAD_LEFT_THUMB)))rbChord=true;
        if(poses&&(pressed&15)){puppet.reset();walking=false;walk=Walk{};talk.active=false;walk.approach=false;}
        if(pressed&XINPUT_GAMEPAD_LEFT_THUMB)setMode(modifier&&(!puppet||!puppet->frozen)?1:0);
        const int mode=walking?2:puppet?(puppet->frozen?1:0):-1;
        if(pressed&XINPUT_GAMEPAD_LEFT_SHOULDER)setMode(mode<0?2:(mode+2)%3);
        if(released&XINPUT_GAMEPAD_RIGHT_SHOULDER){
            if(!rbChord)setMode((mode+1)%3);
            rbChord=false;
        }
        {
            std::lock_guard guard(SocialGroom::mutex);
            auto& lab=SocialGroom::lab;
            lab.visible=padPage==3;
            SocialGroom::showLab.store(lab.visible);
            if(!modifier&&lab.visible){
                auto before=lab.serial;
                lab.edit(int(bool(pressed&2))-int(bool(pressed&1)),int(bool(pressed&8))-int(bool(pressed&4)));
                if(before!=lab.serial&&lab.cursor==0&&lab.tested==0)groom.fresh=true;
            }
        }
        if(!modifier&&padPage==3){
            // Consumed by the groom lab.
        }else if(!modifier&&padPage==2){
            int hair=int(bool(pressed&8))-int(bool(pressed&4));
            int outfit=int(bool(pressed&1))-int(bool(pressed&2));
            if(hair){groom.style=(int(groom.style)+8+hair)%8;groom.fresh=true;}
            if(outfit)cycleKit(outfit);
        }else if(poses){
            if(pressed&XINPUT_GAMEPAD_DPAD_DOWN)target=8;
            if(pressed&XINPUT_GAMEPAD_DPAD_UP)target=0;
            if(pressed&XINPUT_GAMEPAD_DPAD_LEFT)target=std::max(0,pose-1);
            if(pressed&XINPUT_GAMEPAD_DPAD_RIGHT)target=std::min(8,pose+1);
        }else{
            if(pressed&XINPUT_GAMEPAD_DPAD_LEFT)locked=(locked+13)%14;
            if(pressed&XINPUT_GAMEPAD_DPAD_RIGHT)locked=(locked+1)%14;
            if(pressed&XINPUT_GAMEPAD_DPAD_UP)brow=(brow+1)%5;
            if(pressed&XINPUT_GAMEPAD_DPAD_DOWN)brow=(brow+4)%5;
        }
        if(pressed&XINPUT_GAMEPAD_LEFT_SHOULDER)target=pose;
        if(pose!=target && (now>=next || (pressed&15))){
            pose+=target>pose?1:-1;next=now+.095;
        }
        if((pressed&XINPUT_GAMEPAD_X)&&!SocialGroom::testing.load())SocialGroom::requestRun.store(true);
        if(pressed&XINPUT_GAMEPAD_A){cycleKit(1);}

        if(pressed&XINPUT_GAMEPAD_B){sound.profile=(sound.profile+1)%11;muted=sound.profile==0;}
        if(padPage==1&&(pressed&XINPUT_GAMEPAD_DPAD_UP)){locked=0;brow=0;}
        mouth=locked;
    }
    void update(const FrameInput& input,const Grip* hands,double now){
        const double dt=last<0?0:std::clamp(now-last,0.,.05);last=now;
        XINPUT_STATE state{};bool found=false;
        if(input.focused)for(DWORD i=0;i<XUSER_MAX_COUNT;i++)
            if(XInputGetState(i,&state)==ERROR_SUCCESS){found=true;break;}
        if(found)sample(state.Gamepad,now);
        else {prev=0;mouth=locked;target=pose;}
        Grip rigid[2]={hands[0],hands[1]};
        const bool frozen=puppet&&puppet->frozen;

        const Vec facePoints[9]={{-.071f,1.653f,-.051f},{.071f,1.653f,-.051f},
            {-.042f,1.65f,-.119f},{.042f,1.65f,-.119f},{0,1.601f,-.139f},
            {-.074f,1.698f,-.049f},{.074f,1.698f,-.049f},
            {-.031f,1.694f,-.143f},{.031f,1.694f,-.143f}};
        const Tr headBefore=puppet?puppet->delta(3):walking?lastBody[3]:Tr::getIdentity();
        for(int h=0;h<2;h++){
            auto& pin=pinch[h];
            if(!hands[h].pinch){pin.part=-1;continue;}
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
        const float trigger=found?state.Gamepad.bRightTrigger/255.f:0.f;
        auto hq=input.head.q;
        btQuaternion orientation(hq.x,hq.y,hq.z,hq.w);
        if(trigger<.11f)talk.latched=false;
        if(input.focused&&trigger>.18f&&!talk.latched&&!talk.active&&orientation.length2()>.1f){
            talk.latched=true;
            if(walking||(!puppet&&pose==0)||(puppet&&puppet->frozen&&pose==0&&puppet->transform(0).getOrigin().y()>.86f&&puppet->delta(1).getBasis()[1][1]>.8f)){
                if(!walking)setMode(2);
                walk.approach=true;walk.stance=3;
            }else setMode(1);
            if(!walk.approach)talk.begin(*puppet,trigger);
        }
        if(walk.approach&&input.focused&&orientation.length2()>.1f){
            auto hp=input.head.p;
            Tr goal=Tr(orientation.normalized(),Vec(hp.x,hp.y,hp.z))*Talk::decode(Talk::original).inverse()*Talk::decode(Talk::capture[0]);
            walk.destination=goal.getOrigin()-base(0)-anchors[0][0];walk.destination.setY(0);
            Vec dir=goal.getBasis()*Vec(0,0,-1);
            walk.bearing=std::atan2(-dir.x(),-dir.z());
            if((walk.location-walk.destination).length()<.055f&&walk.level>2.99f&&std::abs(std::remainder(walk.heading-walk.bearing,6.2831853f))<.18f){
                setMode(1);
                talk.begin(*puppet,trigger);
            }
        }
        if(talk.active&&puppet){
            if(trigger>.18f)talk.speed=.64f+trigger*.78f;
            if(input.focused&&orientation.length2()>.1f){
                auto hp=input.head.p;
                talk.update(*puppet,Tr(orientation.normalized(),Vec(hp.x,hp.y,hp.z)),pose,float(dt));
                mouth=locked=0;brow=0;
            }
        }else if(puppet)puppet->step(input.focused?float(dt):0.f,rigid);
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
            walk.animate(found&&!walk.approach?state.Gamepad:XINPUT_GAMEPAD{},input.focused?float(dt):0.f,delta);
            shift=walk.location;
        }else if(!puppet){
            const Vec pivot=root+anchors[pose][2];
            Tr nod=at(pivot)*Tr(btQuaternion(Vec(1,0,0),.014f*(breath-.5f)))*at(-pivot);
            // Restore lumbar extension in the authored static poses, without moving the pelvis or legs.
            // Reuse the existing walking posture's 0.14 rad spinal articulation.
            const Vec lumbar=root+anchors[pose][1];
            const Tr extension=at(lumbar)*Tr(btQuaternion(Vec(1,0,0),.14f))*at(-lumbar);
            delta[1]=extension;
            delta[2]=delta[3]=extension*nod;
            for(int i:{7,8,9,13,14,15})delta[i]=extension;
            for(int i=16;i<21;i++)delta[i]=extension*nod;
        }
        for(int i=0;i<countBones;i++)lastBody[i]=delta[i];
        const Vec viewer(input.head.p.x,input.head.p.y,input.head.p.z);
        const Vec local=delta[3].invXform(viewer)-root-metric*Vec(0,1.69385f,-.129f);
        const float distance=local.length();
        auto listener=input.head.q;
        btQuaternion facing(listener.x,listener.y,listener.z,listener.w);
        Vec source=delta[3]*(root+metric*Vec(0,1.63f,-.155f))-viewer;
        float pan=facing.length2()>.1f?source.dot(quatRotate(facing.normalized(),Vec(1,0,0)))/std::max(.28f,source.length()):0.f;
        inhaleSnapshot=inhale; sound.play(muted||!input.focused?0.f:flow*(inhale?.79f:1.f)/(1.f+source.length2()*1.65f),inhale,pan);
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
        if(!puppet&&!walking)for(int k=16;k<21;k++){
            float lag=t*2.14f-.37f*(k-16);
            delta[k]=delta[3]*at({.0013f*(k-15)*std::sin(lag),0,.00065f*(k-15)*std::cos(lag)});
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
            float curious=0.f;
            delta[25+i]=delta[3]*at({0,offset+(brow==0?curious+lift*lift*browMotion:0.f),0});
            Vec center=root+metric*Vec(0,1.69385f,-.129f);
            delta[27+i]=delta[3]*at(center)*Tr(btQuaternion(Vec(1,0,0),blink*(i?.25f:-.63f)))*at(-center);
        }
        // Chest acceleration in world space drives the existing weighted tissue channel.
        Vec chest=delta[1]*(root+metric*Vec(0,1.36f,-.14f));
        float bh=float(dt);
        if(!input.focused||bh<=0||bh>.08f||(chest-prevChest).length2()>.0225f){
            chestReady=false;bustOffset=bustSpeed=prevSpeed=Vec(0,0,0);
        }else if(chestReady){
            Vec speed=(chest-prevChest)/std::max(.001f,bh);
            Vec impulse=delta[1].getBasis().transpose()*(prevSpeed-speed);
            prevSpeed=speed;
            if(impulse.length2()>.64f)impulse=impulse.normalized()*.8f;
            bustSpeed+=impulse*Vec(.33f,.66f,.44f);
            int steps=int(std::ceil(bh*144));
            float h=bh/steps;
            for(int j=0;j<steps;j++){
                bustSpeed-=(bustOffset*255.f+bustSpeed*15.f)*h;
                bustOffset+=bustSpeed*h;
                if(bustOffset.length2()>.000324f)bustOffset=bustOffset.normalized()*.018f;
            }
        }else chestReady=true;
        prevChest=chest;
        delta[23]=delta[1]*at(Vec(0,.0047f*breath,-.007f*breath)+bustOffset);
        delta[24]=delta[3]*at({0,mouth==3?.0025f:0.f,mouth?-.001f:0.f});
        Vec goal[6]={{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0}};
        if(frozen)for(int k=0;k<6;k++)goal[k]=stretch[k];
        float opening=frozen?jaw:0.f;
        for(int h=0;h<2;h++){
            auto& pin=pinch[h];int k=pin.part;
            if(k<0)continue;
            Vec pull=delta[3].invXform(hands[h].p)-root-pin.start;
            if(k>=7)continue;
            if(k==4)opening=std::clamp(-pull.y()*11.f,0.f,.425f);
            else{
                if(k>4)--k;
                float cap=k>=4?.012f:k<2?.017f:.021f;
                goal[k]=pull*(cap/std::sqrt(cap*cap+pull.length2()));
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
        for(int i=0;i<4;i++){
            auto& p=patterns[i];
            for(int k=0;k<p.cols*p.rows;k++)delta[p.first+k]=Tr::getIdentity();
            cloth[i].advance(p,pose,delta,input.focused?float(dt):0.f,i==0?(kit==4||kit==6):i==1?kit!=1:(original()==3||kit==8||original()==9));
        }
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
        groom.update(root,delta,input.focused?float(dt):0.f,hands,kit==13,original()==2?.0133f:0.f);
        if(live.size()>1+2*channels)textile.tick(kit,pose,delta,root,live);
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
        J j={{"asset","Lara20"},{"hairFibres",SocialGroom::scalp},{"hairGuides",SocialGroom::guides},{"groomSegments",SocialGroom::segments},{"browFibres",SocialGroom::brows},{"underarmFibres",SocialGroom::axilla},{"breathProfile",sound.profile},{"breathIn",inhaleSnapshot},{"frame",in.frameId},{"time",in.time},{"phase",phase},
             {"stance",walk.stance},{"heightBlend",walk.level},{"heading",walk.heading},{"stride",walk.stride},{"vbdParticles",textile.particles},{"vbdOffsetSlots",textile.used},{"outfit",kit==13?"midnight":kit==10?"forest-vbd":kit==11?"noel-vbd":kit==12?"classic-vbd":kit==9?"forest":kit==8?"campus":kit==7?"retro":kit==6?"sapphire":kit==5?"denim":kit==4?"prune":kit==3?"noel":kit==2?"classic":"cotton"},{"brow",brow},{"limits",limits},{"sample",pose},{"viseme",mouth},{"head",poseJson(in.head)},{"layout","metres xyz quaternion xyzw"},
             {"mode",walk.approach?"approach":talk.active?"travel":walking?"walk":!puppet?"pose":puppet->frozen?"freeze":"ragdoll"},
             {"rootShift",{shift.x(),shift.y(),shift.z()}}};
        for(size_t i=1;i<=2*channels;i++)j["skinLocalMirrorZ"].push_back(poseJson(live[i].pose));
        for(int i=0;i<countBones;i++){
            Vec v=base(pose)+anchors[pose][i];auto q=btQuaternion::getIdentity();
            if(puppet||walking){auto d=lastBody[i];v=d*v;q=d.getRotation();}
            j["worldJointDeltaRotation"][names[i]]={v.x(),v.y(),v.z(),q.x(),q.y(),q.z(),q.w()};
        }
        {
            std::lock_guard guard(SocialGroom::mutex);
            auto& lab=SocialGroom::lab;
            auto& a=j["hairLab"];
            a={{"serial",lab.serial},{"page",padPage},{"row",lab.cursor},{"tested",lab.tested},{"style",SocialGroom::styleIndex},{"gpuMs",SocialGroom::frameMs.load()}};
            for(int i=0;i<lab.count-1;++i)a[lab.labels[i]]=lab.value[i];
        }
        return j;
    }
    void append(RenderScene& scene)const{
        for(const auto& part:parts){
            if(!visible(part.kit))continue;
            RenderObject o{};
            o.mesh=part.mesh+(part.group==1?unsigned(pose):part.group==2?mouth:0u);
            o.material=part.material;o.flags=DynamicObject|NoCollision|DeformedObject;
            o.id=0x4c090000u+uint32_t(&part-parts.data());
            auto p=base(part.group==3?0:pose)+shift;
            o.current.p={p.x(),p.y()+(original()==2?.0133f:0.f),p.z()};
            o.previous=o.current;scene.objects.push_back(o);
        }
        scene.count=uint32_t(scene.objects.size());
    }
};
}

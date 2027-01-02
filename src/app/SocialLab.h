#pragma once
#include "Assets.h"
#include "VrInputMapping.h"
#include "LaraReview.h"
#include "GhostWorkers.h"
#include "AudioClip.h"
#include "RenderContributions.h"
#include "SocialEventBus.h"
#include <xaudio2.h>
#include <nlohmann/json.hpp>
#include <atomic>
#include <chrono>
#include <fstream>
#include <random>
#include <thread>

namespace OASIS::Social {
inline constexpr XMFLOAT3 Presence{0.f,.16f,5.45f};
inline constexpr XMFLOAT3 Lamp{2.f,5.7f,-4.65f};
inline std::filesystem::path Env(const wchar_t* name){
    wchar_t value[32768]{};const auto n=GetEnvironmentVariableW(name,value,DWORD(std::size(value)));
    return n&&n<std::size(value)?std::filesystem::path(value):std::filesystem::path{};
}
inline SceneData BuildStreet(){
    SceneData s;
    auto mat=[&](const char* name,XMFLOAT4 rgb,float metallic=0.f){
        AssetMaterial m{};m.colorRoughness=rgb;m.emissionMetallic.w=metallic;
        const auto id=uint32_t(s.materials.size());s.materials.push_back(m);s.materialNames.emplace_back(name);return id;
    };
    const auto box=AppendBuildingBox(s);
    const auto grass=mat("Social / lawn",{.075f,.18f,.045f,.95f});
    const auto asphalt=mat("Social / asphalt",{.065f,.068f,.071f,.96f});
    const auto concrete=mat("Social / concrete",{.52f,.50f,.45f,.86f});
    const auto metal=mat("Social / galvanized steel",{.27f,.30f,.31f,.48f},.65f);
    const auto paint=mat("Social / white paint",{.80f,.78f,.66f,.8f});
    const auto brick=mat("Social / warm brick",{.33f,.16f,.105f,.91f});
    const auto inside=mat("Social / plaster",{.69f,.64f,.54f,.85f});
    const auto wood=mat("Social / wood",{.28f,.15f,.075f,.7f});
    const auto red=mat("Social / hydrant",{.72f,.045f,.025f,.45f},.22f);
    const auto berry=mat("Social / fruit",{.50f,.035f,.025f,.55f});
    const auto glazing=mat("Social / glass",{.68f,.81f,.86f,.12f});
    s.materials[glazing].alphaMode=2;s.materials[glazing].alpha=.22f;s.materials[glazing].doubleSided=1;
    auto add=[&](uint32_t mesh,uint32_t material,XMFLOAT3 p,XMFLOAT3 size,uint32_t flags=0,float yaw=0.f){
        RenderObject o{};o.mesh=mesh;o.material=material;o.scale=size;o.flags=flags;o.current.p=p;
        XMStoreFloat4(&o.current.q,XMQuaternionRotationAxis(XMVectorSet(0,1,0,0),yaw));o.previous=o.current;s.objects.push_back(o);
    };
    auto b=[&](uint32_t m,float x,float y,float z,float sx,float sy,float sz,uint32_t flags=0){add(box,m,{x,y,z},{sx,sy,sz},flags);};
    const auto preview=Env(L"OASIS_LARA_BIN");
    Review::parts.clear();
    if(!preview.empty()){
        // Flat, non-orbital scene. Fixed dusk with a single practical lamp.
        auto slab=[&](uint32_t mat,Hair02::Slab r){b(mat,r.x,r.y,r.z,r.width,r.height,r.depth);};
        slab(asphalt,Hair02::street);
        slab(concrete,Hair02::pad);
    }else{
    // Local metric coordinates: road along X, north sidewalk and shelter at positive Z.
    b(grass,0,-.30f,0,54,.60f,44);
    b(asphalt,0,.025f,0,30,.05f,7.2f);
    for(float side:{-1.f,1.f}){
        b(concrete,0,.08f,side*4.55f,30,.16f,1.9f);
        b(concrete,0,.10f,side*3.66f,30,.20f,.16f);
        for(int i=-7;i<=7;++i)b(asphalt,float(i)*2,.161f,side*4.55f,.018f,.002f,1.7f,NoCollision);
    }
    for(int i=-3;i<=3;++i)b(paint,float(i)*4,.054f,0,1.7f,.004f,.09f,NoCollision);
    }
    // Glazed bus shelter: open toward the street; back, ends, roof, bench.
    for(float x:{-1.9f,1.9f})for(float z:{4.65f,6.65f})b(metal,x,1.37f,z,.075f,2.42f,.075f);
    b(metal,0,2.62f,5.65f,4.05f,.15f,2.25f);
    b(glazing,0,1.39f,6.65f,3.72f,2.30f,.025f,AlphaBlendObject|NoCollision|NoShadow|NoRayTracing);
    for(float x:{-1.9f,1.9f})b(glazing,x,1.39f,5.65f,.025f,2.30f,1.9f,AlphaBlendObject|NoCollision|NoShadow|NoRayTracing);
    if(preview.empty())b(concrete,0,.08f,5.80f,4.1f,.16f,2.45f);
    b(wood,0,.60f,6.22f,3.05f,.12f,.42f);
    for(float x:{-1.25f,1.25f})b(metal,x,.365f,6.22f,.09f,.41f,.28f);
    if(!preview.empty()){
        const auto glow=mat("Social / opaline",{.86f,.76f,.56f,.4f});
        s.materials[glow].emissionMetallic={4.f,3.2f,2.25f,0.f};
        b(metal,-2.24f,1.69f,3.18f,.10f,3.06f,.10f);
        b(metal,-1.81f,3.22f,3.18f,.96f,.085f,.085f);
        b(metal,-1.35f,3.15f,3.18f,.42f,.13f,.56f);
        b(glow,-1.35f,3.055f,3.18f,.36f,.065f,.50f,NoShadow|NoCollision);
        Review::Load(s,preview,Env(L"LOCALAPPDATA"));
        return s;
    }
    b(metal,2.65f,1.55f,4.6f,.07f,2.8f,.07f);b(paint,2.65f,2.68f,4.6f,.43f,.56f,.035f);
    // Lamp and hydrant opposite the shelter. Only the lamp's published light is mutable.
    b(metal,Lamp.x,2.85f,Lamp.z,.17f,5.7f,.17f);
    b(metal,Lamp.x,5.65f,Lamp.z+.45f,.15f,.15f,.95f);
    b(metal,Lamp.x,5.68f,Lamp.z+.91f,.35f,.18f,.55f);
    b(paint,Lamp.x,5.56f,Lamp.z+.91f,.27f,.055f,.43f);
    b(red,-2.4f,.49f,-4.95f,.35f,.85f,.35f);
    b(red,-2.4f,.96f,-4.95f,.46f,.15f,.46f);
    b(red,-2.4f,.59f,-4.95f,.65f,.25f,.25f);
    b(metal,-2.4f,.105f,-4.95f,.48f,.21f,.48f);
    // Two storeys, no basement or third floor; actual furnished rooms behind shelter.
    for(float y:{.14f,3.04f,5.94f})b(concrete,0,y,12.8f,13,.22f,8.3f);
    for(float y:{1.59f,4.49f}){
        b(brick,0,y,16.85f,13,2.70f,.22f);
        for(float x:{-6.4f,6.4f})b(brick,x,y,12.8f,.22f,2.7f,8.1f);
        for(float x:{-5.65f,-2.2f,2.2f,5.65f})b(brick,x,y,8.7f,1.45f,2.7f,.22f);
        for(float x:{-3.9f,3.9f}){
            b(brick,x,y-1.05f,8.7f,2.05f,.60f,.22f);
            b(brick,x,y+1.05f,8.7f,2.05f,.60f,.22f);
            b(glazing,x,y,8.7f,2.05f,1.5f,.035f,AlphaBlendObject|NoShadow|NoRayTracing);
        }
        b(brick,0,y+1.05f,8.7f,2.4f,.6f,.22f);
        if(y>3.f)b(glazing,0,y-.3f,8.7f,2.4f,2.1f,.035f,AlphaBlendObject|NoShadow|NoRayTracing);
        b(inside,0,y,13.75f,12.5f,2.7f,.12f);
        b(inside,-.05f,y,11.1f,.12f,2.7f,3.25f);
    }
    // Low risers form a visible access stair outside the west wall.
    for(int i=0;i<15;++i)b(concrete,-7.25f,.10f+.095f*float(i),15.f-.25f*float(i),1.2f,.20f+.19f*float(i),.26f);
    // Import only named rigid assets already present in Legacy. Normalize by their actual bounds.
    const auto root=Env(L"OASIS_SOCIAL_ASSETS");
    struct Model {std::vector<RenderObject> parts;XMFLOAT3 center{};float height{};};
    auto load=[&](const wchar_t* name){
        const auto path=root.empty()?std::filesystem::path(AssetPath(name)):root/name;
        auto source=LoadSceneGLTF(path.wstring(),false,false);
        XMFLOAT3 lo{1.e9f,1.e9f,1.e9f},hi{-1.e9f,-1.e9f,-1.e9f};
        for(const auto& o:source.objects){
            const auto& range=source.meshes.ranges.at(o.mesh);
            const auto world=XMMatrixScaling(o.scale.x,o.scale.y,o.scale.z)*Matrix(o.current);
            for(uint32_t j=0;j<range.vertexCount;++j){
                XMFLOAT3 v;XMStoreFloat3(&v,XMVector3TransformCoord(XMLoadFloat3(&source.meshes.vertices[range.firstVertex+j].position),world));
                lo={std::min(lo.x,v.x),std::min(lo.y,v.y),std::min(lo.z,v.z)};
                hi={std::max(hi.x,v.x),std::max(hi.y,v.y),std::max(hi.z,v.z)};
            }
        }
        if(source.objects.empty()||!(hi.y>lo.y))throw AssetImportError("SOCIAL empty asset");
        const auto offsets=AppendRigidAsset(s,source);
        Model m; m.center={(lo.x+hi.x)*.5f,lo.y,(lo.z+hi.z)*.5f};m.height=hi.y-lo.y;
        for(auto o:source.objects){o.mesh+=offsets.firstMesh;o.material+=offsets.firstMaterial;m.parts.push_back(o);}
        return m;
    };
    auto place=[&](const Model& m,XMFLOAT3 p,float height,uint32_t flags=0){
        const float k=height/m.height;
        for(auto o:m.parts){o.current.p=Add(p,Scale(Sub(o.current.p,m.center),k));o.previous=o.current;o.scale=Scale(o.scale,k);o.flags|=flags;s.objects.push_back(o);}
    };
    const auto giant=load(L"tree_maple_hero01.glb"),normal=load(L"tree_birch01.glb"),maple=load(L"tree_maple01.glb");
    place(giant,{-12,0,8},17.f);place(normal,{12,0,9},8.f);place(normal,{-10,0,-9},7.f);place(maple,{11,0,-9},9.f);
    const auto shrub=load(L"shrub01.glb");place(shrub,{5.8f,0,6.9f},1.1f);
    for(int i=0;i<12;++i){const float a=float(i)*2.4f;b(berry,5.8f+.34f*std::cos(a),.55f+.035f*float(i),6.9f+.34f*std::sin(a),.055f,.055f,.055f,NoCollision);}
    const auto tuft=load(L"grass_tuft01.glb");
    std::mt19937 random(1994);std::uniform_real_distribution<float> jitter(-.43f,.43f);
    for(int x=-25;x<=25;x+=2)for(int z=-20;z<=20;z+=2){
        const float px=float(x)+jitter(random),pz=float(z)+jitter(random);
        if((std::abs(px)<15.3f&&std::abs(pz)<5.55f)||(std::abs(px)<3.f&&pz>4.f&&pz<7.2f)||(std::abs(px)<7.9f&&pz>8.f&&pz<17.4f))continue;
        place(tuft,{px,.005f,pz},.24f,NoCollision);
    }
    const auto sofa=load(L"sofa_lounge01.glb"),table=load(L"coffee_table_round01.glb"),chair=load(L"chair_meeting01.glb"),bed=load(L"hotel_bed01.glb"),shelf=load(L"bookcase_open02.glb");
    for(float y:{.25f,3.15f}){
        place(sofa,{-4.f,y,10.1f},.85f);place(table,{-3.4f,y,11.5f},.48f);
        place(chair,{-2.f,y,11.5f},.90f);place(bed,{3.7f,y,11.9f},.85f);place(shelf,{4.8f,y,9.7f},1.8f);
    }
    // Native ghost geometry, no population or office-ghost scheduler.
    AssetMaterial ghost{};ghost.colorRoughness={.025f,.028f,.035f,.96f};ghost.doubleSided=1;
    const auto gm=uint32_t(s.materials.size());s.materials.push_back(ghost);s.materialNames.emplace_back("Social / Andre Bouchard");
    const auto body=GhostAssets::BuildMesh(s,0,false,false);
    add(body,gm,Presence,{1,1,1},NoCollision|NoShadow|OASIS_INSTANCE_GHOST_VISIBLE,XM_PI);
    return s;
}

class Runtime {
    std::filesystem::path folder_;
    Review::Controls review_;
    RenderContributions base_{};
    std::atomic<bool> stop_{false},on_{true},focused_{false};
    std::atomic<float> x_{-7},z_{5},rx_{1},rz_{0};
    std::thread worker_;
    using Json=nlohmann::json;
    struct Player {
        IXAudio2SourceVoice* voice{};std::vector<int16_t> pcm;uint64_t origin{},observed{};
        ~Player(){if(voice)voice->DestroyVoice();}
        bool Busy()const{if(!voice)return false;XAUDIO2_VOICE_STATE state{};voice->GetState(&state);return state.BuffersQueued!=0;}
        void Play(IXAudio2* engine,std::vector<int16_t> data){
            if(!engine||data.empty()||Busy())return;
            if(!voice){const WAVEFORMATEX fmt{WAVE_FORMAT_PCM,1,24000,48000,2,16,0};if(FAILED(engine->CreateSourceVoice(&voice,&fmt)))return;voice->Start();}
            XAUDIO2_VOICE_STATE st{};voice->GetState(&st);origin=st.SamplesPlayed;observed=0;pcm=std::move(data);
            XAUDIO2_BUFFER b{};b.AudioBytes=UINT32(pcm.size()*2);b.pAudioData=reinterpret_cast<const BYTE*>(pcm.data());b.Flags=XAUDIO2_END_OF_STREAM;
            voice->SubmitSourceBuffer(&b);
        }
        // One perceptual envelope per second, computed from already-played
        // samples. Peak short-window RMS preserves a transient without making
        // every audio sample (or wingbeat) a distinct cognitive observation.
        float PerceptualEnvelope(){
            if(!voice||pcm.empty())return 0.f;
            XAUDIO2_VOICE_STATE st{};voice->GetState(&st);
            const auto end=std::min<uint64_t>(st.SamplesPlayed>=origin?st.SamplesPlayed-origin:0,pcm.size());
            float peak=0.f;
            for(auto i=observed;i<end;){
                const auto stop=std::min<uint64_t>(i+1200,end);double sum=0;
                for(auto j=i;j<stop;++j){const double v=pcm[size_t(j)]/32768.;sum+=v*v;}
                peak=std::max(peak,float(std::sqrt(sum/double(stop-i))));i=stop;
            }
            observed=end;return peak;
        }
        void Position(IXAudio2MasteringVoice* master,float x,float z,float lx,float lz,float rx,float rz){
            if(!voice||!master)return;const float dx=x-lx,dz=z-lz,dist=std::hypot(dx,dz);
            const float pan=dist>.01f?std::clamp((dx*rx+dz*rz)/dist,-1.f,1.f):0.f;
            XAUDIO2_VOICE_DETAILS detail{};master->GetVoiceDetails(&detail);
            if(detail.InputChannels==2){const float matrix[]{std::sqrt(.5f*(1-pan)),std::sqrt(.5f*(1+pan))};voice->SetOutputMatrix(master,1,2,matrix);}
            voice->SetVolume(1.f/(1.f+.20f*dist));
        }
    };
    static std::vector<int16_t> Sound(bool thunder,std::mt19937& gen){
        const unsigned rate=24000,n=rate*(thunder?4u:5u);
        std::vector<int16_t> a(n);std::uniform_real_distribution<float> noise(-1,1);float low=0,phase=0;
        for(unsigned i=0;i<n;++i){const float t=float(i)/rate,u=float(i)/n;low=.95f*low+.05f*noise(gen);
            const float envelope=thunder?std::min(1.f,t*12.f)*std::exp(-t*1.2f):std::sin(XM_PI*u)*std::sin(XM_PI*u);
            phase+=XM_2PI*(thunder?43.f:95.f-32.f*u)/rate;
            const float wave=thunder?(.65f*low+.23f*std::sin(phase)+.12f*noise(gen)):(.60f*std::sin(phase)+.20f*std::sin(phase*2.f)+.20f*low);
            a[i]=int16_t(14500.f*envelope*wave);
        }return a;
    }
    void Work(){
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        const HRESULT co=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        IXAudio2* engine{};IXAudio2MasteringVoice* master{};
        if(SUCCEEDED(XAudio2Create(&engine)))engine->CreateMasteringVoice(&master);
        {
            Player effect,reply;std::mt19937 gen(std::random_device{}());std::uniform_real_distribution<double> gap(8,19);
            using clock=std::chrono::steady_clock;const auto start=clock::now();
            auto seconds=[&]{return std::chrono::duration<double>(clock::now()-start).count();};
            double nextLamp=6.,nextSound=10.,nextPerception=0.;
            bool loud=false,thunder=true;unsigned seq=0;
            EventBus bus;
            constexpr uint64_t Andre=1;
            bus.Subscribe(Andre,Presence.x,Presence.z,uint32_t(Sense::Vision)|uint32_t(Sense::Sound)|uint32_t(Sense::Encounter));
            std::set<uint64_t> previousNearby;
            auto deliver=[&](uint64_t recipient,const Json& e){
                std::ofstream mailbox(folder_/("presence-"+std::to_string(recipient)+".jsonl"),std::ios::app);
                mailbox<<e.dump()<<'\n';
            };
            auto publish=[&](Sense sense,const char* channel,const char* source,const char* before,const char* after,XMFLOAT3 p,std::optional<float> radius,float rms){
                const auto recipients=bus.Recipients(sense,p.x,p.z,radius);
                if(recipients.empty())return;
                const Json e{{"id",++seq},{"time",seconds()},{"channel",channel},{"source",source},{"before",before},{"after",after},{"position",{p.x,p.y,p.z}},{"radius_m",*radius},{"rms",rms}};
                for(const auto id:recipients)deliver(id,e);
            };
            while(!stop_.load()){
                const auto now=seconds();const bool focus=focused_.load();
                if(now>=nextLamp){const bool before=on_.load();on_.store(!before);
                    publish(Sense::Vision,"vision","lampadaire",before?"allume":"eteint",before?"eteint":"allume",Lamp,22.f,0);nextLamp=now+gap(gen);}
                if(now>=nextSound&&!effect.Busy()){
                    thunder=(gen()%2)==0;effect.Play(engine,Sound(thunder,gen));nextSound=now+gap(gen);
                }
                const auto lx=x_.load(),lz=z_.load(),rightX=rx_.load(),rightZ=rz_.load();
                if(now>=nextPerception){
                    nextPerception=now+1.;
                    const auto rms=effect.PerceptualEnvelope();const bool active=loud?rms>.008f:rms>.021f;
                    if(active!=loud){
                        const char* source=thunder?"grondement de tonnerre":"bruit de moteur de passage";
                        // Source composition owns the perceptible reach, not the PNJ or player.
                        publish(Sense::Sound,"son",source,loud?"audible":"silence",active?"audible":"silence",{0,1,-2},thunder?60.f:25.f,rms);loud=active;
                    }
                    const auto local=focus?bus.Recipients(Sense::Encounter,lx,lz,6.f):std::vector<uint64_t>{};
                    const std::set<uint64_t> nearby(local.begin(),local.end());
                    for(auto id:nearby)if(!previousNearby.contains(id)){
                        deliver(id,Json{{"id",++seq},{"time",now},{"channel","rencontre"},{"source","passant"},{"before","hors de portee"},{"after","a proximite"}});
                    }
                    previousNearby=nearby;
                    const auto tmp=folder_/"state.tmp",dest=folder_/"state.json";
                    {std::ofstream out(tmp,std::ios::trunc);out<<Json{{"time",now},{"player",{lx,lz}},{"presence",{Presence.x,Presence.z}},{"focused",focus},{"lamp",on_.load()},{"speaking",reply.Busy()},{"last_event",seq}}.dump();}
                    MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING);
                }
                if(!reply.Busy()&&focus){
                    std::error_code ec;const auto path=folder_/"reply.wav";
                    if(std::filesystem::exists(path,ec)){auto pcm=LoadMonoWavAtRate(path,24000);std::filesystem::remove(path,ec);
                        if(std::hypot(lx-Presence.x,lz-Presence.z)<7.f)reply.Play(engine,std::move(pcm));}
                }
                effect.Position(master,0,-2,lx,lz,rightX,rightZ);reply.Position(master,Presence.x,Presence.z,lx,lz,rightX,rightZ);
                // Audio placement/transport cadence only, not cognitive observation.
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        }
        if(master)master->DestroyVoice();if(engine)engine->Release();if(SUCCEEDED(co))CoUninitialize();
    }
public:
    explicit Runtime(RenderContributions base):folder_(Env(L"OASIS_SOCIAL_IPC")),base_(base){
        if(!Review::parts.empty())return;
        if(folder_.empty()||!std::filesystem::is_directory(folder_))Fail("SOCIAL requires its local launcher");
        worker_=std::thread([this]{try{Work();}catch(...){DiagnosticLine("social_worker_error\r\n");}});
    }
    ~Runtime(){stop_.store(true);if(worker_.joinable())worker_.join();}
    Runtime(const Runtime&)=delete;Runtime& operator=(const Runtime&)=delete;
    auto Snapshot(const FrameInput& input)const{return review_.snapshot(input);}
    void Observe(const FrameInput& input,double stepSeconds){
        if(!Review::parts.empty()){
            Review::Grip grips[2]{};
            const auto& actions=StandardVrActions();
            for(unsigned i=0;i<2;i++){
                const auto& hand=input.PoseState(actions.handPose,i);
                auto p=hand.pose.p;const auto q=hand.pose.q;
                grips[i]={input.focused&&hand.tracked&&input.Analog(actions.grab,i)>.38f,Review::Vec(p.x,p.y,p.z),btQuaternion(q.x,q.y,q.z,q.w),
                          input.focused&&hand.tracked&&!input.pauseFrame?std::clamp(input.Analog(i?actions.secondary:actions.primary,i),0.f,1.f):0.f};
            }
            review_.update(input,grips,stepSeconds);
        }
        focused_.store(input.focused);if(!input.focused)return;
        x_.store(input.head.p.x);z_.store(input.head.p.z);
        const auto right=Sub(Transform({1,0,0},input.head),input.head.p);rx_.store(right.x);rz_.store(right.z);
    }
    RenderContributions Bind(){
        auto r=base_;r.context=this;
        r.residentTiles=[](void* p)->const GpuSceneCache*{auto& self=*static_cast<Runtime*>(p);return self.base_.residentTiles?self.base_.residentTiles(self.base_.context):nullptr;};
        r.appendContext=[](void* p,RenderScene& scene,const FrameInput& input,double time){
            auto& self=*static_cast<Runtime*>(p);
            if(self.base_.appendContext)self.base_.appendContext(self.base_.context,scene,input,time);
            if(!Review::parts.empty())self.review_.append(scene);
            if(self.on_.load()){
                SceneLight l{};l.position={Lamp.x,Lamp.y-.22f,Lamp.z+.91f};l.radius=14.f;l.color={1.f,.79f,.51f};l.power=135.f;l.direction={0,-1,0};l.outerCos=.05f;l.innerCos=.7f;l.id=0x534f43u;l.revision=1;
                if(!Review::parts.empty()){
                    l.position={-1.35f,2.99f,3.18f};
                    l.direction={.421f,-.522f,.742f};
                    l.color={1.f,.83f,.67f};l.power=32.f;l.radius=9.f;
                    l.outerCos=.25f;l.innerCos=.82f;
                }
                scene.lights.push_back(l);scene.lightCount=uint32_t(scene.lights.size());
            }
        };
        return r;
    }
};
}

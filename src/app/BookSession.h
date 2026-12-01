#pragma once

#include "Assets.h"
#include "BookAudio.h"
#include "BookGesture.h"
#include "RenderContributions.h"
#include "VrInputMapping.h"
#include <cstdio>
#include <string_view>

namespace OASIS {

class BookSession {
    static constexpr unsigned Strips=20;
    static constexpr float Width=.171f;
    static constexpr float StackDepth=.019f;
    enum Part : unsigned { Back,Front,Spine,LeftStack,RightStack,LeftPaper,RightPaper,Stand,Proxy,Recto,Verso=Recto+Strips,Count=Verso+Strips };
    std::array<std::vector<RenderObject>,Count> parts_{};
    std::array<uint32_t,BookGesture::SpreadCount*2> paper_{};
    BookGesture gesture_;
    BookAudio audio_;
    RenderContributions underlying_{};
    Pose pose_{},stand_{};
    XMFLOAT4X4 gripOffset_{};
    double previousTime_{};
    bool storedInBag_{};
    float ground_{},fallSpeed_{};

    static std::wstring Asset() {
        const auto count=GetEnvironmentVariableW(L"OASIS_FABLES_ASSET",nullptr,0);
        if(!count)return {};
        std::wstring path(count,L'\0');
        const auto len=GetEnvironmentVariableW(L"OASIS_FABLES_ASSET",path.data(),count);
        if(!len||len>=count)Fail("Fables asset path");
        path.resize(len);
        return path;
    }

    float Thickness(int left) const {
        // A complete codex remains in hand. The three sampled turns transfer
        // leaves between the two stacks without making either stack disappear.
        return StackDepth*(.035f+.31f*float(left));
    }

    void Publish(RenderScene& scene,unsigned part,FXMMATRIX local,FXMMATRIX world,
                 XMFLOAT3 scale={1,1,1},uint32_t material=Invalid) const {
        const auto pose=FromMatrix(local*world);
        for(auto obj:parts_[part]){
            obj.current=obj.previous=pose;
            obj.scale=scale;
            if(material!=Invalid)obj.material=material;
            scene.objects.push_back(obj);
        }
    }

    void Render(RenderScene& scene,const FrameInput& input) const {
        const float distance=Length(Sub(pose_.p,input.head.p));
        if(!gesture_.held&&distance>input.SceneFarZ()+2.f)return;
        const auto book=Matrix(pose_);
        const auto identity=XMMatrixIdentity();
        Publish(scene,Stand,identity,Matrix(stand_));
        if(storedInBag_){
            scene.count=uint32_t(scene.objects.size());
            return;
        }
        if(!gesture_.held&&distance>12.f){
            Publish(scene,Proxy,identity,book);
            scene.count=uint32_t(scene.objects.size());
            return;
        }
        const float angle=(1.f-gesture_.opening)*XM_PI;
        const auto right=XMMatrixRotationY(angle)*XMMatrixTranslation(0,0,StackDepth*(1.f-gesture_.opening));
        Publish(scene,Back,identity,book);
        Publish(scene,Front,right,book);
        const auto spine=XMMatrixRotationY(angle*.5f)*XMMatrixTranslation(0,0,.010f+.007f*gesture_.opening);
        Publish(scene,Spine,spine,book,{.87f+.13f*gesture_.opening,1.f,1.f-.25f*gesture_.opening});
        int left=2*gesture_.spread,rightPage=left+1;
        const bool moving=gesture_.direction!=0;
        if(moving&&gesture_.direction>0)rightPage+=2;
        if(moving&&gesture_.direction<0)left-=2;

        const float hLeft=Thickness(left/2),hRight=StackDepth-hLeft;
        const float leftTop=StackDepth-hLeft,rightTop=StackDepth-hRight;
        Publish(scene,LeftStack,XMMatrixTranslation(0,0,leftTop),book,{1,1,hLeft/StackDepth});
        Publish(scene,RightStack,XMMatrixTranslation(0,0,rightTop)*right,book,{1,1,hRight/StackDepth});
        Publish(scene,LeftPaper,XMMatrixTranslation(0,0,leftTop-.00015f),book,{1,1,1},paper_[left]);
        Publish(scene,RightPaper,XMMatrixTranslation(0,0,rightTop-.00015f)*right,book,{1,1,1},paper_[rightPage]);

        if(moving){
            const bool advance=gesture_.direction>0;
            const float t=advance?gesture_.progress:1.f-gesture_.progress;
            const float tCurve=std::sin(XM_PI*t);
            const uint32_t frontPaper=paper_[advance?2*gesture_.spread+1:2*gesture_.spread-1];
            const uint32_t backPaper=paper_[advance?2*gesture_.spread+2:2*gesture_.spread];
            float x{},z=std::lerp(rightTop,leftTop,t)-.00055f;
            constexpr float step=Width/Strips;
            for(unsigned i=0;i<Strips;++i){
                const float u=(float(i)+.5f)/Strips;
                // Integrate the tangent of a bent page so adjacent strips share
                // an edge and the printed coordinates stay on the moving leaf.
                const float bend=std::clamp(XM_PI*t+tCurve*(u-.28f)*.94f,0.f,XM_PI);
                const auto panel=XMMatrixRotationY(bend)*XMMatrixTranslation(x,0,z);
                Publish(scene,Recto+i,panel,book,{1,1,1},frontPaper);
                Publish(scene,Verso+i,panel,book,{1,1,1},backPaper);
                x+=step*std::cos(bend);
                z-=step*std::sin(bend);
            }
        }
        scene.count=uint32_t(scene.objects.size());
    }

public:
    BookSession(SceneData& scene,XMFLOAT3 site):ground_(site.y) {
        // The GLB opens in Blender with its preview poses. Read its rigid bind
        // meshes here, then publish their real poses from the analog grip.
        auto book=LoadSceneGLTF(Asset(),true,true);
        // Authored materials without library bindings also set assetDegraded.
        // Rig validity depends on its named geometry, independent of that classification.
        if(book.meshNodeNames.size()!=book.objects.size())
            throw AssetImportError("Fables bind mesh names");
        for(auto& motion:book.meshes.motions)motion={};
        for(auto& obj:book.objects)obj.flags=NoCollision;
        const auto n=scene.mg2ForestParts.size();
        const auto offsets=AppendRigidAsset(scene,book);
        scene.mg2ForestParts.resize(n);
        unsigned triangles=0;
        const auto add=[&](unsigned index,std::string_view name){
            for(size_t i=0;i<book.objects.size();++i){
                if(book.meshNodeNames[i]!=name)continue;
                auto part=book.objects[i];
                if(index!=Stand&&index!=Proxy)
                    triangles+=book.meshes.ranges[part.mesh].indexCount/3u;
                part.mesh+=offsets.firstMesh;
                part.material+=offsets.firstMaterial;
                part.id=0x56000000u|part.mesh;
                parts_[index].push_back(part);
            }
            if(parts_[index].empty())throw AssetImportError("Fables mesh part missing: "+std::string(name));
        };
        constexpr std::array names{"plat_gauche","plat_droite","dos_souple","bloc_gauche",
                                   "bloc_droite","papier_gauche","papier_droite","pupitre","silhouette_fermee"};
        for(unsigned i=0;i<names.size();++i)add(i,names[i]);
        for(unsigned i=0;i<Strips;++i){
            char name[16];
            std::snprintf(name,sizeof(name),"recto_%02u",i);
            add(Recto+i,name);
            std::snprintf(name,sizeof(name),"verso_%02u",i);
            add(Verso+i,name);
        }
        for(unsigned i=0;i<paper_.size();++i){
            char title[12];
            std::snprintf(title,sizeof(title),"Page %02u",i);
            const auto found=std::find(book.materialNames.begin(),book.materialNames.end(),title);
            if(found==book.materialNames.end())throw AssetImportError(std::string("Fables material missing: ")+title);
            paper_[i]=offsets.firstMaterial+uint32_t(found-book.materialNames.begin());
        }
        stand_.p={site.x,ground_+1.f,site.z};
        pose_=FromMatrix(XMMatrixRotationX(XM_PIDIV2)*XMMatrixTranslation(site.x+.078f,ground_+1.039f,site.z));
        char line[120];
        std::snprintf(line,sizeof(line),"fables=1668 source_triangles=%u x=%.3f z=%.3f\r\n",triangles,site.x,site.z);
        DiagnosticLine(line);
    }

    void Tick(const FrameInput& frame,bool enabled,float ground) {
        const auto& a=StandardVrActions();
        const auto& left=frame.PoseState(a.handPose,0);
        const auto& right=frame.PoseState(a.handPose,1);
        const float dt=float(std::clamp(frame.time-previousTime_,0.,.05));
        previousTime_=frame.time;
        if(!enabled||!left.tracked)return;
        if(gesture_.held)pose_=FromMatrix(XMLoadFloat4x4(&gripOffset_)*Matrix(left.pose));
        const auto readPosition=TransformPoint({-.045f,0,0},Matrix(pose_));
        const auto relative=TransformPoint(readPosition,XMMatrixInverse(nullptr,Matrix(frame.head)));
        // Estimate the shoulder and pelvis from the head's position and
        // horizontal heading. Head pitch and book orientation do not gate reading.
        static constexpr float ArmReach=.64f;
        static constexpr float ShoulderBelowHead=.25f;
        static constexpr float PelvisBelowHead=.64f;
        const auto forward=TransformDirection({0,0,1},Matrix(frame.head));
        const float heading=std::atan2(forward.x,forward.z);
        const auto body=XMMatrixRotationY(heading)*
            XMMatrixTranslation(frame.head.p.x,frame.head.p.y,frame.head.p.z);
        const auto shoulder=TransformPoint({-.18f,-ShoulderBelowHead,0},body);
        const auto pocket=TransformPoint({-.25f,-PelvisBelowHead-.09f,.12f},body);
        const bool belowPelvis=left.pose.p.y<frame.head.p.y-PelvisBelowHead;
        const bool atReach=Length(Sub(left.pose.p,shoulder))>=ArmReach;
        const bool heldBefore=gesture_.held;
        const bool canRead=!belowPelvis&&!atReach;
        const float grip=frame.Analog(a.grab,0);
        // Moving an already-open book never counts as a fresh release.
        if(!canRead&&grip>.12f)gesture_.reading=false;
        const auto grabPoint=storedInBag_?pocket:TransformPoint({-.079f,0,0},Matrix(pose_));
        const bool grabbed=gesture_.EvaluateGrip(grip,
                                                Length(Sub(left.pose.p,grabPoint))<.145f,canRead);
        if(grabbed){
            if(storedInBag_){
                pose_.p=left.pose.p;
                storedInBag_=false;
            }
            XMStoreFloat4x4(&gripOffset_,Matrix(pose_)*XMMatrixInverse(nullptr,Matrix(left.pose)));
            fallSpeed_=0.f;
        }
        if(heldBefore&&!gesture_.held&&belowPelvis){
            storedInBag_=true;
            fallSpeed_=0.f;
        }
        if(storedInBag_)return;
        if(!gesture_.held){
            const bool overStand=std::abs(pose_.p.x-stand_.p.x)<.22f&&std::abs(pose_.p.z-stand_.p.z)<.13f&&pose_.p.y>stand_.p.y-.01f;
            const float support=overStand?stand_.p.y+.039f:ground+.027f;
            if(pose_.p.y>support){
                fallSpeed_+=9.81f*dt;
                pose_.p.y=std::max(support,pose_.p.y-fallSpeed_*dt);
            }
            if(pose_.p.y<=support){
                fallSpeed_=0.f;
                pose_=FromMatrix(XMMatrixRotationX(XM_PIDIV2)*XMMatrixTranslation(pose_.p.x,support,pose_.p.z));
            }
        }
        auto point=TransformPoint({0,0,.025f},Matrix(right.pose));
        point=TransformPoint(point,XMMatrixInverse(nullptr,Matrix(pose_)));
        const auto sound=gesture_.Turn(point.x,point.y,point.z,right.tracked,dt);
        if(sound!=BookGesture::Sound::None)
            audio_.Play(sound==BookGesture::Sound::Settle,relative.x/.33f,Length(relative));
    }

    XMFLOAT3 Position() const {return pose_.p;}

    RenderContributions Bind(RenderContributions base) {
        underlying_=base;
        base.context=this;
        base.appendContext=[](void* p,RenderScene& render,const FrameInput& frame,double time){
            const auto& self=*static_cast<BookSession*>(p);
            auto upstream=self.underlying_;
            if(upstream.appendContext)upstream.appendContext(upstream.context,render,frame,time);
            self.Render(render,frame);
        };
        if(base.lightContext)base.lightContext=[](void* p,SceneLight& light,double t){
            auto upstream=static_cast<BookSession*>(p)->underlying_;
            upstream.lightContext(upstream.context,light,t);
        };
        if(base.residentTiles)base.residentTiles=[](void* p)->const GpuSceneCache* {
            auto upstream=static_cast<BookSession*>(p)->underlying_;
            return upstream.residentTiles(upstream.context);
        };
        return base;
    }
};

}

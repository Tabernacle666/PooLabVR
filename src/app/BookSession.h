#pragma once

#include "Assets.h"
#include "BookAudio.h"
#include "BookGesture.h"
#include "RenderContributions.h"
#include "VrInputMapping.h"
#include <cstdio>

namespace OASIS {

class BookSession {
    static constexpr unsigned Strips=20;
    static constexpr float Width=.171f;
    static constexpr float StackDepth=.019f;
    enum Part : unsigned { Back,Front,Spine,LeftStack,RightStack,LeftPaper,RightPaper,Stand,Recto,Verso=Recto+Strips,Count=Verso+Strips };
    std::array<RenderObject,Count> parts_{};
    std::array<uint32_t,BookGesture::SpreadCount*2> paper_{};
    BookGesture gesture_;
    BookAudio audio_;
    RenderContributions underlying_{};
    Pose pose_{},stand_{};
    XMFLOAT4X4 gripOffset_{};
    double previousTime_{};
    float ground_{},fallSpeed_{};
    bool placed_{};

    static std::wstring Asset() {
        const auto count=GetEnvironmentVariableW(L"OASIS_FABLES_ASSET",nullptr,0);
        if(!count)return {};
        std::wstring path(count,L'\0');
        const auto len=GetEnvironmentVariableW(L"OASIS_FABLES_ASSET",path.data(),count);
        if(!len||len>=count)Fail("Fables asset path");
        path.resize(len);
        return path;
    }

    // LoadSceneGLTF converts glTF +Z (the printed face) to engine -Z.
    // Keep the physical grip pivot fixed when presenting that face to the reader.
    static constexpr float GripX=-.079f;
    static Pose FaceReader(const Pose& current,const Pose& eye) {
        const auto pivot=TransformPoint({GripX,0,0},Matrix(current));
        const auto head=Matrix(eye);
        auto away=XMLoadFloat3(&pivot)-XMLoadFloat3(&eye.p);
        if(XMVectorGetX(XMVector3LengthSq(away))<.0001f)
            away=XMVector3TransformNormal(XMVectorSet(0,0,1,0),head);
        const auto z=XMVector3Normalize(away);
        const auto headUp=XMVector3TransformNormal(XMVectorSet(0,1,0,0),head);
        auto x=XMVector3Cross(headUp,z);
        if(XMVectorGetX(XMVector3LengthSq(x))<.0001f)
            x=XMVector3Cross(XMVector3TransformNormal(XMVectorSet(0,0,1,0),head),z);
        x=XMVector3Normalize(x);
        const auto y=XMVector3Cross(z,x);
        const XMMATRIX basis(XMVectorSetW(x,0.f),XMVectorSetW(y,0.f),XMVectorSetW(z,0.f),XMVectorSet(0,0,0,1));
        return FromMatrix(XMMatrixTranslation(-GripX,0,0)*basis*
            XMMatrixTranslation(pivot.x,pivot.y,pivot.z));
    }

    static bool ReadingFaceTowardEye(const Pose& current,const Pose& eye) {
        const auto model=Matrix(current);
        const auto center=TransformPoint({0,0,0},model);
        const auto toward=XMLoadFloat3(&eye.p)-XMLoadFloat3(&center);
        const auto face=XMVector3TransformNormal(XMVectorSet(0,0,-1,0),model);
        const auto up=XMVector3TransformNormal(XMVectorSet(0,1,0,0),model);
        const auto headUp=XMVector3TransformNormal(XMVectorSet(0,1,0,0),Matrix(eye));
        return XMVectorGetX(XMVector3Dot(face,toward))>0.f&&
               XMVectorGetX(XMVector3Dot(up,headUp))>0.f;
    }

    float Thickness(int left) const {
        // A complete codex remains in hand. The three sampled turns transfer
        // leaves between the two stacks without making either stack disappear.
        return StackDepth*(.035f+.31f*float(left));
    }

    void Publish(RenderScene& scene,unsigned part,FXMMATRIX local,FXMMATRIX world,
                 XMFLOAT3 scale={1,1,1},uint32_t material=Invalid) const {
        auto obj=parts_[part];
        obj.current=FromMatrix(local*world);
        obj.previous=obj.current;
        obj.scale=scale;
        if(material!=Invalid)obj.material=material;
        scene.objects.push_back(obj);
    }

    void Render(RenderScene& scene) const {
        if(!placed_)return;
        const auto book=Matrix(pose_);
        const auto identity=XMMatrixIdentity();
        const float angle=(1.f-gesture_.opening)*XM_PI;
        const auto right=XMMatrixRotationY(angle)*XMMatrixTranslation(0,0,StackDepth*(1.f-gesture_.opening));
        Publish(scene,Stand,identity,Matrix(stand_));
        Publish(scene,Back,identity,book);
        Publish(scene,Front,right,book);
        Publish(scene,Spine,XMMatrixTranslation(0,0,.006f*gesture_.opening),book,
                {.46f+.54f*gesture_.opening,1.f,1.f-.39f*gesture_.opening});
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
    static bool Enabled(){return GetEnvironmentVariableW(L"OASIS_FABLES_ASSET",nullptr,0)!=0;}

    BookSession(SceneData& scene,const Pose& eye,float ground):ground_(ground) {
        auto book=LoadSceneGLTF(Asset(),true);
        if(book.meshNodeNames.size()!=book.objects.size())Fail("Fables mesh nodes");
        const auto bookPart=[&](std::string_view name){
            const auto found=std::find(book.meshNodeNames.begin(),book.meshNodeNames.end(),name);
            if(found==book.meshNodeNames.end())Fail("Fables mesh part missing");
            return book.objects[found-book.meshNodeNames.begin()];
        };
        const auto n=scene.mg2ForestParts.size();
        const auto offsets=AppendRigidAsset(scene,book);
        scene.mg2ForestParts.resize(n);
        constexpr std::array names{"plat_gauche","plat_droite","dos_souple","bloc_gauche",
                                   "bloc_droite","papier_gauche","papier_droite","pupitre"};
        for(unsigned i=0;i<names.size();++i)parts_[i]=bookPart(names[i]);
        for(unsigned i=0;i<Strips;++i){
            char name[16];
            std::snprintf(name,sizeof(name),"recto_%02u",i);
            parts_[Recto+i]=bookPart(name);
            std::snprintf(name,sizeof(name),"verso_%02u",i);
            parts_[Verso+i]=bookPart(name);
        }
        for(auto& p:parts_){
            p.material+=offsets.firstMaterial;
            p.mesh+=offsets.firstMesh;
            p.id=0x56000000u|p.mesh;
        }
        for(unsigned i=0;i<paper_.size();++i){
            char title[12];
            std::snprintf(title,sizeof(title),"Page %02u",i);
            const auto found=std::find(book.materialNames.begin(),book.materialNames.end(),title);
            if(found==book.materialNames.end())Fail("Fables page material missing");
            paper_[i]=offsets.firstMaterial+uint32_t(found-book.materialNames.begin());
        }
        const auto site=TransformPoint({-.58f,0.f,.91f},Matrix(eye));
        stand_.p={site.x,ground+1.f,site.z};
        pose_=FromMatrix(XMMatrixRotationX(XM_PIDIV2)*XMMatrixTranslation(site.x+.078f,ground+1.039f,site.z));
        placed_=true;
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
        const bool read=relative.z>(gesture_.reading?.28f:.34f)&&relative.z<(gesture_.reading?.66f:.58f)&&
            std::abs(relative.x)<.30f&&relative.y>-.52f&&relative.y<.04f;
        const auto grabPoint=TransformPoint({GripX,0,0},Matrix(pose_));
        const bool wasReading=gesture_.reading;
        const bool grabbed=gesture_.EvaluateGrip(frame.Analog(a.grab,0),Length(Sub(left.pose.p,grabPoint))<.145f,read);
        if(grabbed){
            pose_=FaceReader(pose_,frame.head);
            XMStoreFloat4x4(&gripOffset_,Matrix(pose_)*XMMatrixInverse(nullptr,Matrix(left.pose)));
            fallSpeed_=0.f;
        }else if(gesture_.held&&!wasReading&&gesture_.reading&&!ReadingFaceTowardEye(pose_,frame.head)){
            // Raising the closed volume can rotate the wrist by a half-turn.
            // Correct only on entry to reading, never while freely inspecting
            // the open volume or deliberately turning its leather back around.
            pose_=FaceReader(pose_,frame.head);
            XMStoreFloat4x4(&gripOffset_,Matrix(pose_)*XMMatrixInverse(nullptr,Matrix(left.pose)));
        }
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

    bool Held() const {return gesture_.held;}
    XMFLOAT3 Position() const {return pose_.p;}
    float Ground() const {return ground_;}

    RenderContributions Bind(RenderContributions base) {
        underlying_=base;
        base.context=this;
        base.appendContext=[](void* p,RenderScene& render,const FrameInput& frame,double time){
            const auto& self=*static_cast<BookSession*>(p);
            auto upstream=self.underlying_;
            if(upstream.appendContext)upstream.appendContext(upstream.context,render,frame,time);
            self.Render(render);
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

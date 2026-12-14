#pragma once

#include "Assets.h"
#include "BookAudio.h"
#include "BookGesture.h"
#include "BookLeaf.h"
#include "RenderContributions.h"
#include "VrInputMapping.h"
#include <cstdio>
#include <string_view>

namespace OASIS {

class BookSession {
    static constexpr float Width=BookLeaf::Width;
    static constexpr float StackDepth=.019f;
    enum Part : unsigned { Back,Front,Spine,LeftStack,RightStack,LeftPaper,RightPaper,Stand,Proxy,Count };
    std::array<std::vector<RenderObject>,Count> parts_{};
    std::array<uint32_t,BookGesture::SpreadCount*2> paper_{};
    BookGesture gesture_;
    BookLeaf leaf_;
    struct Fragment {
        bool exists{},held{};
        Pose pose{};
        XMFLOAT4X4 grip{};
        XMFLOAT3 velocity{},anchor{};
    };
    struct SheetState {
        Fragment corner,loose;
        bool detached{};
    };
    std::vector<SheetState> sheets_;
    bool rightPinched_{};

    int Attached(int boundary,int direction)const{
        if(direction>0){
            for(int i=boundary;i<int(sheets_.size());++i)
                if(!sheets_[size_t(i)].detached)return i;
        }else{
            for(int i=boundary-1;i>=0;--i)
                if(!sheets_[size_t(i)].detached)return i;
        }
        return -1;
    }
    int ActiveLeaf(int direction)const {
        return Attached(gesture_.spread,direction);
    }
    int VisiblePage(bool left,int boundary)const{
        const int index=Attached(boundary,left?-1:1);
        if(index<0)return left?0:int(paper_.size())-1;
        return 2*index+(left?2:1);
    }
    int Behind(bool left,int page)const{
        const int leaf=(page-1)/2;
        return VisiblePage(left,left?leaf:leaf+1);
    }
    bool Torn(int page)const{
        if(page<=0||page>=int(paper_.size())-1)return false;
        return sheets_[size_t((page-1)/2)].corner.exists;
    }
    float RemovedThickness(int boundary)const{
        // The authored edge block represents 171 physical leaves. Removing
        // one of the sampled leaves removes its actual paper caliper, not
        // the several millimetres traversed between sampled printed spreads.
        constexpr float caliper=StackDepth/171.f;
        float removed=0.f;
        for(int i=0;i<boundary&&i<int(sheets_.size());++i)
            if(sheets_[size_t(i)].detached)removed+=caliper;
        return removed;
    }
    void StackHeights(int& left,int& rightPage,float& leftTop,float& rightTop)const{
        int lb=gesture_.spread,rb=gesture_.spread;
        const int moving=gesture_.direction?ActiveLeaf(gesture_.direction):-1;
        if(moving>=0&&gesture_.direction>0)rb=moving+1;
        if(moving>=0&&gesture_.direction<0)lb=moving;
        left=VisiblePage(true,lb);rightPage=VisiblePage(false,rb);
        const float total=StackDepth-RemovedThickness(int(sheets_.size()));
        const float hLeft=std::clamp(Thickness(lb)-RemovedThickness(lb),.0001f,total-.0001f);
        leftTop=StackDepth-hLeft;rightTop=StackDepth-(total-hLeft);
    }
    bool UpdateFragments(const PoseActionState& hand,bool pinch,float dt,float ground){
        bool occupied=false;
        const auto handPoint=TransformPoint({0,0,.025f},Matrix(hand.pose));
        for(unsigned index=0;index<sheets_.size();++index){
            auto& sheet=sheets_[index];
            for(unsigned kind=0;kind<2;++kind){
                auto& f=kind?sheet.loose:sheet.corner;
                if(!f.exists)continue;
                if(!f.held&&!occupied&&pinch&&!rightPinched_&&hand.tracked&&!gesture_.direction){
                    const auto local=TransformPoint(handPoint,XMMatrixInverse(nullptr,Matrix(f.pose)));
                    const float u=local.x/Width;
                    if(std::abs(local.z)<.055f&&leaf_.Contains(index,kind==0,u,local.y,.009f)){
                        f.anchor=leaf_.ClampGrip(index,kind==0,u,local.y);
                        XMStoreFloat4x4(&f.grip,Matrix(f.pose)*XMMatrixInverse(nullptr,Matrix(hand.pose)));
                        f.held=true;f.velocity={};
                    }
                }
                if(f.held){
                    if(hand.tracked&&pinch){
                        const auto next=FromMatrix(XMLoadFloat4x4(&f.grip)*Matrix(hand.pose));
                        if(dt>.0001f){
                            const auto velocity=Scale(Sub(next.p,f.pose.p),1.f/dt);
                            f.velocity=Scale(velocity,std::min(1.f,3.f/std::max(.001f,Length(velocity))));
                        }
                        f.pose=next;occupied=true;continue;
                    }
                    f.held=false;
                }
                const auto centre=TransformPoint(f.anchor,Matrix(f.pose));
                const bool overStand=std::abs(centre.x-stand_.p.x)<.25f&&
                    std::abs(centre.z-stand_.p.z)<.17f&&centre.y>stand_.p.y+.005f;
                const float support=overStand?stand_.p.y+.015f:ground+.003f;
                if(centre.y>support||f.velocity.y>0.f){
                    f.velocity.y-=9.81f*dt;
                    const float drag=1.f/(1.f+dt*(2.5f+2.f*Length(f.velocity)));
                    f.velocity=Scale(f.velocity,drag);f.pose.p=Add(f.pose.p,Scale(f.velocity,dt));
                }
                if(TransformPoint(f.anchor,Matrix(f.pose)).y<=support){
                    const auto at=TransformPoint(f.anchor,Matrix(f.pose));
                    const auto resting=XMMatrixRotationX(XM_PIDIV2);
                    const auto offset=TransformPoint(f.anchor,resting);
                    f.pose=FromMatrix(resting*XMMatrixTranslation(at.x-offset.x,support-offset.y,at.z-offset.z));
                    f.velocity={};
                }
            }
        }
        return occupied;
    }
    void Tear(const PoseActionState& hand,XMFLOAT3 point){
        const int index=ActiveLeaf(gesture_.direction);
        if(index<0)return;
        auto& sheet=sheets_[size_t(index)];
        const Paper::Pull pull{gesture_.GraspY(),
            std::max(0.f,std::hypot(point.x,point.z)-gesture_.GraspX()),
            point.y-gesture_.GraspY(),point.z-gesture_.PullNormal(),
            uint32_t(index+1)*1668u};
        // A central, predominantly transverse pull loads the spine instead
        // of a corner. A second pull on a damaged leaf can free its remainder.
        const bool whole=sheet.corner.exists||
            (std::abs(pull.gripY)<.048f&&pull.outward>1.15f*std::abs(pull.vertical));
        auto& f=whole?sheet.loose:sheet.corner;
        f.anchor=whole?leaf_.ClampGrip(unsigned(index),false,.985f,pull.gripY):
            leaf_.Tear(unsigned(index),pull);
        auto matrix=leaf_.GripTangent(unsigned(index),f.anchor)*Matrix(pose_);
        const auto delta=Sub(TransformPoint({0,0,.025f},Matrix(hand.pose)),TransformPoint(f.anchor,matrix));
        matrix.r[3]+=XMVectorSet(delta.x,delta.y,delta.z,0.f);
        f.pose=FromMatrix(matrix);f.exists=f.held=true;f.velocity={};
        XMStoreFloat4x4(&f.grip,matrix*XMMatrixInverse(nullptr,Matrix(hand.pose)));
        if(whole){
            sheet.detached=true;
            gesture_.ClearTurn();
            leaf_.Bend(-1,0.f,0.f,0.f,0.f,0.f,0.f);
        }
    }
    unsigned hapticPageSerial_{};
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
        const auto pose=FromMatrix(local*world);
        for(auto obj:parts_[part]){
            obj.current=obj.previous=pose;
            obj.scale=scale;
            if(material!=Invalid)obj.material=material;
            scene.objects.push_back(obj);
        }
    }

    void Render(RenderScene& scene,const FrameInput& input) const {
        if(!placed_)return;
        const auto book=Matrix(pose_);
        const auto identity=XMMatrixIdentity();
        for(size_t i=0;i<sheets_.size();++i){
            const auto& sheet=sheets_[i];
            if(sheet.corner.exists)
                leaf_.CornerFlat(scene,paper_[2*i+1],paper_[2*i+2],uint32_t(i),Matrix(sheet.corner.pose));
            if(sheet.loose.exists)
                leaf_.LooseFlat(scene,paper_[2*i+1],paper_[2*i+2],uint32_t(i),Matrix(sheet.loose.pose));
        }
        // The table stays at the spawn site even when the book is carried away.
        const float distance=Length(Sub(pose_.p,input.head.p));
        const float reach=input.SceneFarZ()+2.f;
        if(Length(Sub(stand_.p,input.head.p))<=reach)Publish(scene,Stand,identity,Matrix(stand_));
        if(!gesture_.held&&distance>reach){scene.count=uint32_t(scene.objects.size());return;}
        // The low-detail mesh represents the closed volume only.
        if(!gesture_.held&&gesture_.opening<.01f&&distance>12.f){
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
        int left{},rightPage{};float leftTop{},rightTop{};
        StackHeights(left,rightPage,leftTop,rightTop);
        const bool moving=gesture_.direction!=0;
        const float hLeft=StackDepth-leftTop,hRight=StackDepth-rightTop;
        Publish(scene,LeftStack,XMMatrixTranslation(0,0,leftTop),book,{1,1,hLeft/StackDepth});
        Publish(scene,RightStack,XMMatrixTranslation(0,0,rightTop)*right,book,{1,1,hRight/StackDepth});
        const auto stackPaper=[&](bool onLeft,int page,float top,FXMMATRIX support){
            int base=page;
            unsigned layers=0;
            while(Torn(base)){base=Behind(onLeft,base);++layers;}
            // Missing leaves do not occur in the reading stack. Torn leaves
            // retain their place and show the next surviving printed face.
            constexpr float caliper=StackDepth/171.f;
            Publish(scene,onLeft?LeftPaper:RightPaper,
                    XMMatrixTranslation(0,0,top-.00015f+caliper*layers)*support,
                    book,{1,1,1},paper_[size_t(base)]);
            unsigned layer=0;
            for(int i=page;i!=base;i=Behind(onLeft,i)){
                const auto transform=XMMatrixTranslation(0,0,top-.00015f+caliper*layer++)*support*book;
                leaf_.RemainingFlat(scene,onLeft,paper_[size_t(i)],uint32_t(i),transform);
            }
        };
        stackPaper(true,left,leftTop,identity);
        stackPaper(false,rightPage,rightTop,right);

        if(moving){
            const int i=ActiveLeaf(gesture_.direction);
            if(i>=0)leaf_.Moving(scene,unsigned(i),paper_[2*i+1],paper_[2*i+2],book);
        }
        scene.count=uint32_t(scene.objects.size());
    }

public:
    static bool Enabled(){return GetEnvironmentVariableW(L"OASIS_FABLES_ASSET",nullptr,0)!=0;}

    BookSession(SceneData& scene,const Pose& eye,float ground):ground_(ground) {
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
        for(unsigned i=0;i<paper_.size();++i){
            char title[12];
            std::snprintf(title,sizeof(title),"Page %02u",i);
            const auto found=std::find(book.materialNames.begin(),book.materialNames.end(),title);
            if(found==book.materialNames.end())throw AssetImportError(std::string("Fables material missing: ")+title);
            paper_[i]=offsets.firstMaterial+uint32_t(found-book.materialNames.begin());
        }
        sheets_.resize((paper_.size()-2)/2);
        leaf_.Install(scene,sheets_.size());
        const auto site=TransformPoint({-.58f,0.f,.91f},Matrix(eye));
        stand_.p={site.x,ground+1.f,site.z};
        pose_=FromMatrix(XMMatrixRotationX(XM_PIDIV2)*XMMatrixTranslation(site.x+.078f,ground+1.039f,site.z));
        placed_=true;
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
        leaf_.Sync();
        if(!enabled)return;
        const bool pinch=right.tracked&&frame.Analog(a.grab,1)>(rightPinched_?.42f:.58f);
        const bool fragmentHeld=UpdateFragments(right,pinch,dt,ground);
        rightPinched_=pinch;
        if(!left.tracked)return;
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
        const int forward=ActiveLeaf(1),backward=ActiveLeaf(-1);
        const int active=gesture_.direction?ActiveLeaf(gesture_.direction):(point.x>0.f?forward:backward);
        const bool graspable=active>=0&&leaf_.Contains(unsigned(active),false,
            std::clamp(std::abs(point.x)/Width,0.f,1.f),point.y,.009f);
        const auto sound=gesture_.Turn(point.x,point.y,point.z,right.tracked&&!fragmentHeld,
            pinch&&!fragmentHeld,graspable,forward>=0?forward+1:-1,backward,active>=0,dt);
        if(sound==BookGesture::Sound::Tear)Tear(right,point);
        if(sound==BookGesture::Sound::Settle||sound==BookGesture::Sound::Tear)++hapticPageSerial_;
        if(sound!=BookGesture::Sound::None)
            audio_.Play(sound==BookGesture::Sound::Tear?2u:sound==BookGesture::Sound::Settle?1u:0u,
                        relative.x/.33f,Length(relative));
        if(gesture_.direction){
            int l{},r{};float leftTop{},rightTop{};
            StackHeights(l,r,leftTop,rightTop);
            leaf_.Bend(ActiveLeaf(gesture_.direction),gesture_.direction>0?gesture_.progress:1.f-gesture_.progress,
                       gesture_.opening,leftTop,rightTop,gesture_.curl,gesture_.lift);
        }else leaf_.Bend(-1,0.f,0.f,0.f,0.f,0.f,0.f);
    }

    bool Held() const {return gesture_.held;}
    unsigned HapticPageSerial()const{return hapticPageSerial_;}
    XMFLOAT3 Position() const {return pose_.p;}
    float Ground() const {return ground_;}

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

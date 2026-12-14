#pragma once

#include "Assets.h"
#include "BookAudio.h"
#include "BookGesture.h"
#include "BookLeaf.h"
#include "PaperSplit.h"
#include "PaperFlight.h"
#include "Graphics.h"
#include <optional>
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
        unsigned sheet{};
        bool corner{},retired{},runtime{};
        Pose pose{};
        std::array<XMFLOAT4X4,2> grip{};
        std::array<XMFLOAT3,2> anchor{};
        std::array<bool,2> held{};
        int primary{-1};
        XMFLOAT3 velocity{},angularVelocity{};
        float stress{};
        bool splitBlocked{},sleeping{};
        Paper::Surface surface;
        Paper::Metrics metrics;
        std::array<uint32_t,2> meshes{Invalid,Invalid};
    };
    struct SheetState {bool torn{},detached{};};
    struct PendingSplit {
        size_t parent{};
        std::array<Paper::Surface,2> surfaces;
        std::array<std::array<uint32_t,2>,2> meshes{{{Invalid,Invalid},{Invalid,Invalid}}};
    };
    std::vector<SheetState> sheets_;
    std::vector<Fragment> fragments_;
    std::optional<PendingSplit> pending_;
    std::array<bool,2> pinched_{};
    bool looseHeld_{};
    uint32_t fractureSerial_{};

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
        return sheets_[size_t((page-1)/2)].torn;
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
    static XMFLOAT3 HandPoint(const PoseActionState& hand){
        return TransformPoint({0,0,.025f},Matrix(hand.pose));
    }
    Paper::Surface SourceSurface(unsigned sheet,bool corner)const{
        Paper::Surface surface;
        for(unsigned c=0;c<BookLeaf::Columns;++c){
            const float u=float(c)/BookLeaf::Columns,v=float(c+1)/BookLeaf::Columns;
            const auto a=leaf_.Interval(sheet,corner,u),b=leaf_.Interval(sheet,corner,v);
            const Paper::Point p{Width*u,a.x},q{Width*v,b.x},r{Width*v,b.y},s{Width*u,a.y};
            Paper::Add(surface,{p,q,r});Paper::Add(surface,{p,r,s});
        }
        return surface;
    }
    static std::vector<Vertex> Triangles(const Paper::Surface& surface,bool verso){
        std::vector<Vertex> vertices;vertices.reserve(surface.size()*3u);
        const float normal=verso?1.f:-1.f;
        for(auto t:surface){
            if(!verso)std::swap(t[1],t[2]);
            for(auto p:t)vertices.push_back({{p.x,p.y,normal*.00006f},{0,0,normal},
                {verso?1.f-p.x/Width:p.x/Width,.5f-p.y/(2.f*BookLeaf::HalfHeight)}});
        }
        return vertices;
    }
    void AttachHand(Fragment& f,unsigned hand,const PoseActionState& controller,XMFLOAT3 anchor){
        f.anchor[hand]=anchor;f.held[hand]=true;f.sleeping=false;
        XMStoreFloat4x4(&f.grip[hand],Matrix(f.pose)*XMMatrixInverse(nullptr,Matrix(controller.pose)));
        if(f.primary<0)f.primary=int(hand);
    }
    void BeginSplit(Graphics& graphics,size_t index){
        auto& f=fragments_[index];
        const Paper::Point a{f.anchor[0].x,f.anchor[0].y},b{f.anchor[1].x,f.anchor[1].y};
        auto division=Paper::Divide(f.surface,a,b,++fractureSerial_);
        // Empty or numerically microscopic fragments cannot carry a grip.
        if(!Paper::Contains(division.side[0],a)||!Paper::Contains(division.side[1],b)||
           Paper::Area(division.side[0])<1.e-7f||Paper::Area(division.side[1])<1.e-7f)return;
        PendingSplit candidate;candidate.parent=index;candidate.surfaces=std::move(division.side);
        for(unsigned part=0;part<2;++part)for(unsigned face=0;face<2;++face){
            auto vertices=Triangles(candidate.surfaces[part],face!=0);
            const auto mesh=graphics.CreateRuntimeMesh(vertices);
            if(!mesh){
                // No partial fracture: retain all paper and release only the
                // unpublished pages. Another pull can retry after retirement.
                for(const auto& pair:candidate.meshes)for(auto m:pair)
                    if(m!=Invalid)graphics.ReleaseRuntimeMesh(m);
                f.splitBlocked=true;
                DiagnosticLine("paper_split deferred=runtime_geometry_capacity\r\n");
                return;
            }
            candidate.meshes[part][face]=*mesh;
        }
        pending_=std::move(candidate);
    }
    bool CompleteSplit(Graphics& graphics,const PoseActionState& left,const PoseActionState& right){
        if(!pending_)return false;
        for(const auto& pair:pending_->meshes)for(auto mesh:pair)
            if(!graphics.RuntimeMeshReady(mesh))return false;
        const auto index=pending_->parent;
        auto& source=fragments_[index];
        const PoseActionState* hands[]{&left,&right};
        std::array<Fragment,2> result;
        for(unsigned hand=0;hand<2;++hand){
            auto& child=result[hand];
            child.sheet=source.sheet;child.runtime=true;child.pose=source.pose;
            child.surface=std::move(pending_->surfaces[hand]);child.meshes=pending_->meshes[hand];
            child.metrics=Paper::Measure(child.surface);
            child.anchor[hand]=source.anchor[hand];child.angularVelocity=source.angularVelocity;
            // The centre of a child inherits the parent's rigid velocity
            // field at that location, including rotation at separation.
            const XMFLOAT3 offset{child.metrics.centre.x-source.metrics.centre.x,
                                  child.metrics.centre.y-source.metrics.centre.y,0.f};
            child.velocity=Add(source.velocity,Cross3(source.angularVelocity,
                TransformDirection(offset,Matrix(source.pose))));
            if(source.held[hand]&&hands[hand]->tracked){
                child.pose.p=Add(child.pose.p,Sub(HandPoint(*hands[hand]),
                    TransformPoint(child.anchor[hand],Matrix(child.pose))));
                AttachHand(child,hand,*hands[hand],child.anchor[hand]);
            }
        }
        source.retired=true;
        if(source.runtime)for(auto mesh:source.meshes)graphics.ReleaseRuntimeMesh(mesh);
        source.held={};source.primary=-1;Paper::Surface{}.swap(source.surface);
        pending_.reset();
        for(auto& child:result)fragments_.push_back(std::move(child));
        ++hapticPageSerial_;
        audio_.Play(2u,0.f,.4f);
        return true;
    }
    static XMFLOAT3 Cross3(XMFLOAT3 a,XMFLOAT3 b){
        return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    }
    static XMFLOAT3 LocalCentre(const Fragment& f){return {f.metrics.centre.x,f.metrics.centre.y,0.f};}
    static void MoveCentre(Fragment& f,XMFLOAT3 world){
        const auto offset=TransformDirection(LocalCentre(f),Matrix(f.pose));
        f.pose.p=Sub(world,offset);
    }
    void Flight(Fragment& f,float dt,float ground){
        if(f.sleeping||f.metrics.mass<=0.f||dt<=0.f)return;
        constexpr Paper::Stock paper{};
        const unsigned steps=std::max(1u,unsigned(std::ceil(dt*240.f)));
        const float h=dt/float(steps);
        const float normalK=Paper::DragCoefficient(f.metrics.area,f.metrics.mass,paper.normalDrag,paper);
        const float edgeK=Paper::DragCoefficient(f.metrics.area,f.metrics.mass,paper.edgeDrag,paper);
        const float width=f.metrics.maximum.x-f.metrics.minimum.x;
        const float height=f.metrics.maximum.y-f.metrics.minimum.y;
        for(unsigned step=0;step<steps&&!f.sleeping;++step){
            const auto model=Matrix(f.pose),inverse=XMMatrixInverse(nullptr,model);
            const auto normal=Unit(TransformDirection({0,0,1},model));
            const auto centre=TransformPoint(LocalCentre(f),model);
            f.velocity.y-=9.81f*h;
            const float vn=Dot(f.velocity,normal);
            const auto tangent=Sub(f.velocity,Scale(normal,vn));
            const float vt=Length(tangent);
            const float nextNormal=Paper::DragSpeed(vn,normalK,h);
            const float nextTangent=Paper::DragSpeed(vt,edgeK,h);
            f.velocity=Add(Scale(normal,nextNormal),Scale(tangent,vt>1.e-6f?nextTangent/vt:0.f));

            // Approximate unsteady centre of pressure: incoming tangential
            // flow biases the pressure towards the leading edge. Its lever
            // arm acts on the actual area moments of this fragment.
            const auto flow=TransformDirection(tangent,inverse);
            const float speed=std::hypot(vn,vt);
            const float flowScale=1.f/std::max(.15f,speed);
            const float shiftX=.12f*width*std::clamp(flow.x*flowScale,-1.f,1.f);
            const float shiftY=.12f*height*std::clamp(flow.y*flowScale,-1.f,1.f);
            const float force=f.metrics.mass*(nextNormal-vn)/h;
            const auto omega=TransformDirection(f.angularVelocity,inverse);
            // Linearized rotational drag from the local distributed air
            // load, integrated implicitly so small fragments remain stable.
            const float damping=1.f+h*(2.f+3.f*std::abs(vn));
            XMFLOAT3 localOmega{
                (omega.x+h*shiftY*force/std::max(1.e-12f,f.metrics.ix))/damping,
                (omega.y-h*shiftX*force/std::max(1.e-12f,f.metrics.iy))/damping,
                omega.z/(1.f+3.f*h)};
            f.angularVelocity=TransformDirection(localOmega,model);
            const float spin=Length(f.angularVelocity);
            if(spin>1.e-5f){
                const auto axis=Unit(f.angularVelocity);
                const auto delta=XMQuaternionRotationAxis(XMLoadFloat3(&axis),spin*h);
                XMStoreFloat4(&f.pose.q,XMQuaternionNormalize(
                    XMQuaternionMultiply(XMLoadFloat4(&f.pose.q),delta)));
            }
            MoveCentre(f,Add(centre,Scale(f.velocity,h)));

            // Contact comes from the actual material boundary (all source
            // triangle vertices), not the book origin or the grip point.
            const auto next=Matrix(f.pose);
            const auto at=TransformPoint(LocalCentre(f),next);
            const bool overStand=std::abs(at.x-stand_.p.x)<.25f&&
                std::abs(at.z-stand_.p.z)<.17f&&centre.y>stand_.p.y+.010f;
            const float support=overStand?stand_.p.y+.012f:ground;
            float bottom=at.y;
            for(const auto& tri:f.surface)for(auto p:tri)
                bottom=std::min(bottom,TransformPoint({p.x,p.y,0.f},next).y);
            if(bottom<support+.0002f){
                f.pose.p.y+=support+.0002f-bottom;
                if(f.velocity.y<0.f)f.velocity.y*= -.08f;
                f.velocity.x*=std::exp(-15.f*h);f.velocity.z*=std::exp(-15.f*h);
                // Ground contact damps rotation and lays the sheet flat
                // while preserving its in-plane direction and visible side.
                const auto n=Unit(TransformDirection({0,0,1},Matrix(f.pose)));
                const XMFLOAT3 up{0,n.y>=0.f?1.f:-1.f,0};
                const auto axis=Cross3(n,up);
                const auto len=Length(axis);
                const float angle=std::atan2(len,std::clamp(Dot(n,up),-1.f,1.f));
                const auto heldCentre=TransformPoint(LocalCentre(f),Matrix(f.pose));
                if(len>1.e-5f){
                    const auto unit=Scale(axis,1.f/len);
                    const auto delta=XMQuaternionRotationAxis(XMLoadFloat3(&unit),
                        angle*(1.f-std::exp(-22.f*h)));
                    XMStoreFloat4(&f.pose.q,XMQuaternionNormalize(
                        XMQuaternionMultiply(XMLoadFloat4(&f.pose.q),delta)));
                    MoveCentre(f,heldCentre);
                }
                f.angularVelocity=Scale(f.angularVelocity,std::exp(-22.f*h));
                if(angle<.025f&&Length(f.velocity)<.12f&&Length(f.angularVelocity)<.2f){
                    if(len>1.e-5f){
                        const auto unit=Scale(axis,1.f/len);
                        const auto rest=XMQuaternionRotationAxis(XMLoadFloat3(&unit),angle*std::exp(-22.f*h));
                        XMStoreFloat4(&f.pose.q,XMQuaternionNormalize(
                            XMQuaternionMultiply(XMLoadFloat4(&f.pose.q),rest)));
                    }
                    MoveCentre(f,{heldCentre.x,support+.0002f,heldCentre.z});
                    f.sleeping=true;f.velocity={};f.angularVelocity={};
                }
            }
        }
    }
    bool UpdateFragments(Graphics& graphics,const PoseActionState& left,const PoseActionState& right,
                         const std::array<bool,2>& pinch,float dt,float ground){
        const PoseActionState* hands[]{&left,&right};
        CompleteSplit(graphics,left,right);
        std::array<bool,2> occupied{};
        for(auto& f:fragments_)if(!f.retired){
            for(unsigned h=0;h<2;++h){
                if(f.held[h]&&(!pinch[h]||!hands[h]->tracked))f.held[h]=false;
                if(f.held[h])occupied[h]=true;
            }
            if(f.primary>=0&&!f.held[unsigned(f.primary)]){
                f.primary=-1;
                for(unsigned h=0;h<2;++h)if(f.held[h]){
                    AttachHand(f,h,*hands[h],f.anchor[h]);break;
                }
            }
        }
        // Grab the closest actual surviving surface, not the original bounds.
        for(unsigned h=0;h<2;++h){
            if(occupied[h]||!pinch[h]||pinched_[h]||!hands[h]->tracked||
               (h==0&&gesture_.held)||gesture_.direction)continue;
            size_t best=fragments_.size();float distance=.055f;XMFLOAT3 anchor{};
            for(size_t i=0;i<fragments_.size();++i){
                const auto& f=fragments_[i];if(f.retired)continue;
                const auto p=TransformPoint(HandPoint(*hands[h]),XMMatrixInverse(nullptr,Matrix(f.pose)));
                if(std::abs(p.z)<distance&&Paper::Contains(f.surface,{p.x,p.y})){
                    best=i;distance=std::abs(p.z);anchor={p.x,p.y,0.f};
                }
            }
            if(best<fragments_.size()){
                AttachHand(fragments_[best],h,*hands[h],anchor);occupied[h]=true;
            }
        }
        for(size_t i=0;i<fragments_.size();++i){
            auto& f=fragments_[i];if(f.retired)continue;
            if(f.primary>=0){
                const unsigned h=unsigned(f.primary);
                const auto next=FromMatrix(XMLoadFloat4x4(&f.grip[h])*Matrix(hands[h]->pose));
                if(dt>.0001f){
                    const auto centre=LocalCentre(f);
                    const auto velocity=Scale(Sub(TransformPoint(centre,Matrix(next)),
                        TransformPoint(centre,Matrix(f.pose))),1.f/dt);
                    f.velocity=velocity;
                    f.angularVelocity=hands[h]->angularVelocity;
                }
                f.pose=next;
                if(f.held[0]&&f.held[1]&&!pending_&&!f.splitBlocked){
                    const float rest=Length(Sub(f.anchor[1],f.anchor[0]));
                    const float stretch=Length(Sub(HandPoint(right),HandPoint(left)))-rest;
                    // Tear work accumulates only under persistent tension.
                    // The material grain makes longitudinal tears easier.
                    const float grain=std::abs(f.anchor[1].x-f.anchor[0].x)/std::max(.001f,rest);
                    const float threshold=.0022f+.0018f*grain;
                    f.stress=std::max(0.f,f.stress+dt*(stretch-.018f));
                    if(f.stress>threshold){f.stress=0.f;BeginSplit(graphics,i);}
                }else f.stress=0.f;
                if(!f.held[0]||!f.held[1])f.splitBlocked=false;
                continue;
            }
            f.stress=0.f;
            f.splitBlocked=false;
            Flight(f,dt,ground);
        }
        looseHeld_=occupied[0]||occupied[1];
        return occupied[1];
    }
    void Tear(const PoseActionState& hand,XMFLOAT3 point){
        const int index=ActiveLeaf(gesture_.direction);
        if(index<0)return;
        auto& sheet=sheets_[size_t(index)];
        const Paper::Pull pull{gesture_.GraspY(),
            std::max(0.f,std::hypot(point.x,point.z)-gesture_.GraspX()),
            point.y-gesture_.GraspY(),point.z-gesture_.PullNormal(),
            uint32_t(index+1)*1668u};
        const bool whole=sheet.torn||
            (std::abs(pull.gripY)<.048f&&pull.outward>1.15f*std::abs(pull.vertical));
        Fragment f;f.sheet=unsigned(index);f.corner=!whole;
        const auto anchor=whole?leaf_.ClampGrip(unsigned(index),false,.985f,pull.gripY):
            leaf_.Tear(unsigned(index),pull);
        f.surface=SourceSurface(unsigned(index),!whole);
        f.metrics=Paper::Measure(f.surface);
        auto matrix=leaf_.GripTangent(unsigned(index),anchor)*Matrix(pose_);
        const auto delta=Sub(HandPoint(hand),TransformPoint(anchor,matrix));
        matrix.r[3]+=XMVectorSet(delta.x,delta.y,delta.z,0.f);
        f.pose=FromMatrix(matrix);
        AttachHand(f,1,hand,anchor);
        fragments_.push_back(std::move(f));
        looseHeld_=true;
        if(whole){
            sheet.detached=true;
            gesture_.ClearTurn();
            leaf_.Bend(-1,0.f,0.f,0.f,0.f,0.f,0.f);
        }else sheet.torn=true;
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
        for(size_t i=0;i<fragments_.size();++i){
            const auto& f=fragments_[i];if(f.retired)continue;
            const auto front=paper_[2*f.sheet+1],back=paper_[2*f.sheet+2];
            if(f.runtime){
                for(unsigned side=0;side<2;++side){
                    RenderObject object{};object.mesh=f.meshes[side];object.material=side?back:front;
                    object.id=0x56900000u+uint32_t(2*i+side);
                    object.current=object.previous=f.pose;object.scale={1,1,1};
                    object.flags=NoCollision|DynamicObject;scene.objects.push_back(object);
                }
            }else if(f.corner)leaf_.CornerFlat(scene,front,back,f.sheet,Matrix(f.pose));
            else leaf_.LooseFlat(scene,front,back,f.sheet,Matrix(f.pose));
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

    void Tick(Graphics& graphics,const FrameInput& frame,bool enabled,float ground) {
        const auto& a=StandardVrActions();
        const auto& left=frame.PoseState(a.handPose,0);
        const auto& right=frame.PoseState(a.handPose,1);
        const float dt=float(std::clamp(frame.time-previousTime_,0.,.05));
        previousTime_=frame.time;
        leaf_.Sync();
        if(!enabled)return;
        const std::array<bool,2> pinch{
            left.tracked&&frame.Analog(a.grab,0)>(pinched_[0]?.42f:.58f),
            right.tracked&&frame.Analog(a.grab,1)>(pinched_[1]?.42f:.58f)};
        const bool fragmentHeld=UpdateFragments(graphics,left,right,pinch,dt,ground);
        pinched_=pinch;
        if(!left.tracked)return;
        if(!gesture_.held&&std::any_of(fragments_.begin(),fragments_.end(),
            [](const Fragment& f){return !f.retired&&f.held[0];}))return;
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
            pinch[1]&&!fragmentHeld,graspable,forward>=0?forward+1:-1,backward,active>=0,dt);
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

    bool Held() const {return gesture_.held||looseHeld_;}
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

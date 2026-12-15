#pragma once

#include "Assets.h"
#include "BookAudio.h"
#include "BookGesture.h"
#include "BookLeaf.h"
#include "BookLibrary.h"
#include "BookEditionCatalog.h"
#include "BookPagination.h"
#include "BookPrintResidency.h"
#include "BookMaterialSurfaces.h"
#include "BookSpineSurface.h"
#include <future>
#include <chrono>
#include <set>
#include <tuple>
#include "Graphics.h"
#include <map>
#include <optional>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <locale>
#include "PaperFlight.h"
#include "RenderContributions.h"
#include "VrInputMapping.h"
#include <cstdio>
#include <string_view>

namespace OASIS {

class BookSession {
    Paper::Format format_{};
    static constexpr Paper::Format SourceFormat{};
    static constexpr float SourceDepth=.019f;
    Paper::Stock stock_{};
    Paper::Binding binding_{};
    std::string stockName_="laid-rag",bindingName_="leather-havana";
    float stackDepth_{SourceDepth};
    bool completePrint_{};
    enum Part : unsigned { Back,Front,Spine,LeftStack,RightStack,LeftPaper,RightPaper,Stand,Proxy,Count };
    std::array<std::vector<RenderObject>,Count> parts_{};
    Paper::EditionCatalog editions_;
    struct Edition {
        float depth{};
        std::map<uint32_t,uint32_t> materials;
        std::filesystem::path printRoot;
    };
    std::vector<Edition> editionResources_;
    size_t activeEdition_{};
    uint32_t neutralMaterial_{Invalid};
    std::vector<uint32_t> paper_; // global edition/face catalogue
    std::vector<std::filesystem::path> printFiles_;
    struct PrintSlot {uint32_t texture{},material{};};
    std::vector<PrintSlot> printSlots_;
    Paper::PrintResidency printResidency_;
    std::future<TextureData> printRead_;
    int readingFace_{-1};
    std::set<int> printFailures_;
    uint32_t MaterialForFace(size_t edition,int local)const{
        const int face=editions_.Face(edition,local);
        const int slot=printResidency_.Find(face);
        return slot>=0?printSlots_[size_t(slot)].material:paper_[size_t(face)];
    }
    Paper::Pagination pagination_;
    BookLeaf::Contour full_{};
    BookGesture gesture_;
    BookLeaf leaf_;
    struct Fragment {
        unsigned sheet{};
        size_t edition{};
        std::array<uint32_t,2> meshes{Invalid,Invalid};
        Pose pose{};
        XMFLOAT4X4 grip{};
        int hand{-1};
        XMFLOAT3 velocity{},angularVelocity{};
        bool sleeping{};
        Paper::Surface surface;
        Paper::Metrics metrics;
    };
    struct Damage {
        BookLeaf::Contour remaining;
        std::array<uint32_t,2> meshes{Invalid,Invalid};
        uint32_t id{};
    };
    using DamageMap=std::map<int,Damage>;
    DamageMap damage_;
    uint32_t nextDamageId_=0x56a00000u;
    // A physical copy owns its state, not its edition's GPU resources.
    // Only the currently manipulated copy needs the live leaf rig.
    struct Volume {
        Pose pose{};
        size_t edition{};
        Paper::Pagination pagination;
        DamageMap damage;
        BookGesture gesture;
        int slot{-1};
        float fallSpeed{};
    };
    std::vector<Volume> volumes_;
    std::vector<Pose> shelfSlots_;
    size_t activeVolume_{};
    int activeSlot_{-1};
    bool libraryGripReady_{true};
    struct PendingTear {
        int index{};
        Damage damage;
        Fragment fragment;
    };
    std::optional<PendingTear> pending_;
    std::vector<Fragment> fragments_;
    std::array<bool,2> pinched_{};
    bool looseHeld_{};
    bool firmPinch_{};

    bool SlotFree(int slot)const{
        if(activeSlot_==slot)return false;
        for(size_t i=0;i<volumes_.size();++i)
            if(i!=activeVolume_&&volumes_[i].slot==slot)return false;
        return true;
    }
    void SelectVolume(size_t index){
        if(index==activeVolume_)return;
        auto& old=volumes_.at(activeVolume_);
        old.pose=pose_;old.pagination=std::move(pagination_);old.damage=std::move(damage_);
        old.gesture=gesture_;old.slot=activeSlot_;old.fallSpeed=fallSpeed_;
        auto& next=volumes_.at(index);
        pose_=next.pose;pagination_=std::move(next.pagination);damage_=std::move(next.damage);
        gesture_=next.gesture;gesture_.ClearTurn();
        activeSlot_=next.slot;fallSpeed_=next.fallSpeed;activeVolume_=index;
        activeEdition_=next.edition;stackDepth_=editionResources_.at(activeEdition_).depth;
    }
    void InstallLibrary(const LibrarySupport* library){
        volumes_.resize(1); // original volume on the stand
        if(!library)return;
        float maxDepth=stackDepth_;
        for(const auto& edition:editionResources_)maxDepth=std::max(maxDepth,edition.depth);
        const auto slots=Paper::LibrarySlots(library->planes,format_.CoverWidth(),format_.CoverHeight(),
            maxDepth+2.f*binding_.boardThickness);
        for(const auto& slot:slots)shelfSlots_.push_back(library->WorldSlot(slot));
        // One copy of each edition, including a second copy of the first.
        const auto initial=Paper::InitialCopies(slots,editions_.Size());
        for(size_t e=0;e<initial.size();++e){
            const size_t i=initial[e];
            Volume copy;copy.pose=shelfSlots_[i];copy.slot=int(i);copy.edition=e;
            copy.pagination.Reset(editions_.At(e).count);copy.gesture.format=format_;
            volumes_.push_back(std::move(copy));
        }
        const auto line="culture_library copies="+std::to_string(volumes_.size())+
            " shelf_slots="+std::to_string(shelfSlots_.size())+"\r\n";
        DiagnosticLine(line.c_str());
    }
    XMFLOAT3 VolumePickup(const Pose& pose,int slot)const{
        // Pick up the visible spine when the book is inside a shelf.
        return slot>=0?pose.p:TransformPoint({format_.GripX(),0,0},Matrix(pose));
    }
    void ChooseVolume(const PoseActionState& left,float grip){
        if(grip<=.12f)libraryGripReady_=true;
        const bool rising=libraryGripReady_&&grip>=.72f;
        if(grip>=.72f)libraryGripReady_=false;
        if(!rising||!left.tracked||gesture_.held||pending_||looseHeld_)return;
        float best=.145f;
        size_t selected=volumes_.size();
        for(size_t i=0;i<volumes_.size();++i){
            const auto& v=volumes_[i];
            const auto point=i==activeVolume_?VolumePickup(pose_,activeSlot_):VolumePickup(v.pose,v.slot);
            const float d=Length(Sub(left.pose.p,point));
            if(d<best){selected=i;best=d;}
        }
        if(selected==volumes_.size())return;
        SelectVolume(selected);
        gesture_.gripReady=true;
    }
    bool StoreOnShelf(const PoseActionState& left){
        int best=-1;float distance=.13f;
        for(size_t i=0;i<shelfSlots_.size();++i){
            if(!SlotFree(int(i)))continue;
            const float d=std::min(Length(Sub(left.pose.p,shelfSlots_[i].p)),
                                   Length(Sub(pose_.p,shelfSlots_[i].p)));
            if(d<distance){distance=d;best=int(i);}
        }
        if(best<0)return false;
        pose_=shelfSlots_[size_t(best)];activeSlot_=best;fallSpeed_=0.f;
        gesture_.ClearTurn();gesture_.reading=false;gesture_.opening=0.f;
        return true;
    }
    void FallVolume(Pose& pose,float& speed,float dt,float ground,float depth)const{
        const bool overStand=std::abs(pose.p.x-stand_.p.x)<.22f&&
            std::abs(pose.p.z-stand_.p.z)<.13f&&pose.p.y>stand_.p.y-.01f;
        const float bottom=depth+binding_.boardThickness+.0015f;
        const float support=(overStand?stand_.p.y+.012f:ground)+bottom;
        if(pose.p.y>support){
            speed+=9.81f*dt;pose.p.y=std::max(support,pose.p.y-speed*dt);
        }
        if(pose.p.y<=support){
            speed=0.f;
            pose=FromMatrix(XMMatrixRotationX(XM_PIDIV2)*XMMatrixTranslation(pose.p.x,support,pose.p.z));
        }
    }
    int ActiveLeaf(int direction)const{return pagination_.Attached(gesture_.spread,direction);}
    const BookLeaf::Contour& Contour(int index)const{
        const auto it=damage_.find(index);
        return it==damage_.end()?full_:it->second.remaining;
    }
    static bool Torn(const Paper::Pagination& pagination,const DamageMap& damage,int page){
        return page>0&&page<pagination.Faces()-1&&damage.contains((page-1)/2);
    }
    bool Torn(int page)const{return Torn(pagination_,damage_,page);}
    float RemovedThickness(int boundary)const{
        // The current historical shell was authored with 171 leaves, while
        // only a handful of print faces are included in the original GLB.
        return stock_.caliper*pagination_.RemovedBefore(boundary);
    }
    void StackHeights(const Paper::Pagination& pagination,const BookGesture& gesture,
                      int& left,int& rightPage,float& leftTop,float& rightTop,float depth)const{
        int lb=gesture.spread,rb=gesture.spread;
        const int moving=gesture.direction?pagination.Attached(gesture.spread,gesture.direction):-1;
        if(moving>=0&&gesture.direction>0)rb=moving+1;
        if(moving>=0&&gesture.direction<0)lb=moving;
        left=pagination.Visible(true,lb);rightPage=pagination.Visible(false,rb);
        const float total=std::max(2.f*stock_.caliper,depth-stock_.caliper*pagination.RemovedBefore(pagination.Leaves()));
        const float hLeft=std::clamp(Thickness(lb,pagination.Leaves(),depth)-stock_.caliper*pagination.RemovedBefore(lb),stock_.caliper,total-stock_.caliper);
        leftTop=depth-hLeft;rightTop=depth-(total-hLeft);
    }
    void StackHeights(int& l,int& r,float& lh,float& rh)const{StackHeights(pagination_,gesture_,l,r,lh,rh,stackDepth_);}
    static XMFLOAT3 HandPoint(const PoseActionState& hand){
        return TransformPoint({0,0,.025f},Matrix(hand.pose));
    }
    Paper::Surface SourceSurface(const BookLeaf::Contour& contour)const{
        Paper::Surface surface;
        for(unsigned c=0;c<BookLeaf::Columns;++c){
            const float u=float(c)/BookLeaf::Columns,v=float(c+1)/BookLeaf::Columns;
            const auto a=BookLeaf::Interval(contour,u),b=BookLeaf::Interval(contour,v);
            const Paper::Point p{format_.width*u,a.x},q{format_.width*v,b.x},r{format_.width*v,b.y},s{format_.width*u,a.y};
            Paper::Add(surface,{p,q,r});Paper::Add(surface,{p,r,s});
        }
        return surface;
    }
    void AttachHand(Fragment& f,unsigned hand,const PoseActionState& controller){
        f.hand=int(hand);f.sleeping=false;
        XMStoreFloat4x4(&f.grip,Matrix(f.pose)*XMMatrixInverse(nullptr,Matrix(controller.pose)));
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
        const auto& paper=stock_;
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
    template<class GroundAt>
    bool UpdateFragments(const PoseActionState& left,const PoseActionState& right,
                         const std::array<bool,2>& pinch,float dt,const GroundAt& groundAt){
        const PoseActionState* hands[]{&left,&right};
        std::array<bool,2> occupied{};
        for(auto& f:fragments_){
            if(f.hand<0)continue;
            const unsigned h=unsigned(f.hand);
            if(!pinch[h]||!hands[h]->tracked)f.hand=-1;
            else occupied[h]=true;
        }
        // Detached paper is a single-hand object, not another fracture target.
        for(unsigned h=0;h<2;++h){
            if(occupied[h]||!pinch[h]||pinched_[h]||!hands[h]->tracked||
               (h==0&&gesture_.held)||(h==1&&pending_)||gesture_.direction)continue;
            size_t best=fragments_.size();float distance=.055f;
            for(size_t i=0;i<fragments_.size();++i){
                const auto& f=fragments_[i];if(f.hand>=0)continue;
                const auto p=TransformPoint(HandPoint(*hands[h]),XMMatrixInverse(nullptr,Matrix(f.pose)));
                if(std::abs(p.z)<distance&&Paper::Contains(f.surface,{p.x,p.y})){
                    best=i;distance=std::abs(p.z);
                }
            }
            if(best<fragments_.size()){
                AttachHand(fragments_[best],h,*hands[h]);occupied[h]=true;
            }
        }
        for(auto& f:fragments_){
            if(f.hand<0){Flight(f,dt,groundAt(f.pose.p));continue;}
            const unsigned h=unsigned(f.hand);
            const auto next=FromMatrix(XMLoadFloat4x4(&f.grip)*Matrix(hands[h]->pose));
            if(dt>.0001f){
                const auto centre=LocalCentre(f);
                f.velocity=Scale(Sub(TransformPoint(centre,Matrix(next)),
                    TransformPoint(centre,Matrix(f.pose))),1.f/dt);
                f.angularVelocity=hands[h]->angularVelocity;
            }
            f.pose=next;
        }
        looseHeld_=occupied[0]||occupied[1];
        return occupied[1];
    }
    std::vector<Vertex> Triangles(const Paper::Surface& surface,bool verso)const{
        std::vector<Vertex> vertices;vertices.reserve(surface.size()*3u);
        const float normal=verso?1.f:-1.f;
        for(auto t:surface){
            if(!verso)std::swap(t[1],t[2]);
            for(auto p:t)vertices.push_back({{p.x,p.y,normal*(.5f*stock_.caliper)},{0,0,normal},
                {verso?1.f-p.x/format_.width:p.x/format_.width,.5f-p.y/(2.f*format_.HalfHeight())}});
        }
        return vertices;
    }
    bool StageFaces(Graphics& graphics,const Paper::Surface& surface,std::array<uint32_t,2>& meshes)const{
        for(unsigned f=0;f<2;++f){
            const auto vertices=Triangles(surface,f!=0);
            const auto mesh=graphics.CreateRuntimeMesh(vertices);
            if(!mesh)return false;
            meshes[f]=*mesh;
        }
        return true;
    }
    bool CompleteTear(Graphics& graphics,const PoseActionState& hand,bool pinch){
        if(!pending_)return false;
        for(auto mesh:pending_->damage.meshes)if(!graphics.RuntimeMeshReady(mesh))return false;
        for(auto mesh:pending_->fragment.meshes)if(!graphics.RuntimeMeshReady(mesh))return false;
        auto& f=pending_->fragment;
        if(hand.tracked&&pinch){
            f.pose=FromMatrix(XMLoadFloat4x4(&f.grip)*Matrix(hand.pose));f.hand=1;
        }else f.hand=-1;
        pending_->damage.id=nextDamageId_++;
        damage_.emplace(pending_->index,std::move(pending_->damage));
        looseHeld_|=f.hand>=0;
        fragments_.push_back(std::move(f));pending_.reset();
        return true;
    }
    bool Tear(Graphics& graphics,const PoseActionState& hand,XMFLOAT3 point){
        const int index=ActiveLeaf(gesture_.direction);
        if(index<0||pending_)return false;
        const auto existing=damage_.find(index);
        const Paper::Pull pull{gesture_.GraspY(),
            std::max(0.f,std::hypot(point.x,point.z)-gesture_.GraspX()),
            point.y-gesture_.GraspY(),point.z-gesture_.PullNormal(),
            uint32_t(index+1)*1668u};
        const bool whole=existing!=damage_.end()||
            (std::abs(pull.gripY)<format_.HalfHeight()*(.048f/.1178f)&&pull.outward>1.15f*std::abs(pull.vertical));
        Fragment f;f.sheet=unsigned(index);f.edition=activeEdition_;
        BookLeaf::Contour removed;
        XMFLOAT3 anchor{};
        PendingTear next;next.index=index;
        if(whole){
            removed=Contour(index);
            anchor=leaf_.ClampGrip(removed,.985f,pull.gripY);
            f.meshes=existing!=damage_.end()?existing->second.meshes:leaf_.Flat();
        }else{
            auto split=Paper::Corner<BookLeaf::Columns>(format_.width,format_.HalfHeight(),pull,stock_.fibreScale);
            next.damage.remaining=split.remaining;removed=split.fragment;
            anchor={format_.width*split.gripU,split.gripY,0.f};
        }
        if(whole&&existing==damage_.end()){
            const float h=format_.HalfHeight();
            Paper::Add(f.surface,{{{0,-h},{format_.width,-h},{format_.width,h}}});
            Paper::Add(f.surface,{{{0,-h},{format_.width,h},{0,h}}});
        }else f.surface=SourceSurface(removed);
        f.metrics=Paper::Measure(f.surface,stock_);
        auto matrix=leaf_.GripTangent(anchor)*Matrix(pose_);
        const auto delta=Sub(HandPoint(hand),TransformPoint(anchor,matrix));
        matrix.r[3]+=XMVectorSet(delta.x,delta.y,delta.z,0.f);
        f.pose=FromMatrix(matrix);
        AttachHand(f,1,hand);
        if(whole){
            fragments_.push_back(std::move(f));looseHeld_=true;
            pagination_.Detach(index);gesture_.ClearTurn();
            return true;
        }
        // Allocate geometry only for a real tear. No geometry allocation per
        // pristine page, and no recursive destruction of loose scraps.
        if(!StageFaces(graphics,SourceSurface(next.damage.remaining),next.damage.meshes)||
           !StageFaces(graphics,f.surface,f.meshes)){
            for(auto mesh:next.damage.meshes)if(mesh!=Invalid)graphics.ReleaseRuntimeMesh(mesh);
            for(auto mesh:f.meshes)if(mesh!=Invalid)graphics.ReleaseRuntimeMesh(mesh);
            DiagnosticLine("book_tear deferred=runtime_geometry_capacity\r\n");
            return false;
        }
        next.fragment=std::move(f);pending_=std::move(next);
        return true;
    }
    unsigned hapticPageSerial_{};
    BookAudio audio_;
    RenderContributions underlying_{};
    Pose pose_{},stand_{};
    XMFLOAT4X4 gripOffset_{};
    double previousTime_{};
    float ground_{},fallSpeed_{};
    bool placed_{};

    static std::wstring Environment(const wchar_t* key) {
        const auto count=GetEnvironmentVariableW(key,nullptr,0);
        if(!count)return {};
        std::wstring path(count,L'\0');
        const auto len=GetEnvironmentVariableW(key,path.data(),count);
        if(!len||len>=count)Fail("Fables asset path");
        path.resize(len);
        return path;
    }
    static std::wstring Asset(){return Environment(L"OASIS_FABLES_ASSET");}
    void InstallPrint(SceneData& scene){
        const auto folder=Environment(L"OASIS_FABLES_PRINT");
        if(folder.empty())return;
        const std::filesystem::path root(folder);
        std::ifstream manifest(root/"faces.txt");
        std::string line;
        if(!std::getline(manifest,line)||(line!="OASIS-PRINT-1"&&line!="OASIS-PRINT-2"&&line!="OASIS-PRINT-3"))
            throw AssetImportError("Book print manifest header");
        const bool physicalFormat=line=="OASIS-PRINT-3";
        if(line!="OASIS-PRINT-1"){
            if(!std::getline(manifest,line)||!line.starts_with("paper:"))
                throw AssetImportError("Book paper recipe");
            stockName_=line.substr(6);
            const auto stock=Paper::StockRecipe(stockName_);
            if(!stock)throw AssetImportError("Unknown book paper recipe: "+stockName_);
            stock_=*stock;
            if(!std::getline(manifest,line)||!line.starts_with("binding:"))
                throw AssetImportError("Book binding recipe");
            bindingName_=line.substr(8);
            const auto binding=Paper::BindingRecipe(bindingName_);
            if(!binding)throw AssetImportError("Unknown book binding recipe: "+bindingName_);
            binding_=*binding;
        }
        if(!std::getline(manifest,line)||!line.starts_with("stock:")||
           !Paper::OverrideStock(stock_,std::string_view(line).substr(6)))
            throw AssetImportError("Book print stock values");
        std::filesystem::path blankPath;
        if(physicalFormat){
            if(!std::getline(manifest,line)||!line.starts_with("format:")||
               !Paper::ReadFormat(format_,std::string_view(line).substr(7)))
                throw AssetImportError("Book physical dimensions");
            if(!std::getline(manifest,line)||!line.starts_with("blank:"))
                throw AssetImportError("Book neutral paper image");
            const std::filesystem::path file(line.substr(6));
            if(file.filename()!=file||file.extension()!=".jpg")
                throw AssetImportError("Book neutral paper path");
            blankPath=root/file;
        }
        const auto authored=paper_;
        const auto grain=stock_.grain==Paper::Grain::Authored?Invalid:Paper::AppendGrain(scene,stock_.grain,true);
        // Shared source faces (including the neutral nonresident face)
        // and streamed faces must have the same optical paper properties.
        for(auto material:authored)Paper::PrintedSurface(scene.materials.at(material),stock_,grain);
        const auto base=scene.materials[authored.at(std::min(size_t(3),authored.size()-1))];
        std::vector<uint32_t> print;
        uint32_t blankMaterial=authored.at(0);
        if(physicalFormat){
            auto neutral=scene.materials.at(blankMaterial);
            neutral.albedo=uint32_t(scene.textures.size());
            scene.textures.push_back(LoadTexture(blankPath.wstring(),TextureUse::Color));
            blankMaterial=uint32_t(scene.materials.size());
            scene.materials.push_back(neutral);scene.materialNames.emplace_back("Book neutral paper");
        }
        while(std::getline(manifest,line)){
            if(line.empty())continue;
            if(line=="blank"){
                print.push_back(blankMaterial);printFiles_.emplace_back();
            }else if(line.starts_with("asset:")){
                int face=-1;const auto text=std::string_view(line).substr(6);
                const auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),face);
                if(error!=std::errc{}||end!=text.data()+text.size()||face<0||size_t(face)>=authored.size())
                    throw AssetImportError("Book print authored face");
                print.push_back(authored[size_t(face)]);
                printFiles_.emplace_back();
            }else if(line.starts_with("file:")){
                const std::filesystem::path file(line.substr(5));
                if(file.filename()!=file||file.extension()!=".jpg")
                    throw AssetImportError("Book print page path");
                print.push_back(blankMaterial);
                printFiles_.push_back(root/file);
            }else throw AssetImportError("Book print face entry");
        }
        if(print.size()<2||print.size()%2||print.size()>size_t(std::numeric_limits<int>::max()))
            throw AssetImportError("Book print spread count");
        paper_=std::move(print);completePrint_=true;neutralMaterial_=blankMaterial;
        // A working-set budget, not a book length or gameplay limit.
        // Each slot keeps the original resolution and full mip chain.
        const auto blank=scene.textures.at(scene.materials.at(blankMaterial).albedo);
        const size_t fileCount=std::count_if(printFiles_.begin(),printFiles_.end(),
            [](const auto& path){return !path.empty();});
        constexpr size_t WorkingSetBytes=96u*1024u*1024u;
        const size_t slots=std::min(fileCount,std::max(size_t(1),WorkingSetBytes/std::max(size_t(1),blank.bytes.size())));
        printResidency_.Reset(slots);
        for(size_t i=0;i<slots;++i){
            auto material=base;material.colorRoughness.w=stock_.roughness;
            material.albedo=uint32_t(scene.textures.size());
            printSlots_.push_back({material.albedo,uint32_t(scene.materials.size())});
            scene.bookPrintTextures.push_back(material.albedo);
            scene.textures.push_back(blank);
            scene.materials.push_back(material);
            scene.materialNames.emplace_back("Book print cache "+std::to_string(i));
        }
        const auto info="book_print faces="+std::to_string(paper_.size())+" resident_slots="+
            std::to_string(slots)+" bytes="+std::to_string(slots*blank.bytes.size())+"\r\n";
        DiagnosticLine(info.c_str());
        stackDepth_=Paper::BlockDepth(stock_,unsigned(paper_.size()/2-1));
    }

    void InstallAdditionalEditions(SceneData& scene,const std::vector<std::string>& names,uint32_t first){
        editions_.Add(int(paper_.size()));editionResources_.push_back({stackDepth_,{},Environment(L"OASIS_FABLES_PRINT")});
        const auto folder=Environment(L"OASIS_PERRAULT_PRINT");
        if(folder.empty())return;
        const std::filesystem::path root(folder);
        std::ifstream manifest(root/"faces.txt");
        std::string line;
        const auto read=[&](std::string_view prefix){
            if(!std::getline(manifest,line)||!std::string_view(line).starts_with(prefix))
                throw AssetImportError("Additional edition manifest");
            return line.substr(prefix.size());
        };
        if(read("OASIS-PRINT-")!="3")throw AssetImportError("Additional edition format");
        const auto stock=Paper::StockRecipe(read("paper:"));
        const auto binding=Paper::BindingRecipe(read("binding:"));
        const auto overrides=read("stock:");
        Paper::Format dimensions;
        if(!stock||!binding||!binding->authoredLeather||
           !Paper::ReadFormat(dimensions,read("format:"))||dimensions!=format_)
            throw AssetImportError("Additional edition requires a compatible geometry family");
        auto actual=*stock;
        if(!Paper::OverrideStock(actual,overrides)||actual.caliper!=stock_.caliper||
           actual.grammage!=stock_.grammage||actual.flexibility!=stock_.flexibility||
           actual.tearWork!=stock_.tearWork||actual.roughness!=stock_.roughness||
           actual.grain!=stock_.grain||actual.tint!=stock_.tint||
           actual.transmission!=stock_.transmission||
           binding->boardThickness!=binding_.boardThickness)
            throw AssetImportError("Additional edition requires a compatible paper family");
        const std::filesystem::path blank(read("blank:"));
        if(blank.filename()!=blank||blank.extension()!=".jpg")
            throw AssetImportError("Additional edition neutral paper");
        const auto neutral=LoadTexture((root/blank).wstring(),TextureUse::Color);
        const auto& reference=scene.textures.at(scene.materials.at(neutralMaterial_).albedo);
        if(neutral.width!=reference.width||neutral.height!=reference.height||
           neutral.format!=reference.format||neutral.mips!=reference.mips)
            throw AssetImportError("Additional edition raster family");
        std::vector<std::filesystem::path> faces;
        while(std::getline(manifest,line)){
            if(line=="blank")faces.emplace_back();
            else if(line.starts_with("file:")){
                const std::filesystem::path file(line.substr(5));
                if(file.filename()!=file||file.extension()!=".jpg")
                    throw AssetImportError("Additional edition page path");
                faces.push_back(root/file);
            }else throw AssetImportError("Additional edition must use its own printed faces");
        }
        if(faces.size()>size_t(std::numeric_limits<int>::max()))
            throw AssetImportError("Additional edition too many faces");
        const auto edition=editions_.Add(int(faces.size()));
        Edition resource;resource.depth=Paper::BlockDepth(stock_,unsigned(faces.size()/2-1));resource.printRoot=root;
        for(uint32_t i=0;i<names.size();++i){
            const std::string_view name=names[i];
            if(!name.starts_with("Veau ")&&!name.starts_with("Mors "))continue;
            auto material=scene.materials.at(first+i);
            Paper::CoverSurface(material,*binding,name.starts_with("Mors "),Invalid,Invalid);
            resource.materials.emplace(first+i,uint32_t(scene.materials.size()));
            scene.materials.push_back(material);
            scene.materialNames.emplace_back("Book edition "+std::to_string(edition)+" binding "+names[i]);
        }
        editionResources_.push_back(std::move(resource));
        paper_.insert(paper_.end(),faces.size(),neutralMaterial_);
        printFiles_.insert(printFiles_.end(),faces.begin(),faces.end());
        const auto info="book_editions="+std::to_string(editions_.Size())+
            " total_faces="+std::to_string(editions_.Total())+"\r\n";
        DiagnosticLine(info.c_str());
    }

    void UpdatePrint(Graphics& graphics,const FrameInput& frame){
        if(printSlots_.empty())return;
        std::vector<int> wanted;
        auto request=[&](size_t edition,int local){
            const int face=editions_.Face(edition,local);
            if(face>=0&&size_t(face)<printFiles_.size()&&!printFiles_[size_t(face)].empty()&&
               !printFailures_.contains(face)&&std::find(wanted.begin(),wanted.end(),face)==wanted.end())
                wanted.push_back(face);
        };
        auto stack=[&](bool left,int face){
            request(activeEdition_,face);
            while(Torn(face)){face=pagination_.Behind(left,face);request(activeEdition_,face);}
        };
        const float distance=Length(Sub(pose_.p,frame.head.p));
        if(gesture_.held||distance<1.5f){
            int l{},r{};float lh{},rh{};StackHeights(l,r,lh,rh);
            stack(true,l);stack(false,r);
            if(gesture_.direction){
                const int i=ActiveLeaf(gesture_.direction);
                if(i>=0){request(activeEdition_,2*i+1);request(activeEdition_,2*i+2);}
            }
            // Prefetch the next and previous spread, including the page
            // revealed under a tear, before the next hand movement.
            for(int direction:{1,-1}){
                const int target=pagination_.Target(gesture_.spread,direction);
                if(target<0)continue;
                stack(true,pagination_.Visible(true,target));
                stack(false,pagination_.Visible(false,target));
            }
        }
        // Open volumes left on the floor retain the actual current pages.
        // Share the same edition cache with the currently read volume.
        for(size_t i=0;i<volumes_.size();++i){
            if(i==activeVolume_)continue;
            const auto& v=volumes_[i];
            if(v.gesture.opening<.01f||Length(Sub(v.pose.p,frame.head.p))>=1.5f)continue;
            for(bool left:{true,false}){
                int face=v.pagination.Visible(left,v.gesture.spread);
                request(v.edition,face);
                while(Torn(v.pagination,v.damage,face)){face=v.pagination.Behind(left,face);request(v.edition,face);}
            }
        }
        // Detached objects retain their face identity. Prioritize held and
        // closest fragments; distant scraps need only the underlying paper.
        std::vector<std::tuple<float,size_t,unsigned>> scraps;
        for(const auto& f:fragments_){
            const float d=f.hand>=0?0.f:Length(Sub(f.pose.p,frame.head.p));
            if(d<1.5f)scraps.emplace_back(d,f.edition,f.sheet);
        }
        std::sort(scraps.begin(),scraps.end());
        for(const auto& [d,edition,sheet]:scraps){request(edition,int(2*sheet+1));request(edition,int(2*sheet+2));}
        if(wanted.size()>printResidency_.Capacity())wanted.resize(printResidency_.Capacity());
        for(int face:wanted)printResidency_.Touch(face);
        if(printRead_.valid()&&printRead_.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            const int face=readingFace_;readingFace_=-1;
            TextureData page=printRead_.get();
            if(page.bytes.empty())printFailures_.insert(face);
            else if(std::find(wanted.begin(),wanted.end(),face)!=wanted.end()){
                const int slot=printResidency_.Victim(wanted);
                if(slot>=0){
                    if(graphics.QueueBookPrintTexture(printSlots_[size_t(slot)].texture,std::move(page)))
                        printResidency_.Assign(slot,face);
                    else printFailures_.insert(face);
                }
            }
            if(printFailures_.contains(face)){
                const auto line="book_print unavailable face="+std::to_string(face)+"\r\n";
                DiagnosticLine(line.c_str());
            }
        }
        if(!printRead_.valid()){
            for(int face:wanted)if(printResidency_.Find(face)<0&&!printFailures_.contains(face)){
                readingFace_=face;
                const auto path=printFiles_[size_t(face)];
                printRead_=std::async(std::launch::async,[path](){
                    const HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
                    if(FAILED(hr))return TextureData{};
                    struct ComScope {~ComScope(){CoUninitialize();}} scope;
                    return TryLoadOverrideTexture(path,TextureUse::Color);
                });
                break;
            }
        }
    }

    void InstallBinding(SceneData& scene,const std::vector<std::string>& names,uint32_t first){
        if(!completePrint_)return;
        const auto albedo=binding_.authoredLeather?Invalid:Paper::AppendGrain(scene,binding_.grain,false);
        const auto normal=binding_.authoredLeather?Invalid:Paper::AppendGrain(scene,binding_.grain,true);
        uint32_t cover=Invalid;
        std::set<uint32_t> gold;
        for(uint32_t i=0;i<names.size();++i){
            const std::string_view name=names[i];
            auto& material=scene.materials.at(first+i);
            if(name.starts_with("Veau ")||name.starts_with("Mors ")){
                const bool edge=name.starts_with("Mors ");
                Paper::CoverSurface(material,binding_,edge,albedo,normal);
                if(!edge&&cover==Invalid)cover=first+i;
            }else if(name.starts_with("Or des ")||name.starts_with("Dorure ")){
                gold.insert(first+i);
            }else if(name.starts_with("Papier ")){
                Paper::Tint(material,stock_.tint);material.colorRoughness.w=stock_.roughness;
                // The block remains opaque: backlighting is for individual leaves.
            }
        }
        if(!binding_.gilt){
            for(auto& part:parts_)
                std::erase_if(part,[&](const auto& object){return gold.contains(object.material);});
        }
        if(!binding_.authoredLeather&&cover!=Invalid){
            // Keep the authored high-quality boards. Replace only the
            // decorated raised-cord spine with a continuous plain spine.
            auto& m=scene.meshes;
            MeshRange range{};range.firstVertex=uint32_t(m.vertices.size());
            range.firstIndex=uint32_t(m.indices.size());range.firstMeshlet=uint32_t(m.meshlets.size());
            constexpr unsigned segments=48;
            for(unsigned y=0;y<2;++y)for(unsigned x=0;x<=segments;++x){
                const float u=float(x)/segments,t=XM_PI*u;
                const float c=std::cos(t),s=std::sin(t);
                m.vertices.push_back({{.019f*c,y?.1215f:-.1215f,.009f*s},
                    Unit({c/.019f,0,s/.009f}),{u,1.f-float(y)}});
            }
            for(unsigned x=0;x<segments;++x){
                const uint32_t a=range.firstVertex+x,b=a+segments+1;
                m.indices.insert(m.indices.end(),{a,b,a+1,a+1,b,b+1});
            }
            // Close the two endcaps with normals perpendicular to the axis.
            for(unsigned end=0;end<2;++end){
                const float y=end?.1215f:-.1215f;
                const XMFLOAT3 n{0,end?1.f:-1.f,0};
                const uint32_t centre=uint32_t(m.vertices.size());
                m.vertices.push_back({{0,y,0},n,{.5f,.5f}});
                for(unsigned x=0;x<=segments;++x){
                    const float t=XM_PI*float(x)/segments;
                    m.vertices.push_back({{.019f*std::cos(t),y,.009f*std::sin(t)},n,
                        {.5f+.5f*std::cos(t),.5f+.5f*std::sin(t)}});
                }
                for(unsigned x=0;x<segments;++x){
                    const uint32_t a=centre+1+x,b=a+1;
                    if(end)m.indices.insert(m.indices.end(),{centre,b,a});
                    else m.indices.insert(m.indices.end(),{centre,a,b});
                }
            }
            // Close the inner side against the binding block.
            const uint32_t base=uint32_t(m.vertices.size());
            for(const auto& v:std::array<XMFLOAT3,4>{{{-.019f,-.1215f,0},{.019f,-.1215f,0},
                 {-.019f,.1215f,0},{.019f,.1215f,0}}})
                m.vertices.push_back({v,{0,0,-1},{(v.x/.019f+1.f)*.5f,(1.f-v.y/.1215f)*.5f}});
            m.indices.insert(m.indices.end(),{base,base+2,base+1,base+1,base+2,base+3});
            FinishRange(m,range);
            RenderObject spine{};spine.mesh=uint32_t(m.ranges.size());spine.material=cover;
            spine.id=0x56000000u|spine.mesh;spine.flags=NoCollision;
            m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();
            if(!m.skin.empty())m.skin.resize(m.vertices.size());
            if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
            parts_[Spine].assign(1,spine);
        }
        const auto info="book_material paper="+stockName_+" binding="+bindingName_+
            " caliper_m="+std::to_string(stock_.caliper)+" board_m="+std::to_string(binding_.boardThickness)+
            " width_m="+std::to_string(format_.width)+" height_m="+std::to_string(format_.height)+"\r\n";
        DiagnosticLine(info.c_str());
    }

    void InstallSpineTitles(SceneData& scene,const std::vector<std::string>& names,uint32_t first){
        if(!binding_.authoredLeather||editionResources_.empty()||editionResources_[0].printRoot.empty())return;
        std::set<uint32_t> leather,gold;
        for(uint32_t i=0;i<names.size();++i){
            const std::string_view name=names[i];
            if(name.starts_with("Veau "))leather.insert(first+i);
            if(name.starts_with("Or des ")||name.starts_with("Dorure "))gold.insert(first+i);
        }
        // Reserve only the two letter compartments in the authored gold
        // decoration. Retain the source leather mesh and all raised cords.
        for(auto& object:parts_[Spine])if(gold.contains(object.material)){
            auto& m=scene.meshes;
            const auto old=m.ranges.at(object.mesh);
            std::vector<uint32_t> indices;indices.reserve(old.indexCount);
            for(uint32_t t=old.firstIndex;t+2<old.firstIndex+old.indexCount;t+=3){
                const auto a=m.vertices[m.indices[t]].position,b=m.vertices[m.indices[t+1]].position,
                    c=m.vertices[m.indices[t+2]].position;
                if(!Paper::ReservedStampPanel((a.x+b.x+c.x)/3.f,(a.y+b.y+c.y)/3.f))
                    indices.insert(indices.end(),{m.indices[t],m.indices[t+1],m.indices[t+2]});
            }
            if(indices.empty())throw AssetImportError("Book spine ornament geometry");
            MeshRange range{};range.firstVertex=uint32_t(m.vertices.size());
            range.firstIndex=uint32_t(m.indices.size());range.firstMeshlet=uint32_t(m.meshlets.size());
            std::map<uint32_t,uint32_t> remap;
            for(auto index:indices){
                auto [it,fresh]=remap.try_emplace(index,uint32_t(m.vertices.size()));
                if(fresh){const auto vertex=m.vertices.at(index);m.vertices.push_back(vertex);}
                m.indices.push_back(it->second);
            }
            FinishRange(m,range);
            object.mesh=uint32_t(m.ranges.size());
            m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();
            if(!m.skin.empty())m.skin.resize(m.vertices.size());
            if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
        }
        for(auto& object:parts_[Spine])if(leather.contains(object.material)){
            const uint32_t original=object.material;
            uint32_t primary=Invalid;
            for(size_t e=0;e<editionResources_.size();++e){
                auto& edition=editionResources_[e];
                const auto path=edition.printRoot/"spine-stamp.png";
                auto mask=LoadTexture(path.wstring(),TextureUse::Linear);
                const auto it=edition.materials.find(original);
                const auto source=it==edition.materials.end()?original:it->second;
                auto material=Paper::FinishSpine(scene,scene.materials.at(source),mask,1668u+uint32_t(e)*29u);
                const auto index=uint32_t(scene.materials.size());
                scene.materials.push_back(material);
                scene.materialNames.emplace_back("Book spine stamped edition "+std::to_string(e));
                if(e==0)primary=index;
                else edition.materials[primary]=index;
            }
            object.material=primary;
        }
    }

    // LoadSceneGLTF converts glTF +Z (the printed face) to engine -Z.
    // Keep the physical grip pivot fixed when presenting that face to the reader.
    Pose FaceReader(const Pose& current,const Pose& eye) const {
        const auto pivot=TransformPoint({format_.GripX(),0,0},Matrix(current));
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
        return FromMatrix(XMMatrixTranslation(-format_.GripX(),0,0)*basis*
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

    float Thickness(int left,int leaves,float depth) const {
        // The source shell's endpaper margins stay visible at either end.
        if(completePrint_)return stock_.caliper*(1.f+float(left));
        const float fraction=float(left)/float(std::max(1,leaves));
        return depth*(.035f+.93f*std::clamp(fraction,0.f,1.f));
    }

    float Thickness(int left)const{return Thickness(left,pagination_.Leaves(),stackDepth_);}

    void Publish(RenderScene& scene,unsigned part,FXMMATRIX local,FXMMATRIX world,
                 XMFLOAT3 scale={1,1,1},uint32_t material=Invalid,size_t volume=0,size_t edition=0) const {
        const auto pose=FromMatrix(local*world);
        size_t stride=0,partIndex=0;
        for(size_t i=0;i<parts_.size();++i){stride+=parts_[i].size();if(i<part)partIndex+=parts_[i].size();}
        for(auto obj:parts_[part]){
            obj.id=0x56000000u+uint32_t(volume*stride+partIndex++);
            obj.current=obj.previous=pose;
            // Keep each part's physical envelope independent of the
            // page raster. The spine's width is governed by block depth.
            if(part==Back||part==Front){
                scale.x=format_.CoverWidth()/SourceFormat.CoverWidth();
                scale.y=format_.CoverHeight()/SourceFormat.CoverHeight();
            }else if(part==LeftStack||part==RightStack||part==LeftPaper||part==RightPaper){
                scale.x=format_.width/SourceFormat.width;
                scale.y=format_.height/SourceFormat.height;
            }else if(part==Spine){
                scale.y=format_.CoverHeight()/SourceFormat.CoverHeight();
            }else if(part==Proxy){
                scale.x=format_.CoverWidth()/SourceFormat.CoverWidth();
                scale.y=format_.CoverHeight()/SourceFormat.CoverHeight();
            }
            obj.scale=scale;
            if(material!=Invalid)obj.material=material;
            else if(part!=Stand){
                const auto& overrides=editionResources_.at(edition).materials;
                const auto it=overrides.find(obj.material);
                if(it!=overrides.end())obj.material=it->second;
            }
            scene.objects.push_back(obj);
        }
    }

    void RenderVolume(RenderScene& scene,const FrameInput& input,const Pose& pose,
                      const BookGesture& gesture,const Paper::Pagination& pagination,
                      const DamageMap& damageMap,size_t volume,size_t edition,bool active)const{
        const float depth=editionResources_.at(edition).depth;
        const auto book=Matrix(pose),identity=XMMatrixIdentity();
        const auto publish=[&](unsigned part,FXMMATRIX local,FXMMATRIX world,
                               XMFLOAT3 scale=XMFLOAT3{1,1,1},uint32_t material=Invalid){
            Publish(scene,part,local,world,scale,material,volume,edition);
        };
        const float distance=Length(Sub(pose.p,input.head.p)),reach=input.SceneFarZ()+2.f;
        if(!gesture.held&&distance>reach)return;
        // The low-detail mesh represents the closed volume only.
        if(!gesture.held&&gesture.opening<.01f&&distance>12.f){
            publish(Proxy,identity,book,{1,1,(depth+2.f*binding_.boardThickness)/(SourceDepth+.013f)});
            scene.count=uint32_t(scene.objects.size());
            return;
        }
        const float angle=(1.f-gesture.opening)*XM_PI;
        const float depthRatio=depth/SourceDepth;
        const auto right=XMMatrixRotationY(angle)*XMMatrixTranslation(0,0,depth*(1.f-gesture.opening));
        const float boardRatio=binding_.boardThickness/.0065f;
        const auto board=XMMatrixTranslation(0,0,depth-SourceDepth*boardRatio);
        publish(Back,board,book,{1,1,boardRatio});
        publish(Front,board*right,book,{1,1,boardRatio});
        const auto spine=XMMatrixRotationY(angle*.5f)*XMMatrixTranslation(0,0,(.010f+.007f*gesture.opening)*depthRatio);
        publish(Spine,spine,book,{(.87f+.13f*gesture.opening)*depthRatio,1.f,(1.f-.25f*gesture.opening)*depthRatio});
        int left{},rightPage{};float leftTop{},rightTop{};
        StackHeights(pagination,gesture,left,rightPage,leftTop,rightTop,depth);
        const bool moving=gesture.direction!=0;
        const float hLeft=depth-leftTop,hRight=depth-rightTop;
        publish(LeftStack,XMMatrixTranslation(0,0,leftTop),book,{1,1,hLeft/SourceDepth});
        publish(RightStack,XMMatrixTranslation(0,0,rightTop)*right,book,{1,1,hRight/SourceDepth});
        const auto stackPaper=[&](bool onLeft,int page,float top,FXMMATRIX support){
            int base=page;
            unsigned layers=0;
            while(Torn(pagination,damageMap,base)){base=pagination.Behind(onLeft,base);++layers;}
            // Missing leaves do not occur in the reading stack. Torn leaves
            // retain their place and show the next surviving printed face.
            const float caliper=stock_.caliper;
            publish(onLeft?LeftPaper:RightPaper,
                    XMMatrixTranslation(0,0,top-.00015f+caliper*layers)*support,
                    book,{1,1,1},MaterialForFace(edition,base));
            unsigned layer=0;
            for(int i=page;i!=base;i=pagination.Behind(onLeft,i)){
                const auto transform=XMMatrixTranslation(0,0,top-.00015f+caliper*layer++)*support*book;
                const auto& damage=damageMap.at((i-1)/2);
                BookLeaf::Publish(scene,damage.meshes[onLeft?1u:0u],MaterialForFace(edition,i),
                    damage.id,
                    (onLeft?XMMatrixRotationY(XM_PI):XMMatrixIdentity())*transform);
            }
        };
        stackPaper(true,left,leftTop,identity);
        stackPaper(false,rightPage,rightTop,right);

        if(moving&&active){
            const int i=pagination.Attached(gesture.spread,gesture.direction);
            if(i>=0)leaf_.Moving(scene,MaterialForFace(edition,2*i+1),MaterialForFace(edition,2*i+2),book);
        }
    }

    void Render(RenderScene& scene,const FrameInput& input) const {
        if(!placed_)return;
        const auto identity=XMMatrixIdentity();
        for(size_t i=0;i<fragments_.size();++i){
            const auto& f=fragments_[i];
            const auto front=MaterialForFace(f.edition,int(2*f.sheet+1)),back=MaterialForFace(f.edition,int(2*f.sheet+2));
            BookLeaf::Publish(scene,f.meshes[0],front,0x56900000u+uint32_t(2*i),Matrix(f.pose));
            BookLeaf::Publish(scene,f.meshes[1],back,0x56900001u+uint32_t(2*i),Matrix(f.pose));
        }
        if(Length(Sub(stand_.p,input.head.p))<=input.SceneFarZ()+2.f)
            Publish(scene,Stand,identity,Matrix(stand_));
        for(size_t i=0;i<volumes_.size();++i){
            if(i==activeVolume_)RenderVolume(scene,input,pose_,gesture_,pagination_,damage_,i,activeEdition_,true);
            else{
                const auto& v=volumes_[i];
                RenderVolume(scene,input,v.pose,v.gesture,v.pagination,v.damage,i,v.edition,false);
            }
        }
        scene.count=uint32_t(scene.objects.size());
    }

public:
    static bool Enabled(){return GetEnvironmentVariableW(L"OASIS_FABLES_ASSET",nullptr,0)!=0;}

    BookSession(SceneData& scene,const Pose& eye,float ground,const LibrarySupport* library=nullptr):ground_(ground) {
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
        try{
            paper_=Paper::FaceCatalog(book.materialNames);
        }catch(const std::invalid_argument& error){throw AssetImportError(error.what());}
        for(auto& material:paper_)material+=offsets.firstMaterial;
        InstallPrint(scene);
        InstallBinding(scene,book.materialNames,offsets.firstMaterial);
        InstallAdditionalEditions(scene,book.materialNames,offsets.firstMaterial);
        InstallSpineTitles(scene,book.materialNames,offsets.firstMaterial);
        pagination_.Reset(editions_.At(0).count);
        gesture_.format=format_;
        leaf_.Install(scene,format_,stock_.caliper);
        full_=leaf_.Full();
        const auto site=TransformPoint({-.58f,0.f,.91f},Matrix(eye));
        stand_.p={site.x,ground+1.f,site.z};
        pose_=FromMatrix(XMMatrixRotationX(XM_PIDIV2)*XMMatrixTranslation(site.x-format_.GripX(),
            stand_.p.y+.0135f+stackDepth_+binding_.boardThickness,site.z));
        placed_=true;
        InstallLibrary(library);
        char line[120];
        std::snprintf(line,sizeof(line),"fables=1668 source_triangles=%u x=%.3f z=%.3f\r\n",triangles,site.x,site.z);
        DiagnosticLine(line);
    }

    template<class GroundAt>
    void Tick(Graphics& graphics,const FrameInput& frame,bool enabled,const GroundAt& groundAt) {
        const auto& a=StandardVrActions();
        const auto& left=frame.PoseState(a.handPose,0);
        const auto& right=frame.PoseState(a.handPose,1);
        const float dt=float(std::clamp(frame.time-previousTime_,0.,.05));
        previousTime_=frame.time;
        leaf_.Sync();
        for(size_t i=0;i<volumes_.size();++i){
            if(i==activeVolume_)continue;
            auto& v=volumes_[i];
            if(v.slot<0)FallVolume(v.pose,v.fallSpeed,dt,groundAt(v.pose.p),editionResources_.at(v.edition).depth);
        }
        UpdatePrint(graphics,frame);
        if(!enabled){firmPinch_=false;gesture_.DisarmTear();return;}
        const std::array<bool,2> pinch{
            left.tracked&&frame.Analog(a.grab,0)>(pinched_[0]?.42f:.58f),
            right.tracked&&frame.Analog(a.grab,1)>(pinched_[1]?.42f:.58f)};
        CompleteTear(graphics,right,pinch[1]);
        const bool fragmentHeld=UpdateFragments(left,right,pinch,dt,groundAt)||pending_.has_value();
        pinched_=pinch;
        if(!left.tracked){firmPinch_=false;gesture_.DisarmTear();return;}
        if(!gesture_.held&&std::any_of(fragments_.begin(),fragments_.end(),
            [](const Fragment& f){return f.hand==0;}))return;
        const float grip=frame.Analog(a.grab,0);
        ChooseVolume(left,grip);
        const bool wasHeld=gesture_.held;
        if(gesture_.held)pose_=FromMatrix(XMLoadFloat4x4(&gripOffset_)*Matrix(left.pose));
        const auto readPosition=TransformPoint({-.045f*format_.width/SourceFormat.width,0,0},Matrix(pose_));
        const auto relative=TransformPoint(readPosition,XMMatrixInverse(nullptr,Matrix(frame.head)));
        const float reachExtra=std::max(0.f,format_.width-SourceFormat.width)*.55f;
        const bool read=relative.z>(gesture_.reading?.28f:.34f)&&relative.z<(gesture_.reading?.66f:.58f)+reachExtra&&
            std::abs(relative.x)<.30f+reachExtra&&relative.y>-.52f-reachExtra&&relative.y<.04f;
        const auto grabPoint=VolumePickup(pose_,activeSlot_);
        const bool wasReading=gesture_.reading;
        // Use the holding hand's distance to the head, not the distance
        // to the outer edge of a large book. Keep the reach independent
        // of the selected paper format.
        const bool armExtended=Length(Sub(left.pose.p,frame.head.p))>.50f;
        const bool grabbed=gesture_.EvaluateGrip(grip,
            Length(Sub(left.pose.p,grabPoint))<.145f,read,armExtended);
        if(grabbed){
            pose_=FaceReader(pose_,frame.head);
            if(activeSlot_>=0){
                // Extract at the spine while preserving the hand's actual
                // grasp point, then use the ordinary reading articulation.
                const auto pivot=TransformPoint({format_.GripX(),0,0},Matrix(pose_));
                pose_.p=Add(pose_.p,Sub(grabPoint,pivot));activeSlot_=-1;
            }
            XMStoreFloat4x4(&gripOffset_,Matrix(pose_)*XMMatrixInverse(nullptr,Matrix(left.pose)));
            fallSpeed_=0.f;
        }else if(gesture_.held&&!wasReading&&gesture_.reading&&!ReadingFaceTowardEye(pose_,frame.head)){
            // Raising the closed volume can rotate the wrist by a half-turn.
            // Correct only on entry to reading, never while freely inspecting
            // the open volume or deliberately turning its leather back around.
            pose_=FaceReader(pose_,frame.head);
            XMStoreFloat4x4(&gripOffset_,Matrix(pose_)*XMMatrixInverse(nullptr,Matrix(left.pose)));
        }
        if(wasHeld&&!gesture_.held&&gesture_.opening<.01f)StoreOnShelf(left);
        if(!gesture_.held&&activeSlot_<0)FallVolume(pose_,fallSpeed_,dt,groundAt(pose_.p),stackDepth_);
        auto point=TransformPoint({0,0,.025f},Matrix(right.pose));
        point=TransformPoint(point,XMMatrixInverse(nullptr,Matrix(pose_)));
        // A thick codex has a different exposed plane on each side.
        // Measure finger displacement from the actual reading surface,
        // not from the fixed origin of the historical shell.
        if(gesture_.opening>=.76f){
            const float total=std::max(2.f*stock_.caliper,stackDepth_-RemovedThickness(pagination_.Leaves()));
            const float hLeft=std::clamp(Thickness(gesture_.spread)-RemovedThickness(gesture_.spread),stock_.caliper,total-stock_.caliper);
            const bool onRight=gesture_.direction?gesture_.direction>0:point.x>0.f;
            const float top=onRight?stackDepth_-(total-hLeft):stackDepth_-hLeft;
            point.z-=top;
        }
        const int forward=ActiveLeaf(1),backward=ActiveLeaf(-1);
        const int active=gesture_.direction?ActiveLeaf(gesture_.direction):(point.x>0.f?forward:backward);
        const bool graspable=active>=0&&BookLeaf::Contains(Contour(active),
            std::clamp(std::abs(point.x)/format_.width,0.f,1.f),point.y,.009f);
        // The configured right trigger is interaction.secondary. It is
        // additional finger pressure, not a tear command in isolation.
        firmPinch_=pinch[1]&&!fragmentHeld&&right.tracked&&
            frame.Analog(a.secondary,1)>(firmPinch_?.35f:.65f);
        auto sound=gesture_.Turn(point.x,point.y,point.z,right.tracked&&!fragmentHeld,
            pinch[1]&&!fragmentHeld,graspable,forward>=0?forward+1:-1,backward,
            active>=0,firmPinch_,dt,stock_.tearWork);
        if(sound==BookGesture::Sound::Tear&&!Tear(graphics,right,point))sound=BookGesture::Sound::None;
        if(sound==BookGesture::Sound::Settle||sound==BookGesture::Sound::Tear)++hapticPageSerial_;
        if(sound!=BookGesture::Sound::None)
            audio_.Play(sound==BookGesture::Sound::Tear?2u:sound==BookGesture::Sound::Settle?1u:0u,
                        relative.x/.33f,Length(relative),stock_.soundPitch,stock_.soundGain);
        if(gesture_.direction){
            int l{},r{};float leftTop{},rightTop{};
            StackHeights(l,r,leftTop,rightTop);
            const int index=ActiveLeaf(gesture_.direction);
            if(index>=0)leaf_.Bend(Contour(index),gesture_.direction>0?gesture_.progress:1.f-gesture_.progress,
                       gesture_.opening,leftTop,rightTop,gesture_.curl,gesture_.lift,stackDepth_,stock_.flexibility);
        }
    }

    unsigned SpreadCount()const{return unsigned(pagination_.Spreads());}
    bool Held() const {return gesture_.held||looseHeld_||pending_.has_value();}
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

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
#include "BookPhysicalProfile.h"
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
        Paper::Profile physical;
        std::map<uint32_t,uint32_t> materials,spineMaterials;
        std::filesystem::path printRoot;
        uint32_t neutral{Invalid};
        size_t raster{};
        std::vector<uint32_t> cacheMaterials;
    };
    struct RasterFamily {
        uint32_t sampleTexture{Invalid};
        size_t first{},count{},files{};
    };
    std::vector<RasterFamily> rasters_;
    std::vector<size_t> faceRaster_;
    std::vector<RenderObject> plainSpine_;
    std::set<uint32_t> goldMaterials_;
    std::vector<Edition> editionResources_;
    size_t activeEdition_{};
    std::vector<uint32_t> paper_; // global edition/face catalogue
    std::vector<std::filesystem::path> printFiles_;
    struct PrintSlot {uint32_t texture{};};
    std::vector<PrintSlot> printSlots_;
    Paper::PrintResidency printResidency_;
    std::future<TextureData> printRead_;
    int readingFace_{-1};
    std::set<int> printFailures_;
    uint32_t MaterialForFace(size_t edition,int local)const{
        const int face=editions_.Face(edition,local);
        const int slot=printResidency_.Find(face);
        if(slot<0)return paper_.at(size_t(face));
        const auto& e=editionResources_.at(edition);
        return e.cacheMaterials.at(size_t(slot)-rasters_.at(e.raster).first);
    }
    Paper::Pagination pagination_;
    BookLeaf::Contour full_{};
    BookGesture gesture_;
    BookLeaf leaf_;
    struct Fragment {
        unsigned sheet{};
        size_t edition{};
        bool intact{};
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
    struct ShelfSlot {Pose pose;Paper::SlotPoint local;size_t edition;};
    std::vector<ShelfSlot> shelfSlots_;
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

    bool SlotFree(int slot,size_t edition)const{
        const auto& candidate=shelfSlots_.at(size_t(slot));
        if(candidate.edition!=edition)return false;
        const auto& a=editionResources_.at(edition).physical;
        for(size_t i=0;i<volumes_.size();++i){
            if(i==activeVolume_)continue;
            const auto& v=volumes_[i];
            if(v.slot<0)continue;
            const auto& occupied=shelfSlots_.at(size_t(v.slot));
            const auto& b=editionResources_.at(v.edition).physical;
            if(Paper::ShelfOverlap(candidate.local.x,candidate.local.y,a.format.CoverHeight(),a.ClosedThickness(),
                 occupied.local.x,occupied.local.y,b.format.CoverHeight(),b.ClosedThickness()))return false;
        }
        return true;
    }
    void SelectEdition(size_t edition){
        activeEdition_=edition;
        const auto& physical=editionResources_.at(edition).physical;
        format_=physical.format;stock_=physical.stock;binding_=physical.binding;
        stackDepth_=physical.depth;completePrint_=physical.complete;
        leaf_.Configure(physical);full_=leaf_.Full();gesture_.format=format_;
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
        SelectEdition(next.edition);
    }
    void InstallLibrary(const LibrarySupport* library){
        volumes_.resize(1);
        if(!library)return;
        for(size_t e=0;e<editionResources_.size();++e){
            const auto& physical=editionResources_[e].physical;
            auto slots=Paper::LibrarySlots(library->planes,physical.format.CoverWidth(),physical.format.CoverHeight(),
                physical.ClosedThickness());
            std::stable_sort(slots.begin(),slots.end(),[](const auto& a,const auto& b){
                return std::abs(a.y-.98f)<std::abs(b.y-.98f);
            });
            const size_t first=shelfSlots_.size();
            for(const auto& slot:slots)shelfSlots_.push_back({library->WorldSlot(slot),slot,e});
            bool placed=false;
            for(size_t i=first;i<shelfSlots_.size();++i){
                if(!SlotFree(int(i),e))continue;
                Volume copy;copy.pose=shelfSlots_[i].pose;copy.slot=int(i);copy.edition=e;
                copy.pagination.Reset(editions_.At(e).count);copy.gesture.format=physical.format;
                volumes_.push_back(std::move(copy));placed=true;break;
            }
            if(!placed){
                const auto msg="culture_library no_shelf_space edition="+std::to_string(e)+"\r\n";
                DiagnosticLine(msg.c_str());
            }
        }
        const auto line="culture_library copies="+std::to_string(volumes_.size())+
            " shelf_candidates="+std::to_string(shelfSlots_.size())+"\r\n";
        DiagnosticLine(line.c_str());
    }
    XMFLOAT3 VolumePickup(const Pose& pose,int slot,size_t edition)const{
        return slot>=0?pose.p:TransformPoint({editionResources_.at(edition).physical.format.GripX(),0,0},Matrix(pose));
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
            const auto point=i==activeVolume_?VolumePickup(pose_,activeSlot_,activeEdition_):VolumePickup(v.pose,v.slot,v.edition);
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
            if(!SlotFree(int(i),activeEdition_))continue;
            const float d=std::min(Length(Sub(left.pose.p,shelfSlots_[i].pose.p)),
                                   Length(Sub(pose_.p,shelfSlots_[i].pose.p)));
            if(d<distance){distance=d;best=int(i);}
        }
        if(best<0)return false;
        pose_=shelfSlots_[size_t(best)].pose;activeSlot_=best;fallSpeed_=0.f;
        gesture_.ClearTurn();gesture_.reading=false;gesture_.opening=0.f;
        return true;
    }
    void FallVolume(Pose& pose,float& speed,float dt,float ground,const Paper::Profile& physical)const{
        const bool overStand=std::abs(pose.p.x-stand_.p.x)<.22f&&
            std::abs(pose.p.z-stand_.p.z)<.13f&&pose.p.y>stand_.p.y-.01f;
        const float bottom=physical.RestHeight();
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
                      int& left,int& rightPage,float& leftTop,float& rightTop,const Paper::Profile& physical)const{
        const float depth=physical.depth;
        int lb=gesture.spread,rb=gesture.spread;
        const int moving=gesture.direction?pagination.Attached(gesture.spread,gesture.direction):-1;
        if(moving>=0&&gesture.direction>0)rb=moving+1;
        if(moving>=0&&gesture.direction<0)lb=moving;
        left=pagination.Visible(true,lb);rightPage=pagination.Visible(false,rb);
        const float total=std::max(2.f*physical.stock.caliper,depth-physical.stock.caliper*pagination.RemovedBefore(pagination.Leaves()));
        const float hLeft=std::clamp(physical.Thickness(lb,pagination.Leaves())-physical.stock.caliper*pagination.RemovedBefore(lb),physical.stock.caliper,total-physical.stock.caliper);
        leftTop=depth-hLeft;rightTop=depth-(total-hLeft);
    }
    void StackHeights(int& l,int& r,float& lh,float& rh)const{StackHeights(pagination_,gesture_,l,r,lh,rh,editionResources_.at(activeEdition_).physical);}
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
        const auto& paper=editionResources_.at(f.edition).physical.stock;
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
            f.intact=existing==damage_.end();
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
    uint32_t AddBookMaterial(SceneData& scene,AssetMaterial material,std::string name){
        const auto id=uint32_t(scene.materials.size());
        scene.materials.push_back(material);scene.materialNames.push_back(std::move(name));return id;
    }
    size_t RasterFor(const SceneData& scene,uint32_t texture){
        const auto& a=scene.textures.at(texture);
        for(size_t i=0;i<rasters_.size();++i){
            const auto& b=scene.textures.at(rasters_[i].sampleTexture);
            if(a.width==b.width&&a.height==b.height&&a.mips==b.mips&&a.format==b.format)return i;
        }
        rasters_.push_back({texture});return rasters_.size()-1;
    }
    void InstallEdition(SceneData& scene,const std::vector<uint32_t>& authored,
                        const std::filesystem::path& root,const std::vector<std::string>& names,uint32_t first){
        Edition resource;resource.printRoot=root;
        auto& physical=resource.physical;
        std::vector<uint32_t> print;
        std::vector<std::filesystem::path> faces;
        std::filesystem::path blankPath;
        std::ifstream manifest;
        bool modern=false;
        std::string line;
        if(!root.empty()){
            manifest.open(root/"faces.txt");
            if(!std::getline(manifest,line)||(line!="OASIS-PRINT-1"&&line!="OASIS-PRINT-2"&&line!="OASIS-PRINT-3"))
                throw AssetImportError("Book print manifest header");
            modern=line=="OASIS-PRINT-3";
            const auto read=[&](std::string_view prefix){
                if(!std::getline(manifest,line)||!std::string_view(line).starts_with(prefix))
                    throw AssetImportError("Book print manifest field");
                return line.substr(prefix.size());
            };
            if(line!="OASIS-PRINT-1"){
                const auto stock=Paper::StockRecipe(read("paper:"));
                const auto binding=Paper::BindingRecipe(read("binding:"));
                if(!stock||!binding)throw AssetImportError("Unknown book material recipe");
                physical.stock=*stock;physical.binding=*binding;
            }
            if(!Paper::OverrideStock(physical.stock,read("stock:")))throw AssetImportError("Book stock values");
            if(modern){
                if(!Paper::ReadFormat(physical.format,read("format:")))throw AssetImportError("Book physical dimensions");
                const std::filesystem::path file(read("blank:"));
                if(file.filename()!=file||file.extension()!=".jpg")throw AssetImportError("Book blank path");
                blankPath=root/file;
            }
            physical.complete=true;
        }
        const auto grain=physical.stock.grain==Paper::Grain::Authored?Invalid:Paper::AppendGrain(scene,physical.stock.grain,true);
        std::vector<uint32_t> sourceFaces;
        for(auto id:authored){
            auto material=scene.materials.at(id);Paper::PrintedSurface(material,physical.stock,grain);
            sourceFaces.push_back(AddBookMaterial(scene,material,"Book authored face"));
        }
        resource.neutral=sourceFaces.at(0);
        if(modern){
            auto neutral=scene.materials.at(resource.neutral);
            neutral.albedo=uint32_t(scene.textures.size());
            auto texture=LoadTexture(blankPath.wstring(),TextureUse::Color);
            if(texture.bytes.empty())throw AssetImportError("Book blank texture");
            scene.textures.push_back(std::move(texture));
            resource.neutral=AddBookMaterial(scene,neutral,"Book neutral paper");
        }
        if(root.empty()){print=sourceFaces;faces.resize(print.size());}
        else while(std::getline(manifest,line)){
            if(line.empty())continue;
            if(line=="blank"){print.push_back(resource.neutral);faces.emplace_back();}
            else if(line.starts_with("asset:")){
                int face=-1;const auto value=std::string_view(line).substr(6);
                const auto [end,error]=std::from_chars(value.data(),value.data()+value.size(),face);
                if(error!=std::errc{}||end!=value.data()+value.size()||face<0||size_t(face)>=sourceFaces.size())
                    throw AssetImportError("Book authored face");
                print.push_back(sourceFaces[size_t(face)]);faces.emplace_back();
            }else if(line.starts_with("file:")){
                const std::filesystem::path file(line.substr(5));
                if(file.filename()!=file||(file.extension()!=".jpg"&&file.extension()!=".png"))
                    throw AssetImportError("Book page path");
                print.push_back(resource.neutral);faces.push_back(root/file);
            }else throw AssetImportError("Book print face entry");
        }
        if(print.size()<2||print.size()%2||print.size()>size_t(std::numeric_limits<int>::max()))
            throw AssetImportError("Book print spread count");
        const auto edition=editions_.Add(int(print.size()));
        if(physical.complete)physical.depth=Paper::BlockDepth(physical.stock,unsigned(print.size()/2-1));
        resource.raster=RasterFor(scene,scene.materials.at(resource.neutral).albedo);
        rasters_[resource.raster].files+=std::count_if(faces.begin(),faces.end(),[](const auto& f){return !f.empty();});
        const auto albedo=physical.binding.authoredLeather?Invalid:Paper::AppendGrain(scene,physical.binding.grain,false);
        const auto normal=physical.binding.authoredLeather?Invalid:Paper::AppendGrain(scene,physical.binding.grain,true);
        for(uint32_t i=0;i<names.size();++i){
            const std::string_view name=names[i];
            auto material=scene.materials.at(first+i);
            if(name.starts_with("Veau ")||name.starts_with("Mors ")){
                Paper::CoverSurface(material,physical.binding,name.starts_with("Mors "),albedo,normal);
            }else if(name.starts_with("Papier ")){
                Paper::Tint(material,physical.stock.tint);material.colorRoughness.w=physical.stock.roughness;
            }else continue;
            resource.materials.emplace(first+i,AddBookMaterial(scene,material,"Book edition binding "+names[i]));
        }
        faceRaster_.insert(faceRaster_.end(),print.size(),resource.raster);
        paper_.insert(paper_.end(),print.begin(),print.end());
        printFiles_.insert(printFiles_.end(),faces.begin(),faces.end());
        const auto info="book_edition="+std::to_string(edition)+" faces="+std::to_string(print.size())+
            " width_m="+std::to_string(physical.format.width)+" height_m="+std::to_string(physical.format.height)+"\r\n";
        DiagnosticLine(info.c_str());
        editionResources_.push_back(std::move(resource));
    }
    void InstallEditions(SceneData& scene,const std::vector<std::string>& names,uint32_t first){
        const auto authored=std::move(paper_);paper_.clear();
        const auto list=Environment(L"OASIS_LIBRARY_PRINT");
        if(list.empty()){
            InstallEdition(scene,authored,Environment(L"OASIS_FABLES_PRINT"),names,first);
            const auto second=Environment(L"OASIS_PERRAULT_PRINT");
            if(!second.empty())InstallEdition(scene,authored,second,names,first);
        }else{
            std::ifstream catalog{std::filesystem::path(list)};
            if(!catalog)throw AssetImportError("Library print catalogue");
            std::string path;
            while(std::getline(catalog,path)){
                if(!path.empty()&&path.back()=='\r')path.pop_back();
                if(path.empty())continue;
                InstallEdition(scene,authored,std::filesystem::u8path(path),names,first);
            }
            if(editionResources_.empty())throw AssetImportError("Empty library print catalogue");
        }
        // Divide the previous shared working budget over actual raster
        // shapes, not over titles. Four slots per shape allow a spread and
        // the moving leaf; the minimum can exceed the nominal byte budget.
        size_t activeFamilies=0,bytes=0;
        for(const auto& group:rasters_)if(group.files)++activeFamilies;
        constexpr size_t Budget=96u*1024u*1024u;
        for(size_t g=0;g<rasters_.size();++g){
            auto& group=rasters_[g];group.first=printSlots_.size();
            if(!group.files)continue;
            const auto blank=scene.textures.at(group.sampleTexture);
            group.count=std::min(group.files,std::max(size_t(4),Budget/std::max(size_t(1),activeFamilies)/std::max(size_t(1),blank.bytes.size())));
            for(size_t i=0;i<group.count;++i){
                const uint32_t texture=uint32_t(scene.textures.size());
                printSlots_.push_back({texture});scene.bookPrintTextures.push_back(texture);
                scene.textures.push_back(blank);bytes+=blank.bytes.size();
                for(auto& edition:editionResources_)if(edition.raster==g){
                    auto material=scene.materials.at(edition.neutral);material.albedo=texture;
                    edition.cacheMaterials.push_back(AddBookMaterial(scene,material,"Book print cache"));
                }
            }
        }
        printResidency_.Reset(printSlots_.size());
        const auto info="book_editions="+std::to_string(editions_.Size())+
            " raster_families="+std::to_string(activeFamilies)+" print_cache_bytes="+std::to_string(bytes)+"\r\n";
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
        std::vector<size_t> counts(rasters_.size());
        std::erase_if(wanted,[&](int face){const auto g=faceRaster_.at(size_t(face));return counts[g]++>=rasters_[g].count;});
        for(int face:wanted)printResidency_.Touch(face);
        if(printRead_.valid()&&printRead_.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            const int face=readingFace_;readingFace_=-1;
            TextureData page=printRead_.get();
            if(page.bytes.empty())printFailures_.insert(face);
            else if(std::find(wanted.begin(),wanted.end(),face)!=wanted.end()){
                const auto& group=rasters_.at(faceRaster_.at(size_t(face)));
                const int slot=printResidency_.Victim(wanted,group.first,group.count);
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

    void InstallPlainSpine(SceneData& scene,const std::vector<std::string>& names,uint32_t first){
        uint32_t cover=Invalid;
        for(uint32_t i=0;i<names.size();++i){
            if(names[i].starts_with("Veau ")&&cover==Invalid)cover=first+i;
            if(names[i].starts_with("Or des ")||names[i].starts_with("Dorure "))goldMaterials_.insert(first+i);
        }
        if(cover==Invalid)throw AssetImportError("Book spine leather source");
        if(std::none_of(editionResources_.begin(),editionResources_.end(),
            [](const auto& e){return !e.physical.binding.authoredLeather;}))return;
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
            plainSpine_.assign(1,spine);
    }

    void InstallSpineTitles(SceneData& scene,const std::vector<std::string>& names,uint32_t first){
        if(editionResources_.empty()||editionResources_[0].printRoot.empty())return;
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
        auto stamp=[&](const RenderObject& object,bool plain){
            for(size_t e=0;e<editionResources_.size();++e){
                auto& edition=editionResources_[e];
                const auto& binding=edition.physical.binding;
                if(plain==binding.authoredLeather||edition.printRoot.empty())continue;
                const auto it=edition.materials.find(object.material);
                const auto source=it==edition.materials.end()?object.material:it->second;
                auto mask=LoadTexture((edition.printRoot/"spine-stamp.png").wstring(),TextureUse::Linear);
                auto material=Paper::FinishSpine(scene,scene.materials.at(source),mask,1668u+uint32_t(e)*29u,binding.gilt,!binding.authoredLeather);
                edition.spineMaterials[object.material]=AddBookMaterial(scene,material,"Book spine stamped edition "+std::to_string(e));
            }
        };
        for(const auto& object:parts_[Spine])if(leather.contains(object.material))stamp(object,false);
        for(const auto& object:plainSpine_)stamp(object,true);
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

    float Thickness(int left)const{return editionResources_.at(activeEdition_).physical.Thickness(left,pagination_.Leaves());}

    void Publish(RenderScene& scene,unsigned part,FXMMATRIX local,FXMMATRIX world,
                 XMFLOAT3 scale={1,1,1},uint32_t material=Invalid,size_t volume=0,size_t edition=0) const {
        const auto pose=FromMatrix(local*world);
        size_t stride=0,partIndex=0;
        for(size_t i=0;i<parts_.size();++i){stride+=parts_[i].size();if(i<part)partIndex+=parts_[i].size();}
        const auto& e=editionResources_.at(edition);
        const auto& physical=e.physical;
        const auto& objects=(part==Spine&&!physical.binding.authoredLeather)?plainSpine_:parts_[part];
        for(auto obj:objects){
            obj.id=0x56000000u+uint32_t(volume*stride+partIndex++);
            if(part!=Stand&&!physical.binding.gilt&&goldMaterials_.contains(obj.material))continue;
            obj.current=obj.previous=pose;
            // Keep each part's physical envelope independent of the
            // page raster. The spine's width is governed by block depth.
            if(part==Back||part==Front){
                scale.x=physical.format.CoverWidth()/SourceFormat.CoverWidth();
                scale.y=physical.format.CoverHeight()/SourceFormat.CoverHeight();
            }else if(part==LeftStack||part==RightStack||part==LeftPaper||part==RightPaper){
                scale.x=physical.format.width/SourceFormat.width;
                scale.y=physical.format.height/SourceFormat.height;
            }else if(part==Spine){
                scale.y=physical.format.CoverHeight()/SourceFormat.CoverHeight();
            }else if(part==Proxy){
                scale.x=physical.format.CoverWidth()/SourceFormat.CoverWidth();
                scale.y=physical.format.CoverHeight()/SourceFormat.CoverHeight();
            }
            obj.scale=scale;
            if(material!=Invalid)obj.material=material;
            else if(part!=Stand){
                const auto& resources=editionResources_.at(edition);
                const auto stamp=resources.spineMaterials.find(obj.material);
                if(part==Spine&&stamp!=resources.spineMaterials.end())obj.material=stamp->second;
                else{
                    const auto it=resources.materials.find(obj.material);
                    if(it!=resources.materials.end())obj.material=it->second;
                }
            }
            scene.objects.push_back(obj);
        }
    }

    void RenderVolume(RenderScene& scene,const FrameInput& input,const Pose& pose,
                      const BookGesture& gesture,const Paper::Pagination& pagination,
                      const DamageMap& damageMap,size_t volume,size_t edition,bool active)const{
        const auto& physical=editionResources_.at(edition).physical;
        const float depth=physical.depth;
        const auto book=Matrix(pose),identity=XMMatrixIdentity();
        const auto publish=[&](unsigned part,FXMMATRIX local,FXMMATRIX world,
                               XMFLOAT3 scale=XMFLOAT3{1,1,1},uint32_t material=Invalid){
            Publish(scene,part,local,world,scale,material,volume,edition);
        };
        const float distance=Length(Sub(pose.p,input.head.p)),reach=input.SceneFarZ()+2.f;
        if(!gesture.held&&distance>reach)return;
        // The low-detail mesh represents the closed volume only.
        if(!gesture.held&&gesture.opening<.01f&&distance>12.f){
            publish(Proxy,identity,book,{1,1,(depth+2.f*physical.binding.boardThickness)/(SourceDepth+.013f)});
            scene.count=uint32_t(scene.objects.size());
            return;
        }
        const float angle=(1.f-gesture.opening)*XM_PI;
        const float depthRatio=depth/SourceDepth;
        const auto right=XMMatrixRotationY(angle)*XMMatrixTranslation(0,0,depth*(1.f-gesture.opening));
        const float boardRatio=physical.binding.boardThickness/.0065f;
        const auto board=XMMatrixTranslation(0,0,depth-SourceDepth*boardRatio);
        publish(Back,board,book,{1,1,boardRatio});
        publish(Front,board*right,book,{1,1,boardRatio});
        const auto spine=XMMatrixRotationY(angle*.5f)*XMMatrixTranslation(0,0,(.010f+.007f*gesture.opening)*depthRatio);
        publish(Spine,spine,book,{(.87f+.13f*gesture.opening)*depthRatio,1.f,(1.f-.25f*gesture.opening)*depthRatio});
        int left{},rightPage{};float leftTop{},rightTop{};
        StackHeights(pagination,gesture,left,rightPage,leftTop,rightTop,physical);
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
            const float caliper=physical.stock.caliper;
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
            const auto scale=f.intact?BookLeaf::FlatScale(editionResources_.at(f.edition).physical):XMFLOAT3{1,1,1};
            BookLeaf::Publish(scene,f.meshes[0],front,0x56900000u+uint32_t(2*i),Matrix(f.pose),false,scale);
            BookLeaf::Publish(scene,f.meshes[1],back,0x56900001u+uint32_t(2*i),Matrix(f.pose),false,scale);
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
        InstallEditions(scene,book.materialNames,offsets.firstMaterial);
        InstallPlainSpine(scene,book.materialNames,offsets.firstMaterial);
        InstallSpineTitles(scene,book.materialNames,offsets.firstMaterial);
        pagination_.Reset(editions_.At(0).count);
        leaf_.Install(scene);
        SelectEdition(0);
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
            if(v.slot<0)FallVolume(v.pose,v.fallSpeed,dt,groundAt(v.pose.p),editionResources_.at(v.edition).physical);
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
        const auto grabPoint=VolumePickup(pose_,activeSlot_,activeEdition_);
        const bool wasReading=gesture_.reading;
        // Measure horizontal hand reach, independent of eye-to-hand height
        // and book format. A seated reading pose is not a drop gesture.
        const auto handReach=Sub(left.pose.p,frame.head.p);
        const bool armExtended=BookGesture::ArmExtended(handReach.x,handReach.z);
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
        if(!gesture_.held&&activeSlot_<0)FallVolume(pose_,fallSpeed_,dt,groundAt(pose_.p),editionResources_.at(activeEdition_).physical);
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

#pragma once
#include "../../tools/world50_variants/snake/Format.h"
#include "ReliefCables.h"
#include "LeanStatus.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace OASIS::Snake {
struct Eye {
    WorldPoint position{},forward{};
    std::array<WorldPoint,4> planes{};
    double pixelsPerRadian{},error{};
};
struct View {
    std::array<Eye,4> eyes{};
    unsigned count{};
};
inline WorldPoint Position(Address a,int z){
    return EarthGeo::Direction(a.lat+1.-(a.y+.5)/a.h,a.lon+(a.x+.5)/a.w)*(Planet::Radius+z);
}
inline Address Moved(Address a,int dir){return Move(a,D[dir].x,D[dir].y);}
inline ReliefCables::Arc Section(Address origin,const Link& link){
    ReliefCables::Arc a{};
    std::copy_n(link.z,5,a.z);
    a.end=link.end;a.shape=link.shape;a.polarity=link.ridge?1:-1;a.wet=link.wet?255:0;
    const auto right=(link.dir+2)&7;
    a.pitch=float((Position(Moved(origin,right),0)-Position(Moved(origin,(right+4)&7),0)).Length()*.5);
    return a;
}
struct Degree {
    Address origin;
    const uint8_t* bytes;
    uint32_t length;
    int columns;
    uint32_t count;
    ReliefCables::Packet sphere{};
    Page Info(uint32_t n)const{
        Require(n<count);
        return Read<Page>(bytes+sizeof(Header)+sizeof(Page)*n);
    }
    Address Start(uint32_t n)const{
        auto a=origin;a.x=int(n%columns)*Side;a.y=int(n/columns)*Side;return a;
    }
    template<class Emit> void Each(uint32_t n,Emit emit)const{
        const auto p=Info(n);
        const auto* src=bytes+p.offset;
        Require(World50CRC(src,p.length)==p.crc);
        Decoder reader{src,src+p.length};
        for(uint32_t i=0;i<p.count;++i){
            const auto link=reader.Next();
            auto a=Start(n);a.x+=link.xy%Side;a.y+=link.xy/Side;
            Require(a.x<a.w&&a.y<a.h);
            emit(a,link);
        }
        Require(reader.p==reader.end);
    }
};
struct Task {
    uint32_t tile,page;
    int step;
    bool operator==(const Task&)const=default;
};

// Only the block directory and a real native link per occupied block are
// resident. The other links are read on demand, never traced on a game thread.
class Archive {
    std::vector<Degree> tiles_;
    Lean::Entry& owner_;
    std::mutex lock_;
    std::condition_variable_any wake_;
    View pending_{};
    bool changed_{};
    std::atomic<std::shared_ptr<const ReliefCables>> detail_{};
    std::jthread worker_;

    static void Append(ReliefCables& dst,Address a,int z,int end,int dir,bool ridge,unsigned weight,int group){
        const auto p=Position(a,z),q=Position(Moved(a,dir),end);
        const float power=float(weight)/15.f; // four-bit local connectivity
        // Negative widths mark an unresolved group. The fragment footprint
        // changes, both endpoints still belong to a native link.
        const float width=group==1?std::sqrt(float(weight)):-float(group);
        dst.segments.push_back({RelativeTo(p,{}),ridge?power:-power,RelativeTo(q,{}),width});
    }
    // Bound each patch including links across its outermost row/column.
    static ReliefCables::Packet Bounds(Address a,int w,int h,int low,int high,double floor){
        const double lat=a.lat+1.-(a.y+.5*h)/a.h,lon=a.lon+(a.x+.5*w)/a.w;
        const double r=Planet::Radius+.5*(low+high),top=Planet::Radius+high;
        const double north=(.5*h+1.)/a.h;
        const double east=(.5*w+1.)/a.w*std::cos(EarthGeo::Rad*std::max(0.,std::abs(lat)-north));
        ReliefCables::Packet b{};
        b.center=EarthGeo::Direction(lat,lon)*r;
        b.radius=top*EarthGeo::Rad*(north+east)+.5*(high-low);
        b.tangent=std::sqrt(std::max(0.,top*top-floor*floor));
        return b;
    }
    int StepFor(const View& view,const ReliefCables::Packet& b)const{
        int result=Side;
        for(unsigned i=0;i<view.count;++i){
            const auto& e=view.eyes[i];
            if(!(e.error>0.&&e.pixelsPerRadian>0.))continue;
            const double r2=basis.floorRadius*basis.floorRadius;
            const double d2=EarthGeo::Dot(e.position,e.position);
            if(EarthGeo::Dot(e.position,b.center)+b.radius*std::sqrt(d2)+
               b.tangent*std::sqrt(std::max(0.,d2-r2))<r2)continue;
            const auto d=b.center-e.position;
            const double depth=EarthGeo::Dot(d,e.forward);
            if(depth+b.radius<=0.)continue;
            const double width=(depth-b.radius)*e.error/e.pixelsPerRadian;
            if(width>=Side*50.*std::numbers::sqrt2)continue;
            bool outside=false;
            for(auto plane:e.planes)if(EarthGeo::Dot(d,plane)<-b.radius){outside=true;break;}
            if(outside)continue;
            int size=1;
            while(size<Side&&2.*size*50.*std::numbers::sqrt2<=width)size*=2;
            result=std::min(result,size);
        }
        return result;
    }
    std::vector<Task> Plan(const View& view,std::stop_token stop)const{
        std::vector<Task> jobs;
        for(uint32_t i=0;i<tiles_.size();++i){
            const auto& t=tiles_[i];
            if(stop.stop_requested())break;
            if(!t.sphere.count||StepFor(view,t.sphere)==Side)continue;
            for(uint32_t j=0;j<t.count;++j){
                const auto page=t.Info(j);
                if(!page.count)continue;
                const auto a=t.Start(j);
                const auto b=Bounds(a,std::min(Side,a.w-a.x),std::min(Side,a.h-a.y),
                                    page.low,page.high,basis.floorRadius);
                const int step=StepFor(view,b);
                if(step<Side)jobs.push_back({i,j,step});
            }
        }
        return jobs;
    }
    struct Pick {uint16_t xy{};int16_t z{},end{};uint8_t dir{},weight{};bool ridge{};};
    static void DrawPage(ReliefCables& dst,const Degree& t,uint32_t n,int step,std::vector<Pick>& bins){
        const auto p=t.Info(n);
        if(step>1)bins.assign(size_t(Side/step)*(Side/step),{});
        auto add=[&](const Pick& v){
            auto a=t.Start(n);
            a.x+=v.xy%Side;a.y+=v.xy/Side;
            Require(a.x<a.w&&a.y<a.h);
            Append(dst,a,v.z,v.end,v.dir,v.ridge,v.weight,step);
        };
        auto choose=[&](Pick v){
            if(step==1){add(v);return;}
            auto& bin=bins[(v.xy/Side/step)*(Side/step)+v.xy%Side/step];
            if(v.weight>bin.weight)bin=v;
        };
        if(step>=Group){
            auto* ptr=t.bytes+p.middle;
            Require(World50CRC(ptr,4*std::popcount(p.mask))==p.midCRC);
            for(uint64_t mask=p.mask;mask;mask&=mask-1){
                const int k=std::countr_zero(mask);
                const auto v=Read<uint32_t>(ptr);ptr+=4;
                const int x=(k%Across)*Group+int(v&15),y=(k/Across)*Group+int((v>>4)&15);
                const auto z=int16_t(v>>16);
                choose({uint16_t(y*Side+x),z,z,uint8_t((v>>8)&7),uint8_t((v>>12)&15),bool(v&2048)});
            }
        }else{
            t.Each(n,[&](Address,const Link& a){
                choose({a.xy,a.z[2],a.end,a.dir,a.power,a.ridge});
            });
        }
        if(step>1)for(auto& v:bins)if(v.weight)add(v);
    }
    void Stream(std::stop_token stop)try{
        std::vector<Task> previous;
        std::vector<Pick> bins;
        while(!stop.stop_requested()){
            View view;
            {
                std::unique_lock guard(lock_);
                if(!wake_.wait(guard,stop,[this]{return changed_;}))return;
                view=pending_;changed_=false;
            }
            auto plan=Plan(view,stop);
            if(plan==previous)continue;
            auto net=std::make_shared<ReliefCables>();
            net->floorRadius=basis.floorRadius;
            for(auto [tile,page,step]:plan){
                if(stop.stop_requested())return;
                DrawPage(*net,tiles_[tile],page,step,bins);
            }
            if(net->segments.size()>UINT32_MAX)throw std::runtime_error("Snake draw address space");
            detail_.store(net);
            previous=std::move(plan);
        }
    }catch(...){Lean::state.Reject(owner_);}
public:
    ReliefCables basis;
    uint64_t total{};
    explicit Archive(Lean::Entry& entry):owner_(entry){}
    ~Archive(){if(worker_.joinable()){worker_.request_stop();wake_.notify_all();worker_.join();}}
    const auto& Degrees()const{return tiles_;}
    void Add(Address origin,const uint8_t* data,uint32_t bytes,uint64_t expected){
        Require(bytes>=sizeof(Header));
        const auto header=Read<Header>(data);
        const int cols=(origin.w+Side-1)/Side,rows=(origin.h+Side-1)/Side;
        const auto prefix=sizeof(Header)+size_t(cols*rows)*sizeof(Page);
        Require(header.source==expected&&header.pages==unsigned(cols*rows)&&prefix<=bytes&&
                header.crc==DirectoryCRC(header,data+sizeof(Header)));
        Degree t{origin,data,bytes,cols,header.pages};
        size_t middle=prefix,start=t.Info(0).offset,detail=start;
        int low=0,high=0;
        t.sphere.first=uint32_t(basis.segments.size());
        for(uint32_t n=0;n<header.pages;++n){
            const auto p=t.Info(n);
            Require(p.middle==middle&&p.offset==detail&&p.count<=2*Side*Side&&
                    p.length>=size_t(p.count)*6&&p.length<=size_t(p.count)*24);
            middle+=4*std::popcount(p.mask);detail+=p.length;
            Require(middle<=start&&detail<=bytes&&bool(p.count)==bool(p.mask));
            if(!p.count)continue;
            auto a=t.Start(n);
            a.x+=p.xy%Side;a.y+=(p.xy/Side)%Side;
            Require(a.x<a.w&&a.y<a.h&&p.dir<8&&p.power&&p.power<=15&&p.low<=p.peak&&p.high>=p.peak);
            Append(basis,a,p.peak,p.peakEnd,p.dir,(p.xy&16384)!=0,p.power,Side);
            total+=p.count;
            low=std::min(low,int(p.low));high=std::max(high,int(p.high));
        }
        Require(detail==bytes&&middle==start);
        basis.floorRadius=std::min(basis.floorRadius,Planet::Radius+low);
        auto box=Bounds(origin,origin.w,origin.h,low,high,basis.floorRadius);
        box.first=t.sphere.first;box.count=uint32_t(basis.segments.size())-box.first;
        box.tangent=Planet::Radius+high;
        t.sphere=box;tiles_.push_back(t);
    }
    void Start(){
        for(auto& t:tiles_)if(t.sphere.count){
            auto& b=t.sphere;
            b.tangent=std::sqrt(b.tangent*b.tangent-basis.floorRadius*basis.floorRadius);
            basis.packets.push_back(b);
        }
        basis.snake=this;
        worker_=std::jthread([this](std::stop_token stop){Stream(stop);});
    }
    std::shared_ptr<const ReliefCables> Request(const View& view){
        {std::lock_guard guard(lock_);pending_=view;changed_=true;}
        wake_.notify_one();
        return detail_.load();
    }
};
}

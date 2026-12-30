#pragma once
#include "EarthWorld50.h"
#include "EarthGeo.h"
#include <chrono>
#include <map>
#include <mutex>
#include <thread>
#include <iomanip>
#include <array>
#include <memory>
namespace OASIS {
// One atlas. The reader validates immutable P4 degrees off the render thread.
// Frame ownership alone changes the set visible to terrain and contact jobs.
class LeanWorld {
    using Path=std::filesystem::path;
    using Degree=EarthWorld50::Degree;
    Path dir_;
    EarthWorld50 map_;
    std::atomic<double> maximum_{};
    std::vector<std::unique_ptr<Degree>> storage_;
    std::mutex lock_;
    std::vector<Degree*> staged_;
    std::atomic<uint64_t> focus_{};
    std::vector<unsigned char> seen_=std::vector<unsigned char>(180*360);
    std::jthread reader_;
    uint64_t cursor_{},lastFocus_{UINT64_MAX};
    void WriteFocus(){
        const auto value=focus_.load();
        if(value==lastFocus_)return;
        std::error_code ec;
        const auto path=dir_/"focus",temp=dir_/"focus.new";
        if(!value)std::filesystem::remove(path,ec);
        else{
            std::ofstream out(temp,std::ios::binary);
            out<<std::setprecision(12)<<double(value>>32)/1.e6-90.<<' '<<double(uint32_t(value))/1.e6-180.;
            out.close();
            if(!out)return;
            std::filesystem::rename(temp,path,ec);
        }
        if(!ec)lastFocus_=value;
    }
    void Read(std::stop_token stop){
        std::ifstream in(dir_/"index",std::ios::binary);
        if(!in||!in.seekg(std::streamoff(cursor_)))return;
        struct Notice{uint16_t key,level;uint32_t crc;} n{};
        static_assert(sizeof(n)==8);
        std::map<unsigned,Notice> pending;
        while(in.read(reinterpret_cast<char*>(&n),sizeof(n))){
            cursor_+=sizeof(n);
            if(n.key>=seen_.size()||!EarthWorld50::PrismRank(n.level)){++Lean::state.errors;continue;}
            if(EarthWorld50::PrismRank(n.level)>seen_[n.key])pending[n.key]=n;
        }
        for(const auto& [id,notice]:pending){
            if(stop.stop_requested())return;
            WriteFocus();
            auto name=std::to_string(id)+"-"+std::to_string(notice.level)+".p4";
            try{
                auto d=std::make_unique<Degree>();
                d->Open(dir_/name,id,notice.level,notice.crc);
                seen_[id]=static_cast<unsigned char>(EarthWorld50::PrismRank(notice.level));
                int16_t peak{};
                std::memcpy(&peak,d->file.bytes+20,2);
                maximum_=std::max(maximum_.load(),double(peak));
                storage_.push_back(std::move(d));
                std::lock_guard guard(lock_);
                staged_.push_back(storage_.back().get());
                Lean::state.incoming=true;
            }catch(...){
                // A final record may already have superseded this preview.
                if(notice.level==3||std::filesystem::exists(dir_/name))++Lean::state.errors;
            }
        }
    }
    using Coverage=std::array<unsigned char,180*360>;
    std::atomic<std::shared_ptr<const Coverage>> coverage_{};
    std::atomic<bool> building_{},seenComplete_{};
    void CheckBuild(){
        if(!coverage_.load()){
            std::ifstream file(dir_/"coverage",std::ios::binary);
            if(file){
                auto data=std::make_shared<Coverage>();
                if(file.read(reinterpret_cast<char*>(data->data()),data->size()))coverage_.store(data);
            }
        }
        building_=!std::filesystem::exists(dir_/"paused")&&!std::filesystem::exists(dir_/"error.log")&&
            std::filesystem::exists(dir_.parent_path().parent_path().parent_path()/"prism.pending");
    }
    void Run(std::stop_token stop){
        while(!stop.stop_requested()){
            try{WriteFocus();CheckBuild();Read(stop);seenComplete_=true;}catch(...){++Lean::state.errors;}
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
    }
    // The supporting triangles of a contact chart and any deformed pages
    // stay on their original height field. Blend through the next native ring.
    struct Hold {WorldPoint center;uint64_t epoch;};
    struct Supports {
        double radius{},ring{};
        std::map<GpuTileKey,std::vector<Hold>> bins;
    };
    std::atomic<std::shared_ptr<const Supports>> supports_{};
    inline static std::atomic<uint64_t> serial_{};
    std::atomic<uint64_t> generation_{++serial_};
    const Supports* ActiveSupports()const{
        // No shared-pointer contention between sample workers. A thread owns
        // its immutable view until it first samples a different generation.
        struct Cache {uint64_t generation{};std::shared_ptr<const Supports> value;};
        thread_local Cache state;
        auto generation=generation_.load();
        if(generation!=state.generation)state={generation,supports_.load()};
        return state.value.get();
    }
    std::atomic<uint64_t> epoch_{};
public:
    explicit LeanWorld(const Path& assets){
        auto& state=Lean::state;
        state.Reset();state.enabled=false;state.incoming=false;state.landing=false;
        std::ifstream in(assets/"world50.directory",std::ios::binary);
        std::string path;
        if(!std::getline(in,path)||path.empty())throw std::runtime_error("Prisme: world50.directory");
        dir_=Path(std::u8string(path.begin(),path.end()));
        if(!std::filesystem::is_directory(dir_))throw std::runtime_error("Prisme: missing build directory");
        map_.Live();
        reader_=std::jthread([this](std::stop_token stop){Run(stop);});
    }
    ~LeanWorld(){
        reader_.request_stop();if(reader_.joinable())reader_.join();
        std::error_code ec;std::filesystem::remove(dir_/"focus",ec);
        Lean::state.incoming=false;
    }
    bool AwaitPreview(double latitude,double longitude)const{
        int lat=std::clamp(int(std::floor(latitude)),-90,89);
        int lon=(int(std::floor(longitude))+540)%360-180;
        if(map_.Get(lat,lon)||Lean::state.errors)return false;
        auto mask=coverage_.load();
        if(!mask)return building_.load();
        if(!(*mask)[(lat+90)*360+lon+180])return false;
        return building_.load()||Lean::state.incoming.load()||seenComplete_.load()==false;
    }
    void Focus(WorldPoint relative){
        if(relative.Length()==0.){focus_=0;return;}
        const auto c=EarthGeo::Geographic(relative);
        focus_=(uint64_t(std::llround((c.lat+90.)*1.e6))<<32)|uint32_t(std::llround((c.lon+180.)*1.e6));
    }
    bool Commit(WorldPoint eye,double reach,const std::vector<WorldPoint>& anchors,double radius,double ring){
        std::vector<Degree*> next;
        {
            std::lock_guard guard(lock_);
            next.swap(staged_);
            Lean::state.incoming=false;
        }
        if(next.empty())return false;
        const auto before=epoch_.load();
        bool visible=false;
        std::vector<WorldPoint> centers;
        for(auto d:next){
            const auto& t=d->tile;
            centers.push_back(EarthGeo::Direction(t.south+.5,t.west+.5)*Planet::Radius);
        }
        // One degree bounds the centre-to-corner arc plus edge interpolation.
        const double extent=EarthGeo::Rad*Planet::Radius;
        std::shared_ptr<Supports> holds;
        for(const auto& center:centers)visible|=(center-eye).Length()<=reach+extent;
        for(auto point:anchors){
            if(std::none_of(centers.begin(),centers.end(),[&](WorldPoint c){
                return (c-point).Length()<=extent+radius+ring;
            }))continue;
            if(!holds){
                auto old=supports_.load();
                holds=old?std::make_shared<Supports>(*old):std::make_shared<Supports>();
                holds->radius=radius;holds->ring=ring;
            }
            const double bin=radius+ring;
            const auto k=GpuTileKey::At(point,bin);
            for(int x=-1;x<=1;++x)for(int y=-1;y<=1;++y)for(int z=-1;z<=1;++z)
                holds->bins[{k.x+x,k.z+z,0,k.y+y}].push_back({point,before});
        }
        if(holds){supports_.store(holds);generation_=++serial_;}
        for(auto d:next)map_.Publish(*d,before+1);
        epoch_=before+1;
        return visible;
    }
    template<class Sample>
    auto At(EarthGeo::Coord c,Sample sample)const{
        auto latest=epoch_.load();
        auto holds=ActiveSupports();
        if(!holds)return sample(latest);
        const auto p=EarthGeo::Direction(c.lat,c.lon)*Planet::Radius;
        const auto it=holds->bins.find(GpuTileKey::At(p,holds->radius+holds->ring));
        if(it==holds->bins.end())return sample(latest);
        // Work backwards: every new epoch contributes only outside its supports.
        auto result=sample(latest);
        const auto& entries=it->second;
        double remaining=1.;
        for(size_t n=entries.size();n&&remaining>0.;){
            const auto epoch=entries[n-1].epoch;
            double distance=holds->radius+holds->ring;
            do{distance=std::min(distance,(entries[--n].center-p).Length());}
            while(n&&entries[n-1].epoch==epoch);
            const double u=std::clamp((distance-holds->radius)/holds->ring,0.,1.);
            if(u>=1.)continue;
            auto previous=sample(epoch);
            const double fraction=1.-u*u*(3.-2.*u);
            if(fraction==1.&&remaining==1.)result=previous;
            else{
                auto newer=sample(epoch+1);
                result.height+=float(remaining*fraction)*(previous.height-newer.height);
                result.proceduralWeight+=float(remaining*fraction)*(previous.proceduralWeight-newer.proceduralWeight);
            }
            remaining*=fraction;
        }
        return result;
    }
    const EarthWorld50& Current(const EarthWorld50&)const{return map_;}
    double Maximum()const{return maximum_.load();}
};
}

#include "../src/core/building/UrbanThumbnail.h"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <set>
using namespace OASIS::Buildings;
int main(){
    using namespace Urban;
    static_assert(Count==96);
    std::set<std::string_view> names,groups;
    std::set<Thumbnail> previews;
    const auto save=std::filesystem::temp_directory_path()/"oasis-urban-test.json";
    size_t parts=0;
    for(uint32_t i=1;i<=Count;++i){
        const auto& r=Get(i);assert(names.insert(r.name).second);groups.insert(r.category);
        assert(std::string_view(r.name).size()<=16);
        const auto d=Define(i,0x10000u+i);
        Plan plan=Generate(d);assert(plan.levels.size()==size_t(d.floors+1));
        const auto model=Build(d,plan);
        std::set<uint64_t> ids;
        float xmax=0,zmax=0,ymax=0;
        for(const auto& sector:model){
            if(sector.level<0){assert(sector.parts.empty());continue;}
            assert(!sector.parts.empty()&&!sector.contactNodes.empty());
            for(const auto& p:sector.parts){
                assert(ids.insert(p.id).second&&p.id>>32==d.id);
                assert(DamageLevel({p.id,p.bounds,p.bounds})==sector.level);
                const auto [a,b]=p.bounds;
                assert(a.x>=-.001f&&a.z>=-.001f&&a.x<b.x&&a.y<b.y&&a.z<b.z);
                assert(b.x<=d.width+.001f&&b.z<=d.depth+.001f&&b.y<=d.height+.002f);
                xmax=std::max(xmax,b.x);zmax=std::max(zmax,b.z);ymax=std::max(ymax,b.y);
            }
        }
        assert(std::abs(xmax-r.width)<.001f&&std::abs(zmax-r.depth)<.001f&&std::abs(ymax-d.height)<.002f);
        auto thumbnail=MakeThumbnail(i);assert(std::any_of(thumbnail.begin(),thumbnail.end(),[](auto p){return p!=0;}));
        previews.insert(thumbnail);
        // Each native plan, including an actual damage record, survives a
        // round-trip without invoking the old office room validation.
        const auto bound=model[1].parts[0].bounds;
        plan.damage.push_back({model[1].parts[0].id,bound,bound});++plan.revision;
        assert(Save(save,d,plan));
        const auto loaded=Load(save,d);
        assert(loaded.revision==plan.revision&&loaded.damage.size()==1&&loaded.damage[0].part==plan.damage[0].part);
        const auto damaged=Build(d,loaded);
        assert(damaged[1].parts.size()<model[1].parts.size());
        parts+=ids.size();
    }
    std::filesystem::remove(CurrentSave(save));
    assert(groups.size()==6&&previews.size()==Count);
    std::cout<<Count<<" recipes; "<<parts<<" structural components; "<<previews.size()<<" distinct actual thumbnails; damage/save round-trips OK\n";
}

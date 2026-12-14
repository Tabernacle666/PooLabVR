#include "../src/core/building/BuildingPlan.h"
#include <cassert>
#include <chrono>
using namespace OASIS::Buildings;
namespace fs=std::filesystem;
int main(){
    const auto root=fs::temp_directory_path()/("oasis-plan-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!fs::create_directory(root))return 1;
    assert(CurrentSave({}).empty());
    for(auto letter:{"pilot","a","s-west","i","s-east"}){
        const auto name=std::string(letter)+".json";
        const auto d=ReadDefinition(fs::path("assets/buildings/oasis")/name);
        const auto path=root/"moteur"/"buildings"/(name=="pilot.json"?"building.json":name);
        auto plan=Load(path,d);
        plan.damage.push_back({(uint64_t(d.id)<<32)|1,{{0,0,0},{3,3,1}},{{1,1,0},{2,2,1}}});
        ++plan.revision;
        if(!Save(path,d,plan))return 2;
        assert(!fs::exists(path)&&fs::exists(CurrentSave(path)));
        auto restored=Load(path,d);
        assert(restored.revision==plan.revision&&restored.damage.size()==1);
        assert(restored.damage.front().opening==plan.damage.front().opening);
        assert(restored.damage.front().part==plan.damage.front().part);
        assert(Load({},d).damage.empty());
        restored.damage.clear();
        if(!Save(path,d,restored))return 3;
        assert(Load(path,d).damage.empty());
    }
    fs::remove_all(root);
}

#pragma once
#include "PlantAddress.h"
#include <memory>
namespace OASIS::Forest {
using FireMap=std::vector<std::array<float,4>>;
struct TreeFire {
    struct State {
        PlantAddress address{};
        float front{},extent{},heat{},clock{},scale=1.f;
        uint32_t offset{};
        bool started{};
    };
    std::array<State,2> trees{};
    std::shared_ptr<const FireMap> map;
};
}

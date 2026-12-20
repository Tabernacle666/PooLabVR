#pragma once
#include "Bank.h"
#include <filesystem>
#include <string>
#include <variant>
#include <vector>

namespace fairlady {
struct Parameter {
    std::string key;
    std::wstring label;
    std::variant<float*,int*,unsigned*,bool*> target;
    float low,high;
    float Value() const;
    float Position() const;
    bool Assign(float v);
    void Move(float fraction);
};
struct Module {
    std::wstring name;
    std::vector<Parameter> knobs;
};
struct Patch {
    VehiclePreset id{};
    PowertrainConfig drive{};
    AudioParameters sound{};
    Native native{};
    static Patch Factory(VehiclePreset id);
    // Descriptors are views over this instance. Never cache across copies.
    std::vector<Module> Modules(bool includeInactive=false);
    void Resize(int n);
    void SwapSlot(int slot);
    int Cylinder(int slot) const;
    bool Save(const std::filesystem::path& path);
    static bool Load(const std::filesystem::path& path,Patch& dest);
    std::vector<std::pair<int,std::wstring>> Sources() const;
    Patch Solo(int source) const;
    void Start(PowertrainSimulation& sim) const;
    void Apply(PowertrainSimulation& sim) const;
};
}

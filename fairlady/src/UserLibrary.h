#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "ProceduralAudioDSP.h"
#include "PowertrainSimulation.h"

namespace fairlady {

enum class ReferenceComponent : std::uint32_t {
    EngineSource = 1,
    Intake,
    Exhaust,
    Turbo,
    Converter,
    Transmission,
    Mixer
};

struct GaugeCalibration {
    float minimum = 0.0f;
    float maximum = 8000.0f;
    float startDegrees = 190.0f;
    float endDegrees = -10.0f;
    float pivotX = 0.5f;
    float pivotY = 0.5f;
    float radius = 0.42f;
};

struct VehicleAssetPack {
    std::wstring id;
    std::wstring displayName;
    std::wstring basePreset;
    std::wstring quality;
    std::filesystem::path folder;
    std::filesystem::path heroPath;
    std::filesystem::path dashboardPath;
    std::filesystem::path rpmGaugePath;
    std::filesystem::path speedGaugePath;
    std::filesystem::path enginePath;
    GaugeCalibration rpmGauge{};
    GaugeCalibration speedGauge{0.0f, 320.0f, 190.0f, -10.0f, 0.5f, 0.5f, 0.42f};
};

class UserLibrary final {
public:
    bool Initialize(const std::filesystem::path& overrideRoot = {});
    [[nodiscard]] const std::filesystem::path& Root() const { return root_; }
    [[nodiscard]] std::filesystem::path ReferencesRoot() const;
    [[nodiscard]] std::filesystem::path VehiclesRoot() const;

    bool SaveWorkshop(const std::wstring& id,int slot,const AudioParameters& p,const PowertrainConfig& c) const;
    bool LoadWorkshop(const std::wstring& id,int slot,AudioParameters& p,PowertrainConfig& c) const;
    bool ApplyDefaults(const std::wstring& vehicleId, AudioParameters& parameters) const;
    bool SaveComponent(const std::wstring& vehicleId, ReferenceComponent component,
                       const AudioParameters& parameters) const;
    bool RemoveComponent(const std::wstring& vehicleId, ReferenceComponent component) const;
    [[nodiscard]] bool HasComponent(const std::wstring& vehicleId, ReferenceComponent component) const;

    [[nodiscard]] std::vector<VehicleAssetPack> ScanVehicleAssetPacks() const;
    bool ImportVehicleAssets(const std::vector<std::filesystem::path>& files,
                             const std::wstring& basePreset,
                             VehicleAssetPack& createdPack) const;
    bool SaveVehicleManifest(const VehicleAssetPack& pack) const;
    bool LoadVehicleManifest(const std::filesystem::path& folder, VehicleAssetPack& pack) const;

    bool SaveLastVisualPack(const std::wstring& id) const;
    [[nodiscard]] std::wstring LoadLastVisualPack() const;

    static const wchar_t* ComponentFileName(ReferenceComponent component);
    static const wchar_t* ComponentDisplayName(ReferenceComponent component);

private:
    std::filesystem::path ComponentPath(const std::wstring& vehicleId,
                                        ReferenceComponent component) const;

    std::filesystem::path root_;
};

} // namespace fairlady

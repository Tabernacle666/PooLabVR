#include "UserLibrary.h"
#include "Workshop.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cwctype>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>

namespace fairlady {
namespace {
constexpr std::uint32_t kReferenceMagic = 0x46524C42u; // FRLB
constexpr std::uint32_t kReferenceVersion = 1;

struct ReferenceHeader {
    std::uint32_t magic = kReferenceMagic;
    std::uint32_t version = kReferenceVersion;
    std::uint32_t component = 0;
    std::uint32_t payloadBytes = 0;
};



struct LegacyTurboWaveConfigV090 {
    int compressorBladeCount = 10;
    int turbineBladeCount = 12;
    float compressorInletDiameterM = 0.060f;
    float ductModalFrequencyHz = 2850.0f;
    float ductDampingRatio = 0.46f;
    float ductRadiationEfficiency = 0.030f;
    float bladeFlowModulationDepth = 0.16f;
    float housingModalFrequencyHz = 4200.0f;
    float housingDampingRatio = 0.16f;
    float housingRadiationEfficiency = 0.0f;
    float imbalanceMassKg = 0.0f;
    float eccentricityM = 0.0f;
    float thermalClearanceStartK = 430.0f;
    float thermalEccentricityPerK = 0.0f;
};

struct LegacyTurboWaveConfigV080 {
    int compressorBladeCount = 10;
    int turbineBladeCount = 12;
    float housingModalFrequencyHz = 4200.0f;
    float housingDampingRatio = 0.16f;
    float housingRadiationEfficiency = 0.0f;
    float imbalanceMassKg = 0.0f;
    float eccentricityM = 0.0f;
    float thermalClearanceStartK = 430.0f;
    float thermalEccentricityPerK = 0.0f;
};

struct LegacyMixerReference {
    float outputReferenceAmplitude = 0.020f;
    float masterTrimDb = 0.0f;
    std::array<float, kAudioBusCount> busTrimDb{};
    std::array<bool, kAudioBusCount> busEnabled{};
};

struct MixerReference {
    float outputReferenceAmplitude = 0.020f;
    float masterTrimDb = 0.0f;
    std::array<float, kAudioBusCount> busTrimDb{};
    std::array<bool, kAudioBusCount> busEnabled{};
    std::array<MixerChannelConfig, kAudioBusCount> busMixer{};
    MixerChannelConfig masterMixer{};
};

template <typename T>
bool WritePayload(const std::filesystem::path& path, ReferenceComponent component, const T& payload) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if(ec)return false;
    auto temp=path;
    temp += L".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    ReferenceHeader header{};
    header.component = static_cast<std::uint32_t>(component);
    header.payloadBytes = static_cast<std::uint32_t>(sizeof(T));
    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    out.write(reinterpret_cast<const char*>(&payload), sizeof(T));
    out.close();
    if(!out)return false;
    // Keep the previous working component, even if a write is interrupted.
    if(std::filesystem::exists(path,ec)){
        auto backup=path;
        backup+=L".bak";
        std::filesystem::copy_file(path,backup,std::filesystem::copy_options::overwrite_existing,ec);
        if(ec)return false;
    }
    std::filesystem::rename(temp,path,ec);
    return !ec;
}

template <typename T>
bool ReadPayload(const std::filesystem::path& path, ReferenceComponent component, T& payload) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    ReferenceHeader header{};
    in.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!in || header.magic != kReferenceMagic || header.version != kReferenceVersion ||
        header.component != static_cast<std::uint32_t>(component) ||
        header.payloadBytes != sizeof(T)) return false;
    in.read(reinterpret_cast<char*>(&payload), sizeof(T));
    return static_cast<bool>(in);
}

std::wstring Lower(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(), [](wchar_t c) {
        return static_cast<wchar_t>(std::towlower(c));
    });
    return value;
}

std::wstring Trim(const std::wstring& value) {
    const auto begin = value.find_first_not_of(L" \t\r\n");
    if (begin == std::wstring::npos) return {};
    const auto end = value.find_last_not_of(L" \t\r\n");
    return value.substr(begin, end - begin + 1);
}

std::wstring TimeId() {
    const auto now = std::chrono::system_clock::now();
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    return L"Imported_" + std::to_wstring(seconds);
}

float ParseFloat(const std::unordered_map<std::wstring, std::wstring>& values,
                 const wchar_t* key, float fallback) {
    const auto it = values.find(key);
    if (it == values.end()) return fallback;
    try { return std::stof(it->second); } catch (...) { return fallback; }
}

std::filesystem::path ValuePath(const std::filesystem::path& folder,
                                const std::unordered_map<std::wstring, std::wstring>& values,
                                const wchar_t* key) {
    const auto it = values.find(key);
    if (it == values.end() || it->second.empty()) return {};
    return folder / it->second;
}

void WriteGauge(std::wofstream& out, const wchar_t* prefix, const GaugeCalibration& gauge) {
    out << prefix << L"_min=" << gauge.minimum << L"\n";
    out << prefix << L"_max=" << gauge.maximum << L"\n";
    out << prefix << L"_start_deg=" << gauge.startDegrees << L"\n";
    out << prefix << L"_end_deg=" << gauge.endDegrees << L"\n";
    out << prefix << L"_pivot_x=" << gauge.pivotX << L"\n";
    out << prefix << L"_pivot_y=" << gauge.pivotY << L"\n";
    out << prefix << L"_radius=" << gauge.radius << L"\n";
}

GaugeCalibration ReadGauge(const std::unordered_map<std::wstring, std::wstring>& values,
                           const wchar_t* prefix, GaugeCalibration gauge) {
    const std::wstring p(prefix);
    gauge.minimum = ParseFloat(values, (p + L"_min").c_str(), gauge.minimum);
    gauge.maximum = ParseFloat(values, (p + L"_max").c_str(), gauge.maximum);
    gauge.startDegrees = ParseFloat(values, (p + L"_start_deg").c_str(), gauge.startDegrees);
    gauge.endDegrees = ParseFloat(values, (p + L"_end_deg").c_str(), gauge.endDegrees);
    gauge.pivotX = ParseFloat(values, (p + L"_pivot_x").c_str(), gauge.pivotX);
    gauge.pivotY = ParseFloat(values, (p + L"_pivot_y").c_str(), gauge.pivotY);
    gauge.radius = ParseFloat(values, (p + L"_radius").c_str(), gauge.radius);
    return gauge;
}

} // namespace

bool UserLibrary::Initialize(const std::filesystem::path& overrideRoot) {
    if (!overrideRoot.empty()) {
        root_ = overrideRoot;
    } else {
#ifdef _WIN32
        wchar_t* localAppData = nullptr;
        std::size_t length = 0;
        if (_wdupenv_s(&localAppData, &length, L"LOCALAPPDATA") != 0 || !localAppData) return false;
        root_ = std::filesystem::path(localAppData) / L"FairladyLab";
        std::free(localAppData);
#else
        if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg) {
            root_ = std::filesystem::path(xdg) / "FairladyLab";
        } else if (const char* home = std::getenv("HOME"); home && *home) {
            root_ = std::filesystem::path(home) / ".local" / "share" / "FairladyLab";
        } else {
            std::error_code tempError;
            root_ = std::filesystem::temp_directory_path(tempError) / "FairladyLab";
            if (tempError) return false;
        }
#endif
    }
    std::error_code ec;
    std::filesystem::create_directories(ReferencesRoot(), ec);
    if (ec) return false;
    std::filesystem::create_directories(VehiclesRoot(), ec);
    if (ec) return false;
    std::filesystem::create_directories(root_ / L"Settings", ec);
    return !ec;
}

std::filesystem::path UserLibrary::ReferencesRoot() const { return root_ / L"Library" / L"References"; }
std::filesystem::path UserLibrary::VehiclesRoot() const { return root_ / L"Vehicles"; }

std::filesystem::path UserLibrary::ComponentPath(const std::wstring& vehicleId,
                                                 ReferenceComponent component) const {
    return ReferencesRoot() / vehicleId / ComponentFileName(component);
}

namespace {
// Independent versioned snapshot, including cylinder count and the dyno.
// Do not extend the payload of historical single-component references.
constexpr auto workshopId=static_cast<ReferenceComponent>(0x44455631u);
struct Snapshot {
    AudioParameters audio;
    PowertrainConfig config;
};
std::filesystem::path SlotName(int slot){
    return L"Devil-v1-"+std::to_wstring(slot)+L".bin";
}
}
bool UserLibrary::SaveWorkshop(const std::wstring& id,int slot,const AudioParameters& p,const PowertrainConfig& c) const{
    if(slot<0||slot>2||!p.cylinders)return false;
    Snapshot snapshot{p,c};
    snapshot.audio.monitorSolo=false;
    snapshot.audio.muted=false;
    return WritePayload(ReferencesRoot()/id/SlotName(slot),workshopId,snapshot);
}
bool UserLibrary::LoadWorkshop(const std::wstring& id,int slot,AudioParameters& p,PowertrainConfig& c) const{
    Snapshot snapshot{};
    if(slot<0||slot>2||!ReadPayload(ReferencesRoot()/id/SlotName(slot),workshopId,snapshot))return false;
    auto& a=snapshot.audio;
    if(a.cylinders<1||a.cylinders>12||snapshot.config.gearCount!=c.gearCount)return false;
    for(auto k:Workshop(a,snapshot.config))
        if(!std::isfinite(*k.value)||*k.value<k.low||*k.value>k.high)return false;
    for(int i=0;i<12;i++){
        if(!(std::abs(a.engine.ignitionPhaseTrimDegrees[i])<=90)||
            !(a.pipes.trim[i]>=-.25f && a.pipes.trim[i]<=.35f))return false;
    }
    SyncEngine(a,snapshot.config);
    p=a;c=snapshot.config;
    return true;
}

bool UserLibrary::ApplyDefaults(const std::wstring& vehicleId, AudioParameters& p) const {
    bool applied = false;
    EngineWaveConfig engine{};
    if (ReadPayload(ComponentPath(vehicleId, ReferenceComponent::EngineSource), ReferenceComponent::EngineSource, engine)) {
        p.engine = engine; applied = true;
    }
    IntakeWaveConfig intake{};
    if (ReadPayload(ComponentPath(vehicleId, ReferenceComponent::Intake), ReferenceComponent::Intake, intake)) {
        p.intake = intake; applied = true;
    }
    ExhaustWaveConfig exhaust{};
    if (ReadPayload(ComponentPath(vehicleId, ReferenceComponent::Exhaust), ReferenceComponent::Exhaust, exhaust)) {
        p.exhaust = exhaust; applied = true;
    }
    TurboWaveConfig turbo{};
    const auto turboPath = ComponentPath(vehicleId, ReferenceComponent::Turbo);
    if (ReadPayload(turboPath, ReferenceComponent::Turbo, turbo)) {
        p.turbo = turbo; applied = true;
    } else {
        LegacyTurboWaveConfigV090 legacy090{};
        if (ReadPayload(turboPath, ReferenceComponent::Turbo, legacy090)) {
            p.turbo.compressorBladeCount = legacy090.compressorBladeCount;
            p.turbo.turbineBladeCount = legacy090.turbineBladeCount;
            p.turbo.compressorInletDiameterM = legacy090.compressorInletDiameterM;
            p.turbo.ductModalFrequencyHz = legacy090.ductModalFrequencyHz;
            p.turbo.ductDampingRatio = legacy090.ductDampingRatio;
            p.turbo.ductRadiationEfficiency = legacy090.ductRadiationEfficiency;
            p.turbo.bladeFlowModulationDepth = legacy090.bladeFlowModulationDepth;
            p.turbo.housingModalFrequencyHz = legacy090.housingModalFrequencyHz;
            p.turbo.housingDampingRatio = legacy090.housingDampingRatio;
            p.turbo.housingRadiationEfficiency = legacy090.housingRadiationEfficiency;
            p.turbo.imbalanceMassKg = legacy090.imbalanceMassKg;
            p.turbo.eccentricityM = legacy090.eccentricityM;
            p.turbo.thermalClearanceStartK = legacy090.thermalClearanceStartK;
            p.turbo.thermalEccentricityPerK = legacy090.thermalEccentricityPerK;
            applied = true;
        } else {
            LegacyTurboWaveConfigV080 legacy080{};
            if (ReadPayload(turboPath, ReferenceComponent::Turbo, legacy080)) {
                p.turbo.compressorBladeCount = legacy080.compressorBladeCount;
                p.turbo.turbineBladeCount = legacy080.turbineBladeCount;
                p.turbo.housingModalFrequencyHz = legacy080.housingModalFrequencyHz;
                p.turbo.housingDampingRatio = legacy080.housingDampingRatio;
                p.turbo.housingRadiationEfficiency = legacy080.housingRadiationEfficiency;
                p.turbo.imbalanceMassKg = legacy080.imbalanceMassKg;
                p.turbo.eccentricityM = legacy080.eccentricityM;
                p.turbo.thermalClearanceStartK = legacy080.thermalClearanceStartK;
                p.turbo.thermalEccentricityPerK = legacy080.thermalEccentricityPerK;
                applied = true;
            }
        }
    }
    ConverterWaveConfig converter{};
    if (ReadPayload(ComponentPath(vehicleId, ReferenceComponent::Converter), ReferenceComponent::Converter, converter)) {
        p.converter = converter; applied = true;
    }
    TransmissionWaveConfig transmission{};
    if (ReadPayload(ComponentPath(vehicleId, ReferenceComponent::Transmission), ReferenceComponent::Transmission, transmission)) {
        p.transmission = transmission; applied = true;
    }
    const auto mixerPath = ComponentPath(vehicleId, ReferenceComponent::Mixer);
    MixerReference mixer{};
    if (ReadPayload(mixerPath, ReferenceComponent::Mixer, mixer)) {
        p.outputReferenceAmplitude = mixer.outputReferenceAmplitude;
        p.masterTrimDb = mixer.masterTrimDb;
        p.busTrimDb = mixer.busTrimDb;
        p.busEnabled = mixer.busEnabled;
        p.busMixer = mixer.busMixer;
        p.masterMixer = mixer.masterMixer;
        applied = true;
    } else {
        LegacyMixerReference legacyMixer{};
        if (ReadPayload(mixerPath, ReferenceComponent::Mixer, legacyMixer)) {
            p.outputReferenceAmplitude = legacyMixer.outputReferenceAmplitude;
            p.masterTrimDb = legacyMixer.masterTrimDb;
            p.busTrimDb = legacyMixer.busTrimDb;
            p.busEnabled = legacyMixer.busEnabled;
            applied = true;
        }
    }
    return applied;
}

bool UserLibrary::SaveComponent(const std::wstring& vehicleId, ReferenceComponent component,
                                const AudioParameters& p) const {
    const auto path = ComponentPath(vehicleId, component);
    switch (component) {
        case ReferenceComponent::EngineSource: return WritePayload(path, component, p.engine);
        case ReferenceComponent::Intake: return WritePayload(path, component, p.intake);
        case ReferenceComponent::Exhaust: return WritePayload(path, component, p.exhaust);
        case ReferenceComponent::Turbo: return WritePayload(path, component, p.turbo);
        case ReferenceComponent::Converter: return WritePayload(path, component, p.converter);
        case ReferenceComponent::Transmission: return WritePayload(path, component, p.transmission);
        case ReferenceComponent::Mixer: {
            MixerReference mixer{};
            mixer.outputReferenceAmplitude = p.outputReferenceAmplitude;
            mixer.masterTrimDb = p.masterTrimDb;
            mixer.busTrimDb = p.busTrimDb;
            mixer.busEnabled = p.busEnabled;
            mixer.busMixer = p.busMixer;
            mixer.masterMixer = p.masterMixer;
            return WritePayload(path, component, mixer);
        }
    }
    return false;
}

bool UserLibrary::RemoveComponent(const std::wstring& vehicleId, ReferenceComponent component) const {
    std::error_code ec;
    return std::filesystem::remove(ComponentPath(vehicleId, component), ec) && !ec;
}

bool UserLibrary::HasComponent(const std::wstring& vehicleId, ReferenceComponent component) const {
    std::error_code ec;
    return std::filesystem::exists(ComponentPath(vehicleId, component), ec) && !ec;
}

const wchar_t* UserLibrary::ComponentFileName(ReferenceComponent component) {
    switch (component) {
        case ReferenceComponent::EngineSource: return L"engine_source.flref";
        case ReferenceComponent::Intake: return L"intake.flref";
        case ReferenceComponent::Exhaust: return L"exhaust_muffler.flref";
        case ReferenceComponent::Turbo: return L"turbo.flref";
        case ReferenceComponent::Converter: return L"converter.flref";
        case ReferenceComponent::Transmission: return L"transmission.flref";
        case ReferenceComponent::Mixer: return L"mixer.flref";
    }
    return L"unknown.flref";
}

const wchar_t* UserLibrary::ComponentDisplayName(ReferenceComponent component) {
    switch (component) {
        case ReferenceComponent::EngineSource: return L"ENGINE SOURCE";
        case ReferenceComponent::Intake: return L"INTAKE PATH";
        case ReferenceComponent::Exhaust: return L"EXHAUST / MUFFLER";
        case ReferenceComponent::Turbo: return L"TURBO HOUSING";
        case ReferenceComponent::Converter: return L"TORQUE CONVERTER";
        case ReferenceComponent::Transmission: return L"TRANSMISSION";
        case ReferenceComponent::Mixer: return L"FINAL MIX";
    }
    return L"COMPONENT";
}

std::vector<VehicleAssetPack> UserLibrary::ScanVehicleAssetPacks() const {
    std::vector<VehicleAssetPack> packs;
    std::error_code ec;
    if (!std::filesystem::exists(VehiclesRoot(), ec)) return packs;
    for (const auto& entry : std::filesystem::directory_iterator(VehiclesRoot(), ec)) {
        if (!entry.is_directory()) continue;
        VehicleAssetPack pack{};
        if (LoadVehicleManifest(entry.path(), pack)) packs.push_back(std::move(pack));
    }
    std::sort(packs.begin(), packs.end(), [](const VehicleAssetPack& a, const VehicleAssetPack& b) {
        return a.displayName < b.displayName;
    });
    return packs;
}

bool UserLibrary::ImportVehicleAssets(const std::vector<std::filesystem::path>& files,
                                      const std::wstring& basePreset,
                                      VehicleAssetPack& pack) const {
    if (files.empty()) return false;
    pack = {};
    pack.id = TimeId();
    pack.displayName = L"Imported Vehicle " + pack.id.substr(pack.id.find(L'_') + 1);
    pack.basePreset = basePreset;
    pack.quality = L"USER ASSET";
    pack.folder = VehiclesRoot() / pack.id;
    pack.rpmGauge.maximum = basePreset.find(L"K10") != std::wstring::npos ? 5000.0f : 8000.0f;
    pack.speedGauge.maximum = basePreset.find(L"K10") != std::wstring::npos ? 160.0f : 320.0f;

    std::error_code ec;
    std::filesystem::create_directories(pack.folder, ec);
    if (ec) return false;

    int extra = 0;
    bool heroAssigned = false;
    for (const auto& file : files) {
        if (!std::filesystem::exists(file, ec) || ec) continue;
        const std::wstring lower = Lower(file.filename().wstring());
        std::wstring target;
        if (lower.find(L"tach") != std::wstring::npos || lower.find(L"rpm") != std::wstring::npos) target = L"gauge_rpm";
        else if (lower.find(L"speed") != std::wstring::npos || lower.find(L"cluster") != std::wstring::npos) target = L"gauge_speed";
        else if (lower.find(L"dashboard") != std::wstring::npos || lower.find(L"dash") != std::wstring::npos) target = L"dashboard";
        else if (lower.find(L"engine") != std::wstring::npos || lower.find(L"motor") != std::wstring::npos) target = L"engine";
        else if (!heroAssigned || lower.find(L"vehicle") != std::wstring::npos || lower.find(L"rear") != std::wstring::npos || lower.find(L"hero") != std::wstring::npos) {
            target = L"hero"; heroAssigned = true;
        } else target = L"extra_" + std::to_wstring(++extra);
        const std::wstring extension = file.extension().wstring().empty() ? L".png" : file.extension().wstring();
        const auto destination = pack.folder / (target + extension);
        std::filesystem::copy_file(file, destination, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) { ec.clear(); continue; }
        if (target == L"hero") pack.heroPath = destination;
        else if (target == L"dashboard") pack.dashboardPath = destination;
        else if (target == L"gauge_rpm") pack.rpmGaugePath = destination;
        else if (target == L"gauge_speed") pack.speedGaugePath = destination;
        else if (target == L"engine") pack.enginePath = destination;
    }
    return SaveVehicleManifest(pack);
}

bool UserLibrary::SaveVehicleManifest(const VehicleAssetPack& pack) const {
    std::error_code ec;
    std::filesystem::create_directories(pack.folder, ec);
    if (ec) return false;
    std::wofstream out(pack.folder / L"vehicle.ini", std::ios::trunc);
    if (!out) return false;
    out << L"id=" << pack.id << L"\n";
    out << L"name=" << pack.displayName << L"\n";
    out << L"base=" << pack.basePreset << L"\n";
    out << L"quality=" << pack.quality << L"\n";
    auto relativeName = [&](const std::filesystem::path& value) -> std::wstring {
        return value.empty() ? L"" : value.filename().wstring();
    };
    out << L"hero=" << relativeName(pack.heroPath) << L"\n";
    out << L"dashboard=" << relativeName(pack.dashboardPath) << L"\n";
    out << L"gauge_rpm=" << relativeName(pack.rpmGaugePath) << L"\n";
    out << L"gauge_speed=" << relativeName(pack.speedGaugePath) << L"\n";
    out << L"engine=" << relativeName(pack.enginePath) << L"\n";
    WriteGauge(out, L"rpm", pack.rpmGauge);
    WriteGauge(out, L"speed", pack.speedGauge);
    return static_cast<bool>(out);
}

bool UserLibrary::LoadVehicleManifest(const std::filesystem::path& folder, VehicleAssetPack& pack) const {
    std::wifstream in(folder / L"vehicle.ini");
    if (!in) return false;
    std::unordered_map<std::wstring, std::wstring> values;
    std::wstring line;
    while (std::getline(in, line)) {
        const auto split = line.find(L'=');
        if (split == std::wstring::npos) continue;
        values[Trim(line.substr(0, split))] = Trim(line.substr(split + 1));
    }
    pack = {};
    pack.folder = folder;
    pack.id = values[L"id"];
    pack.displayName = values[L"name"];
    pack.basePreset = values[L"base"];
    pack.quality = values[L"quality"];
    if (pack.id.empty()) pack.id = folder.filename().wstring();
    if (pack.displayName.empty()) pack.displayName = pack.id;
    if (pack.basePreset.empty()) pack.basePreset = L"300ZX_1988_TT";
    if (pack.quality.empty()) pack.quality = L"USER ASSET";
    pack.heroPath = ValuePath(folder, values, L"hero");
    pack.dashboardPath = ValuePath(folder, values, L"dashboard");
    pack.rpmGaugePath = ValuePath(folder, values, L"gauge_rpm");
    pack.speedGaugePath = ValuePath(folder, values, L"gauge_speed");
    pack.enginePath = ValuePath(folder, values, L"engine");
    pack.rpmGauge.maximum = pack.basePreset.find(L"K10") != std::wstring::npos ? 5000.0f : 8000.0f;
    pack.speedGauge.maximum = pack.basePreset.find(L"K10") != std::wstring::npos ? 160.0f : 320.0f;
    pack.rpmGauge = ReadGauge(values, L"rpm", pack.rpmGauge);
    pack.speedGauge = ReadGauge(values, L"speed", pack.speedGauge);
    return true;
}

bool UserLibrary::SaveLastVisualPack(const std::wstring& id) const {
    std::wofstream out(root_ / L"Settings" / L"last_visual_pack.txt", std::ios::trunc);
    if (!out) return false;
    out << id;
    return static_cast<bool>(out);
}

std::wstring UserLibrary::LoadLastVisualPack() const {
    std::wifstream in(root_ / L"Settings" / L"last_visual_pack.txt");
    std::wstring id;
    std::getline(in, id);
    return Trim(id);
}

} // namespace fairlady

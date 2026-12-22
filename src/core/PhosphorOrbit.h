#pragma once
#include "Core.h"
#include <optional>
#include <bitset>

namespace OASIS {
enum class SoilProjectorMode : uint8_t { None, Mud, Snow, Water, Sand, Wall };
enum class OrbitControl : uint32_t { None, Select, Adjust, Color, Set, Aux=10 };
enum class OrbitFeature : uint32_t {
    None, FogDensity, DlssScale, PatternSpeed, Opacity, Deformation,
    Glitter, GlitterWidth, WaveStrength, WaveSpeed, WaveDuration,
    SceneReflections, Antialiasing, PeripheralShading, SolarVisibility,
    ForestFog, ForestDew, ForestInsects, ForestFogTone, ForestFogContrast, ForestBarkSpecular, WeatherRadius, WeatherIntensity, WeatherRain, WeatherSnow, ForestFogAltitude, MoonTint, WeatherCycle, WindVolume, RainVolume, AudioTail, SkyCycle, SkyHour, FlySize, FlyHeight, FireflyDuty, FireflyPower, FireflySurfaceRadius, FireflyFogRadius, FireflySurfaceGain, FireflyFogGain, BigRedIdle, BigRedInertia, BigRedTorque, BigRedClutch, BigRedShiftDip, BigRedMisfireLow, BigRedMisfireHigh, BigRedHeadlamp, BigRedTail, BigRedBrake, BigRedVolumeX1, BigRedVolumeY1, BigRedVolumeX2, BigRedVolumeY2, BigRedVolumeX3, BigRedVolumeY3, TreeReach, FruitReach, TreeMin, TreeMax, FruitMin, FruitMax, TreeDensity, FirShare, SpruceShare, FruitDensity, BroadleafFullness, BroadleafBladeSize, BroadleafRegression, ShaderReordering, BroadleafCurveX, BroadleafCurveY, MicroFireflyMode, MicroVehicleMode, MicroOtherMode, MicroFireflyGain, MicroVehicleGain, MicroFireflyRange, MicroTailRange, MicroTailNearBoost, MicroBarkBoost, BigRedLensGain, OrganicCrystals, OrganicFog, ExitVehicle, PortalOpacity, PortalRefraction, PortalPattern, PortalRippleStrength, PortalRippleDuration, PortalTintR, PortalTintG, PortalTintB, FireflyMemory, FireflyGuide, FireflyBodyGain, ShuttleJetMin, ShuttleJetMax, ShuttleFanMin, ShuttleFanMax, ShuttleImpact, ShuttleIgnition, ShuttleDust, ShuttleExterior, ShuttleAudioCue, ShuttleAudioGain, ShuttleAudioPitch, ShuttleHapticCue, ShuttleHapticMode, ShuttleHapticForce, ShuttleHapticDuration, ShuttleHapticDelay, ShuttleHapticEcho, ShuttleHapticEchoDuration, ShuttleHapticInterval, ShuttleMaterialSlot, ShuttleMaterialRed, ShuttleMaterialGreen, ShuttleMaterialBlue, ShuttleMaterialGamma, ShuttleMaterialUv, ShuttleMaterialRough, ShuttleMaterialNormal, ShuttleMaterialMetal, ShuttleMaterialEmission, ShuttleMaterialOpacity, ShuttleFactory, BikeIdle, BikeInertia, BikeTorque, BikeClutch, BikeShiftDip, BikeMisfireLow, BikeMisfireHigh, BikeHeadlamp, BikeTail, BikeBrake, BikeVolumeX1, BikeVolumeY1, BikeVolumeX2, BikeVolumeY2, BikeVolumeX3, BikeVolumeY3, BikeLensGain, BikeWheelieCg, ShipAngleL, ShipAngleR, ShipDeadZone, ShipReactor, ShipFanRpm, ShipFanRise, ShipFlames, ForestAltitudeRatio, ForestAltitudeX1, ForestAltitudeR1, ForestAltitudeX2, ForestAltitudeR2, ForestAltitudeR3, BikeTorque1000, BikeTorque1900, BikeTorque3000, BikeTorque4800, BikeTorque6400, BikeTorque7950, ShipAirImpurity, ShipBeamSoftness, ShipBeamScatter, ShipBeamSamples, ShipHighRange, ShipHighIntensity, ShipHighElevation, ShipCruiseVolume, ShipCondensationRate, WoodMode, WoodDistance, WoodHysteresis, CanopyMode, CanopySize112, CanopySize10k, CanopyCount112, CanopyCount10k, WoodAt30, WoodAt60, WoodAt120, FernReach, FernDensity, RandomGreen, Mg2PixelError, ImmersionSteamVR, ImmersionUnreal, ImmersionDCS, ImmersionOpenXR, ImmersionActive, RetiredGrassFootScale, HumanGhosts, BarkSpom, SkyMode, MossRelief, SoilCohesion, DryCycle, FaunaCycle, FloraCycle, SeasonCycle, VehicleCoat, VehicleSky, WheelShine, TyreSheen, TestClouds, CloudCover,
    MixBlock, MixIntake, MixTurbo, MixTail, MixBox, MixTyres, MixWind, MixBody, MixCabin, Count
};
inline constexpr uint32_t OrbitFeatureCount=uint32_t(OrbitFeature::Count)-1u;
inline constexpr uint32_t OrbitVisibleRows=8u;
using OrbitFeatureMask=std::bitset<uint32_t(OrbitFeature::Count)>;
inline OrbitFeatureMask OrbitFeatureBit(OrbitFeature feature){OrbitFeatureMask bits;bits.set(uint32_t(feature));return bits;}

struct OrbitControlZone {
    OrbitControl control;
    XMFLOAT2 center,halfSize;
    float front;
};

// Face coordinates of the movable pieces in assets/phosphor_orbit.glb,
// with a little extra room around each piece for controller aim.
inline constexpr std::array<OrbitControlZone,5> OrbitControlZones{{
    {OrbitControl::Select,{-3.37f,.66f},{.66f,.66f},-.991f},
    {OrbitControl::Adjust,{-3.37f,-.80f},{.66f,.66f},-.991f},
    {OrbitControl::Color,{1.90f,1.63f},{.57f,.38f},-.73f},
    {OrbitControl::Set,{3.49f,.39f},{.53f,.67f},-.92f},
    {OrbitControl::Aux,{3.49f,-.74f},{.39f,.24f},-.76f}
}};

struct OrbitDisplay {
    bool urbanPage{};
    XMUINT4 urbanMeta{}; // index, count, valid target, unused
    std::array<XMUINT4,5> urbanText{};
    std::array<XMUINT4,288> urbanPixels{}; // 96 x 48 RGB332 thumbnail

    OrbitFeatureMask features{};
    uint32_t rows{},rowsHigh{},color{};
    OrbitFeature selected{},lastTouched{};
    OrbitControl hover{},locked{};
    float selectAngle{},adjustAngle{},colorTravel{},setTravel{};
    float liveMark{},factoryMark{},userMark{-1.f},value{};
    bool rangeKnown{};
    std::optional<XMFLOAT4> pointer;
    std::array<XMUINT4,6> buildingText{};
    std::array<XMUINT4,4> graphicsText{};
    std::array<XMFLOAT4,8> jointWire{};
    bool buildingPage{},plasterPage{},jointPreview{};
    XMUINT4 shellMeta{},shellContext{};
    bool pauseOpen{};
    XMUINT4 pauseTitle{};
    std::array<XMUINT4,8> pauseValues{};
    std::array<XMUINT4,8> shellRows{};
    std::array<XMUINT4,4> shellInfo{},shellRight{};
    // Chronological 250 ms bins: submit interval peak, Render CPU peak,
    // adjustment request flag, physical weather intensity. Negative = unavailable.
    std::array<XMFLOAT4,80> shellHistory{};
    XMFLOAT4 shellTelemetry{-1.f,-1.f,-1.f,-1.f};
    std::array<XMFLOAT4,80> shellGpuHistory{};
    XMFLOAT4 shellSky{-1.f,0.f,0.f,0.f};
    std::array<XMFLOAT4,3> shellVehiclePoints{};
    std::array<XMFLOAT4,40> shellVehicleGraph{}; // RPM history, volume curve samples
    XMFLOAT4 shellVehicleState{};
};

inline std::optional<Pose> VrGlovePose(const PoseActionState& grip,uint32_t hand){
    if(!grip.tracked)return std::nullopt;
    // The GLBs use +Z along the fingers and +Y on the back of the hand.
    // In the engine's OpenXR grip frame, +Z points from pinky to thumb.
    const float side=hand==0u?1.f:-1.f;
    const auto gloveToGrip=XMMatrixSet(0.f,0.f,side,0.f,
                                     -side,0.f,0.f,0.f,
                                     0.f,-1.f,0.f,0.f,
                                     0.f,0.f,0.f,1.f);
    return FromMatrix(gloveToGrip*Matrix(grip.pose));
}

inline XMMATRIX PhosphorOrbitModel(const Pose& leftGlove,float unitsPerMeter=1.f){
    const float scale=.034f*unitsPerMeter;
    // Turn counterclockwise in the face plane, then mount on the glove.
    // Translation follows both rotations so the wrist anchor stays fixed.
    return XMMatrixScaling(scale,scale,scale)*XMMatrixRotationZ(XM_PIDIV2)*
        XMMatrixRotationX(XM_PIDIV2)*XMMatrixTranslation(0.f,.049f*unitsPerMeter,-.072f*unitsPerMeter)*Matrix(leftGlove);
}
}

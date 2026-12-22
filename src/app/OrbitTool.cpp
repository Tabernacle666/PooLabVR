#include "building/UrbanThumbnail.h"
#include <cstring>
#include "OrbitTool.h"
#include "RiverReach.h"
#include "BuildingSession.h"
#include "Graphics.h"
#include "LocalProfile.h"
#include "VrInputMapping.h"
#include "WeatherField.h"
#include "VehicleInteraction.h"
#include "ShuttlePilot.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string_view>

namespace OASIS {
namespace {
constexpr uint32_t Right=1;
constexpr float FogMax=.40f,FogStep=.01f;
constexpr float Neutral=.16f,SameStep=.0001f;
constexpr float DirectionEnter=.52f,DirectionHold=.28f,DirectionDominance=1.10f;
constexpr double RepeatDelay=.30;
// Navigation remains deliberate; numeric detents accelerate independently.
constexpr double RepeatSlow=1./6.,RepeatFast=1./15.,RepeatMax=1./20.;
constexpr double ColorReturnTime=.13;
struct Setting {
    std::string_view key;
    float minimum,maximum,step;
    float MembraneSettings::* member{};
    float AtmosphereSettings::* exterior{};
    bool appearance{}; // a zero-valued appearance parameter is not an OFF state
    float VehicleLab::BigRedTuning::* vehicle{};
};
constexpr std::array<Setting,OrbitFeatureCount> Settings{{
    {"fog_density",0.f,FogMax,FogStep},
    {"dlss_scale",0.f,1.f,0.f},
    {"membrane_pattern_speed",0.f,3.f,.10f,&MembraneSettings::patternSpeed},
    {"membrane_opacity",0.f,.45f,.01f,&MembraneSettings::opacity},
    {"membrane_deformation",0.f,20.f,1.f,&MembraneSettings::deformation},
    {"membrane_glitter",0.f,2.f,.05f,&MembraneSettings::glitter},
    {"membrane_glitter_width",5.f,35.f,1.f,&MembraneSettings::glitterWidth},
    {"membrane_wave_strength",0.f,2.f,.05f,&MembraneSettings::waveStrength},
    {"membrane_wave_speed",.25f,2.5f,.05f,&MembraneSettings::waveSpeed},
    {"membrane_wave_duration",.25f,2.f,.05f,&MembraneSettings::waveDuration},
    {"scene_reflections",0.f,2.f,1.f},
    {"scene_antialiasing",0.f,3.f,1.f},
    {"peripheral_shading",0.f,1.f,1.f},
    {"shadow_quality",0.f,2.f,1.f},
    {"forest_fog",0.f,1.f,.05f,nullptr,&AtmosphereSettings::forestFog},
    {"forest_dew",0.f,1.f,.05f,nullptr,&AtmosphereSettings::forestDew},
    {"forest_insects",0.f,1.f,.05f,nullptr,&AtmosphereSettings::forestInsects},
    {"forest_fog_tone",0.f,1.f,.05f,nullptr,&AtmosphereSettings::forestFogTone,true},
    {"forest_fog_contrast",0.f,1.f,.05f,nullptr,&AtmosphereSettings::forestFogContrast,true},
    {"forest_bark_specular",0.f,1.f,.05f,nullptr,&AtmosphereSettings::forestBarkSpecular,true},
    {"weather_radius",3.f,112.f,1.f,nullptr,&AtmosphereSettings::weatherRadius,true},
    {"weather_intensity",0.f,1.f,.05f,nullptr,&AtmosphereSettings::weatherIntensity,true},
    {"weather_rain",0.f,1.f,.05f,nullptr,&AtmosphereSettings::weatherRain,true},
    {"weather_snow",0.f,1.f,.05f,nullptr,&AtmosphereSettings::weatherSnow,true},
    {"forest_fog_altitude",0.f,4.f,.1f,nullptr,&AtmosphereSettings::forestFogAltitude,true},
    {"moon_tint",0.f,1.f,.05f,nullptr,&AtmosphereSettings::moonTint,true},
    {"weather_cycle",0.f,4.f,.05f,nullptr,&AtmosphereSettings::weatherCycle,true},
    {"wind_volume",0.f,1.f,.05f,nullptr,&AtmosphereSettings::windVolume,true},
    {"rain_volume",0.f,1.f,.05f,nullptr,&AtmosphereSettings::rainVolume,true},
    {"weather_audio_tail",0.f,30.f,1.f,nullptr,&AtmosphereSettings::audioTail,true},
    {"sky_cycle",0.f,4.f,.05f,nullptr,&AtmosphereSettings::skyCycle,true},
    {"sky_hour",0.f,24.f,.25f,nullptr,&AtmosphereSettings::skyHour,true},
    {"fly_size",0.25f,2.f,0.05f,nullptr,&AtmosphereSettings::flySize,true},
    {"fly_height",0.4f,1.8f,0.05f,nullptr,&AtmosphereSettings::flyHeight,true},
    {"firefly_duty",0.05f,0.4f,0.01f,nullptr,&AtmosphereSettings::fireflyDuty,true},
    {"firefly_power",0.f,3.f,0.05f,nullptr,&AtmosphereSettings::fireflyPower,true},
    {"firefly_surface_radius",0.1f,1.5f,0.05f,nullptr,&AtmosphereSettings::fireflySurfaceRadius,true},
    {"firefly_fog_radius",0.1f,1.5f,0.05f,nullptr,&AtmosphereSettings::fireflyFogRadius,true},
    {"firefly_surface_gain",0.f,1.5f,0.025f,nullptr,&AtmosphereSettings::fireflySurfaceGain,true},
    {"firefly_fog_gain",0.f,2.f,0.05f,nullptr,&AtmosphereSettings::fireflyFogGain,true},
    {"bigred_idleRpm",750.f,1200.f,10.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::idleRpm},
    {"bigred_inertia",0.03f,0.15f,0.001f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::inertia},
    {"bigred_lowTorque",50.f,150.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::lowTorque},
    {"bigred_clutchNm",15.f,45.f,1.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::clutchNm},
    {"bigred_shiftDip",0.f,150.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::shiftDip},
    {"bigred_misfireLow",0.f,300.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::misfireLow},
    {"bigred_misfireHigh",0.f,300.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::misfireHigh},
    {"bigred_headlampPower",0.f,720.f,10.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::headlampPower},
    {"bigred_tailGain",0.f,200.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::tailGain},
    {"bigred_brakeGain",0.f,200.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::brakeGain},
    {"bigred_volumeX1",500.f,2500.f,50.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::volumeX1},
    {"bigred_volumeY1",0.f,500.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::volumeY1},
    {"bigred_volumeX2",2600.f,5500.f,50.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::volumeX2},
    {"bigred_volumeY2",0.f,500.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::volumeY2},
    {"bigred_volumeX3",5600.f,7800.f,50.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::volumeX3},
    {"bigred_volumeY3",0.f,500.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::volumeY3},
    {"forest_tree_reach",20.f,300.f,5.f,nullptr,&AtmosphereSettings::treeReach,true},
    {"forest_fruit_reach",20.f,300.f,5.f,nullptr,&AtmosphereSettings::fruitReach,true},
    {"forest_tree_min",0.1f,1.f,0.05f,nullptr,&AtmosphereSettings::treeMin,true},
    {"forest_tree_max",1.f,6.f,0.1f,nullptr,&AtmosphereSettings::treeMax,true},
    {"forest_fruit_min",0.1f,1.f,0.05f,nullptr,&AtmosphereSettings::fruitMin,true},
    {"forest_fruit_max",1.f,4.f,0.1f,nullptr,&AtmosphereSettings::fruitMax,true},
    {"forest_trees_per_cell_v2",1.f,5.f,1.f,nullptr,&AtmosphereSettings::treeDensity,true},
    {"forest_fir_share",0.f,1.f,.05f,nullptr,&AtmosphereSettings::firShare,true},
    {"forest_spruce_share",0.f,1.f,.05f,nullptr,&AtmosphereSettings::spruceShare,true},
    {"forest_fruit_density",0.f,1.f,.05f,nullptr,&AtmosphereSettings::fruitDensity,true},
    {"retired_broadleaf_fullness",0.f,1.f,1.f},
    {"retired_broadleaf_blade_size",0.f,1.f,1.f},
    {"retired_broadleaf_regression",0.f,1.f,1.f},
    {"shader_reordering",0.f,1.f,1.f},
    {"retired_broadleaf_curve_x",0.f,1.f,1.f},
    {"retired_broadleaf_curve_y",0.f,1.f,1.f},
    {"micro_firefly_mode",0.f,2.f,1.f},
    {"micro_vehicle_mode",0.f,2.f,1.f},
    {"micro_other_mode",0.f,2.f,1.f},
    {"micro_firefly_gain",0.f,20.f,.25f,nullptr,&AtmosphereSettings::microFireflyGain,true},
    {"micro_vehicle_gain",0.f,20.f,.25f,nullptr,&AtmosphereSettings::microVehicleGain,true},
    {"micro_firefly_range",.25f,2.f,.05f,nullptr,&AtmosphereSettings::microFireflyRange,true},
    {"micro_tail_range",.25f,3.f,.05f,nullptr,&AtmosphereSettings::microTailRange,true},
    {"micro_tail_near",1.f,6.f,.25f,nullptr,&AtmosphereSettings::microTailNearBoost,true},
    {"micro_bark_boost",0.f,4.f,.1f,nullptr,&AtmosphereSettings::microBarkBoost,true},
    {"bigred_lens_gain",0.f,1200.f,25.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::headlampLensGain},
    {"organic_crystals",0.f,1.f,.01f,nullptr,&AtmosphereSettings::organicCrystals,true},
    {"organic_fog",0.f,4.f,.05f,nullptr,&AtmosphereSettings::organicFog,true},
    {"exit_vehicle_ms",float(VehicleInteraction::ExitMinMs),float(VehicleInteraction::ExitMaxMs),10.f},
    {"portal_film_opacity",0.f,PortalFilmLimits::OpacityMax,.005f,nullptr,&AtmosphereSettings::organicFilmOpacity,true},
    {"portal_film_refraction",0.f,PortalFilmLimits::RefractionMax,1.f,nullptr,&AtmosphereSettings::organicFilmRefraction,true},
    {"portal_film_pattern",0.f,PortalFilmLimits::PatternMax,.1f,nullptr,&AtmosphereSettings::organicFilmPattern,true},
    {"portal_ripple_strength",0.f,PortalFilmLimits::StrengthMax,.05f,nullptr,&AtmosphereSettings::organicRippleStrength,true},
    {"portal_ripple_duration",PortalFilmLimits::DurationMin,PortalFilmLimits::DurationMax,.01f,nullptr,&AtmosphereSettings::organicRippleDuration,true},
    {"portal_film_tint_r",0.f,1.f,.01f,nullptr,&AtmosphereSettings::organicFilmTintR,true},
    {"portal_film_tint_g",0.f,1.f,.01f,nullptr,&AtmosphereSettings::organicFilmTintG,true},
    {"portal_film_tint_b",0.f,1.f,.01f,nullptr,&AtmosphereSettings::organicFilmTintB,true},
    {"retired_firefly_memory",0.f,0.f,0.f}, // reserved ordinal: old profiles must not shift
    {"firefly_guide",0.f,1.f,.05f,nullptr,&AtmosphereSettings::fireflyGuide,true},
    {"firefly_body_gain",0.f,1.f,.01f,nullptr,&AtmosphereSettings::fireflyBodyGain,true},
    {"ShuttleJetMin",0.f,100.f,5.f},
    {"ShuttleJetMax",0.f,100.f,5.f},
    {"ShuttleFanMin",0.f,100.f,5.f},
    {"ShuttleFanMax",0.f,100.f,5.f},
    {"ShuttleImpact",0.f,100.f,5.f},
    {"ShuttleIgnition",0.f,100.f,5.f},
    {"ShuttleDust",0.f,100.f,5.f},
    {"ShuttleExterior",0.f,100.f,5.f},
    {"ShuttleAudioCue",0.f,11.f,1.f},
    {"ShuttleAudioGain",0.f,200.f,5.f},
    {"ShuttleAudioPitch",25.f,200.f,5.f},
    {"ShuttleHapticCue",0.f,11.f,1.f},
    {"ShuttleHapticMode",0.f,3.f,1.f},
    {"ShuttleHapticForce",0.f,100.f,5.f},
    {"ShuttleHapticDuration",10.f,2000.f,10.f},
    {"ShuttleHapticDelay",0.f,2000.f,10.f},
    {"ShuttleHapticEcho",0.f,100.f,5.f},
    {"ShuttleHapticEchoDuration",10.f,2000.f,10.f},
    {"ShuttleHapticInterval",10.f,2000.f,10.f},
    {"ShuttleMaterialSlot",0.f,16.f,1.f},
    {"ShuttleMaterialRed",0.f,300.f,5.f},
    {"ShuttleMaterialGreen",0.f,300.f,5.f},
    {"ShuttleMaterialBlue",0.f,300.f,5.f},
    {"ShuttleMaterialGamma",25.f,300.f,5.f},
    {"ShuttleMaterialUv",10.f,400.f,5.f},
    {"ShuttleMaterialRough",-100.f,100.f,5.f},
    {"ShuttleMaterialNormal",0.f,300.f,5.f},
    {"ShuttleMaterialMetal",-100.f,100.f,5.f},
    {"ShuttleMaterialEmission",0.f,400.f,5.f},
    {"ShuttleMaterialOpacity",0.f,200.f,5.f},
    {"ShuttleFactory",0.f,1.f,1.f},
    {"bike_idleRpm",750.f,1600.f,10.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::idleRpm},
    {"bike_inertia",0.03f,0.15f,0.001f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::inertia},
    {"bike_lowTorque",50.f,150.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::lowTorque},
    {"bike_clutchNm",15.f,100.f,1.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::clutchNm},
    {"bike_shiftDip",0.f,150.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::shiftDip},
    {"bike_misfireLow",0.f,300.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::misfireLow},
    {"bike_misfireHigh",0.f,300.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::misfireHigh},
    {"bike_headlampPower",0.f,720.f,10.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::headlampPower},
    {"bike_tailGain",0.f,200.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::tailGain},
    {"bike_brakeGain",0.f,200.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::brakeGain},
    {"bike_volumeX1",500.f,2500.f,50.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::volumeX1},
    {"bike_volumeY1",0.f,500.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::volumeY1},
    {"bike_volumeX2",2600.f,5500.f,50.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::volumeX2},
    {"bike_volumeY2",0.f,500.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::volumeY2},
    {"bike_volumeX3",5600.f,8000.f,50.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::volumeX3},
    {"bike_volumeY3",0.f,500.f,5.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::volumeY3},
    {"bike_lens_gain",0.f,1200.f,25.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::headlampLensGain},
    {"bike_wheelie_cg_height",.45f,1.15f,.01f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::wheelieCgHeight},
    {"ShipAngleL",-40.f,40.f,1.f},
    {"ShipAngleR",-40.f,40.f,1.f},
    {"ShipDeadZone",0.f,45.f,1.f},
    {"ShipReactor",0.f,125.f,5.f},
    {"ShipFanRpm",12.f,120.f,1.f},
    {"ShipFanRise",1.f,50.f,1.f},
    {"ShipFlames",30.f,70.f,1.f},
    {"ForestAltitudeRatio",10.f,10000.f,1.f},
    {"ForestAltitudeX1",1.f,119.f,1.f},
    {"ForestAltitudeR1",10.f,10000.f,1.f},
    {"ForestAltitudeX2",1.f,119.f,1.f},
    {"ForestAltitudeR2",10.f,10000.f,1.f},
    {"ForestAltitudeR3",10.f,10000.f,1.f},
    {"bike_torque1000",0.f,100.f,1.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::torque1000},
    {"bike_torque1900",0.f,100.f,1.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::torque1900},
    {"bike_torque3000",0.f,100.f,1.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::torque3000},
    {"bike_torque4800",0.f,100.f,1.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::torque4800},
    {"bike_torque6400",0.f,100.f,1.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::torque6400},
    {"bike_torque7950",0.f,100.f,1.f,nullptr,nullptr,true,&VehicleLab::BigRedTuning::torque7950},
    {"ShipAirImpurity",0.f,100.f,1.f},
    {"ShipBeamSoftness",5.f,80.f,1.f},
    {"ShipBeamScatter",0.f,300.f,5.f},
    {"ShipBeamSamples",4.f,24.f,1.f},
    {"ShipHighRange",120.f,400.f,5.f},
    {"ShipHighIntensity",0.f,100.f,5.f},
    {"ShipHighElevation",0.f,20.f,1.f},
    {"ShipCruiseVolume",0.f,100.f,5.f},
    {"ShipCondensationRate",1.f,12.f,1.f},
    {"retired_forest_policy_0",0.f,1.f,1.f},
    {"retired_forest_policy_1",0.f,1.f,1.f},
    {"retired_forest_policy_2",0.f,1.f,1.f},
    {"retired_forest_policy_3",0.f,1.f,1.f},
    {"retired_forest_policy_4",0.f,1.f,1.f},
    {"retired_forest_policy_5",0.f,1.f,1.f},
    {"retired_forest_policy_6",0.f,1.f,1.f},
    {"retired_forest_policy_7",0.f,1.f,1.f},
    {"retired_forest_policy_8",0.f,1.f,1.f},
    {"retired_forest_policy_9",0.f,1.f,1.f},
    {"retired_forest_policy_10",0.f,1.f,1.f},
    {"forest_fern_reach",0.f,1000.f,10.f,nullptr,&AtmosphereSettings::fernReach,true},
    {"forest_fern_density",0.f,4.f,.25f,nullptr,&AtmosphereSettings::fernDensity,true},
    {"forest_random_green",0.f,1.f,.05f,nullptr,&AtmosphereSettings::randomGreen,true},
    {"mg2_pixel_error",1.1f,2.f,.9f,nullptr,&AtmosphereSettings::mg2PixelError,true},
    {"immersion_steamvr",50.f,200.f,1.f},
    {"immersion_unreal",50.f,150.f,1.f},
    {"immersion_dcs",45.f,80.f,.5f},
    {"immersion_openxr",50.f,150.f,.5f},
    {"immersion_active",0.f,4.f,1.f},
    {"grass_foot_scale",.5f,4.f,.25f}, // retired profile slot; keep later feature IDs stable
    {"human_ghosts",0.f,1.f,1.f},
    {"forest_bark_spom",0.f,1.f,1.f,nullptr,&AtmosphereSettings::barkSpom,true},
    {"sky_mode",0.f,4.f,1.f,nullptr,&AtmosphereSettings::skyMode,true},
    {"forest_moss_relief_mm",0.f,8.f,.5f,nullptr,&AtmosphereSettings::mossReliefMm,true},
    {"soil_cohesion",.5f,2.f,.01f,nullptr,&AtmosphereSettings::soilCohesion,true},
    {"dry_cycle",0.f,4.f,.05f,nullptr,&AtmosphereSettings::dryCycle,true},
    {"fauna_cycle",0.f,4.f,.05f,nullptr,&AtmosphereSettings::faunaCycle,true},
    {"flora_cycle",0.f,4.f,.05f,nullptr,&AtmosphereSettings::floraCycle,true},
    {"season_cycle",0.f,4.f,.05f,nullptr,&AtmosphereSettings::seasonCycle,true},
    {"vehicle_coat",0.f,1.f,0.05f,nullptr,&AtmosphereSettings::vehicleCoat,true},
    {"vehicle_sky",0.f,1.f,0.05f,nullptr,&AtmosphereSettings::vehicleSky,true},
    {"wheel_shine",0.f,1.f,0.05f,nullptr,&AtmosphereSettings::wheelShine,true},
    {"tyre_sheen",0.f,1.f,0.05f,nullptr,&AtmosphereSettings::tyreSheen,true},
    {"test_clouds",0.f,1.f,1.0f,nullptr,&AtmosphereSettings::testClouds,true},
    {"cloud_cover",0.f,1.f,0.05f,nullptr,&AtmosphereSettings::cloudCover,true},
    {"mix_block",0.f,2.f,.05f,nullptr,&AtmosphereSettings::mixBlock,true},
    {"mix_intake",0.f,2.f,.05f,nullptr,&AtmosphereSettings::mixIntake,true},
    {"mix_turbo",0.f,2.f,.05f,nullptr,&AtmosphereSettings::mixTurbo,true},
    {"mix_tail",0.f,2.f,.05f,nullptr,&AtmosphereSettings::mixTail,true},
    {"mix_box",0.f,2.f,.05f,nullptr,&AtmosphereSettings::mixBox,true},
    {"mix_tyres",0.f,2.f,.05f,nullptr,&AtmosphereSettings::mixTyres,true},
    {"mix_wind",0.f,2.f,.05f,nullptr,&AtmosphereSettings::mixWind,true},
    {"mix_body",0.f,2.f,.05f,nullptr,&AtmosphereSettings::mixBody,true},
    {"mix_cabin",0.f,3.f,1.f,nullptr,&AtmosphereSettings::mixCabin,true},
}};
constexpr MembraneSettings FactoryFilm{};
const AtmosphereSettings FactoryAtmosphere{};

bool IsBikeTool(OrbitFeature f){return (f>=OrbitFeature::BikeIdle&&f<=OrbitFeature::BikeWheelieCg)||(f>=OrbitFeature::BikeTorque1000&&f<=OrbitFeature::BikeTorque7950);}
const VehicleLab::BigRedTuning& VehicleFactory(OrbitFeature f){return IsBikeTool(f)?VehicleLab::FactoryBike:VehicleLab::FactoryBigRed;}
bool IsShuttleTool(OrbitFeature f){return (f>=OrbitFeature::ShuttleJetMin&&f<=OrbitFeature::ShuttleFactory)||(f>=OrbitFeature::ShipAngleL&&f<=OrbitFeature::ShipFlames)||(f>=OrbitFeature::ShipAirImpurity&&f<=OrbitFeature::ShipCondensationRate);}
unsigned ShuttleIndex(OrbitFeature f){if(f>=OrbitFeature::ShipAirImpurity&&f<=OrbitFeature::ShipCondensationRate)return 38u+uint32_t(f)-uint32_t(OrbitFeature::ShipAirImpurity);return f>=OrbitFeature::ShipAngleL?31u+uint32_t(f)-uint32_t(OrbitFeature::ShipAngleL):uint32_t(f)-uint32_t(OrbitFeature::ShuttleJetMin);}
bool IsPortalFilm(OrbitFeature f){return f>=OrbitFeature::PortalOpacity&&f<=OrbitFeature::PortalTintB;}
bool RawPortalValue(OrbitFeature f){return f==OrbitFeature::MixCabin||f==OrbitFeature::PortalRefraction||f==OrbitFeature::PortalPattern||f==OrbitFeature::PortalRippleDuration;}
bool IsMicroChoice(OrbitFeature feature){return feature>=OrbitFeature::MicroFireflyMode&&feature<=OrbitFeature::MicroOtherMode;}
uint32_t MicroChoiceIndex(OrbitFeature feature){return uint32_t(feature)-uint32_t(OrbitFeature::MicroFireflyMode);}
float MicroFactory(OrbitFeature feature){return feature==OrbitFeature::MicroOtherMode?0.f:2.f;}
bool IsGraphicsChoice(OrbitFeature feature){
    return IsMicroChoice(feature)||feature==OrbitFeature::ShaderReordering||(feature>=OrbitFeature::SceneReflections&&feature<=OrbitFeature::SolarVisibility);
}

float GraphicsChoice(OrbitFeature feature,const RenderingOptions& values){
    if(IsMicroChoice(feature))return float(values.microModes[MicroChoiceIndex(feature)]);
    switch(feature){
        case OrbitFeature::SceneReflections:return float(values.reflections);
        case OrbitFeature::Antialiasing:return float(values.antialiasing);
        case OrbitFeature::PeripheralShading:return float(values.peripheral);
        case OrbitFeature::SolarVisibility:return values.solarVisibility==SceneSolarVisibility::Low?0.f:values.solarVisibility==SceneSolarVisibility::Exact?2.f:1.f;
        case OrbitFeature::ShaderReordering:return values.shaderReordering?1.f:0.f;
        default:return 0.f;
    }
}

void ChangeGraphicsChoice(OrbitFeature feature,float value,RenderingOptions& values){
    if(IsMicroChoice(feature)){values.microModes[MicroChoiceIndex(feature)]=uint32_t(value);return;}
    switch(feature){
        case OrbitFeature::SceneReflections:values.reflections=SceneReflections(uint32_t(value));break;
        case OrbitFeature::Antialiasing:values.antialiasing=SceneAntialiasing(uint32_t(value));break;
        case OrbitFeature::PeripheralShading:values.peripheral=PeripheralShading(uint32_t(value));break;
        case OrbitFeature::SolarVisibility:values.solarVisibility=value<.5f?SceneSolarVisibility::Low:value<1.5f?SceneSolarVisibility::Adaptive:SceneSolarVisibility::Exact;break;
        case OrbitFeature::ShaderReordering:values.shaderReordering=value>=.5f;break;
        default:break;
    }
}

std::string_view GraphicsChoiceLabel(OrbitFeature feature,float value){
    if(IsMicroChoice(feature))return value<.5f?"EMISSIF":value<1.5f?"PBR":"PBR + DXR";
    constexpr std::array reflections{"COMPLET","SELECTIF","AMBIANCE"};
    constexpr std::array antialiasing{"NATIF","FXAA LEGER","FXAA FORT","MSAA 4X"};
    constexpr std::array peripheral{"VRS ON","VRS OFF"};
    constexpr std::array solar{"LOW","MEDIUM","HIGH"};
    const auto index=uint32_t(value);
    switch(feature){
        case OrbitFeature::SceneReflections:return reflections[index];
        case OrbitFeature::Antialiasing:return antialiasing[index];
        case OrbitFeature::PeripheralShading:return peripheral[index];
        case OrbitFeature::SolarVisibility:return solar[index];
        case OrbitFeature::ShaderReordering:return value>=.5f?"ON":"OFF";
        default:return {};
    }
}

std::string_view DlssStatusLabel(DlssRenderStatus state){
    switch(state){
        case DlssRenderStatus::Pending:return "EN ATTENTE";
        case DlssRenderStatus::Disabled:return "NATIF";
        case DlssRenderStatus::Unavailable:return "NGX INDISPO";
        case DlssRenderStatus::SceneBlocked:return "NATIF / SCENE";
        case DlssRenderStatus::MsaaBlocked:return "NATIF / MSAA";
        case DlssRenderStatus::Active:return "DLSS ACTIF";
        case DlssRenderStatus::EvaluationFailed:return "ECHEC DLSS";
    }
    return {};
}

XMUINT4 PackOrbitText(std::string_view text){
    std::array<uint32_t,4> bits{};
    for(size_t i=0;i<std::min(text.size(),size_t(16));++i)
        bits[i/4]|=uint32_t(static_cast<unsigned char>(text[i]))<<(8*(i%4));
    return {bits[0],bits[1],bits[2],bits[3]};
}

bool IsImmersionFeature(OrbitFeature feature){
    return feature>=OrbitFeature::ImmersionSteamVR&&feature<=OrbitFeature::ImmersionOpenXR;
}
unsigned ImmersionIndex(OrbitFeature feature){return uint32_t(feature)-uint32_t(OrbitFeature::ImmersionSteamVR);}
ImmersionMethod ImmersionMode(OrbitFeature feature){return ImmersionMethod(1u+ImmersionIndex(feature));}
const char* ImmersionName(ImmersionMethod method){
    constexpr const char* names[]={"NATIVE","STEAMVR","UNREAL","DCS","OPENXR"};
    return names[std::min(unsigned(method),4u)];
}
bool KnownFeature(OrbitFeature feature){
    return feature!=OrbitFeature::None&&feature<OrbitFeature::Count;
}

const Setting& Definition(OrbitFeature feature){
    return Settings[uint32_t(feature)-1u];
}

std::string DryDuration(float rate){
    if(rate<=0.f)return "EN PAUSE";
    const double seconds=RiverReach::DrySeconds/rate;
    const double unit=seconds>=3599.5?3600.:seconds>=239.5?60.:1.;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<std::fixed<<std::setprecision(1)<<seconds/unit<<(unit==3600.?" H":unit==60.?" MIN":" SEC");
    return out.str();
}
bool Crossed(float before,float after,float mark){
    return (before<mark-SameStep&&after>=mark-SameStep)||
           (before>mark+SameStep&&after<=mark+SameStep);
}
}

OrbitProfile::OrbitProfile(const std::wstring& runtimeConfig){
    if(runtimeConfig.empty())return;
    namespace fs=std::filesystem;
    auto folder=fs::path(runtimeConfig).parent_path();
    for(;folder.has_relative_path();folder=folder.parent_path()){
        std::error_code ec;
        if(fs::exists(folder/".git",ec)&&fs::is_regular_file(folder/"compile and run.bat",ec)){
            path_=folder/".oasis-local"/"orbit.ini";
            break;
        }
    }
    if(path_.empty())path_=fs::path(runtimeConfig).parent_path()/".oasis-local"/"orbit.ini";
    // Keep LocalFile()'s legacy directory for controls/materials/shuttle.
    // ORBIT tuning itself must survive deleting or replacing a build tree.
    storagePath_=path_;
    for(auto root=fs::path(runtimeConfig).parent_path();root.has_relative_path();root=root.parent_path()){
        std::error_code ec;
        if(fs::exists(root/".git",ec)&&fs::is_regular_file(root/"pull_compile_run.bat",ec)){
            storagePath_=root/".oasis-local"/"orbit.ini";break;
        }
    }
    std::error_code ec;
    const bool migrate=storagePath_!=path_&&!fs::exists(storagePath_,ec)&&fs::is_regular_file(path_,ec);
    std::ifstream file(migrate?path_:storagePath_);
    if(migrate)dirty_=true;
    for(std::string line;std::getline(file,line);){
        std::istringstream entry(line);
        entry.imbue(std::locale::classic());
        std::string key;
        float value{};
        if(!std::getline(entry,key,'=')||!(entry>>value)||!std::isfinite(value))continue;
        entry>>std::ws;
        if(!entry.eof())continue;
        if(key=="shell_color"&&value>=0.f&&value<=4.f&&std::trunc(value)==value){shellColor_=uint32_t(value);continue;}
        const bool liveKey=key.starts_with("live.");if(liveKey)key.erase(0,5);
        if(key=="solar_visibility"){
            if(value==0.f||value==1.f||value==2.f){
                const auto i=uint32_t(OrbitFeature::SolarVisibility)-1u;
                const float migrated=value==1.f?2.f:1.f;
                if(liveKey){if(!savedLive_[i])savedLive_[i]=live_[i]=migrated;}
                else if(!values_[i])values_[i]=migrated;
                dirty_=true;
            }
            continue;
        }
        for(size_t i=0;i<Settings.size();++i){
            const auto& setting=Settings[i];
            if(key==setting.key&&(setting.exterior&&!setting.appearance?std::abs(value)>=setting.minimum&&std::abs(value)<=setting.maximum:value>=setting.minimum&&value<=setting.maximum)&&
               (i!=uint32_t(OrbitFeature::DlssScale)-1u||value>0.f)&&
               (!(IsGraphicsChoice(OrbitFeature(i+1u))||OrbitFeature(i+1u)==OrbitFeature::ImmersionActive)||std::trunc(value)==value))
                {if(liveKey)savedLive_[i]=live_[i]=value;else values_[i]=value;}
        }
    }
}

std::optional<float> OrbitProfile::Get(OrbitFeature feature)const{
    return KnownFeature(feature)?values_[uint32_t(feature)-1u]:std::nullopt;
}

std::optional<float> OrbitProfile::Effective(OrbitFeature feature)const{
    if(!KnownFeature(feature))return std::nullopt;
    const auto live=live_[uint32_t(feature)-1u];
    const auto value=live?live:Get(feature);
    if(!value&&feature==OrbitFeature::HumanGhosts)return OrbitPreview::humanGhosts[0].factory;
    return value;
}

void OrbitProfile::Remember(OrbitFeature feature,float value,bool persist){
    if(!KnownFeature(feature))return;
    const auto i=uint32_t(feature)-1u;
    live_[i]=value;
    if(persist&&savedLive_[i]!=value){savedLive_[i]=value;dirty_=true;dirtyAt_=GetTickCount64();}
}

bool OrbitProfile::Set(OrbitFeature feature,std::optional<float> value){
    if(!KnownFeature(feature))return false;
    const auto i=uint32_t(feature)-1u;
    auto& slot=values_[i];
    if(slot==value&&savedLive_[i]==value)return true;
    slot=value;savedLive_[i]=value;
    dirty_=true;dirtyAt_=GetTickCount64();
    return true;
}

bool OrbitProfile::Flush(){
    if(!dirty_)return true;
    if(storagePath_.empty()){dirty_=false;return true;} // ephemeral review profile
    if(!WriteLocalProfile(storagePath_,[&](std::ostream& out){
        out.imbue(std::locale::classic());
        out<<std::setprecision(std::numeric_limits<float>::max_digits10);
        out<<"shell_color="<<shellColor_<<'\n';
        for(size_t i=0;i<values_.size();++i)
            if(values_[i])out<<Settings[i].key<<'='<<*values_[i]<<'\n';
        for(size_t i=0;i<savedLive_.size();++i)
            if(savedLive_[i])out<<"live."<<Settings[i].key<<'='<<*savedLive_[i]<<'\n';
    }))return false;
    dirty_=false;
    return true;
}

bool OrbitProfile::FlushIfDue(){
    if(!dirty_)return true;
    const auto now=GetTickCount64();
    if(now-dirtyAt_<1000u)return true;
    dirtyAt_=now; // limit retry frequency on I/O failure as well
    return Flush();
}

void OrbitProfile::RestoreAtmosphere(AtmosphereSettings& atmosphere)const{
    auto& curve=atmosphere.forestAltitude;
    for(unsigned i=0;i<ForestAltitudeCurve::Fields;++i)
        if(const auto v=Effective(OrbitFeature(uint32_t(OrbitFeature::ForestAltitudeRatio)+i));v&&std::isfinite(*v))curve.values[i]=*v;
    curve.values[1]=std::clamp(curve.values[1],1.f,118.f);
    curve.values[3]=std::clamp(curve.values[3],curve.values[1]+1.f,119.f);
    for(unsigned i=0;i<ForestAltitudeCurve::Fields;++i)curve.Set(i,curve.values[i]);
    if(atmosphere.forestAtmosphere)for(uint32_t i=0;i<Settings.size();++i){
        if(!atmosphere.betaDayNight&&i+1u>=uint32_t(OrbitFeature::WeatherRadius))continue;
        if(const auto member=Settings[i].exterior)
            if(const auto value=Effective(OrbitFeature(i+1u)))atmosphere.*member=*value;
    }
    if(atmosphere.organicPortalEnabled)for(uint32_t i=uint32_t(OrbitFeature::PortalOpacity);i<=uint32_t(OrbitFeature::PortalTintB);++i)
        if(const auto value=Effective(OrbitFeature(i)))atmosphere.*Definition(OrbitFeature(i)).exterior=*value;
    atmosphere.treeDensity=std::clamp(std::round(atmosphere.treeDensity),1.f,5.f);
    if(atmosphere.weatherRain>0.f&&atmosphere.weatherSnow>0.f)atmosphere.weatherSnow=0.f;
    atmosphere.spruceShare=std::min(atmosphere.spruceShare,1.f-atmosphere.firShare);
    if(atmosphere.radius<=0.f)return;
    if(const auto density=Effective(OrbitFeature::FogDensity))atmosphere.density=*density;
    if(!atmosphere.membrane)return;
    for(uint32_t i=0;i<Settings.size();++i){
        const auto member=Settings[i].member;
        if(member)if(const auto value=Effective(OrbitFeature(i+1u)))atmosphere.film.*member=*value;
    }
}

void OrbitProfile::RestoreRendering(Graphics& graphics)const{
    const auto defaults=graphics.GetRenderingOptions();
    auto options=defaults;
    for(uint32_t i=uint32_t(OrbitFeature::SceneReflections);i<=uint32_t(OrbitFeature::SolarVisibility);++i){
        const auto feature=OrbitFeature(i);
        if(const auto value=Effective(feature))ChangeGraphicsChoice(feature,*value,options);
    }
    if(const auto value=Effective(OrbitFeature::ShaderReordering))ChangeGraphicsChoice(OrbitFeature::ShaderReordering,*value,options);
    for(uint32_t i=uint32_t(OrbitFeature::MicroFireflyMode);i<=uint32_t(OrbitFeature::MicroOtherMode);++i)if(const auto value=Effective(OrbitFeature(i)))ChangeGraphicsChoice(OrbitFeature(i),*value,options);
    if(!graphics.SetRenderingOptions(options)){
        options.antialiasing=defaults.antialiasing;
        graphics.SetRenderingOptions(options);
    }
}

std::optional<float> OrbitTool::ImmersionFactory(OrbitFeature feature)const{
    if(feature==OrbitFeature::ImmersionDCS){
        if(immersionObserved_.valid)return immersionObserved_.nativeMm;
        return std::nullopt;
    }
    return 100.f;
}
std::optional<float> OrbitTool::ImmersionValue(OrbitFeature feature)const{
    const auto value=immersionLive_[ImmersionIndex(feature)];
    return value?value:ImmersionFactory(feature);
}
ImmersionConfig OrbitTool::Immersion()const noexcept{
    const auto mode=unsigned(immersionActive_);
    if(!immersionAvailable_||!mode||mode>4u)return {};
    const auto& live=immersionLive_[mode-1u];
    return live?ImmersionConfig{immersionActive_,*live}:ImmersionConfig{};
}
void OrbitTool::RestoreImmersion(){
    immersionActive_=ImmersionMethod::Native;
    for(unsigned i=0;i<immersionLive_.size();++i)
        immersionLive_[i]=profile_.Get(OrbitFeature(uint32_t(OrbitFeature::ImmersionSteamVR)+i));
    const auto mode=profile_.Get(OrbitFeature::ImmersionActive).value_or(0.f);
    if(mode>=1.f&&mode<=4.f&&std::trunc(mode)==mode&&immersionLive_[unsigned(mode)-1u])
        immersionActive_=ImmersionMethod(unsigned(mode));
}
void OrbitTool::Restore(Graphics& graphics,AtmosphereSettings& atmosphere,bool restoreSettings){
    if(restoreSettings&&immersionAvailable_)RestoreImmersion();
    if(restoreSettings)profile_.RestoreAtmosphere(atmosphere);
    VehicleInteraction::SetExitMilliseconds(int(std::lround(profile_.Effective(OrbitFeature::ExitVehicle).value_or(float(VehicleInteraction::ExitDefaultMs)))));
    for(uint32_t i=1u;i<uint32_t(OrbitFeature::Count);++i)
        if(const auto member=Definition(OrbitFeature(i)).vehicle)
            if(auto* tuning=VehicleSettings(OrbitFeature(i)))
                if(const auto value=profile_.Effective(OrbitFeature(i)))tuning->*member=*value;
    if(bike_)bike_->CopyBikeTorqueFrom(bikeTorqueDraft_);
    display_.color=profile_.ShellColor();
    graphics.SetAtmosphere(atmosphere);
    factoryAntialiasing_=uint32_t(graphics.GetRenderingOptions().antialiasing);
    if(restoreSettings)profile_.RestoreRendering(graphics);
    if(logo_&&restoreSettings)pendingDlss_=profile_.Effective(OrbitFeature::DlssScale);
    Refresh(graphics.GetDlssScaleControl(),graphics.GetRenderingOptions(),graphics.GetRenderingState(),atmosphere);
    RefreshShell(atmosphere);
}

void OrbitTool::UpdatePointer(const PoseActionState& aim,FXMMATRIX model){
    const auto previous=display_.hover;
    display_.hover=OrbitControl::None;
    display_.pointer.reset();
    const auto inverse=XMMatrixInverse(nullptr,model);
    const auto forward=Sub(Transform({0,0,1},aim.pose),aim.pose.p);
    XMFLOAT3 origin,direction;
    XMStoreFloat3(&origin,XMVector3TransformCoord(XMLoadFloat3(&aim.pose.p),inverse));
    XMStoreFloat3(&direction,XMVector3TransformNormal(XMLoadFloat3(&forward),inverse));
    if(direction.z<=.15f*Length(direction)||origin.z>=-.44f)return;
    const XMFLOAT2 slope{direction.x/direction.z,direction.y/direction.z};
    const XMFLOAT2 intercept{origin.x-slope.x*origin.z,origin.y-slope.y*origin.z};
    const float faceDistance=(-.64f-origin.z)/direction.z;
    if(faceDistance>=0.f&&faceDistance<=1.2f)
        display_.pointer=XMFLOAT4{intercept.x,intercept.y,slope.x,slope.y};

    float best=1.f;
    for(const auto& zone:OrbitControlZones){
        // The preview catalogue and AUX are available independently of live features.
        const float t=(zone.front-origin.z)/direction.z;
        if(t<0.f||t>1.2f)continue;
        const float dx=(intercept.x+slope.x*zone.front-zone.center.x)/zone.halfSize.x;
        const float dy=(intercept.y+slope.y*zone.front-zone.center.y)/zone.halfSize.y;
        const float distance=dx*dx+dy*dy;
        if(zone.control==previous&&distance<=1.35f){
            display_.hover=previous;
            break;
        }
        if(distance<best){
            best=distance;
            display_.hover=zone.control;
        }
    }
}

void OrbitTool::ResetDirection(bool armed)noexcept{
    gestureArmed_=armed;
    heldDirection_=Direction::None;
    repeatAt_=heldSince_=0.;
}

void OrbitTool::Drop(){
    if(display_.locked!=OrbitControl::None)awaitNeutral_=true;
    display_.locked=OrbitControl::None;
    ResetDirection();
    steps_=0;snapDirection_=0;
}

void OrbitTool::Navigate(Direction direction){
    if(mg2Review_)return; // review leaf stays selected; AUX and ADJUST remain live
    HapticEvent(direction==Direction::Up||direction==Direction::Down?HapticAction::ToolSelect:HapticAction::ToolLevel);
    if(direction==Direction::Left){
        if(display_.buildingPage||display_.plasterPage){
            display_.buildingPage=display_.plasterPage=display_.jointPreview=false;
            joint_.reset();
        }else shell_.Back();
        snapDirection_=0;
        return;
    }
    if(display_.buildingPage){
        if(direction==Direction::Up||direction==Direction::Down)
            scope_=std::clamp(scope_+(direction==Direction::Up?-1:1),0,2);
        return;
    }
    if(display_.plasterPage)return;
    if(direction==Direction::Right){
        if(shell_.IsHapticActions()){
            constexpr unsigned groups[]={0,unsigned(HapticAction::ToolPush),unsigned(HapticAction::Grab),unsigned(HapticAction::LightSwitch),unsigned(HapticAction::ShipBoard),unsigned(HapticAction::VehicleBoard),unsigned(HapticAction::Basalt),unsigned(HapticAction::MembraneEnter)};
            unsigned next=0;for(auto i:groups)if(i>shell_.Cursor()){next=i;break;}shell_.SelectHapticRow(next);return;
        }
        if(shell_.Level()==3&&shell_.RootIndex()==3u)OpenEditorPage();
        else{
            const bool wasPause=PauseOpen();
            shell_.Enter();
            if(!wasPause&&PauseOpen()){
                Drop();pauseArmed_=false;pauseControl_=OrbitControl::None;
                display_.hover=OrbitControl::None;display_.pointer.reset();
            }
        }
        if(shell_.HapticLeaf())hapticSegment_=hapticNamePos_=0;
    }else if(direction==Direction::Up||direction==Direction::Down)
        {shell_.Move(direction==Direction::Up?-1:1);if(shell_.HapticLeaf())hapticSegment_=hapticNamePos_=0;}
    snapDirection_=0;
}

void OrbitTool::ReadGesture(XMFLOAT2 stick,double time){
    const float radius=std::hypot(stick.x,stick.y);
    if(radius<=Neutral){
        ResetDirection(true);
        return;
    }
    if(!gestureArmed_)return;
    const auto control=display_.locked;
    const bool select=control==OrbitControl::Select,adjust=control==OrbitControl::Adjust;
    const auto direction=[&](float threshold){
        const float x=std::abs(stick.x),y=std::abs(stick.y);
        if((select||adjust)&&x>=threshold&&x>=DirectionDominance*y)
            return stick.x>0.f?Direction::Right:Direction::Left;
        if(!adjust&&y>=threshold&&y>=DirectionDominance*x)
            return stick.y>0.f?Direction::Up:Direction::Down;
        return Direction::None;
    };
    bool fire=false;
    int increment=1;
    if(heldDirection_==Direction::None){
        const auto next=direction(DirectionEnter);
        if(next==Direction::None)return;
        heldDirection_=next;heldSince_=time;repeatAt_=time+RepeatDelay;fire=true;
    }else{
        // Changing axes requires a genuine return to neutral. Diagonal drift
        // cannot enter/leave a menu or reverse an active adjustment.
        if(direction(DirectionHold)!=heldDirection_){heldSince_=time;repeatAt_=time+RepeatDelay;return;}
        const bool repeat=adjust||(select&&(heldDirection_==Direction::Up||heldDirection_==Direction::Down));
        if(!repeat||time<repeatAt_)return;
        const double held=std::max(0.,time-heldSince_);
        double interval=held<1.?RepeatSlow:RepeatFast;
        if(select)interval=held<1.?RepeatSlow:1./12.;
        if(adjust&&!display_.buildingPage&&!display_.plasterPage&&!shell_.HapticLeaf()){
            // Use the selected catalogue entry (not the previous frame's selection).
            if(const auto* entry=shell_.CurrentEntry();entry&&entry->feature!=OrbitFeature::None){
                const auto f=entry->feature;
                const auto& setting=Definition(f);
                const float span=setting.step>0.f?(setting.maximum-setting.minimum)/setting.step:0.f;
                // Switches and commands are single-shot, even under a held stick.
                if((setting.step>0.f&&span<=1.f)||f==OrbitFeature::SkyMode||f==OrbitFeature::ShuttleFactory||
                    f==OrbitFeature::ShuttleAudioCue||f==OrbitFeature::ShuttleHapticCue||
                    f==OrbitFeature::ShuttleMaterialSlot||IsGraphicsChoice(f))return;
                // Large scalar ranges can consume many detents in one setter call.
                // DLSS and shuttle setters may do per-step work; keep them at one.
                if(!IsShuttleTool(f)&&f!=OrbitFeature::DlssScale&&span>=100.f){
                    if(held>=3.){increment=25;interval=RepeatMax;}
                    else if(held>=2.)increment=10;
                    increment=std::min(increment,std::max(1,int(span/40.f)));
                }
            }
        }
        repeatAt_=time+interval;fire=true;
    }
    if(!fire)return;
    if(select){Navigate(heldDirection_);return;}
    if(adjust){
        steps_=heldDirection_==Direction::Right?increment:-increment;
        HapticEvent(HapticAction::ToolAdjust);
        return;
    }
    // SET and COLOR keep their original single-shot vertical gestures.
    if(control==OrbitControl::Color&&heldDirection_==Direction::Down&&!building_)return;
    steps_=heldDirection_==Direction::Up?1:-1;
    if(control==OrbitControl::Set)HapticEvent(HapticAction::ToolSet);
    gestureArmed_=false;
    if(control==OrbitControl::Color)colorReturn_=time+ColorReturnTime;
}

void OrbitTool::CycleRightHand(){
    HapticEvent(HapticAction::ToolCycle);
    if(marineTools_&&!diveLamp_&&rightTool_==RightHandTool::Empty){
        diveLamp_=true;
    }else{
        diveLamp_=false;
        const auto last=urbanEnabled_?SoilProjectorMode::Wall:SoilProjectorMode::Snow;
        if(soilProjectorEnabled_&&rightTool_==RightHandTool::Scoria&&projector_<last){
            projector_=SoilProjectorMode(unsigned(projector_)+1u);
        }else{
            rightTool_=rightTool_==RightHandTool::Basalt?RightHandTool::Scoria:
                rightTool_==RightHandTool::Scoria?(urbanEnabled_?RightHandTool::Urban:RightHandTool::Empty):
                rightTool_==RightHandTool::Urban?RightHandTool::Empty:RightHandTool::Basalt;
            urbanNeutral_=false;urbanDirection_=0;
            projector_=SoilProjectorMode::Mud;
        }
    }
    Drop();display_.hover=OrbitControl::None;display_.pointer.reset();
}
void OrbitTool::EnableUrbanTool(bool enable){
    urbanEnabled_=enable;
    if(enable){urbanNeutral_=false;RefreshUrban();}
}
void OrbitTool::RefreshUrban(){
    using namespace Buildings::Urban;
    const auto& r=Get(urbanRecipe_);
    const auto thumb=MakeThumbnail(urbanRecipe_);
    static_assert(sizeof(thumb)==sizeof(display_.urbanPixels));
    std::memcpy(display_.urbanPixels.data(),thumb.data(),sizeof(thumb));
    display_.urbanMeta={urbanRecipe_,uint32_t(Count),0,0};
    char size[32],area[32],height[32];
    std::snprintf(size,sizeof(size),"%.0f X %.0f M",r.width,r.depth);
    std::snprintf(height,sizeof(height),"H %.1f M",r.floorHeight*r.floors);
    std::snprintf(area,sizeof(area),"%.0f M2",r.width*r.depth);
    display_.urbanText={PackOrbitText(r.name),PackOrbitText(r.category),PackOrbitText(size),
        PackOrbitText(height),PackOrbitText(area)};
}
bool OrbitTool::ReadInput(const FrameInput& input){
    steps_=0;
    display_.colorTravel=.13f*std::clamp(float((colorReturn_-input.time)/ColorReturnTime),0.f,1.f);
    const auto& actions=StandardVrActions();
    const bool click=input.focused&&input.Pressed(actions.noclip,Right);
    const auto left=VrGlovePose(input.PoseState(actions.handPose,0),0);
    const auto& right=input.PoseState(actions.aimPose,Right);
    const auto& turn=input.State(actions.turn);
    const auto stick=turn.vector[Right];
    const bool neutral=turn.active[Right]&&std::hypot(stick.x,stick.y)<=Neutral;
    const bool canPoint=!diveLamp_&&input.focused&&right.tracked&&(organicInside_||rightTool_==RightHandTool::Empty)&&left;
    const auto grab=actions.grab;
    if(canPoint)UpdatePointer(right,PhosphorOrbitModel(*left));
    else{
        display_.hover=OrbitControl::None;
        display_.pointer.reset();
    }
    if(!canPoint||!input.Down(grab,Right))Drop();
    if(canPoint&&input.Pressed(grab,Right)&&display_.hover!=OrbitControl::None){
        display_.locked=display_.hover;
        HapticEvent(display_.locked==OrbitControl::Aux?HapticAction::ToolAux:display_.locked==OrbitControl::Set?HapticAction::ToolPush:HapticAction::ToolClick);
        ResetDirection(neutral);
        awaitNeutral_=false;
        if(display_.locked==OrbitControl::Aux&&!display_.buildingPage&&!display_.plasterPage){
            if(shell_.IsHapticActions())haptics_.Mute(shell_.Cursor());else shell_.NextView();
        }
    }
    // A held Orbit control owns the click before equip / noclip can see it.
    if(!organicInside_&&input.focused&&input.Pressed(marineTools_?actions.vehicleRearBrake:actions.equipRightTool,Right)&&
       !(click&&display_.locked!=OrbitControl::None)){
        CycleRightHand();
    }
    if(urbanEnabled_&&rightTool_==RightHandTool::Urban&&!organicInside_){
        display_.urbanPage=true;
        if(!input.focused||!turn.active[Right]){urbanDirection_=0;urbanNeutral_=false;return true;}
        if(neutral){urbanDirection_=0;urbanNeutral_=true;return true;}
        // Direct detents; dead zone + neutral latch prevent a drifting stick
        // from selecting a different recipe on equip. Vertical jumps one category.
        const int direction=std::abs(stick.x)>=std::abs(stick.y)?
            (stick.x>.62f?1:stick.x<-.62f?-1:0):(stick.y>.68f?16:stick.y<-.68f?-16:0);
        if(urbanNeutral_&&direction!=0){
            const bool fresh=direction!=urbanDirection_;
            if(fresh||input.time>=urbanRepeat_){
                if(fresh)urbanHeldSince_=input.time;
                urbanDirection_=direction;
                const double hold=input.time-urbanHeldSince_;
                const int count=int(Buildings::Urban::Count);
                urbanRecipe_=uint32_t((int(urbanRecipe_)-1+direction+count)%count+1);
                RefreshUrban();HapticEvent(HapticAction::ToolAdjust);
                urbanRepeat_=input.time+(fresh?.45:hold>1.4?.10:.22);
            }
        }
        return true;
    }
    display_.urbanPage=false;
    if(display_.locked!=OrbitControl::None){
        // Stick click never navigates ORBIT, but is still consumed here
        // so it cannot leak into noclip or weapon equip.
        if(display_.locked==OrbitControl::Aux)return true;
        if(click&&shell_.IsHapticActions()&&display_.locked==OrbitControl::Select){haptics_.Mute(shell_.Cursor());return true;}
        if(turn.active[Right])ReadGesture(stick,input.time);
        else ResetDirection();
        return true;
    }
    const bool consume=awaitNeutral_;
    if(input.focused&&neutral)awaitNeutral_=false;
    return consume;
}

void OrbitTool::ReadPauseInput(const FrameInput& input){
    steps_=0;display_.hover=OrbitControl::None;display_.pointer.reset();
    if(!PauseOpen()||!input.focused){ResetDirection();pauseArmed_=false;return;}
    const auto& a=StandardVrActions();
    const auto& turn=input.State(a.turn);const auto stick=turn.vector[Right];
    const bool neutral=turn.active[Right]&&std::hypot(stick.x,stick.y)<=Neutral;
    if(!pauseArmed_){
        display_.locked=OrbitControl::None;
        if(neutral){pauseArmed_=true;ResetDirection(true);}
        return;
    }
    if(input.Pressed(a.shuttle,Right)||input.Pressed(a.quit,0u)){
        Navigate(Direction::Left);Drop();pauseArmed_=false;pauseControl_=OrbitControl::None;
        return;
    }
    if(input.Pressed(a.vehicleRearBrake,Right)){
        if(shell_.Level()<3){Navigate(Direction::Right);display_.locked=OrbitControl::None;}
        else{display_.locked=OrbitControl::Set;steps_=1;HapticEvent(HapticAction::ToolSet);}
        ResetDirection();pauseArmed_=false;pauseControl_=OrbitControl::None;return;
    }
    if(input.Pressed(a.primary,0u)){ // Y remains capture, including in pause.
        if(shell_.Level()==3){display_.locked=OrbitControl::Set;steps_=-1;}
        ResetDirection();pauseArmed_=false;pauseControl_=OrbitControl::None;return;
    }
    if(input.Pressed(a.gravity,0u)){
        if(shell_.IsHapticActions())haptics_.Mute(shell_.Cursor());
        else shell_.NextView();
        HapticEvent(HapticAction::ToolAux);ResetDirection();pauseArmed_=false;
        pauseControl_=OrbitControl::None;display_.locked=OrbitControl::None;return;
    }
    if(!turn.active[Right]){ResetDirection();pauseArmed_=false;return;}
    if(neutral){ResetDirection(true);pauseControl_=OrbitControl::None;display_.locked=OrbitControl::None;return;}
    if(pauseControl_==OrbitControl::None){
        const float x=std::abs(stick.x),y=std::abs(stick.y);
        if(std::max(x,y)<DirectionEnter||std::max(x,y)<DirectionDominance*std::min(x,y))return;
        pauseControl_=shell_.Level()==3&&x>y?OrbitControl::Adjust:OrbitControl::Select;
    }
    display_.locked=pauseControl_;
    ReadGesture(stick,input.time);
    if(!PauseOpen()){Drop();pauseArmed_=false;pauseControl_=OrbitControl::None;}
}

std::optional<float> OrbitTool::UserValue(OrbitFeature feature)const{
    if(IsShuttleTool(feature))return std::nullopt;
    auto value=profile_.Get(feature);
    if(feature==OrbitFeature::DlssScale&&value&&*value<1.f&&dlssMinimum_>0.f)
        value=std::clamp(*value,dlssMinimum_,dlssMaximum_);
    return value;
}

void OrbitTool::Refresh(const DlssScaleControl& dlss,const RenderingOptions& options,
                        const RenderingState& rendered,const AtmosphereSettings& atmosphere){
    if(dlss.minimum>0.f&&dlss.minimum<=dlss.maximum){
        dlssMinimum_=dlss.minimum;
        dlssMaximum_=dlss.maximum;
    }
    display_.features.reset();
    std::array<OrbitFeature,OrbitFeatureCount> active{};
    uint32_t count=0,selected=0;
    for(uint32_t i=1;i<uint32_t(OrbitFeature::Count);++i){
        const auto feature=OrbitFeature(i);
        if(feature==OrbitFeature::RetiredGrassFootScale)continue;
        const bool enabled=feature==OrbitFeature::HumanGhosts?atmosphere.betaDayNight:feature==OrbitFeature::ImmersionActive?false:IsImmersionFeature(feature)?immersionAvailable_:feature==OrbitFeature::ForestAltitudeRatio?atmosphere.betaDayNight:IsShuttleTool(feature)?shuttle_!=nullptr:feature==OrbitFeature::ExitVehicle?true:(feature==OrbitFeature::OrganicCrystals||feature==OrbitFeature::OrganicFog||IsPortalFilm(feature))?atmosphere.organicPortalEnabled:(feature==OrbitFeature::ShaderReordering||IsMicroChoice(feature))?true:Definition(feature).vehicle?VehicleSettings(feature)!=nullptr:feature>=OrbitFeature::WeatherRadius?atmosphere.betaDayNight:
            Definition(feature).exterior?atmosphere.forestAtmosphere:
            feature==OrbitFeature::FogDensity?atmosphere.radius>0.f:
            feature==OrbitFeature::DlssScale?logo_:IsGraphicsChoice(feature)||
            (atmosphere.membrane&&atmosphere.radius>0.f);
        if(!enabled)continue;
        if(feature==display_.selected)selected=count;
        active[count++]=feature;
        display_.features|=OrbitFeatureBit(feature);
    }
    // The selected leaf, not the former flat-list cursor, owns all live operations.
    const auto* entry=shell_.CurrentEntry();
    display_.selected=entry&&KnownFeature(entry->feature)&&
        (display_.features&OrbitFeatureBit(entry->feature)).any()?entry->feature:OrbitFeature::None;
    display_.rows=display_.rowsHigh=0u;
    const uint32_t first=std::min(selected,count>OrbitVisibleRows?count-OrbitVisibleRows:0u);
    for(uint32_t i=0;i<OrbitVisibleRows&&first+i<count;++i){
        // Legacy rows are only five bits; the current menu uses shellRows.
        if(uint32_t(active[first+i])>=32u)continue;
        if(i<6u)display_.rows|=uint32_t(active[first+i])<<(5u*i);
        else display_.rowsHigh|=uint32_t(active[first+i])<<(5u*(i-6u));
    }

    display_.rangeKnown=false;
    display_.value=display_.liveMark=display_.factoryMark=0.f;
    display_.userMark=-1.f;
    display_.setTravel=0.f;
    display_.graphicsText={};
    if(display_.selected==OrbitFeature::None)return;
    const auto feature=display_.selected;
    const auto& setting=Definition(feature);
    if(feature==OrbitFeature::SkyMode){
        constexpr const char* names[]={"CYCLE","JOUR","NUIT","NUIT NOIRE","FIGE"};
        const int i=std::clamp(int(std::lround(atmosphere.skyMode)),0,4);
        display_.value=float(i);display_.liveMark=float(i)*.25f;display_.rangeKnown=true;
        display_.graphicsText[0]=PackOrbitText(names[i]);return;
    }
    if(feature==OrbitFeature::HumanGhosts||feature==OrbitFeature::BarkSpom){
        const bool on=feature==OrbitFeature::BarkSpom?atmosphere.barkSpom>.5f:profile_.Effective(feature).value_or(0.f)>.5f;
        display_.value=display_.liveMark=on?1.f:0.f;display_.rangeKnown=true;
        display_.graphicsText[0]=PackOrbitText(on?"ENABLE":"DISABLE");
        return;
    }
    if(IsImmersionFeature(feature)){
        const auto live=ImmersionValue(feature),factory=ImmersionFactory(feature);
        if(!live||!factory)return;
        const auto normalize=[&](float x){return std::clamp((x-setting.minimum)/(setting.maximum-setting.minimum),0.f,1.f);};
        display_.rangeKnown=true;display_.value=*live;
        display_.liveMark=normalize(*live);display_.factoryMark=normalize(*factory);
        if(const auto user=UserValue(feature)){
            display_.userMark=normalize(*user);
            if(immersionActive_==ImmersionMode(feature)&&std::abs(*live-*user)<=SameStep)display_.setTravel=.17f;
        }
        return;
    }
    if(feature==OrbitFeature::ForestAltitudeRatio){
        const auto i=std::min(shell_.View(),5u);const auto& curve=atmosphere.forestAltitude;
        const auto normalize=[&](float v){return ForestAltitudeCurve::IsAltitude(i)?v/120.f:ForestAltitudeCurve::Encode(v);};
        display_.value=curve.values[i];display_.liveMark=normalize(display_.value);
        display_.factoryMark=normalize(ForestAltitudeCurve{}.values[i]);display_.rangeKnown=true;
        if(const auto v=profile_.Get(OrbitFeature(uint32_t(feature)+i)))display_.userMark=normalize(*v);
        return;
    }
    if(IsShuttleTool(feature)&&shuttle_){
        const unsigned i=ShuttleIndex(feature);
        const auto normal=[&](float x){return std::clamp((x-setting.minimum)/(setting.maximum-setting.minimum),0.f,1.f);};
        const float value=i==30u?(GetTickCount64()<shuttleFactoryUntil_?1.f:0.f):float(shuttle_->ToolValue(i));
        display_.value=value;display_.liveMark=normal(value);
        display_.factoryMark=normal(float(shuttle_->ToolFactory(i)));
        display_.rangeKnown=true;
        return;
    }
    const bool scaling=feature==OrbitFeature::DlssScale;
    const float minimum=scaling?dlssMinimum_:setting.minimum;
    const float maximum=setting.maximum;
    const bool discrete=IsGraphicsChoice(feature);
    const float factory=feature==OrbitFeature::ExitVehicle?float(VehicleInteraction::ExitDefaultMs):setting.vehicle?VehicleFactory(feature).*setting.vehicle:setting.exterior?FactoryAtmosphere.*setting.exterior:setting.member?FactoryFilm.*setting.member:scaling?1.f:
        discrete?(IsMicroChoice(feature)?MicroFactory(feature):feature==OrbitFeature::Antialiasing?float(factoryAntialiasing_):feature==OrbitFeature::SolarVisibility?1.f:0.f):factoryFog_;
    const float live=feature==OrbitFeature::ExitVehicle?float(VehicleInteraction::ExitMilliseconds()):setting.vehicle?VehicleSettings(feature)->*setting.vehicle:setting.exterior?atmosphere.*setting.exterior:setting.member?atmosphere.film.*setting.member:
        scaling?pendingDlss_.value_or(dlss.value):discrete?GraphicsChoice(feature,options):atmosphere.density;
    if(setting.exterior&&(!setting.appearance||feature==OrbitFeature::WeatherRain||feature==OrbitFeature::WeatherSnow))display_.graphicsText[0]=PackOrbitText(live>0.f?"ON":"OFF");
    if(feature==OrbitFeature::MoonTint)display_.graphicsText[0]=PackOrbitText(live<.025f?"CENDRE":live>.975f?"BLEU PALE":"CENDRE BLEU");
    if(discrete){
        auto applied=GraphicsChoiceLabel(feature,GraphicsChoice(feature,rendered.applied));
        if(rendered.dlss==DlssRenderStatus::Pending)applied="EN ATTENTE";
        else if(feature==OrbitFeature::Antialiasing&&rendered.msaa4AllocationFailed)
            applied="MSAA MEMOIRE";
        if(feature==OrbitFeature::ShaderReordering){
            if(!rendered.serSupported)applied="INDISPONIBLE";
            else if(live>0.f&&!rendered.applied.shaderReordering)applied="EN ATTENTE";
            else if(live==0.f&&rendered.solarRayGenActive)applied="REF RAYGEN";
        }
        display_.graphicsText[0]=PackOrbitText(GraphicsChoiceLabel(feature,live));
        display_.graphicsText[1]=PackOrbitText(applied);
    }else if(scaling){
        display_.graphicsText[0]=PackOrbitText(std::to_string(std::lround(100.f*live))+"%");
        auto status=DlssStatusLabel(rendered.dlss);
        display_.graphicsText[1]=PackOrbitText(status);
        const auto dimensions=[](uint32_t width,uint32_t height){
            return width&&height?std::to_string(width)+"X"+std::to_string(height):std::string("-");
        };
        display_.graphicsText[2]=PackOrbitText(dimensions(rendered.width,rendered.height));
        display_.graphicsText[3]=PackOrbitText(dimensions(rendered.outputWidth,rendered.outputHeight));
    }
    const auto user=UserValue(feature);
    auto normalize=[&](float v){return maximum>minimum?std::clamp((v-minimum)/(maximum-minimum),0.f,1.f):0.f;};
    const bool percent=(setting.exterior&&feature!=OrbitFeature::TreeDensity&&feature!=OrbitFeature::Mg2PixelError&&feature!=OrbitFeature::MossRelief&&feature!=OrbitFeature::FernReach&&!RawPortalValue(feature)&&feature!=OrbitFeature::FireflyMemory&&feature!=OrbitFeature::WeatherRadius&&feature!=OrbitFeature::ForestFogAltitude&&feature!=OrbitFeature::AudioTail&&feature!=OrbitFeature::SkyHour&&feature!=OrbitFeature::FlyHeight&&feature!=OrbitFeature::MicroFireflyRange&&feature!=OrbitFeature::MicroTailRange&&feature!=OrbitFeature::FireflySurfaceRadius&&feature!=OrbitFeature::FireflyFogRadius&&feature!=OrbitFeature::FireflySurfaceGain&&feature!=OrbitFeature::FireflyFogGain&&!(feature>=OrbitFeature::TreeReach&&feature<=OrbitFeature::FruitMax))||scaling||feature==OrbitFeature::Opacity||feature==OrbitFeature::Glitter||
        feature==OrbitFeature::WaveStrength;
    const float magnitude=setting.exterior?std::abs(live):live;
    display_.value=percent?100.f*magnitude:magnitude;
    display_.rangeKnown=!scaling||(minimum>0.f&&maximum>minimum);
    display_.liveMark=normalize(magnitude);
    display_.factoryMark=normalize(setting.exterior?std::abs(factory):factory);
    if(user){
        display_.userMark=normalize(setting.exterior?std::abs(*user):*user);
        if(std::abs(live-*user)<=SameStep)display_.setTravel=.17f;
    }
}

void OrbitTool::SetBuilding(BuildingSession* building){
    if(building_==building)return;
    building_=building;
    joint_.reset();shown_={};shownRevision_=0;
}
void OrbitTool::SetOrganicContext(bool inside){
    if(organicInside_==inside)return;
    organicInside_=inside;Suspend();steps_=0;
    shell_.SetPauseAvailable(pauseEnabled_&&!inside);
    display_.buildingPage=display_.plasterPage=false;
    ClearBuildingContext();
    if(inside)display_.buildingText={PackOrbitText("DANS LE PORTAIL")};
}
void OrbitTool::ClearBuildingContext(){
    joint_.reset();shown_={};shownRevision_=0;
    display_.jointPreview=false;
    if(display_.buildingPage||display_.plasterPage)steps_=0;
    display_.buildingText={PackOrbitText("HORS EDIFICE")};
}
void OrbitTool::BuildingContext(const FrameInput& input){
    if(!building_)return;
    using namespace Buildings;
    const auto target=building_->Locate(input.head.p);
    const auto revision=building_->Plan().revision;
    const auto scope=Scope(scope_);
    const bool same=target.inside==shown_.inside&&revision==shownRevision_&&
        (scope==Scope::Building||target.level==shown_.level)&&
        (scope!=Scope::Room||target.room==shown_.room);
    if(steps_&&display_.locked==OrbitControl::Color&&steps_>0){
        const bool wasBuilding=display_.buildingPage;
        const bool wasPlaster=display_.plasterPage;
        display_.buildingPage=!wasBuilding&&!wasPlaster;
        display_.plasterPage=wasBuilding;
        joint_.reset();
        steps_=0;
    }else if(display_.plasterPage){
        if(jointRevision_!=revision||input.insideSphere!=0u)joint_.reset();
        jointRevision_=revision;
        const auto& aim=input.PoseState(StandardVrActions().aimPose,1);
        if(display_.locked==OrbitControl::None&&display_.hover==OrbitControl::None&&
           aim.tracked&&input.focused&&rightTool_==RightHandTool::Empty&&input.insideSphere==0u)
            if(const auto* hit=building_->Inspect(aim.pose))joint_=*hit;
        if(steps_&&display_.locked==OrbitControl::Adjust)
            patchQuality_=std::clamp(patchQuality_+steps_,1,3);
        if(steps_&&joint_&&display_.locked==OrbitControl::Set)
            building_->Repair(joint_->id,joint_->kind,PatchQuality(patchQuality_),jointRevision_);
        steps_=0;
        auto& text=display_.buildingText;
        text[0]=PackOrbitText("PLATRIER");
        text[1]=PackOrbitText(joint_?(joint_->kind==JointKind::PartitionFacade?"JOINT OUVERT":"RECOUVREMENT"):"VISER UN JOINT");
        text[2]=PackOrbitText(joint_?(joint_->approved?"JOINT CANNE":std::to_string(building_->JointCount(joint_->kind))+" JOINTS LIBRES"):"");
        constexpr std::array quality{"TRIANGLES MIN","COMPROMIS 80-20","REALISME MAX"};
        text[3]=PackOrbitText(quality[patchQuality_-1]);
        text[4]=PackOrbitText(joint_&&!joint_->approved?"S : VALIDER":"");
        text[5]=PackOrbitText(building_->Status());
        display_.jointPreview=joint_.has_value();
        if(joint_){
            std::array<XMFLOAT2,16> projected;
            float left=0.f,right=0.f,bottom=0.f,top=0.f;
            for(unsigned box=0;box<2;++box)for(unsigned i=0;i<8;++i){
                const auto& b=joint_->sources[box];
                const float x=((i&1u)?b.hi.x:b.lo.x)-joint_->seam.lo.x;
                const float y=((i&2u)?b.hi.y:b.lo.y)-joint_->seam.lo.y;
                const float z=((i&4u)?b.hi.z:b.lo.z)-joint_->seam.lo.z;
                const XMFLOAT2 p{.76f*x-.66f*z,-.83f*y+.32f*(x+z)};
                projected[box*8+i]=p;
                left=std::min(left,p.x);right=std::max(right,p.x);
                bottom=std::min(bottom,p.y);top=std::max(top,p.y);
            }
            const float scale=std::min(186.f/std::max(.01f,right-left),217.f/std::max(.01f,top-bottom));
            auto place=[&](XMFLOAT2 p){return XMFLOAT2{484.f+(p.x-(left+right)*.5f)*scale,
                147.f+(p.y-(bottom+top)*.5f)*scale};};
            for(unsigned i=0;i<8;++i){
                const auto a=place(projected[i]),b=place(projected[8+i]);
                display_.jointWire[i]={a.x,a.y,b.x,b.y};
            }
        }
        return;
    }else if(steps_&&display_.buildingPage){
        const int direction=steps_>0?1:-1;
        if(display_.locked==OrbitControl::Adjust)operation_=std::clamp(operation_+direction,0,4);
        if(display_.locked==OrbitControl::Set){
            if(operation_==3)variantStep_=std::clamp(variantStep_+direction,1,99);
            else if(same&&target.inside){
                if(operation_==4)building_->FixRoom(target);
                else building_->Request({target,scope,Action(operation_),variantStep_,revision});
            }
        }
        if(display_.locked!=OrbitControl::Color)steps_=0;
    }
    shown_=target;shownRevision_=revision;
    auto& text=display_.buildingText;
    text[0]=PackOrbitText(target.inside?std::string("OASIS ")+building_->Definition().letter:"HORS EDIFICE");
    text[1]=PackOrbitText(target.inside?(target.level<0?"ETAGE B1":"ETAGE "+std::to_string(target.level)):"ETAGE -");
    const auto room=target.room&&target.room<BathroomTarget?
        " "+std::to_string(target.room&0xffffu):std::string{};
    text[2]=PackOrbitText(std::string(building_->RoomLabel(target))+room);
    constexpr std::array scopes{"SALLE","ETAGE","EDIFICE"};
    constexpr std::array operations{"REGENERER","CANNER","DECANNER","VARIANTE","FIX-ROOM"};
    text[3]=PackOrbitText(std::string(scopes[scope_])+
        (building_->Plan().Locked(Scope(scope_),target)?" / BLOQUE":""));
    text[4]=PackOrbitText(std::string(operations[operation_])+
        ((operation_==0||operation_==3)?" "+std::to_string(variantStep_):""));
    text[5]=PackOrbitText(building_->Status().empty()?
        (operation_==4?"S : CORRIGER SALLE":"S POUR APPLIQUER"):building_->Status());
}


void OrbitTool::OpenEditorPage(){
    const auto* group=shell_.CurrentGroup();const auto* entry=shell_.CurrentEntry();
    if(!group||!entry)return;
    if(!building_||organicInside_)return;
    const std::string_view category=group->label;
    if(category=="BUILDING"){
        display_.buildingPage=true;display_.plasterPage=false;
        const auto i=shell_.Cursor();
        if(i<3u)scope_=int(i);
        else operation_=int(i-3u);
    }else if(category=="PLASTER"){
        display_.buildingPage=false;display_.plasterPage=true;joint_.reset();
    }
}

void OrbitTool::RecordFrame(Graphics& graphics,const XRFrame& frame,float renderCpuMs,uint64_t residentCount){
    const auto& input=frame.input;
    playerValid_=frame.headValid;
    if(frame.headValid)playerPosition_=input.head.p;
    residentCount_=residentCount;
    physicalWeather_=input.weatherPhysicalIntensity;
    const auto wind=Weather::MeanWind(physicalWeather_,input.weatherTime);
    windSpeed_=Weather::Len(wind);
    if(!frame.submitted||frame.captureOnly)return;
    cameraInstances_=frame.cameraInstances;cameraTiles_=frame.cameraTiles;
    forestTriangles_=frame.forestTriangles;forestClusters_=frame.forestClusters;
    if(mg2Review_){
        const auto m=graphics.GetMg2ClusterStatus();const auto r=graphics.GetRenderingState();
        mg2BlasBuilt_=m.blasBuilt;mg2BlasReused_=m.blasReused;mg2ClasBuilt_=m.clasBuilt;mg2ClasReused_=m.clasReused;
        mg2Registry_=m.registryInstances;mg2Variants_=m.variants;mg2RaySlots_=r.dxrRaySlots;
        mg2PtlasCapacity_=r.ptlasCapacity;mg2PtlasWrites_=r.ptlasWrites;mg2PtlasActive_=r.ptlasActive;
        mg2RetireBacklog_=m.retireBacklog;mg2Publications_=m.publications;mg2Pending_=r.dxrForestBuildPending;mg2AgeMs_=m.generationAgeMs;
        mg2Failed_=std::string_view(m.lastFailure)!="aucune";
        reviewCurrent_={m.publishedBlas,m.publishedClusterRefs,r.dxrRaySlots,frame.forestTriangles};
        for(size_t i=0;i<reviewCurrent_.size();++i)reviewPeak_[i]=std::max(reviewPeak_[i],reviewCurrent_[i]);
        const auto stamp=QpcCounter();
        if(!reviewSampleAt_){reviewSampleAt_=stamp;reviewPrevious_=reviewCurrent_;}
        else if(const double seconds=QpcSeconds(stamp-reviewSampleAt_);seconds>=1.){
            for(size_t i=0;i<reviewCurrent_.size();++i)
                reviewRate_[i]=int64_t(std::llround((double(reviewCurrent_[i])-double(reviewPrevious_[i]))/seconds));
            reviewPrevious_=reviewCurrent_;reviewSampleAt_=stamp;
        }
    }
    display_.shellSky=frame.orbitSky;
    const auto gpu=graphics.GetOrbitGpuMetrics();
    gpuLatest_=organicInside_?XMFLOAT4{-1.f,-1.f,-1.f,0.f}:XMFLOAT4{gpu.frameSpanMs,gpu.directMs,gpu.computeMs,0.f};
    gpuPeak_.x=std::max(gpuPeak_.x,gpuLatest_.x);gpuPeak_.y=std::max(gpuPeak_.y,gpuLatest_.y);gpuPeak_.z=std::max(gpuPeak_.z,gpuLatest_.z);
    const auto now=QpcCounter();
    const float interval=lastSubmit_?float(1000.*QpcSeconds(now-lastSubmit_)):-1.f;
    lastSubmit_=now;
    display_.shellTelemetry={interval,renderCpuMs,physicalWeather_,windSpeed_};
    peakInterval_=std::max(peakInterval_,interval);peakRender_=std::max(peakRender_,renderCpuMs);
    if(!binStart_)binStart_=now;
    else ++submittedInBin_;
    const double binSeconds=QpcSeconds(now-binStart_);
    if(binSeconds<.25)return;
    const auto metrics=graphics.GetMetrics();
    vramUsed_=metrics.vramUsed;vramBudget_=metrics.vramBudget;
    history_[historyNext_]={peakInterval_,peakRender_,historyMark_?1.f:0.f,physicalWeather_};
    gpuPeak_.w=float(double(submittedInBin_)/binSeconds);
    submittedInBin_=0;
    gpuHistory_[historyNext_]=gpuPeak_;gpuPeak_={-1.f,-1.f,-1.f,0.f};
    historyNext_=(historyNext_+1u)%unsigned(history_.size());
    historyCount_=std::min(historyCount_+1u,unsigned(history_.size()));
    peakInterval_=peakRender_=-1.f;historyMark_=false;binStart_=now;
    if(bigRed_){bigRedHistory_[bigRedNext_]=bigRedTelemetry_.running?bigRedTelemetry_.rpm:0.f;bigRedNext_=(bigRedNext_+1u)%40u;bigRedCount_=std::min(40u,bigRedCount_+1u);}
    if(bike_){bikeHistory_[bikeNext_]=bikeTelemetry_.running?bikeTelemetry_.rpm:0.f;bikeNext_=(bikeNext_+1u)%40u;bikeCount_=std::min(40u,bikeCount_+1u);}
    const unsigned pad=unsigned(history_.size())-historyCount_;
    for(unsigned i=0;i<pad;++i){display_.shellHistory[i]={-1.f,-1.f,0.f,-1.f};display_.shellGpuHistory[i]={-1.f,-1.f,-1.f,-1.f};}
    for(unsigned i=0;i<historyCount_;++i){
        const auto j=(historyNext_+unsigned(history_.size())-historyCount_+i)%unsigned(history_.size());
        display_.shellHistory[pad+i]=history_[j];display_.shellGpuHistory[pad+i]=gpuHistory_[j];
    }
}

void OrbitTool::RefreshHaptics(){
    const bool actions=shell_.IsHapticActions();const auto row=shell_.Cursor();
    const auto first=std::min(row,shell_.Count()>OrbitVisibleRows?shell_.Count()-OrbitVisibleRows:0u);
    display_.shellMeta={3u,row-first,shell_.View(),shell_.ViewCount()};
    display_.shellContext={8u,actions?0u:3u,1u|(display_.locked==OrbitControl::Aux?2u:0u),0u};
    display_.shellRows={};display_.shellInfo={};display_.shellRight={};
    auto info=[&](int i,std::string_view s){display_.shellInfo[i]=PackOrbitText(s);};
    auto right=[&](int i,std::string_view s){display_.shellRight[i]=PackOrbitText(s);};
    for(unsigned i=0;i<OrbitVisibleRows&&first+i<shell_.Count();++i){const auto j=first+i;
        if(actions){const auto& b=haptics_.Binding(j);std::string label=HapticActions[j].label;if(!haptics_.Connected(j))label="?"+label;else if(!b.gain||!b.preset)label="-"+label;display_.shellRows[i]=PackOrbitText(label);}
        else if(!shell_.IsHapticOutput()){const int id=haptics_.PresetAt(j);display_.shellRows[i]=PackOrbitText(id?haptics_.Name(id):"+ NEW PRESET");}
    }
    if(shell_.IsHapticOutput()){
        static constexpr const char* names[]={"BACKEND","TEST LEFT","TEST RIGHT","TEST BOTH"};
        for(unsigned i=0;i<4;++i)display_.shellRows[i]=PackOrbitText(names[i]);
        info(0,names[row]);info(1,row==0?"ADJUST LIVE":"SET UP TO TEST");
        info(2,row==0?"SET SAVES":"250 MS CORE");
        info(3,row==0?(haptics_.Backend()?"CORE":"AUTO"):"READY");
        right(0,"TEST AMPLITUDE");right(1,"100%");right(2,"BACKEND");right(3,haptics_.Backend()?"CORE":"AUTO");
        return;
    }
    if(actions){const auto& b=haptics_.Binding(row);info(0,HapticActions[row].label);info(1,"SET +/- PRESET");info(2,haptics_.Connected(row)?"RS MUTE / >GROUP":"NOT WIRED / >GRP");info(3,std::to_string(b.gain)+"%");right(0,"PRESET");right(1,haptics_.Name(b.preset));right(2,"INTENSITY");right(3,std::to_string(b.gain)+"%");display_.rangeKnown=true;display_.liveMark=.01f*b.gain;display_.factoryMark=.01f*HapticActions[row].gain;display_.shellContext.w=1u;return;}
    const auto id=haptics_.PresetAt(row);const auto* preset=haptics_.Preset(id);
    if(!preset){info(0,"NEW PRESET");info(1,"SET UP TO ADD");return;}
    const auto& s=preset->segments[std::min(hapticSegment_,unsigned(preset->count-1))];
    const unsigned mode=shell_.View();static constexpr const char* labels[]={"WAVE","START HZ","END HZ","DURATION MS","ATTACK MS","DECAY MS","SUSTAIN %","RELEASE MS","LEVEL %","SEGMENT","SEG COUNT","REPEATS","GAP MS","NAME POS","NAME CHAR","TEST L/R/B","COPY / DELETE"};
    info(0,preset->name);info(1,labels[mode]);info(2,"ADJUST / SET");right(0,"SEG "+std::to_string(hapticSegment_+1)+"/"+std::to_string(preset->count));right(1,std::to_string(preset->Duration())+" MS");right(2,labels[mode]);
    std::string value;static constexpr const char* waves[]={"SINE","TRIANGLE","SQUARE","NOISE"};
    if(mode==0)value=waves[s.v[0]];else if(mode<9)value=std::to_string(s.v[mode]);else if(mode==9)value=std::to_string(hapticSegment_+1);else if(mode==10)value=std::to_string(preset->count);else if(mode==11)value=std::to_string(preset->repeats);else if(mode==12)value=std::to_string(preset->gap);else if(mode==13)value=std::to_string(hapticNamePos_+1);else if(mode==14)value=std::string(1,hapticNamePos_<preset->name.size()?preset->name[hapticNamePos_]:' ');else if(mode==15)value=hapticPreviewHand_==0?"LEFT":hapticPreviewHand_==1?"RIGHT":"BOTH";else value="UP COPY / DN DEL";
    info(3,value);right(3,value);
    for(unsigned i=0;i<40;++i){const float t=float(preset->Duration())*i/39.f;display_.shellVehicleGraph[i]={preset->Signal(t),preset->Envelope(t),0,0};}
    display_.shellContext.z|=256u;
}
void OrbitTool::EditHaptics(){
    if(!steps_)return;const int step=steps_>0?1:-1;const auto row=shell_.Cursor();
    if(shell_.IsHapticOutput()){
        if(display_.locked==OrbitControl::Adjust){
            if(row==0)haptics_.SetBackend(haptics_.Backend()+step);
        }else if(display_.locked==OrbitControl::Set){
            if(row>=1&&step>0)hapticProbe_=int(row);
            else if(row==0&&step<0)haptics_.SetBackend(1);
            haptics_.FlushDue(true);
        }
    }else if(shell_.IsHapticActions()){
        if(display_.locked==OrbitControl::Adjust)haptics_.Gain(row,step*5);
        else if(display_.locked==OrbitControl::Set)haptics_.Bind(row,step);
    }else{
        const auto id=haptics_.PresetAt(row);auto* p=haptics_.EditPreset(id);const auto m=shell_.View();
        if(display_.locked==OrbitControl::Set){
            if(!p&&step>0){if(haptics_.New())shell_.SetHapticCounts(haptics_.PresetCount()+1,unsigned(HapticActions.size()));}
            else if(p&&m==15&&step>0)hapticPreview_=id;
            else if(p&&m==16){if(step>0)haptics_.New(id);else haptics_.Delete(id);shell_.SetHapticCounts(haptics_.PresetCount()+1,unsigned(HapticActions.size()));hapticSegment_=0;}
            haptics_.FlushDue(true);
        }else if(p&&display_.locked==OrbitControl::Adjust){
            auto& s=p->segments[std::min(hapticSegment_,unsigned(p->count-1))];
            if(m<9)s.Set(m,s.v[m]+step*(m==0?1:(m==3||m==4||m==5||m==7)&&s.v[m]<100?1:5));
            else if(m==9)hapticSegment_=unsigned(std::clamp(int(hapticSegment_)+step,0,p->count-1));
            else if(m==10){p->count=std::clamp(p->count+step,1,8);hapticSegment_=std::min(hapticSegment_,unsigned(p->count-1));}
            else if(m==11)p->repeats=std::clamp(p->repeats+step,1,6);
            else if(m==12)p->gap=std::clamp(p->gap+step*10,0,2000);
            else if(m==13)hapticNamePos_=unsigned(std::clamp(int(hapticNamePos_)+step,0,15));
            else if(m==14){static const std::string alphabet=" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";p->name.resize(std::max(p->name.size(),size_t(hapticNamePos_+1)),' ');auto pos=alphabet.find(p->name[hapticNamePos_]);if(pos==alphabet.npos)pos=0;p->name[hapticNamePos_]=alphabet[(int(pos)+step+int(alphabet.size()))%alphabet.size()];}
            else if(m==15)hapticPreviewHand_=(hapticPreviewHand_+step+3)%3;
            if(m!=9&&m!=13&&m!=15&&m!=16)haptics_.Changed();
        }
    }steps_=0;
}
void OrbitTool::RefreshShell(const AtmosphereSettings& atmosphere){
    if(shell_.HapticLeaf()&&!display_.buildingPage&&!display_.plasterPage){RefreshHaptics();return;}
    using namespace OrbitPreview;
    const auto* entry=shell_.CurrentEntry();
    const auto* group=shell_.CurrentGroup();
    const auto root=shell_.RootIndex();
    const auto feature=display_.selected;
    const bool connected=entry&&KnownFeature(entry->feature)&&entry->feature==feature;
    const auto first=std::min(shell_.Cursor(),shell_.Count()>OrbitVisibleRows?shell_.Count()-OrbitVisibleRows:0u);
    display_.shellMeta={shell_.Level(),shell_.Cursor()-first,shell_.View(),shell_.ViewCount()};
    const bool reviewQueues=mg2Review_&&feature==OrbitFeature::Mg2PixelError&&shell_.View()==1u;
    const bool gpuGraph=reviewQueues||(root==0u&&group&&std::string_view(group->label)=="GPU"&&(!entry||std::string_view(entry->label)!="VRAM"));
    const bool splitGpu=reviewQueues||(gpuGraph&&entry&&std::string_view(entry->label)=="DIRECT COMPUTE");
    const bool skyPanel=root==2u&&group&&std::string_view(group->label)=="SKY";
    const uint32_t entryFlags=(gpuGraph?16u:0u)|(splitGpu?32u:0u)|(skyPanel?64u:0u)|(entry?(1u|(uint32_t(entry->feature)<<8u)):0u)|
        (display_.locked==OrbitControl::Aux?2u:0u)|(connected?4u:0u)|(historyCount_?8u:0u);
    display_.shellContext={root,uint32_t(shell_.Kind()),entryFlags,connected&&display_.rangeKnown?1u:0u};
    display_.shellRows={};display_.shellInfo={};display_.shellRight={};
    // This shared graph payload is otherwise exclusively used by VEHICLES.
    for(unsigned i=0;i<OrbitVisibleRows&&first+i<shell_.Count();++i)
        display_.shellRows[i]=PackOrbitText(shell_.Label(first+i));
    display_.shellInfo[0]=PackOrbitText(entry?entry->label:group?group->label:shell_.CurrentRoot().label);
    display_.shellInfo[1]=PackOrbitText(entry?entry->detail:
        root==0?"MESURES RENDU":root==1?"IMAGE ET GPU":root==2?"MONDE EXTERIEUR":root==4?"MICROFAUNE":root==5?"MECANIQUE":root==6?"FLORE / FPS LIVE":root==7?"COMMANDES JOUEUR":root==9?"ECHELLE PERCUE":"OBJETS DU MONDE");
    display_.shellInfo[2]=PackOrbitText(entry?entry->hint:
        shell_.Count()==0?"VIDE / GAUCHE":shell_.Level()==1?"DROITE POUR ENTRER":"GAUCHE / DROITE");
    display_.shellInfo[3]=PackOrbitText(entry?"NON CONNECTE":"");
    if(display_.buildingPage||display_.plasterPage){display_.shellMeta.z=0u;display_.shellMeta.w=1u;return;}
    auto fmt=[](float value,int decimals){
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<std::fixed<<std::setprecision(decimals)<<value;return out.str();
    };
    auto line=[&](unsigned row,std::string text){display_.shellRight[row]=PackOrbitText(text);};
    const std::string_view category=group?group->label:"";
    if(root==9u){
        line(0,std::string("ACT ")+ImmersionName(immersionObserved_.valid?immersionObserved_.applied.method:ImmersionMethod::Native));
        if(connected&&IsImmersionFeature(feature)){
            const auto factory=ImmersionFactory(feature),user=UserValue(feature);
            const int digits=Definition(feature).step<1.f?1:0;
            line(1,"F "+(factory?fmt(*factory,digits):"-")+" U "+(user?fmt(*user,digits):"-"));
            line(2,immersionObserved_.valid?"IPD "+fmt(immersionObserved_.nativeMm,1)+" MM":"IPD EN ATTENTE");
            line(3,immersionObserved_.valid?"RND "+fmt(immersionObserved_.renderedMm,1)+" MM":"RND EN ATTENTE");
            const auto live=ImmersionValue(feature);
            display_.shellInfo[3]=PackOrbitText(live?fmt(*live,digits)+(*entry->unit?std::string(" ")+entry->unit:""):"NATIVE EN ATTENTE");
            return;
        }
        line(1,immersionAvailable_?"SET + SAVE":"STEREO REQUIS");
        line(2,"SET - FACTORY");
        return;
    }
    if(mg2Review_&&category=="MG2"&&shell_.View()==0u){
        // Existing fixed-size text payload; dedicated shader layout, no
        // texture upload or new draw call. Other AUX screens unchanged.
        display_.shellContext.z|=0x80000000u;
        display_.buildingPage=display_.plasterPage=false;
        const auto coord=[&](const char* name,float value){
            return PackOrbitText(std::string(name)+(playerValid_?fmt(value,0):"-")+" M");
        };
        display_.graphicsText[0]=coord("X ",playerPosition_.x);
        display_.graphicsText[1]=coord("Y ",playerPosition_.y);
        display_.graphicsText[2]=coord("Z ",playerPosition_.z);
        display_.graphicsText[3]=coord("ALT ",playerPosition_.y-atmosphere.center.y);
        const std::array<const char*,4> labels{"BLAS MG2","CLUSTER REF",mg2PtlasActive_?"PTLAS SLOTS":"TLAS SLOTS","TRI MG2"};
        for(unsigned i=0;i<4;++i){
            display_.shellRows[i]=PackOrbitText(labels[i]);
            display_.shellRows[i+4]=PackOrbitText(std::to_string(reviewCurrent_[i]));
            display_.shellInfo[i]=PackOrbitText(std::to_string(reviewPeak_[i]));
            display_.shellRight[i]=PackOrbitText((reviewRate_[i]>0?std::string("+"):std::string())+std::to_string(reviewRate_[i]));
        }
        display_.shellVehiclePoints[0]={display_.shellTelemetry.y,gpuLatest_.x,atmosphere.mg2PixelError,display_.shellTelemetry.x};
        display_.shellVehiclePoints[1].x=0.f;
        return;
    }
    if(root==0){
        if(category=="MG2"&&mg2Review_){
            const auto ms=[&](float v){return v>=0.f?fmt(v,1):std::string("-");};
            line(0,"CPU "+ms(display_.shellTelemetry.y)+" MS");line(1,"GPU "+ms(gpuLatest_.x)+" MS");
            switch(shell_.View()){
                case 0:line(2,"FRAME "+ms(display_.shellTelemetry.x));line(3,"MS / REFERENCE");break;
                case 1:line(2,"DIRECT "+ms(gpuLatest_.y));line(3,"COMPUTE "+ms(gpuLatest_.z));break;
                case 2:line(2,"TRI "+std::to_string(forestTriangles_));line(3,"CLUST "+std::to_string(forestClusters_));break;
                case 3:line(2,"BLAS+ "+std::to_string(mg2BlasBuilt_));line(3,"BLAS R "+std::to_string(mg2BlasReused_));break;
                case 4:line(2,(mg2PtlasActive_?"PTLAS ":"TLAS ")+std::to_string(mg2RaySlots_));line(3,mg2PtlasActive_?"WRITE "+std::to_string(mg2PtlasWrites_):"VAR "+std::to_string(mg2Variants_));break;
                case 5:line(2,"AGE "+ms(mg2AgeMs_));line(3,mg2Pending_?"MG2 PENDING":"MG2 IDLE");break;
            }
        }else if(category=="MG2"){
            line(0,"RENDER CPU MS");line(1,display_.shellTelemetry.y>=0.f?fmt(display_.shellTelemetry.y,2):"-");
            line(2,"GPU MS");line(3,gpuLatest_.x>=0.f?fmt(gpuLatest_.x,2):"-");
        }else if(category=="GPU"){
            if(gpuGraph){
                line(0,"DIRECT MS");line(1,gpuLatest_.y>=0.f?fmt(gpuLatest_.y,2):"-");
                line(2,"COMPUTE MS");line(3,gpuLatest_.z>=0.f?fmt(gpuLatest_.z,2):"-");
            }else{
                line(0,"VRAM MIO");line(1,vramBudget_?std::to_string(vramUsed_/(1024ull*1024ull)):"-");
                line(2,"BUDGET MIO");line(3,vramBudget_?std::to_string(vramBudget_/(1024ull*1024ull)):"-");
            }
        }else if(category=="SCENE"){
            const std::string_view name=entry?entry->label:"";
            if(name=="TRIANGLES"){line(0,"TRI MG2");line(1,std::to_string(forestTriangles_));line(2,"CLUSTERS");line(3,std::to_string(forestClusters_));}
            else{line(0,"ROUTES CPU");line(1,std::to_string(residentCount_));line(2,"CAM CANDIDATS");line(3,std::to_string(cameraInstances_));}
        }
    }else if(root==1){
        line(0,"GRAPHICS");line(1,connected?"LIVE":"SELECT");
        if(feature==OrbitFeature::DlssScale){
            line(0,"ENTREE");display_.shellRight[1]=display_.graphicsText[2];
            line(2,"SORTIE");display_.shellRight[3]=display_.graphicsText[3];
        }else if(connected&&IsGraphicsChoice(feature)){
            line(0,"DEMANDE");display_.shellRight[1]=display_.graphicsText[0];
            line(2,"APPLIQUE");display_.shellRight[3]=display_.graphicsText[1];
        }
    }else if(root==2){
        if(feature==OrbitFeature::FogDensity){
            line(0,"TRANS 1M");line(1,fmt(100.f*std::exp(-atmosphere.density),1)+"%");
            line(2,"TRANS 5M");line(3,fmt(100.f*std::exp(-5.f*atmosphere.density),1)+"%");
        }else if(category=="AUDIO"){
            line(0,"RAYON M");line(1,fmt(atmosphere.weatherRadius,0));
            line(2,"PORTEE M");line(3,fmt(atmosphere.weatherRadius+atmosphere.audioTail,0));
        }else if(category=="WIND"||category=="PRECIPITATION"||!group){
            line(0,"VENT M/S");line(1,atmosphere.betaDayNight&&windSpeed_>=0.f?fmt(windSpeed_,1):"-");
            line(2,"REEL %");line(3,atmosphere.betaDayNight&&physicalWeather_>=0.f?fmt(100.f*physicalWeather_,0):"-");
        }else if(category=="SKY"){
            line(0,"HEURE");line(1,display_.shellSky.x>=0.f?fmt(display_.shellSky.x,2)+" H":"-");
            line(2,"SOLEIL DEG");line(3,display_.shellSky.x>=0.f?fmt(display_.shellSky.y,2):"-");
        }else if(connected){
            line(0,"VALEUR LIVE");line(1,fmt(display_.value,2));
            if(display_.graphicsText[0].x){line(2,"ETAT");display_.shellRight[3]=display_.graphicsText[0];}
        }
    }else if(root==5&&category=="BIG RED"&&bigRed_){
        const auto& b=*bigRed_;
        const bool volume=feature>=OrbitFeature::BigRedVolumeX1&&feature<=OrbitFeature::BigRedVolumeY3;
        // Separate flag from historical performance flags. Volume graph is
        // displayed for all six coordinates; AUX B selects measured RPM otherwise.
        display_.shellContext.z|=128u;
        if(volume)display_.shellContext.w|=2u;
        display_.shellVehiclePoints={XMFLOAT4{b.volumeX1,b.volumeY1,0,0},
            XMFLOAT4{b.volumeX2,b.volumeY2,0,0},XMFLOAT4{b.volumeX3,b.volumeY3,0,0}};
        display_.shellVehicleState={bigRedTelemetry_.rpm,float(bigRedTelemetry_.gear),
            100.f*b.Volume(bigRedTelemetry_.rpm),bigRedTelemetry_.running?1.f:0.f};
        for(unsigned i=0;i<40;++i){
            const unsigned pad=40u-bigRedCount_;
            const float rpm=i<pad?-1.f:bigRedHistory_[(bigRedNext_+i)%40u];
            display_.shellVehicleGraph[i]={rpm,100.f*b.Volume(7800.f*float(i)/39.f),0,0};
        }
        constexpr const char* gears[]={"R","N","SL","1","2","3","4"};
        line(0,"RPM "+fmt(bigRedTelemetry_.rpm,0));
        line(1,"GEAR "+std::string(gears[std::clamp(bigRedTelemetry_.gear,0,6)]));
        line(2,"GAIN "+fmt(display_.shellVehicleState.z,0)+"%");
        line(3,bigRedTelemetry_.running?"MOTEUR ON":"MOTEUR OFF");
    }else if(root==5&&category=="MOTO"&&bike_){
        const auto& b=*bike_;
        const bool volume=feature>=OrbitFeature::BikeVolumeX1&&feature<=OrbitFeature::BikeVolumeY3;
        const bool torque=BikeTorqueField(feature);
        // Separate flag from historical performance flags. Volume graph is
        // displayed for all six coordinates; AUX B selects measured RPM otherwise.
        display_.shellContext.z|=128u;
        if(volume)display_.shellContext.w|=2u;
        display_.shellVehiclePoints={XMFLOAT4{b.volumeX1,b.volumeY1,0,0},
            XMFLOAT4{b.volumeX2,b.volumeY2,0,0},XMFLOAT4{b.volumeX3,b.volumeY3,0,0}};
        display_.shellVehicleState={bikeTelemetry_.rpm,float(bikeTelemetry_.gear),
            100.f*b.Volume(bikeTelemetry_.rpm),bikeTelemetry_.running?1.f:0.f};
        for(unsigned i=0;i<40;++i){
            const unsigned pad=40u-bikeCount_;
            const float rpm=i<pad?-1.f:bikeHistory_[(bikeNext_+i)%40u];
            display_.shellVehicleGraph[i]={rpm,100.f*b.Volume(8000.f*float(i)/39.f),0,0};
        }
        constexpr const char* gears[]={"1","N","2","3","4","5"};
        line(0,"RPM "+fmt(bikeTelemetry_.rpm,0));
        line(1,"GEAR "+std::string(gears[std::clamp(bikeTelemetry_.gear,0,5)]));
        line(2,"GAIN "+fmt(display_.shellVehicleState.z,0)+"%");
        line(3,bikeTelemetry_.running?"MOTEUR ON":"MOTEUR OFF");
        if(torque){
            display_.shellContext.w|=8u;
            auto draft=bikeTorqueDraft_;draft.lowTorque=b.lowTorque;
            const auto points=draft.BikeTorquePoints();
            for(unsigned i=0;i<40;++i){
                const float rpm=8000.f*i/39.f;
                display_.shellVehicleGraph[i]={rpm,draft.BikeTorqueAt(rpm),0.f,0.f};
            }
            for(unsigned i=0;i<points.size();++i){
                display_.shellVehicleGraph[i].z=draft.BikeTorqueRpm[i];
                display_.shellVehicleGraph[i].w=points[i];
            }
            display_.shellVehicleState={bikeTelemetry_.rpm,float(uint32_t(feature)-uint32_t(OrbitFeature::BikeTorque1000)),
                b.BikeTorqueAt(bikeTelemetry_.rpm),bikeTelemetry_.running?1.f:0.f};
            line(2,"LIVE "+fmt(display_.shellVehicleState.z,1)+" NM");
            line(3,bikeTorqueDue_?"ATTENTE 2 SEC":"COURBE ACTIVE");
        }
    }else if(root==5&&shuttle_){
        if(connected&&IsShuttleTool(feature)){
            const unsigned i=ShuttleIndex(feature);
            line(0,shuttle_->ToolName(i));line(1,"LIVE");
            line(2,i==30u?"SET / CONFIRM":"FACTORY");
            line(3,i==30u?(GetTickCount64()<shuttleFactoryUntil_?"ARMED 4 SEC":"NOT ARMED"):fmt(float(shuttle_->ToolFactory(i)),0));
        }else line(0,"SHIP PROFILES");
    }else if(root==7&&category=="HORLOGES"&&connected){
        const float rate=atmosphere.*Definition(feature).exterior;
        line(0,entry->detail);
        line(1,rate>0.f&&rate<.05f?"TEMPS LONG":fmt(rate*100.f,0)+" %");
        if(rate<=0.f)line(2,"EN PAUSE");
        else if(feature==OrbitFeature::DryCycle)line(2,DryDuration(rate));
        else if(feature==OrbitFeature::SeasonCycle)line(2,fmt(float(EnvironmentClocks::Year/60.)/rate,1)+" MIN / AN");
        else line(2,entry->hint);
        line(3,"SET POUR GARDER");
    }else if(root==7&&category=="LOD"){
        const auto& curve=atmosphere.forestAltitude;
        const float altitude=playerValid_?std::max(0.f,playerPosition_.y-atmosphere.center.y):0.f;
        for(unsigned i=0;i<4u;++i)display_.shellVehicleGraph[i]={curve.X(i),curve.Y(i),0.f,0.f};
        display_.shellVehicleState={altitude,curve.Radius(altitude),float(shell_.View()),0.f};
        if(connected)display_.shellContext.w|=4u;
        line(0,"ALTITUDE M");line(1,fmt(altitude,0));
        line(2,"RAYON M");line(3,fmt(curve.Radius(altitude),0));
    }else if(root==7){
        line(0,"HOLD B SORTIE");
        line(1,std::to_string(VehicleInteraction::ExitMilliseconds())+" MS");
        line(2,"USINE 1400 MS");line(3,"TOUS VEHICULES");
    }else if(root==6&&category=="FOUGERE"){
        line(0,"FOUGERE MG2 / OMM");
        line(1,"DISTANCE LIBRE");
        line(2,fmt(atmosphere.fernDensity*100.f,0)+"% ROSETTES");
        line(3,"PATCH 40 X 40 M");
    }else if(root==6&&category=="PORTAIL"){
        line(0,organicInside_?"DANS PORTAIL":"APERCU PORTAIL");
        line(1,"CRISTAUX "+fmt(100.f*atmosphere.organicCrystals,0)+"%");
        line(2,"FOG "+fmt(100.f*atmosphere.organicFog,0)+"%");
        line(3,connected&&IsPortalFilm(feature)?"FILM / LIVE":"V18.2 / LIVE");
    }else if(root==6){
        line(0,"FPS SOUMIS");
        const float fps=historyCount_?gpuHistory_[(historyNext_+unsigned(history_.size())-1u)%unsigned(history_.size())].w:-1.f;
        line(1,fps>=0.f?fmt(fps,1):"-");
        if(feature==OrbitFeature::FirShare||feature==OrbitFeature::SpruceShare){
            line(2,"FEUILLUS %");line(3,fmt(100.f*std::max(0.f,1.f-atmosphere.firShare-atmosphere.spruceShare),0));
        }else{line(2,"TRI MG2");line(3,std::to_string(forestTriangles_));}
        if(floraStatus_){line(0,floraStatus_==1u?"ATTENTE 1S":floraStatus_==2u?"MG2 EN COURS":"APPLIQUE");}
    }else if(root==4){
        line(0,category=="MOUCHE"?"ESSAIM UNIQUE":"12 LUCIOLES");
        line(1,connected?"LIVE":"SELECT");
        line(2,category=="MOUCHE"?"JOUR":"NUIT SANS LUNE");
        line(3,connected?fmt(display_.value,2):"-");
    }else if(root==3){
        line(0,"ASSET -");
        line(1,playerValid_?"JX "+fmt(playerPosition_.x,1):"JOUEUR -");
        line(2,playerValid_?"JY "+fmt(playerPosition_.y,1):"-");
        line(3,playerValid_?"JZ "+fmt(playerPosition_.z,1):"OBJET -");
        if(category=="BUILDING"||category=="PLASTER")display_.shellInfo[3]=PackOrbitText("DROITE OUVRIR");
    }
    if(!connected){
        display_.rangeKnown=false;display_.userMark=-1.f;display_.setTravel=0.f;
        if(entry&&KnownFeature(entry->feature))display_.shellInfo[3]=PackOrbitText("HORS CONTEXTE");
        if(root==0&&entry){
            const std::string_view name=entry->label;
            if(name=="FRAMETIME")display_.shellInfo[3]=PackOrbitText(display_.shellTelemetry.x>0.f?fmt(display_.shellTelemetry.x,2)+" MS":"-");
            else if(name=="VRAM")display_.shellInfo[3]=PackOrbitText(vramBudget_?std::to_string(vramUsed_/(1024ull*1024ull))+" MIO":"-");
            else if(name=="GPU MS")display_.shellInfo[3]=PackOrbitText(gpuLatest_.x>=0.f?fmt(gpuLatest_.x,2)+" MS":"-");
            else if(name=="DIRECT COMPUTE")display_.shellInfo[3]=PackOrbitText(gpuLatest_.x>=0.f?"LIVE":"INDISPONIBLE");
            else if(name=="OBJETS")display_.shellInfo[3]=PackOrbitText(std::to_string(residentCount_));
            else if(name=="TRIANGLES")display_.shellInfo[3]=PackOrbitText(std::to_string(forestTriangles_));
            else if(name=="INSTANCES")display_.shellInfo[3]=PackOrbitText(std::to_string(cameraInstances_));
            else if(name=="FPS"||name=="RENDER"||name=="HEADROOM")display_.shellInfo[3]=PackOrbitText("LIVE");
        }
        return;
    }
    const auto& setting=Definition(feature);
    if(feature==OrbitFeature::HumanGhosts||feature==OrbitFeature::BarkSpom||feature==OrbitFeature::SkyMode){
        display_.shellInfo[3]=display_.graphicsText[0];
    }else if(feature==OrbitFeature::ForestAltitudeRatio){
        constexpr const char* names[]={"P1 R","P2 ALT","P2 R","P3 ALT","P3 R","P4 R"};
        display_.shellInfo[3]=PackOrbitText(std::string(names[std::min(shell_.View(),5u)])+" "+fmt(display_.value,0)+" M");
    }else if(feature==OrbitFeature::DryCycle){
        display_.shellInfo[3]=PackOrbitText(DryDuration(atmosphere.dryCycle));
    }else if(feature==OrbitFeature::MixCabin){
        constexpr const char* names[]{"AUTO","MACHINE","VOITURE","LUXE"};
        display_.shellInfo[3]=PackOrbitText(names[std::clamp(int(display_.value),0,3)]);
    }else if(feature==OrbitFeature::TestClouds){
        display_.shellInfo[3]=PackOrbitText(display_.value>50.f?"ON":"OFF");
    }else if(feature==OrbitFeature::Mg2PixelError){
        display_.shellInfo[3]=PackOrbitText(fmt(display_.value,1)+" PX");
    }else if(IsShuttleTool(feature)&&shuttle_){
        const unsigned i=ShuttleIndex(feature);
        if(i==8u||i==11u||i==19u)display_.shellInfo[3]=PackOrbitText(shuttle_->ToolName(i));
        else if(i==30u)display_.shellInfo[3]=PackOrbitText(GetTickCount64()<shuttleFactoryUntil_?"CONFIRM SET":"SET TO ARM");
        else display_.shellInfo[3]=PackOrbitText(fmt(display_.value,0)+(*entry->unit?std::string(" ")+entry->unit:""));
    }else if(IsGraphicsChoice(feature)||feature==OrbitFeature::DlssScale){
        display_.shellInfo[3]=display_.graphicsText[0];
    }else{
        const bool percent=(setting.exterior&&feature!=OrbitFeature::TreeDensity&&feature!=OrbitFeature::Mg2PixelError&&feature!=OrbitFeature::MossRelief&&feature!=OrbitFeature::FernReach&&!RawPortalValue(feature)&&feature!=OrbitFeature::FireflyMemory&&feature!=OrbitFeature::WeatherRadius&&feature!=OrbitFeature::ForestFogAltitude&&feature!=OrbitFeature::AudioTail&&feature!=OrbitFeature::SkyHour&&feature!=OrbitFeature::FlyHeight&&feature!=OrbitFeature::MicroFireflyRange&&feature!=OrbitFeature::MicroTailRange&&feature!=OrbitFeature::FireflySurfaceRadius&&feature!=OrbitFeature::FireflyFogRadius&&feature!=OrbitFeature::FireflySurfaceGain&&feature!=OrbitFeature::FireflyFogGain&&!(feature>=OrbitFeature::TreeReach&&feature<=OrbitFeature::FruitMax))||
            feature==OrbitFeature::Opacity||feature==OrbitFeature::Glitter||feature==OrbitFeature::WaveStrength;
        const int precision=percent?0:setting.step<.01f?3:setting.step<.1f?2:setting.step<1.f?1:0;
        display_.shellInfo[3]=PackOrbitText(fmt(display_.value,precision)+(percent?"%":(*entry->unit?std::string(" ")+entry->unit:"")));
    }
}

void OrbitTool::RefreshPause(const DlssScaleControl& dlss,const RenderingOptions& options,
                             const AtmosphereSettings& atmosphere){
    display_.pauseOpen=PauseOpen();if(!display_.pauseOpen)return;
    display_.pauseValues={};
    const auto* group=shell_.CurrentGroup();
    display_.pauseTitle=PackOrbitText(shell_.Level()==1?"PARAMETRES":group?group->label:shell_.CurrentRoot().label);
    if(shell_.Level()!=3)return;
    const unsigned first=std::min(shell_.Cursor(),shell_.Count()>OrbitVisibleRows?shell_.Count()-OrbitVisibleRows:0u);
    for(unsigned i=0;i<OrbitVisibleRows&&first+i<shell_.Count();++i){
        const unsigned row=first+i;
        if(row==shell_.Cursor()){display_.pauseValues[i]=display_.shellInfo[3];continue;}
        if(shell_.IsHapticActions()){
            display_.pauseValues[i]=PackOrbitText(std::to_string(haptics_.Binding(row).gain)+"%");continue;
        }
        if(shell_.HapticLeaf()){
            if(!shell_.IsHapticOutput()){
                if(const auto* p=haptics_.Preset(haptics_.PresetAt(row)))
                    display_.pauseValues[i]=PackOrbitText(std::to_string(p->Duration())+" MS");
            }
            continue;
        }
        const auto* e=shell_.EntryAt(row);if(!e||!KnownFeature(e->feature))continue;
        const auto f=e->feature;if(!display_.features.test(uint32_t(f))){display_.pauseValues[i]=PackOrbitText("INDISPONIBLE");continue;}
        if(IsGraphicsChoice(f)){display_.pauseValues[i]=PackOrbitText(GraphicsChoiceLabel(f,GraphicsChoice(f,options)));continue;}
        if(f==OrbitFeature::ForestAltitudeRatio){display_.pauseValues[i]=PackOrbitText("COURBE");continue;}
        const auto& def=Definition(f);
        std::optional<float> value;
        if(IsImmersionFeature(f))value=ImmersionValue(f);
        else if(IsShuttleTool(f)&&shuttle_){
            const auto j=ShuttleIndex(f);
            if(j==8u||j==11u||j==19u){display_.pauseValues[i]=PackOrbitText(shuttle_->ToolName(j));continue;}
            if(j==30u){display_.pauseValues[i]=PackOrbitText("CONFIRMER");continue;}
            value=float(shuttle_->ToolValue(j));
        }else if(f==OrbitFeature::ExitVehicle)value=float(VehicleInteraction::ExitMilliseconds());
        else if(def.vehicle&&VehicleSettings(f))value=VehicleSettings(f)->*def.vehicle;
        else if(def.exterior)value=atmosphere.*def.exterior;
        else if(def.member)value=atmosphere.film.*def.member;
        else if(f==OrbitFeature::DlssScale)value=dlss.value;
        else if(f==OrbitFeature::FogDensity)value=atmosphere.density;
        if(!value)continue;
        if(f==OrbitFeature::DryCycle){display_.pauseValues[i]=PackOrbitText(DryDuration(*value));continue;}
        if(f==OrbitFeature::TestClouds){display_.pauseValues[i]=PackOrbitText(*value>.5f?"ON":"OFF");continue;}
        const bool percent=std::string_view(e->unit)=="%";
        const bool scaled=percent&&(def.exterior||def.member||f==OrbitFeature::DlssScale);
        const float step=def.step*(scaled?100.f:1.f);
        const float v=*value*(scaled?100.f:1.f);
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<std::fixed<<std::setprecision(step<.01f?3:step<.1f?2:step<1.f?1:0)<<v;
        if(*e->unit)out<<' '<<e->unit;
        display_.pauseValues[i]=PackOrbitText(out.str());
    }
}

bool OrbitTool::Apply(Graphics& graphics,AtmosphereSettings& atmosphere){
    const auto rendered=graphics.GetRenderingState();
    if(pendingDlss_&&rendered.canAdjustDlss){
        graphics.SetDlssScale(*pendingDlss_==1.f?0.f:*pendingDlss_);
        pendingDlss_.reset();
    }
    const auto dlss=graphics.GetDlssScaleControl();
    auto options=graphics.GetRenderingOptions();
    bool saved=true;
    // Navigation has already updated the shell in ReadInput. Apply the original
    // setter/snap/profile path, never the preview catalogue's illustrative ranges.
    Refresh(dlss,options,rendered,atmosphere);
    if(display_.selected!=OrbitFeature::ShuttleFactory)shuttleFactoryUntil_=0;
    // Special editor pages are handled solely by BuildingContext.
    if(display_.buildingPage||display_.plasterPage)steps_=0;
    if(shell_.HapticLeaf()&&!display_.buildingPage&&!display_.plasterPage)EditHaptics();
    if(steps_&&!display_.buildingPage&&!display_.plasterPage&&
       (display_.locked==OrbitControl::Adjust||display_.locked==OrbitControl::Set)){
        if(display_.selected==OrbitFeature::None)steps_=0;
        else if(display_.selected<OrbitFeature::TreeReach||display_.selected==OrbitFeature::ShaderReordering||display_.selected>=OrbitFeature::MicroFireflyMode)historyMark_=true;
    }
    if(steps_){
        const auto feature=display_.selected;
        const bool scaling=feature==OrbitFeature::DlssScale;
        switch(display_.locked){
        case OrbitControl::Adjust:{
            if(feature==OrbitFeature::None)break;
            display_.lastTouched=feature;
            const int direction=steps_>0?1:-1;
            // Hold a crossed marker for the next detent in that direction.
            // Reversing or grabbing again moves away immediately.
            const int count=std::abs(steps_)-(snapDirection_==direction?1:0);
            snapDirection_=0;
            if(!count)break;
            if(feature==OrbitFeature::HumanGhosts){profile_.Remember(feature,direction>0?1.f:0.f,true);break;}
            if(feature==OrbitFeature::SkyMode){
                atmosphere.skyMode=float((std::clamp(int(std::lround(atmosphere.skyMode)),0,4)+direction+5)%5);
                profile_.Remember(feature,atmosphere.skyMode,true);graphics.SetAtmosphere(atmosphere);break;
            }
            if(IsImmersionFeature(feature)){
                const auto live=ImmersionValue(feature);
                if(!live||!ImmersionFactory(feature))break;
                const auto& setting=Definition(feature);
                const float target=std::clamp(*live+float(direction*count)*setting.step,setting.minimum,setting.maximum);
                float next=target;
                if(const auto factory=ImmersionFactory(feature);factory&&Crossed(*live,target,*factory))next=*factory;
                if(const auto user=UserValue(feature);user&&Crossed(*live,target,*user)&&std::abs(*user-*live)<=std::abs(next-*live))next=*user;
                if(next!=target)snapDirection_=direction;
                immersionLive_[ImmersionIndex(feature)]=next;
                immersionActive_=ImmersionMode(feature);
                break;
            }
            if(feature==OrbitFeature::ForestAltitudeRatio){
                const unsigned i=std::min(shell_.View(),5u);
                auto& curve=atmosphere.forestAltitude;
                const float v=curve.values[i];
                const float next=ForestAltitudeCurve::IsAltitude(i)?v+float(direction*count):
                    ForestAltitudeCurve::Decode(ForestAltitudeCurve::Encode(v)+float(direction*count)*.004f);
                curve.Set(i,next);
                profile_.Remember(OrbitFeature(uint32_t(feature)+i),curve.values[i],true);
            }else if(IsShuttleTool(feature)&&shuttle_){
                const unsigned i=ShuttleIndex(feature);
                if(i!=30u)shuttle_->ToolEdit(i,direction*count,false);
            }else if(feature==OrbitFeature::ExitVehicle){
                const int live=VehicleInteraction::ExitMilliseconds();
                const auto& setting=Definition(feature);
                const float target=std::clamp(float(live)+float(direction*count)*setting.step,setting.minimum,setting.maximum);
                float next=target;
                if(Crossed(float(live),target,float(VehicleInteraction::ExitDefaultMs)))next=float(VehicleInteraction::ExitDefaultMs);
                if(const auto user=UserValue(feature);user&&Crossed(float(live),target,*user)&&std::abs(*user-live)<=std::abs(next-live))next=*user;
                if(next!=target)snapDirection_=direction;
                VehicleInteraction::SetExitMilliseconds(int(std::lround(next)));
                if(live!=VehicleInteraction::ExitMilliseconds())profile_.Remember(feature,float(VehicleInteraction::ExitMilliseconds()),true);
            }else if(const auto member=Definition(feature).vehicle){
                if(!VehicleSettings(feature))break;
                const auto& setting=Definition(feature);
                auto& live=VehicleSettings(feature)->*member;
                const float target=std::clamp(live+float(direction*count)*setting.step,setting.minimum,setting.maximum);
                float next=target;
                const float factory=VehicleFactory(feature).*member;
                if(Crossed(live,target,factory))next=factory;
                if(const auto user=UserValue(feature);user&&Crossed(live,target,*user)&&
                    std::abs(*user-live)<=std::abs(next-live))next=*user;
                if(next!=target)snapDirection_=direction;
                if(next!=live){live=next;profile_.Remember(feature,live,true);if(BikeTorqueField(feature))bikeTorqueDue_=GetTickCount64()+2000u;}
            }else if(const auto member=Definition(feature).exterior){
                const auto& setting=Definition(feature);
                auto& live=atmosphere.*member;
                const float magnitude=std::abs(live);
                const float maximum=setting.maximum;
                const float next=feature==OrbitFeature::DryCycle?RiverReach::DryDial(magnitude,direction*count):
                    std::clamp(setting.minimum+(std::round((magnitude-setting.minimum)/setting.step)+float(direction*count))*setting.step,setting.minimum,maximum);
                if(((feature>=OrbitFeature::WeatherRadius&&feature<=OrbitFeature::FireflyFogGain)||feature>=OrbitFeature::TreeReach)){
                    float target=next;
                    const float factory=FactoryAtmosphere.*member;
                    if(Crossed(live,next,factory))target=factory;
                    if(const auto user=UserValue(feature);user&&
                       (feature==OrbitFeature::DryCycle?(live<*user&&next>=*user)||(live>*user&&next<=*user):Crossed(live,next,*user))&&
                       std::abs(*user-live)<=std::abs(target-live))target=*user;
                    if(feature==OrbitFeature::FirShare)target=std::min(target,1.f-atmosphere.spruceShare);
                    if(feature==OrbitFeature::SpruceShare)target=std::min(target,1.f-atmosphere.firShare);
                    target=std::clamp(target,setting.minimum,maximum);
                    if(feature==OrbitFeature::TreeDensity)target=std::round(target);
                    if(target!=next)snapDirection_=direction;
                    if(target!=live){
                        live=target;profile_.Remember(feature,live,true);
                        if(live>0.f&&(feature==OrbitFeature::WeatherRain||feature==OrbitFeature::WeatherSnow)){
                            const bool rain=feature==OrbitFeature::WeatherRain;
                            auto& other=rain?atmosphere.weatherSnow:atmosphere.weatherRain;
                            other=0.f;profile_.Remember(rain?OrbitFeature::WeatherSnow:OrbitFeature::WeatherRain,other,true);
                        }
                        if(feature!=OrbitFeature::SoilCohesion&&feature<OrbitFeature::MixBlock)graphics.SetAtmosphere(atmosphere);
                    }
                }else{
                    const float signedNext=!setting.appearance&&std::signbit(live)?-next:next;
                    if(signedNext!=live){
                        live=signedNext;profile_.Remember(feature,live);saved=profile_.Set(feature,live);
                        graphics.SetAtmosphere(atmosphere);
                    }
                }
            }else if(IsGraphicsChoice(feature)){
                const auto& setting=Definition(feature);
                const float maximum=feature==OrbitFeature::Antialiasing&&!rendered.msaa4Supported?
                    float(SceneAntialiasing::FxaaStrong):setting.maximum;
                const float next=std::clamp(GraphicsChoice(feature,options)+float(direction*count),
                                            setting.minimum,maximum);
                ChangeGraphicsChoice(feature,next,options);
                if(graphics.SetRenderingOptions(options))profile_.Remember(feature,next,true);
            }else if(!scaling){
                const auto& setting=Definition(feature);
                auto& live=setting.member?atmosphere.film.*setting.member:atmosphere.density;
                const float factory=setting.member?FactoryFilm.*setting.member:factoryFog_;
                const float grid=std::round((live-setting.minimum)/setting.step)+float(direction*count);
                const float target=std::clamp(setting.minimum+grid*setting.step,setting.minimum,setting.maximum);
                float next=target;
                if(Crossed(live,target,factory))next=factory;
                if(const auto user=UserValue(feature);user&&Crossed(live,target,*user)&&
                   std::abs(*user-live)<=std::abs(next-live))
                    next=*user;
                if(next!=target)snapDirection_=direction;
                if(next!=live){
                    live=next;
                    profile_.Remember(feature,live,true);
                    graphics.SetAtmosphere(atmosphere);
                }
            }else if(rendered.canAdjustDlss){
                for(int i=0;i<count;++i){
                    const float before=graphics.GetDlssScaleControl().value;
                    graphics.UpdateDlss(direction);
                    const auto after=graphics.GetDlssScaleControl();
                    if(!after.available||std::abs(after.value-before)<=SameStep)break;
                    if(const auto user=UserValue(feature);user&&Crossed(before,after.value,*user)){
                        graphics.SetDlssScale(*user==1.f?0.f:*user);
                        snapDirection_=direction;
                        break;
                    }
                    if(after.value==1.f){
                        snapDirection_=direction;
                        break;
                    }
                }
                const auto adjusted=graphics.GetDlssScaleControl();
                if(adjusted.available)profile_.Remember(feature,adjusted.value,true);
            }
            break;
        }
        case OrbitControl::Color:
            display_.color=(display_.color+1u)%5u;
            profile_.SetShellColor(display_.color);
            break;
        case OrbitControl::Set:{
            if(feature==OrbitFeature::None)break;
            display_.lastTouched=feature;
            if(feature==OrbitFeature::HumanGhosts){const float factory=OrbitPreview::humanGhosts[0].factory;const float v=steps_<0?factory:profile_.Effective(feature).value_or(factory);profile_.Remember(feature,v,true);saved=profile_.Set(feature,v);break;}
            if(IsImmersionFeature(feature)){
                if(steps_<0){
                    immersionLive_[ImmersionIndex(feature)].reset();
                    immersionActive_=ImmersionMethod::Native;
                    saved=profile_.Set(feature,std::nullopt);
                    saved=profile_.Set(OrbitFeature::ImmersionActive,0.f)&&saved;
                }else if(const auto live=ImmersionValue(feature);live&&ImmersionFactory(feature)){
                    const auto& setting=Definition(feature);
                    const float value=std::clamp(*live,setting.minimum,setting.maximum);
                    immersionLive_[ImmersionIndex(feature)]=value;
                    immersionActive_=ImmersionMode(feature);
                    saved=profile_.Set(feature,value);
                    saved=profile_.Set(OrbitFeature::ImmersionActive,float(unsigned(immersionActive_)))&&saved;
                }
                // Save only on explicit S, not while moving the slider.
                saved=profile_.Flush()&&saved;
                break;
            }
            if(feature==OrbitFeature::ForestAltitudeRatio){
                const unsigned i=std::min(shell_.View(),5u);auto& curve=atmosphere.forestAltitude;
                const auto key=OrbitFeature(uint32_t(feature)+i);
                if(steps_<0)curve.Set(i,ForestAltitudeCurve{}.values[i]);
                profile_.Remember(key,curve.values[i],true);
                saved=profile_.Set(key,steps_>0?std::optional{curve.values[i]}:std::nullopt);
                if(steps_<0)profile_.Remember(key,curve.values[i],true);
                break;
            }
            if(IsShuttleTool(feature)&&shuttle_){
                const unsigned i=ShuttleIndex(feature);
                if(i==30u){
                    if(steps_<0)shuttleFactoryUntil_=0;
                    else if(GetTickCount64()<shuttleFactoryUntil_){shuttle_->ToolOverwriteFactory();shuttleFactoryUntil_=0;}
                    else shuttleFactoryUntil_=GetTickCount64()+4000u;
                }else if(steps_<0)shuttle_->ToolEdit(i,0,true);
                break;
            }
            if(feature==OrbitFeature::ExitVehicle){
                if(steps_<0)VehicleInteraction::SetExitMilliseconds(VehicleInteraction::ExitDefaultMs);
                const float live=float(VehicleInteraction::ExitMilliseconds());
                profile_.Remember(feature,live);
                saved=profile_.Set(feature,steps_>0?std::optional{live}:std::nullopt);
                break;
            }
            if(const auto member=Definition(feature).vehicle){
                if(!VehicleSettings(feature))break;
                auto& live=VehicleSettings(feature)->*member;
                if(steps_<0){live=VehicleFactory(feature).*member;if(BikeTorqueField(feature))bikeTorqueDue_=GetTickCount64()+2000u;}
                profile_.Remember(feature,live);
                saved=profile_.Set(feature,steps_>0?std::optional{live}:std::nullopt);
                break;
            }
            if(const auto exterior=Definition(feature).exterior){
                auto& live=atmosphere.*exterior;
                if(((feature>=OrbitFeature::WeatherRadius&&feature<=OrbitFeature::FireflyFogGain)||feature>=OrbitFeature::TreeReach)){
                    if(steps_<0){
                        live=FactoryAtmosphere.*exterior;
                        profile_.Remember(feature,live);
                        saved=profile_.Set(feature,std::nullopt);
                        if(feature!=OrbitFeature::SoilCohesion&&feature<OrbitFeature::MixBlock)graphics.SetAtmosphere(atmosphere);
                    }else{
                        profile_.Remember(feature,live);saved=profile_.Set(feature,live);
                        if(live>0.f&&(feature==OrbitFeature::WeatherRain||feature==OrbitFeature::WeatherSnow)){
                            const auto other=feature==OrbitFeature::WeatherRain?OrbitFeature::WeatherSnow:OrbitFeature::WeatherRain;
                            // A saved active precipitation is exclusive; last explicit SET wins.
                            if(const auto prior=profile_.Get(other);prior&&*prior>0.f)saved=profile_.Set(other,std::nullopt)&&saved;
                        }
                    }
                    break;
                }
                if(steps_<0){
                    live=Definition(feature).appearance?FactoryAtmosphere.*exterior:
                        live==0.f?FactoryAtmosphere.*exterior:-live;
                    graphics.SetAtmosphere(atmosphere);
                }
                profile_.Remember(feature,live);saved=profile_.Set(feature,live);
                break;
            }
            if(IsMicroChoice(feature)&&steps_<0){ChangeGraphicsChoice(feature,MicroFactory(feature),options);graphics.SetRenderingOptions(options);}
            if(feature==OrbitFeature::ShaderReordering&&steps_<0){
                options.shaderReordering=false;graphics.SetRenderingOptions(options);
            }
            const auto member=Definition(feature).member;
            const float live=member?atmosphere.film.*member:scaling?pendingDlss_.value_or(dlss.value):
                IsGraphicsChoice(feature)?GraphicsChoice(feature,options):atmosphere.density;
            profile_.Remember(feature,live);
            saved=profile_.Set(feature,steps_>0?std::optional{live}:std::nullopt);
            break;
        }
        default:break;
        }
        if(snapDirection_)HapticEvent(HapticAction::ToolSnap);
        steps_=0;
    }
    if(bike_&&bikeTorqueDue_&&GetTickCount64()>=bikeTorqueDue_){bike_->CopyBikeTorqueFrom(bikeTorqueDraft_);bikeTorqueDue_=0;}
    const auto updated=graphics.GetDlssScaleControl();
    if(rendered.canAdjustDlss&&!pendingDlss_&&updated.available)
        profile_.Remember(OrbitFeature::DlssScale,updated.value);
    const auto requested=graphics.GetRenderingOptions();
    for(uint32_t i=uint32_t(OrbitFeature::SceneReflections);i<=uint32_t(OrbitFeature::SolarVisibility);++i){
        const auto feature=OrbitFeature(i);
        profile_.Remember(feature,GraphicsChoice(feature,requested));
    }
    profile_.Remember(OrbitFeature::ShaderReordering,GraphicsChoice(OrbitFeature::ShaderReordering,requested));
    for(uint32_t i=uint32_t(OrbitFeature::MicroFireflyMode);i<=uint32_t(OrbitFeature::MicroOtherMode);++i)profile_.Remember(OrbitFeature(i),GraphicsChoice(OrbitFeature(i),requested));
    Refresh(updated,requested,rendered,atmosphere);
    RefreshShell(atmosphere);
    RefreshPause(updated,requested,atmosphere);
    const bool hapticSaved=haptics_.FlushDue();
    return profile_.FlushIfDue()&&saved&&hapticSaved;
}
}

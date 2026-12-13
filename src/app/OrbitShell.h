#pragma once
#include "PhosphorOrbit.h"
#include "PortalFilmLimits.h"
#include "VehicleInteraction.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace OASIS::OrbitPreview {
// ORBIT-02: navigation catalogue; OrbitFeature remains the authoritative live setting ID.
enum Visual : uint32_t { Overview, Graph, Spatial, Wave, Optical, Geometry, Weather, Dial };
struct Entry {
    const char* label;
    OrbitFeature feature;
    float minimum, maximum, step, factory;
    Visual visual;
    const char* detail, *hint, *unit;
};
using F=OrbitFeature;
inline constexpr Entry perfGlobal[]={
    {"FRAMETIME",F::None,0,0,0,0,Graph,"FRAME INTERVAL","INTERVAL SOUMIS","MS"},
    {"FPS",F::None,0,0,0,0,Dial,"CADENCE RENDU","MESURE EXISTANTE",""},
    {"RENDER",F::None,0,0,0,0,Dial,"RENDU / CIBLE","MESURE EXISTANTE",""},
    {"HEADROOM",F::None,0,0,0,0,Dial,"MARGE RENDU","MESURE EXISTANTE",""}};
inline constexpr Entry perfGpu[]={
    {"GPU MS",F::None,0,0,0,0,Graph,"MAX FILE GPU","SOMME PAR FILE","MS"},
    {"DIRECT COMPUTE",F::None,0,0,0,0,Graph,"FILES GPU","D / C DISTINCTS","MS"},
    {"VRAM",F::None,0,0,0,0,Overview,"MEMOIRE GPU","USAGE / BUDGET",""}};
inline constexpr Entry perfMg2[]={
    {"PIXEL ERROR",F::Mg2PixelError,1.1f,2.f,.9f,1.1f,Graph,"SEUIL MG2 LIVE","1.1 / 2.0 PX","PX"}};
inline constexpr Entry perfScene[]={
    {"OBJETS",F::None,0,0,0,0,Geometry,"REGISTRE CPU","ROUTES ACTIVES",""},
    {"TRIANGLES",F::None,0,0,0,0,Geometry,"TRIANGLES MG2","CUT SOUMIS",""},
    {"INSTANCES",F::None,0,0,0,0,Geometry,"INSTANCES CAMERA","CANDIDATS CPU",""}};
inline constexpr Entry resolution[]={
    {"DLSS SCALE",F::DlssScale,50,100,1,100,Optical,"RESOLUTION INTERNE","PIXELS VARIENT","%"}};
inline constexpr Entry image[]={
    {"ANTICRENELAGE",F::Antialiasing,0,3,1,0,Optical,"CONTOURS IMAGE","NATIF / FXAA",""},
    {"VRS",F::PeripheralShading,0,1,1,0,Spatial,"CHAMP VISUEL","ON / OFF",""}};
inline constexpr Entry lighting[]={
    {"REFLETS DE SCENE",F::SceneReflections,0,2,1,0,Optical,"REFLETS SURFACE","COMPLET A AMB",""},
    {"OMBRES SOLEIL",F::SolarVisibility,0,2,1,1,Spatial,"STEREO IDENTIQUE","LOW MEDIUM HIGH",""},
    {"SER",F::ShaderReordering,0,1,1,0,Spatial,"REORDRE GPU","SOLAIRE ADAPT",""},
    {"RT LUCIOLES",F::MicroFireflyMode,0,2,1,2,Optical,"MICRO LUMIERE","EMISSIF/PBR/DXR",""},
    {"RT VEHICULES",F::MicroVehicleMode,0,2,1,2,Optical,"MICRO LUMIERE","EMISSIF/PBR/DXR",""},
    {"RT AUTRES",F::MicroOtherMode,0,2,1,0,Optical,"MICRO LUMIERE","EMISSIF/PBR/DXR",""}};
inline constexpr Entry atmosphere[]={
    {"FOG DENSITY",F::FogDensity,0,.4f,.01f,.1f,Optical,"TRANSMISSION","DENSITE BRUME",""},
    {"BRUME FORET",F::ForestFog,0,100,5,20,Optical,"BRUME LOCALE","INTENSITE","%"},
    {"GRIS BRUME",F::ForestFogTone,0,100,5,50,Optical,"TEINTE BRUME","CLAIR / SOMBRE","%"},
    {"CONTRASTE BRUME",F::ForestFogContrast,0,100,5,75,Optical,"CONTRASTE","DOUX / MARQUE","%"},
    {"BRUME ALTITUDE",F::ForestFogAltitude,0,4,.1f,0,Spatial,"HAUTEUR AU SOL","COUPE VERTICALE","M"}};
inline constexpr Entry wind[]={
    {"METEO RAYON",F::WeatherRadius,3,112,1,42,Spatial,"RAYON PHYSIQUE","FONDU AUDIO","M"},
    {"METEO INTENSITE",F::WeatherIntensity,0,100,5,18,Weather,"CONSIGNE MAX","INTENSITE REELLE","%"},
    {"CYCLE",F::WeatherCycle,25,400,5,100,Wave,"VITESSE CYCLE","100% HISTORIQUE","%"}};
inline constexpr Entry precipitation[]={
    {"PLUIE",F::WeatherRain,0,100,5,0,Weather,"DENSITE PLUIE","PRECIPITATION","%"},
    {"NEIGE",F::WeatherSnow,0,100,5,0,Weather,"DENSITE NEIGE","PRECIPITATION","%"}};
inline constexpr Entry forest[]={
    {"RANDOM GREEN",F::RandomGreen,0,100,5,45,Optical,"TEINTE PAR ARBRE","NUANCES COURONNE","%"},
    {"DISTANCE",F::TreeReach,20.f,300.f,5.f,112.f,Spatial,"DISTANCE","REGLAGE LIVE","M"},
    {"TAILLE MIN",F::TreeMin,0.1f,1.f,0.05f,0.35f,Spatial,"TAILLE MIN","REGLAGE LIVE","X"},
    {"TAILLE MAX",F::TreeMax,1.f,6.f,0.1f,4.f,Spatial,"TAILLE MAX","REGLAGE LIVE","X"},
    {"SAPIN",F::FirShare,0,100,5,0,Spatial,"PART SAPIN","SOLDE FEUILLUS","%"},
    {"EPINETTE",F::SpruceShare,0,100,5,0,Spatial,"PART EPINETTE","SOLDE FEUILLUS","%"},
    {"ROSEE",F::ForestDew,0,100,5,35,Optical,"HUMIDITE","FEUILLES","%"},
    {"BARK SPECULAR",F::ForestBarkSpecular,0,100,5,20,Optical,"REFLET ECORCE","SEC / HUMIDE","%"},
    {"SPOM",F::BarkSpom,0.f,1.f,1.f,1.f,Optical,"RELIEF ECORCE","ENABLE / DISABLE",""},
    {"MOUSSE",F::MossRelief,0.f,8.f,.5f,3.5f,Optical,"EPAISSEUR MOUSSE","0 = ORIGINAL / SPOM","MM"}};
inline constexpr Entry vegetation[]={
    {"DENSITE",F::FruitDensity,0,100,5,100,Spatial,"OCCUPATION TUILE","REGLAGE LIVE","%"},
    {"TAILLE MIN",F::FruitMin,0.1f,1.f,0.05f,0.4f,Spatial,"TAILLE MIN","REGLAGE LIVE","X"},
    {"TAILLE MAX",F::FruitMax,1.f,4.f,0.1f,2.2f,Spatial,"TAILLE MAX","REGLAGE LIVE","X"}
};
inline constexpr Entry sky[]={
    {"MODE CIEL",F::SkyMode,0.f,4.f,1.f,0.f,Overview,"JOUR / NUIT / NOIRE","ADJUST POUR CHANGER",""},
    {"LUNE TEINTE",F::MoonTint,0,100,5,50,Optical,"CENDRE / BLEU","TEINTE LUNAIRE","%"},
    {"CYCLE JOUR NUIT",F::SkyCycle,25,400,5,100,Spatial,"VITESSE DU CIEL","100% HISTORIQUE","%"},
    {"HEURE",F::SkyHour,0,24,.25f,12,Spatial,"PHASE SOLAIRE","0 / 24 MINUIT","H"}};
inline constexpr Entry membrane[]={
    {"MOTIF SPEED",F::PatternSpeed,0,3,.1f,.8f,Wave,"VITESSE MOTIF","DEPLACEMENT","X"},
    {"OPACITY",F::Opacity,0,45,1,5,Optical,"TRANSMISSION","OPACITE","%"},
    {"DEFORMATION",F::Deformation,0,20,1,8,Geometry,"REFRACTION","DEFORMATION","PX"},
    {"SUN GLITTER",F::Glitter,0,200,5,155,Optical,"LOBE LUMINEUX","INTENSITE","%"},
    {"GLITTER WIDTH",F::GlitterWidth,5,35,1,28,Spatial,"ANGLE DU LOBE","OUVERTURE","DEG"},
    {"WAVE STRENGTH",F::WaveStrength,0,200,5,100,Wave,"AMPLITUDE","ONDE MEMBRANE","%"},
    {"WAVE SPEED",F::WaveSpeed,.25f,2.5f,.05f,1,Wave,"PROPAGATION","VITESSE ONDE","X"},
    {"WAVE DAMPING",F::WaveDuration,.25f,2,.05f,1.05f,Wave,"AMORTISSEMENT","DUREE DE VAGUE","S"}};
inline constexpr Entry audio[]={
    {"VOLUME VENT",F::WindVolume,0,100,5,100,Wave,"VOLUME VENT","GAIN LINEAIRE","%"},
    {"VOLUME PLUIE",F::RainVolume,0,100,5,100,Wave,"VOLUME PLUIE","GAIN LINEAIRE","%"},
    {"FONDU SPATIAL",F::AudioTail,0,30,1,17,Spatial,"PORTEE AUDIO","APRES RAYON","M"}};
inline constexpr Entry inspect[]={
    {"ASSET",F::None,0,0,0,0,Geometry,"IDENTITE ASSET","VISER UN OBJET",""},
    {"POS JOUEUR",F::None,0,0,0,0,Spatial,"POSITION JOUEUR","NON CONNECTE",""},
    {"POS ASSET",F::None,0,0,0,0,Spatial,"POSITION ASSET","NON CONNECTE",""},
    {"DISTANCE",F::None,0,0,0,0,Spatial,"DISTANCE CIBLE","NON CONNECTE","M"}};
inline constexpr Entry transform[]={
    {"POSITION X",F::None,-10,10,.1f,0,Geometry,"AXE X","ESPACE MONDE","M"},
    {"POSITION Y",F::None,-10,10,.1f,0,Geometry,"AXE Y","ESPACE MONDE","M"},
    {"POSITION Z",F::None,-10,10,.1f,0,Geometry,"AXE Z","ESPACE MONDE","M"},
    {"ROTATION X",F::None,-180,180,5,0,Geometry,"ROTATION X","PIVOT","DEG"},
    {"ROTATION Y",F::None,-180,180,5,0,Geometry,"ROTATION Y","PIVOT","DEG"},
    {"ROTATION Z",F::None,-180,180,5,0,Geometry,"ROTATION Z","PIVOT","DEG"},
    {"ECHELLE",F::None,.1f,3,.1f,1,Geometry,"ECHELLE OBJET","PIVOT","X"}};
inline constexpr Entry material[]={
    {"COULEUR",F::None,0,100,5,50,Optical,"TEINTE SURFACE","A RACCORDER","%"},
    {"RUGOSITE",F::None,0,100,5,50,Optical,"LOBE SPECULAIRE","A RACCORDER","%"},
    {"REFLEXION",F::None,0,100,5,50,Optical,"REFLET SURFACE","A RACCORDER","%"},
    {"EMISSIVITE",F::None,0,100,5,0,Optical,"EMISSION","A RACCORDER","%"}};
inline constexpr Entry building[]={
    {"SALLE",F::None,0,0,0,0,Geometry,"PORTEE SALLE","COLOR EXISTANT",""},
    {"ETAGE",F::None,0,0,0,0,Geometry,"PORTEE ETAGE","COLOR EXISTANT",""},
    {"EDIFICE",F::None,0,0,0,0,Geometry,"PORTEE EDIFICE","COLOR EXISTANT",""},
    {"REGENERER",F::None,0,0,0,0,Geometry,"REGENERATION","COLOR EXISTANT",""},
    {"CANNER",F::None,0,0,0,0,Geometry,"CANNER","COLOR EXISTANT",""},
    {"DECANNER",F::None,0,0,0,0,Geometry,"DECANNER","COLOR EXISTANT",""},
    {"VARIANTE",F::None,1,99,1,1,Geometry,"VARIANTE","COLOR EXISTANT",""},
    {"FIX ROOM",F::None,0,0,0,0,Geometry,"FIX ROOM","COLOR EXISTANT",""}};
inline constexpr Entry plaster[]={
    {"JOINT",F::None,0,0,0,0,Geometry,"INSPECTION","COLOR EXISTANT",""},
    {"QUALITE",F::None,1,3,1,2,Geometry,"QUALITE JOINT","COLOR EXISTANT",""},
    {"VALIDATION",F::None,0,0,0,0,Geometry,"VALIDER JOINT","COLOR EXISTANT",""}};
inline constexpr Entry flies[]={
    {"ACTIVITE",F::ForestInsects,0,100,5,40,Weather,"ESSAIM UNIQUE","DENSITE","%"},
    {"TAILLE",F::FlySize,0.25f,2.f,0.05f,1.f,Spatial,"TAILLE","REGLAGE LIVE","%"},
    {"HAUTEUR",F::FlyHeight,0.4f,1.8f,0.05f,1.15f,Spatial,"HAUTEUR","REGLAGE LIVE","M"}};
inline constexpr Entry firefly[]={
    {"PULSATION",F::FireflyDuty,0.05f,0.4f,0.01f,0.15f,Wave,"PULSATION","REGLAGE LIVE","%"},
    {"ENERGIE",F::FireflyPower,0.f,3.f,0.05f,1.f,Optical,"ENERGIE SURFACES","REGLAGE LIVE","%"},
    {"PUISSANCE PBR",F::MicroFireflyGain,0,2000,25,100,Optical,"LUMIERE SURFACES","HALO INCHANGE","%"},
    {"PORTEE PBR",F::MicroFireflyRange,.25f,2.f,.05f,.75f,Spatial,"PORTEE SURFACES","HALO INCHANGE","M"},
    {"BOOST ECORCE",F::MicroBarkBoost,0,400,10,200,Optical,"ECORCE PBR","HALO INCHANGE","%"},
    {"GUIDAGE",F::FireflyGuide,0,100,5,100,Spatial,"VEGETATION VISIBLE","REPARTITION","%"},
    {"CORPS LUMINEUX",F::FireflyBodyGain,0,100,1,35,Optical,"POINT / HALO","PBR INCHANGE","%"}};
inline constexpr Entry bigRed[]={
    {"IDLE RPM",F::BigRedIdle,750.f,1200.f,10.f,920.f,Dial,"IDLE RPM","REGLAGE LIVE","RPM"},
    {"INERTIA",F::BigRedInertia,0.03f,0.15f,0.001f,0.065f,Geometry,"INERTIA","REGLAGE LIVE","KG M2"},
    {"LOW TORQUE",F::BigRedTorque,50.f,150.f,5.f,100.f,Geometry,"LOW TORQUE","REGLAGE LIVE","%"},
    {"CLUTCH",F::BigRedClutch,15.f,45.f,1.f,29.f,Geometry,"CLUTCH","REGLAGE LIVE","NM"},
    {"SHIFT DIP",F::BigRedShiftDip,0.f,150.f,5.f,70.f,Dial,"SHIFT DIP","REGLAGE LIVE","RPM"},
    {"MISFIRE LOW",F::BigRedMisfireLow,0.f,300.f,5.f,100.f,Wave,"MISFIRE LOW","REGLAGE LIVE","%"},
    {"MISFIRE HIGH",F::BigRedMisfireHigh,0.f,300.f,5.f,100.f,Wave,"MISFIRE HIGH","REGLAGE LIVE","%"},
    {"HEADLIGHT",F::BigRedHeadlamp,0.f,720.f,10.f,360.f,Optical,"HEADLIGHT","REGLAGE LIVE","X"},
    {"CABOCHON AV",F::BigRedLensGain,0,1200,25,400,Optical,"LUMINANCE VERRE","BEAM INCHANGE","%"},
    {"TAIL LIGHT",F::BigRedTail,0.f,200.f,5.f,100.f,Optical,"TAIL LIGHT","REGLAGE LIVE","%"},
    {"BRAKE LIGHT",F::BigRedBrake,0.f,200.f,5.f,100.f,Optical,"BRAKE LIGHT","REGLAGE LIVE","%"},
    {"TAIL PBR",F::MicroVehicleGain,0,2000,25,100,Optical,"LUMIERE SURFACES","GAIN FEU ARRIERE","%"},
    {"TAIL RANGE",F::MicroTailRange,.25f,3.f,.05f,2.5f,Spatial,"PORTEE FEU AR","METRES","M"},
    {"TAIL NEAR",F::MicroTailNearBoost,100,600,25,100,Optical,"BOOST PROXIMITE","5 A 60 CM","%"},
    {"VOL P1 RPM",F::BigRedVolumeX1,500.f,2500.f,50.f,920.f,Wave,"VOL P1 RPM","COURBE AUDIO","RPM"},
    {"VOL P1 GAIN",F::BigRedVolumeY1,0.f,500.f,5.f,300.f,Wave,"VOL P1 GAIN","COURBE AUDIO","%"},
    {"VOL P2 RPM",F::BigRedVolumeX2,2600.f,5500.f,50.f,3500.f,Wave,"VOL P2 RPM","COURBE AUDIO","RPM"},
    {"VOL P2 GAIN",F::BigRedVolumeY2,0.f,500.f,5.f,200.f,Wave,"VOL P2 GAIN","COURBE AUDIO","%"},
    {"VOL P3 RPM",F::BigRedVolumeX3,5600.f,7800.f,50.f,7800.f,Wave,"VOL P3 RPM","COURBE AUDIO","RPM"},
    {"VOL P3 GAIN",F::BigRedVolumeY3,0.f,500.f,5.f,150.f,Wave,"VOL P3 GAIN","COURBE AUDIO","%"}};
inline constexpr Entry bike[]={
    {"IDLE RPM",F::BikeIdle,750.f,1600.f,10.f,1200.f,Dial,"IDLE RPM","REGLAGE LIVE","RPM"},
    {"INERTIA",F::BikeInertia,0.03f,0.15f,0.001f,0.082f,Geometry,"INERTIA","REGLAGE LIVE","KG M2"},
    {"LOW TORQUE",F::BikeTorque,50.f,150.f,5.f,100.f,Geometry,"LOW TORQUE","REGLAGE LIVE","%"},
    {"TORQUE 1000",F::BikeTorque1000,0.f,100.f,1.f,15.f,Graph,"COUPLE MOTEUR","LIVE APRES 2 SEC","NM"},
    {"TORQUE 1900",F::BikeTorque1900,0.f,100.f,1.f,22.f,Graph,"COUPLE MOTEUR","LIVE APRES 2 SEC","NM"},
    {"TORQUE 3000",F::BikeTorque3000,0.f,100.f,1.f,32.f,Graph,"COUPLE MOTEUR","LIVE APRES 2 SEC","NM"},
    {"TORQUE 4800",F::BikeTorque4800,0.f,100.f,1.f,39.f,Graph,"COUPLE MOTEUR","LIVE APRES 2 SEC","NM"},
    {"TORQUE 6400",F::BikeTorque6400,0.f,100.f,1.f,35.f,Graph,"COUPLE MOTEUR","LIVE APRES 2 SEC","NM"},
    {"TORQUE 7950",F::BikeTorque7950,0.f,100.f,1.f,25.f,Graph,"COUPLE MOTEUR","LIVE APRES 2 SEC","NM"},
    {"CLUTCH",F::BikeClutch,15.f,100.f,1.f,46.f,Geometry,"CLUTCH","REGLAGE LIVE","NM"},
    {"SHIFT DIP",F::BikeShiftDip,0.f,150.f,5.f,70.f,Dial,"SHIFT DIP","REGLAGE LIVE","RPM"},
    {"MISFIRE LOW",F::BikeMisfireLow,0.f,300.f,5.f,100.f,Wave,"MISFIRE LOW","REGLAGE LIVE","%"},
    {"MISFIRE HIGH",F::BikeMisfireHigh,0.f,300.f,5.f,100.f,Wave,"MISFIRE HIGH","REGLAGE LIVE","%"},
    {"HEADLIGHT",F::BikeHeadlamp,0.f,720.f,10.f,360.f,Optical,"HEADLIGHT","REGLAGE LIVE","X"},
    {"CABOCHON AV",F::BikeLensGain,0,1200,25,400,Optical,"LUMINANCE VERRE","BEAM INCHANGE","%"},
    {"TAIL LIGHT",F::BikeTail,0.f,200.f,5.f,100.f,Optical,"TAIL LIGHT","REGLAGE LIVE","%"},
    {"BRAKE LIGHT",F::BikeBrake,0.f,200.f,5.f,100.f,Optical,"BRAKE LIGHT","REGLAGE LIVE","%"},
    {"TAIL PBR",F::MicroVehicleGain,0,2000,25,100,Optical,"LUMIERE SURFACES","GAIN FEU ARRIERE","%"},
    {"TAIL RANGE",F::MicroTailRange,.25f,3.f,.05f,2.5f,Spatial,"PORTEE FEU AR","METRES","M"},
    {"TAIL NEAR",F::MicroTailNearBoost,100,600,25,100,Optical,"BOOST PROXIMITE","5 A 60 CM","%"},
    {"VOL P1 RPM",F::BikeVolumeX1,500.f,2500.f,50.f,1200.f,Wave,"VOL P1 RPM","COURBE AUDIO","RPM"},
    {"VOL P1 GAIN",F::BikeVolumeY1,0.f,500.f,5.f,300.f,Wave,"VOL P1 GAIN","COURBE AUDIO","%"},
    {"VOL P2 RPM",F::BikeVolumeX2,2600.f,5500.f,50.f,3500.f,Wave,"VOL P2 RPM","COURBE AUDIO","RPM"},
    {"VOL P2 GAIN",F::BikeVolumeY2,0.f,500.f,5.f,200.f,Wave,"VOL P2 GAIN","COURBE AUDIO","%"},
    {"VOL P3 RPM",F::BikeVolumeX3,5600.f,8000.f,50.f,7800.f,Wave,"VOL P3 RPM","COURBE AUDIO","RPM"},
    {"VOL P3 GAIN",F::BikeVolumeY3,0.f,500.f,5.f,150.f,Wave,"VOL P3 GAIN","COURBE AUDIO","%"},
    {"CENTRE GRAVITE",F::BikeWheelieCg,.45f,1.15f,.01f,.90f,Geometry,"HAUTEUR MASSE","CABRAGE PHYSIQUE","M"}};
struct Group {const char* label;std::span<const Entry> entries;Visual visual;};
inline constexpr Group perfGroups[]={{"GLOBAL",perfGlobal,Dial},{"GPU",perfGpu,Graph},{"SCENE",perfScene,Geometry},{"MG2",perfMg2,Graph}};
inline constexpr Group graphicsGroups[]={{"RESOLUTION",resolution,Optical},{"IMAGE",image,Optical},{"LIGHTING",lighting,Spatial}};
inline constexpr Group weatherGroups[]={{"ATMOSPHERE",atmosphere,Optical},{"WIND",wind,Weather},{"PRECIPITATION",precipitation,Weather},{"SKY",sky,Spatial},{"MEMBRANE",membrane,Wave},{"AUDIO",audio,Wave}};
inline constexpr Entry portal[]={
    {"CRISTAUX ACTIFS",F::OrganicCrystals,0,100,1,100,Optical,"FACETTES SOURCE","REFRACTION COLOREE","%"},
    {"FOG",F::OrganicFog,0,400,5,100,Optical,"DENSITE UNIFORME","V18.2 = 100%","%"},
    {"FILM OPACITY",F::PortalOpacity,0,100*PortalFilmLimits::OpacityMax,.5f,5,Optical,"TRANSMISSION","MEMBRANE LIQUIDE","%"},
    {"FILM REFRACTION",F::PortalRefraction,0,PortalFilmLimits::RefractionMax,1,8,Optical,"DEPLACEMENT UV","PX REF 2720","PX"},
    {"FILM SPEED",F::PortalPattern,0,PortalFilmLimits::PatternMax,.1f,.8f,Wave,"ONDE AU REPOS","LIMITE 72 HZ","X"},
    {"RIPPLE STRENGTH",F::PortalRippleStrength,0,100*PortalFilmLimits::StrengthMax,5,100,Wave,"AMPLITUDE CONTACT","CRETE LIQUIDE","%"},
    {"RIPPLE DURATION",F::PortalRippleDuration,PortalFilmLimits::DurationMin,PortalFilmLimits::DurationMax,.01f,1.05f,Wave,"DUREE ONDE","HORLOGE X0.4","S"},
    {"FILM TINT R",F::PortalTintR,0,100,1,100,Optical,"TEINTE ROUGE","GAIN LINEAIRE","%"},
    {"FILM TINT G",F::PortalTintG,0,100,1,100,Optical,"TEINTE VERTE","GAIN LINEAIRE","%"},
    {"FILM TINT B",F::PortalTintB,0,100,1,100,Optical,"TEINTE BLEUE","GAIN LINEAIRE","%"}};
inline constexpr Entry timing[]={{"EXITVEHICULE",F::ExitVehicle,float(VehicleInteraction::ExitMinMs),float(VehicleInteraction::ExitMaxMs),10.f,float(VehicleInteraction::ExitDefaultMs),Overview,"HOLD B / SORTIE","DELAI COMMUN","MS"}};
inline constexpr Entry altitudeLod[]={
    {"FORETALTITUDERATIO",F::ForestAltitudeRatio,10.f,10000.f,1.f,112.f,Graph,"AUX A-F / POINT","ADJUST X OU Y","M"},
    };
inline constexpr Group gameplayGroups[]={{"TIMING",timing,Overview},{"LOD",altitudeLod,Graph}};
inline constexpr Entry ferns[]={
    {"DENSITE",F::FernDensity,0.f,400.f,25.f,100.f,Spatial,"ROSETTES / PATCH","0 A 400%","%"}};
inline constexpr Group floraGroups[]={{"FORET",forest,Spatial},{"VEGETATION",vegetation,Spatial},{"PORTAIL",portal,Optical},{"FOUGERE",ferns,Spatial}};
inline constexpr Group editorGroups[]={{"INSPECT",inspect,Geometry},{"TRANSFORM",transform,Geometry},{"MATERIAL",material,Optical},{"BUILDING",building,Geometry},{"PLASTER",plaster,Geometry}};
inline constexpr Entry humanGhosts[]={{"PRESENCE",F::HumanGhosts,0.f,1.f,1.f,1.f,Spatial,"TRAVAILLEURS FANTOMES","ENABLE / DISABLE",""}};
inline constexpr Group faunaGroups[]={{"MOUCHE",flies,Spatial},{"LUCIOLE",firefly,Optical},{"HUMAIN",humanGhosts,Spatial}};
inline constexpr Entry shuttleMix[]={
    {"JET MIN",F::ShuttleJetMin,0,100,5,10,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"JET MAX",F::ShuttleJetMax,0,100,5,72,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"FAN MIN",F::ShuttleFanMin,0,100,5,8,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"FAN MAX",F::ShuttleFanMax,0,100,5,60,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"IMPACTS",F::ShuttleImpact,0,100,5,65,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"IGNITION",F::ShuttleIgnition,0,100,5,72,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"DUST DENSITY",F::ShuttleDust,0,100,5,65,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"EXTERIOR",F::ShuttleExterior,0,100,5,30,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"}};
inline constexpr Entry shuttleAudio[]={
    {"EVENT",F::ShuttleAudioCue,0,11,1,0,Overview,"PROFIL EXISTANT","REGLAGE LIVE",""},
    {"GAIN",F::ShuttleAudioGain,0,200,5,100,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"PITCH",F::ShuttleAudioPitch,25,200,5,100,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"}};
inline constexpr Entry shuttleHaptic[]={
    {"EVENT",F::ShuttleHapticCue,0,11,1,0,Overview,"PROFIL EXISTANT","REGLAGE LIVE",""},
    {"MODE",F::ShuttleHapticMode,0,3,1,0,Overview,"PROFIL EXISTANT","REGLAGE LIVE",""},
    {"FORCE",F::ShuttleHapticForce,0,100,5,0,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"DURATION",F::ShuttleHapticDuration,10,2000,10,32,Overview,"PROFIL EXISTANT","REGLAGE LIVE","MS"},
    {"DELAY",F::ShuttleHapticDelay,0,2000,10,0,Overview,"PROFIL EXISTANT","REGLAGE LIVE","MS"},
    {"ECHO FORCE",F::ShuttleHapticEcho,0,100,5,100,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"ECHO DURATION",F::ShuttleHapticEchoDuration,10,2000,10,32,Overview,"PROFIL EXISTANT","REGLAGE LIVE","MS"},
    {"INTERVAL",F::ShuttleHapticInterval,10,2000,10,65,Overview,"PROFIL EXISTANT","REGLAGE LIVE","MS"}};
inline constexpr Entry shuttleMaterials[]={
    {"MATERIAL",F::ShuttleMaterialSlot,0,16,1,0,Overview,"PROFIL EXISTANT","REGLAGE LIVE",""},
    {"RED",F::ShuttleMaterialRed,0,300,5,100,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"GREEN",F::ShuttleMaterialGreen,0,300,5,100,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"BLUE",F::ShuttleMaterialBlue,0,300,5,100,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"GAMMA",F::ShuttleMaterialGamma,25,300,5,100,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"UV",F::ShuttleMaterialUv,10,400,5,100,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"ROUGHNESS",F::ShuttleMaterialRough,-100,100,5,0,Overview,"PROFIL EXISTANT","REGLAGE LIVE","PT"},
    {"NORMAL",F::ShuttleMaterialNormal,0,300,5,100,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"METALLIC",F::ShuttleMaterialMetal,-100,100,5,0,Overview,"PROFIL EXISTANT","REGLAGE LIVE","PT"},
    {"EMISSION",F::ShuttleMaterialEmission,0,400,5,100,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"},
    {"OPACITY",F::ShuttleMaterialOpacity,0,200,5,100,Overview,"PROFIL EXISTANT","REGLAGE LIVE","%"}};
inline constexpr Entry shuttleFactory[]={
    {"SAVE FACTORY",F::ShuttleFactory,0,1,1,0,Overview,"SET TWICE 4 SEC","TOUS PROFILS",""}};
inline constexpr Entry shipDev[]={
    {"ANGLE G",F::ShipAngleL,-40,40,1,0,Overview,"VAISSEAU","REGLAGE DEV","DEG"},
    {"ANGLE D",F::ShipAngleR,-40,40,1,0,Overview,"VAISSEAU","REGLAGE DEV","DEG"},
    {"ZONE NEUTRE",F::ShipDeadZone,0,45,1,10,Overview,"VAISSEAU","REGLAGE DEV","%"},
    {"REACTEURS",F::ShipReactor,0,125,5,100,Overview,"VAISSEAU","REGLAGE DEV","%"},
    {"ROTOR RPM X50",F::ShipFanRpm,12,120,1,77,Overview,"VAISSEAU","REGLAGE DEV",""},
    {"MONTEE X0.1 S",F::ShipFanRise,1,50,1,8,Overview,"VAISSEAU","REGLAGE DEV",""},
    {"FLAMMES X0.1",F::ShipFlames,30,70,1,30,Overview,"VAISSEAU","REGLAGE DEV",""}};
inline constexpr Entry shipBeams[]={
    {"AIR IMPURETE",F::ShipAirImpurity,0,100,1,10,Optical,"AIR HORS BROUILLARD","REGLAGE LIVE","%"},
    {"CONTOURS",F::ShipBeamSoftness,5,80,1,35,Optical,"PENOMBRE OPTIQUE","REGLAGE LIVE","%"},
    {"DIFFUSION",F::ShipBeamScatter,0,300,5,100,Optical,"VOLUME SEULEMENT","PBR INCHANGE","%"},
    {"QUALITE NUIT",F::ShipBeamSamples,4,24,1,12,Overview,"ECHANTILLONS MAX","ADAPTATIF JOUR NUIT",""},
    {"HIGH PORTEE",F::ShipHighRange,120,400,5,180,Optical,"PHARES DE ROUTE","REGLAGE LIVE","M"},
    {"HIGH INTENSITE",F::ShipHighIntensity,0,100,5,80,Optical,"PHARES DE ROUTE","REGLAGE LIVE","%"},
    {"HIGH ELEVATION",F::ShipHighElevation,0,20,1,6,Optical,"RELATIF LOW BEAM","REGLAGE LIVE","DEG"}};
inline constexpr Entry shipCruiseGlass[]={
    {"X4 VOLUME",F::ShipCruiseVolume,0,100,5,50,Overview,"RONRONNEMENT ARRIERE","REGLAGE LIVE","%"},
    {"CONDENSATION",F::ShipCondensationRate,1,12,1,3,Optical,"GOUTTES TOUTE VERRIERE","AU DESSUS DE 110 M","/S"}};
inline constexpr Entry tires[]={
    {"TIRES ON",F::TireEnable,0.f,1.f,1.f,1.f,Wave,"TIRES ON","0 OFF / 1 ON",""},
    {"SOLO TIRES",F::TireSolo,0.f,1.f,1.f,0.f,Wave,"SOLO TIRES","MOTEUR MUET",""},
    {"GAIN GLOBAL",F::TireMaster,-24.f,24.f,1.f,0.f,Wave,"GAIN GLOBAL","GAIN AVANT MIX","DB"},
    {"VOL 0 KMH",F::TireDb0,-24.f,24.f,1.f,0.f,Graph,"VOL 0 KMH","COURBE VITESSE","DB"},
    {"VOL 10 KMH",F::TireDb10,-24.f,24.f,1.f,0.f,Graph,"VOL 10 KMH","COURBE VITESSE","DB"},
    {"VOL 25 KMH",F::TireDb25,-24.f,24.f,1.f,0.f,Graph,"VOL 25 KMH","COURBE VITESSE","DB"},
    {"VOL 50 KMH",F::TireDb50,-24.f,24.f,1.f,0.f,Graph,"VOL 50 KMH","COURBE VITESSE","DB"},
    {"VOL 75 KMH",F::TireDb75,-24.f,24.f,1.f,0.f,Graph,"VOL 75 KMH","COURBE VITESSE","DB"},
    {"VOL 100 KMH",F::TireDb100,-24.f,24.f,1.f,0.f,Graph,"VOL 100 KMH","COURBE VITESSE","DB"},
    {"VOL 150 KMH",F::TireDb150,-24.f,24.f,1.f,0.f,Graph,"VOL 150 KMH","COURBE VITESSE","DB"},
    {"VOL 250 KMH",F::TireDb250,-24.f,24.f,1.f,0.f,Graph,"VOL 250 KMH","COURBE VITESSE","DB"},
    {"FACTORY RESET",F::TireReset,0.f,1.f,1.f,0.f,Wave,"FACTORY RESET","SET - RESET TOUT",""}};
inline constexpr Entry tireCoefficients[]={
    {"CHANT",F::TireSing,0.f,100.f,5.f,100.f,Wave,"CHANT","TONAL / BRUIT","%"},
    {"HARMONIQUE 2",F::TireH2,0.f,300.f,5.f,100.f,Wave,"HARMONIQUE 2","OCTAVE","%"},
    {"HARMONIQUE 3",F::TireH3,0.f,300.f,5.f,100.f,Wave,"HARMONIQUE 3","QUINTE / OCTAVE","%"},
    {"HARMONIQUES 4/5",F::TireUpper,0.f,300.f,5.f,100.f,Wave,"HARMONIQUES 4/5","GRAIN TONAL","%"},
    {"CHANT TERRE",F::TireSingDirt,0.f,100.f,5.f,55.f,Wave,"CHANT TERRE","TONALITE TERRE","%"},
    {"CHANT PLEIN",F::TireSingSpeed,10.f,80.f,5.f,35.f,Wave,"CHANT PLEIN","FIN TRANSITION","KMH"},
    {"GAIN AVANT",F::TireFront,0.f,400.f,5.f,100.f,Wave,"GAIN AVANT","PNEU AVANT","%"},
    {"GAIN ARRIERE",F::TireRear,0.f,400.f,5.f,100.f,Wave,"GAIN ARRIERE","ESSIEU RIGIDE","%"},
    {"ROULEMENT",F::TireRolling,0.f,400.f,5.f,100.f,Wave,"ROULEMENT","BRUIT CONTINU","%"},
    {"CRAMPONS",F::TireImpact,0.f,400.f,5.f,100.f,Wave,"CRAMPONS","IMPACTS PERIODIQUES","%"},
    {"BRILLANCE",F::TireBrightness,0.f,300.f,5.f,100.f,Wave,"BRILLANCE","HAUTES FREQUENCES","%"},
    {"RESONANCE",F::TireDecay,25.f,400.f,5.f,100.f,Wave,"RESONANCE","DUREE DES IMPACTS","%"},
    {"ASPHALTE GAIN",F::TireAsphalt,0.f,400.f,5.f,100.f,Wave,"ASPHALTE GAIN","GAIN DU SOL","%"},
    {"TERRE GAIN",F::TireDirt,0.f,400.f,5.f,100.f,Wave,"TERRE GAIN","GAIN DU SOL","%"},
    {"ASPHALTE CRAMP",F::TireAsphaltLugs,0.f,400.f,5.f,100.f,Wave,"ASPHALTE CRAMP","IMPACTS ASPHALTE","%"},
    {"TERRE CRAMP",F::TireDirtLugs,0.f,400.f,5.f,100.f,Wave,"TERRE CRAMP","IMPACTS TERRE","%"},
    {"ASPHALTE TON",F::TireAsphaltTone,25.f,400.f,5.f,100.f,Wave,"ASPHALTE TON","FILTRE DE SOL","%"},
    {"TERRE TON",F::TireDirtTone,25.f,400.f,5.f,100.f,Wave,"TERRE TON","FILTRE DE SOL","%"},
    {"SPATIALISATION",F::TireStereo,0.f,200.f,5.f,100.f,Wave,"SPATIALISATION","LARGEUR STEREO","%"}};
inline constexpr Group vehicleGroups[]={{"BIG RED",bigRed,Geometry},{"MOTO",bike,Geometry},{"SHIP MIX",shuttleMix,Overview},{"SHIP AUDIO",shuttleAudio,Overview},{"MATERIALS",shuttleMaterials,Overview},{"SHIP FACTORY",shuttleFactory,Overview},{"SHIP DEV",shipDev,Overview},{"SHIP BEAMS",shipBeams,Optical},{"SHIP CRUISE/GLASS",shipCruiseGlass,Overview},{"TIRES",tires,Graph},{"TIRES COEFF",tireCoefficients,Wave}};
inline constexpr Group hapticGroups[]={{"PRESETS",std::span<const Entry>{},Wave},{"ACTIONS",std::span<const Entry>{},Overview},{"OUTPUT",std::span<const Entry>{},Overview}};
inline constexpr Entry immersionSteamVR[]={
    {"WORLD SCALE",F::ImmersionSteamVR,50.f,200.f,1.f,100.f,Optical,"TRACKING / STYLE","50-200% / SET","%"}};
inline constexpr Entry immersionUnreal[]={
    {"WORLD TO METERS",F::ImmersionUnreal,50.f,150.f,1.f,100.f,Optical,"TRACKING COMPLET","50-150 / SET",""}};
inline constexpr Entry immersionDCS[]={
    {"FORCE IPD",F::ImmersionDCS,45.f,80.f,.5f,0.f,Optical,"ICD / DCS STYLE","45-80 MM / SET","MM"}};
inline constexpr Entry immersionOpenXR[]={
    {"WORLD SCALE",F::ImmersionOpenXR,50.f,150.f,.5f,100.f,Optical,"TOOLKIT / STEREO","50-150% / SET","%"}};
inline constexpr Group immersionGroups[]={{"STEAMVR",immersionSteamVR,Optical},{"UNREAL",immersionUnreal,Optical},{"DCS",immersionDCS,Optical},{"OPENXR",immersionOpenXR,Optical}};
struct Root {const char* label;std::span<const Group> groups;Visual visual;};
// Stable root IDs: renderer and editor dispatch use these, never a visible row index.
inline constexpr Root roots[]={{"PERFORMANCE",perfGroups,Dial},{"RENDU",graphicsGroups,Optical},{"CIEL / METEO",weatherGroups,Weather},{"EDITEUR",editorGroups,Geometry},{"FAUNE",faunaGroups,Spatial},{"VEHICULES",vehicleGroups,Geometry},{"FLORE",floraGroups,Spatial},{"COMMANDES",gameplayGroups,Overview},{"HAPTIQUES",hapticGroups,Wave},{"IMMERSION",immersionGroups,Optical},{"PARAMETRES",std::span<const Group>{},Overview}};
inline constexpr unsigned SettingsRoot=10u;
// Destination is defined once; the settings IDs and all profile keys are unchanged.
inline constexpr bool IniOnly(F f){
    return f==F::WeatherRadius||f==F::AudioTail||f==F::GlitterWidth||
        f==F::WaveSpeed||f==F::WaveDuration;
}
inline constexpr bool LiveEntry(unsigned root,unsigned group,F f){
    switch(root){
        case 0:return true;
        case 1:return f==F::DlssScale||f==F::SceneReflections||f==F::SolarVisibility;
        case 2:return group==0||group==2||(group==1&&f==F::WeatherIntensity)||
            (group==3&&f!=F::MoonTint);
        case 3:return group==0||group==3||group==4;
        case 4:return f==F::ForestInsects||f==F::HumanGhosts||f==F::FireflyPower||
            f==F::MicroFireflyGain||f==F::MicroFireflyRange||f==F::FireflyGuide||f==F::FireflyBodyGain;
        case 5:return (f>=F::TireEnable&&f<=F::TireSingSpeed)||f==F::BigRedHeadlamp||f==F::BigRedLensGain||f==F::BigRedTail||f==F::BigRedBrake||
            f==F::BikeHeadlamp||f==F::BikeLensGain||f==F::BikeTail||f==F::BikeBrake||
            (group==7&&f!=F::ShipBeamSamples);
        case 6:return f!=F::FirShare&&f!=F::SpruceShare;
        default:return false;
    }
}
class Shell {
    unsigned level_{1},root_{},group_{},cursor_{},view_{};
    std::array<unsigned,2> hapticCounts_{};
    bool territoryReview_{},pauseAvailable_{},advanced_{};
    bool Filtered()const{return pauseAvailable_&&!territoryReview_;}
    bool EntryAllowed(unsigned r,unsigned g,const Entry& e)const{
        if(!Filtered())return true;
        if(IniOnly(e.feature))return false;
        // These editor groups have no setters; do not offer phantom controls.
        if(r==3&&(g==1||g==2))return false;
        return LiveEntry(r,g,e.feature)!=advanced_;
    }
    bool GroupAllowed(unsigned r,unsigned g)const{
        if(!Filtered())return true;
        if(r==8u)return advanced_;
        for(const auto& e:roots[r].groups[g].entries)if(EntryAllowed(r,g,e))return true;
        return false;
    }
    bool RootAllowed(unsigned r)const{
        if(r==SettingsRoot)return Filtered();
        if(!Filtered())return true;
        for(unsigned g=0;g<roots[r].groups.size();++g)if(GroupAllowed(r,g))return true;
        return false;
    }
    unsigned RootAt(unsigned ordinal)const{
        if(Filtered()&&advanced_){if(!ordinal)return SettingsRoot;--ordinal;}
        for(unsigned r=0;r<std::size(roots);++r){
            if(advanced_&&r==SettingsRoot)continue;
            if(RootAllowed(r)&&!ordinal--)return r;
        }
        return 0;
    }
    unsigned GroupAt(unsigned r,unsigned ordinal)const{
        for(unsigned g=0;g<roots[r].groups.size();++g)
            if(GroupAllowed(r,g)&&!ordinal--)return g;
        return unsigned(roots[r].groups.size());
    }
    unsigned RootOrdinal(unsigned r)const{
        const unsigned n=RootCount();
        for(unsigned i=0;i<n;++i)if(RootAt(i)==r)return i;
        return 0;
    }
    unsigned GroupOrdinal(unsigned r,unsigned g)const{
        for(unsigned i=0;i<GroupCount(r);++i)if(GroupAt(r,i)==g)return i;
        return 0;
    }
    unsigned RootCount()const{
        unsigned n=0;for(unsigned r=0;r<std::size(roots);++r)n+=RootAllowed(r)?1u:0u;return n;
    }
    unsigned GroupCount(unsigned r)const{
        unsigned n=0;for(unsigned g=0;g<roots[r].groups.size();++g)n+=GroupAllowed(r,g)?1u:0u;return n;
    }
    void ToggleAdvanced(){
        advanced_=!advanced_;level_=1;root_=group_=view_=0;
        cursor_=RootOrdinal(SettingsRoot);
    }
public:
    unsigned Level()const{return level_;}
    bool Advanced()const{return advanced_;}
    void SetPauseAvailable(bool value){
        if(value==pauseAvailable_)return;
        pauseAvailable_=value;advanced_=false;level_=1;root_=group_=cursor_=view_=0;
    }
    bool HapticLeaf()const{return level_==3&&root_==8u;}
    bool IsHapticActions()const{return HapticLeaf()&&group_==1u;}
    bool IsHapticOutput()const{return HapticLeaf()&&group_==2u;}
    void SetHapticCounts(unsigned p,unsigned a){hapticCounts_={p,a};if(HapticLeaf())cursor_=std::min(cursor_,Count()?Count()-1:0u);}
    void SetTerritoryReview(){territoryReview_=true;}
    void SelectHapticRow(unsigned row){if(HapticLeaf())cursor_=std::min(row,Count()?Count()-1:0u);}
    unsigned RootIndex()const{return level_==1?RootAt(cursor_):root_;}
    const Root& CurrentRoot()const{return roots[RootIndex()];}
    const Group* CurrentGroup()const{
        if(level_==1)return nullptr;
        const auto i=level_==2?GroupAt(root_,cursor_):group_;
        return i<CurrentRoot().groups.size()?&CurrentRoot().groups[i]:nullptr;
    }
    const Entry* EntryAt(unsigned ordinal)const{
        if(level_!=3||HapticLeaf())return nullptr;
        const auto* g=CurrentGroup();if(!g)return nullptr;
        for(const auto& e:g->entries)if(EntryAllowed(root_,group_,e)&&!ordinal--)return &e;
        return nullptr;
    }
    const Entry* CurrentEntry()const{return EntryAt(cursor_);}
    unsigned Count()const{
        if(level_==1)return RootCount();
        if(level_==2)return GroupCount(root_);
        if(IsHapticOutput())return 4u;
        if(HapticLeaf())return hapticCounts_[group_];
        const auto* g=CurrentGroup();unsigned n=0;
        if(g)for(const auto& e:g->entries)n+=EntryAllowed(root_,group_,e)?1u:0u;
        return n;
    }
    unsigned Cursor()const{return cursor_;}
    unsigned View()const{return view_;}
    Visual Kind()const{
        if(const auto* e=CurrentEntry())return e->visual;
        if(const auto* g=CurrentGroup())return g->visual;
        return CurrentRoot().visual;
    }
    unsigned ViewCount()const{
        if(RootIndex()==9u)return 1u;
        if(const auto* e=CurrentEntry()){
            if(e->feature==F::Mg2PixelError||e->feature==F::ForestAltitudeRatio)return 6u;
        }
        return HapticLeaf()?(IsHapticActions()||IsHapticOutput()?1u:17u):RootIndex()==6u?4u:RootIndex()==5u?2u:Kind()==Dial||Kind()==Graph?2u:RootIndex()==1u?3u:2u;
    }
    const char* Label(unsigned i)const{
        if(i>=Count())return "";
        if(level_==1){const auto r=RootAt(i);return r==SettingsRoot&&advanced_?"REPRENDRE":roots[r].label;}
        if(level_==2)return roots[root_].groups[GroupAt(root_,i)].label;
        if(const auto* e=EntryAt(i))return e->label;
        return "";
    }
    void Move(int delta){
        const auto n=int(Count());if(!n)return;
        const auto next=unsigned(std::clamp(int(cursor_)+delta,0,n-1));
        if(next!=cursor_){cursor_=next;view_=0;}
    }
    void Enter(){
        if(!Count())return;
        if(level_==1){
            const auto r=RootAt(cursor_);if(r==SettingsRoot){ToggleAdvanced();return;}
            root_=r;level_=2;cursor_=view_=0;
        }else if(level_==2){group_=GroupAt(root_,cursor_);level_=3;cursor_=view_=0;}
    }
    void Back(){
        if(level_==1){if(advanced_)ToggleAdvanced();return;}
        cursor_=level_==3?GroupOrdinal(root_,group_):RootOrdinal(root_);--level_;view_=0;
    }
    void NextView(){view_=(view_+1)%ViewCount();}

};
}

#pragma once
#include "ProceduralAudioDSP.h"
#include "PowertrainSimulation.h"
#include <algorithm>
#include <cmath>

namespace fairlady {
struct Knob {
    const wchar_t* label;
    float* value;
    float low, high;
    const wchar_t *unit, *part, *effect;
    float Fraction()const{return std::clamp((*value-low)/(high-low),0.f,1.f);}
    void Move(float v){*value=std::lerp(low,high,std::clamp(v,0.f,1.f));}
};
inline auto Workshop(AudioParameters& p,PowertrainConfig& c){
    auto& e=p.engine;
    auto& r=p.pipes;
    return std::array{
        Knob{L"Angle du V",&e.bankAngleDegrees,0.0f,180.0f,L"°",L"Orientation des bancs",L"Modifie la projection des efforts du piston."},
        Knob{L"Axe rayonnant",&e.blockRadiatorNormalDegrees,-180.0f,180.0f,L"°",L"Face du bloc écoutée",L"Fait ressortir un banc ou additionne les deux."},
        Knob{L"Mode du bloc",&e.blockModalFrequencyHz,70.0f,1200.0f,L"Hz",L"Résonance du carter",L"Du grondement grave à une note plus haute."},
        Knob{L"Amortissement",&e.blockDampingRatio,0.01f,0.8f,L"",L"Rigidité et pertes du bloc",L"De la résonance prolongée au coup sec."},
        Knob{L"Masse du bloc",&e.blockMassKg,60.0f,420.0f,L"kg",L"Masse vibrante",L"Un bloc lourd rayonne moins à force égale."},
        Knob{L"Alésage",&e.boreM,0.05f,0.13f,L"m",L"Diamètre du piston",L"Plus de surface augmente la force à pression égale."},
        Knob{L"Cylindrée",&e.displacementL,0.25f,8.0f,L"L",L"Volume balayé",L"Change le remplissage et la pression par combustion."},
        Knob{L"Pression crête",&e.peakCylinderPressurePa,2000000.0f,12000000.0f,L"Pa",L"Chambre de combustion",L"Plafond de pression et niveau relatif de la détente."},
        Knob{L"Ouverture éch.",&e.exhaustValveOpenDegreesAfterFire,60.0f,220.0f,L"°",L"Came d’échappement après PMH",L"Décale la détente par rapport au coup de bloc."},
        Knob{L"Admission",&e.intakeValveEventDegreesBeforeFire,240.0f,520.0f,L"°",L"Came d’admission avant PMH",L"Décale l’aspiration par rapport à la combustion."},
        Knob{L"Conduit adm.",&p.intake.runnerLengthM,0.08f,1.5f,L"m",L"Pipe d’admission",L"Retarde et atténue l’aspiration."},
        Knob{L"Plénum",&p.intake.plenumVolumeM3,0.0008f,0.016f,L"m³",L"Volume du collecteur d’admission",L"Plus de volume abaisse la résonance."},
        Knob{L"Primaire",&p.exhaust.runnerLengthM,0.08f,1.8f,L"m",L"Tube du collecteur",L"Longueur commune avant corrections par cylindre."},
        Knob{L"Pertes paroi",&p.exhaust.wallLossNepersPerM,0.0f,2.0f,L"Np/m",L"Paroi des tubes",L"Atténue davantage les trajets longs."},
        Knob{L"Passage turbo",&p.exhaust.turbinePressureTransmissionAtFullLoad,0.05f,1.0f,L"",L"Turbine de la ligne commune",L"Transmet plus de pression à pleine charge."},
        Knob{L"Attaque",&r.rise,1.0f,18.0f,L"°",L"Début de levée de soupape",L"Petit angle pour un claquement plus vif."},
        Knob{L"Détente",&r.decay,4.0f,65.0f,L"°",L"Vidange du cylindre",L"Allonge la queue de chaque impulsion."},
        Knob{L"Jet initial",&r.blow,0.0f,2.0f,L"×",L"Détente à l’ouverture",L"Ajoute du mordant à chaque coup sous charge."},
        Knob{L"Entrée d’air",&r.intake,0.0f,1.0f,L"×",L"Micro de la bouche d’admission",L"Fait ressortir l’aspiration."},
        Knob{L"Bloc direct",&r.block,0.0f,2.0f,L"×",L"Micro du bloc",L"Dose le choc mécanique au centre."},
        Knob{L"Ligne gauche",&r.left,0.3f,4.0f,L"m",L"Échappement gauche",L"Décale ses impulsions et ses retours."},
        Knob{L"Ligne droite",&r.right,0.3f,4.0f,L"m",L"Échappement droit",L"Un écart change les interférences entre bancs."},
        Knob{L"Retour 1",&r.reflection,-0.8f,0.8f,L"",L"Première réflexion du tube",L"Renforce ou creuse certaines fréquences selon le signe."},
        Knob{L"Retour 2",&r.echo,-0.5f,0.5f,L"",L"Deuxième réflexion du tube",L"Modifie la couleur du deuxième écho."},
        Knob{L"Pertes retour",&r.edgeLoss,300.0f,8000.0f,L"Hz",L"Absorption des parois",L"Laisse davantage d’aigus dans les échos."},
        Knob{L"Coupe-bas",&r.hp,15.0f,180.0f,L"Hz",L"Filtre de sortie",L"Enlève progressivement le sous-grave."},
        Knob{L"Coupe-haut",&r.lp,600.0f,12000.0f,L"Hz",L"Filtre du silencieux",L"Laisse passer les harmoniques aiguës."},
        Knob{L"Seuil du grain",&r.edge,180.0f,4000.0f,L"Hz",L"Filtre de présence",L"Choisit où l’accent sur le claquement commence."},
        Knob{L"Grain",&r.bright,0.0f,3.0f,L"×",L"Accent de présence",L"Renforce les fronts et le râpeux du jet."},
        Knob{L"Saturation",&r.saturation,1.0f,130.0f,L"×",L"Compression des lignes",L"Arrondit les crêtes et densifie les coups."},
        Knob{L"Lignes séparées",&r.side,0.0f,0.008f,L"",L"Niveau des deux sorties",L"Du bloc seul avec admission aux sorties dominantes."},
        Knob{L"Ligne commune",&r.common,0.0f,16.0f,L"×",L"Sortie du silencieux commun",L"Dose la partie réunie des deux collecteurs."},
        Knob{L"Oreille opposée",&r.cross,0.0f,1.0f,L"×",L"Diffraction autour de la tête",L"Atténue la séparation gauche et droite."},
        Knob{L"Retard opposé",&r.delay,0.0f,36.0f,L"éch.",L"Trajet entre oreilles à 48 kHz",L"Décale l’arrivée de 0 à 0,75 ms."},
        Knob{L"Ombre tête",&r.shadow,400.0f,12000.0f,L"Hz",L"Filtrage de l’oreille opposée",L"Restitue les aigus du côté éloigné."},
        Knob{L"Sol",&r.ambience,0.0f,2.0f,L"×",L"Réflexions courtes du sol",L"Du son direct à un espace plus présent."},
        Knob{L"Étage chaud",&r.drive,50.0f,1500.0f,L"×",L"Gain avant limiteur",L"Augmente la densité et comprime les sommets."},
        Knob{L"Sortie",&r.level,0.02f,0.8f,L"×",L"Gain après limiteur",L"Ajuste le niveau sans déplacer la saturation."},
        Knob{L"Gain général",&p.masterTrimDb,-20.0f,20.0f,L"dB",L"Mixage général",L"Ajuste le niveau final avant protection."},
        Knob{L"Rayonnement",&e.blockRadiationEfficiency,0.0f,0.5f,L"",L"Surface du bloc",L"Change l’énergie rayonnée par le carter."},
        Knob{L"Ralenti",&c.idleRpm,500.0f,1800.0f,L"tr/min",L"Régulateur du ralenti",L"Déplace le régime de repos."},
        Knob{L"Régime max.",&c.redlineRpm,2500.0f,9500.0f,L"tr/min",L"Limiteur et banc de reprise",L"Change la hauteur en haut de plage."},
        Knob{L"Couple crête",&c.peakTorqueNm,25.0f,1000.0f,L"Nm",L"Couple du moteur",L"Change la vitesse de montée en charge."},
        Knob{L"Inertie",&c.engineInertiaKgM2,0.05f,1.2f,L"kg·m²",L"Vilebrequin et volant",L"Ralentit les variations de régime."},
        Knob{L"Pression cible",&c.wastegateTargetBoostBar,0.0f,0.94f,L"bar",L"Wastegate du turbo",L"Change la charge si le turbo est présent."},
        Knob{L"Rapport de pont",&c.finalDrive,2.0f,6.0f,L"",L"Couple conique",L"Rapport court à droite, plus de tours à vitesse égale."},
        Knob{L"Décrochage",&c.converterStallRpm,1200.0f,4200.0f,L"tr/min",L"Convertisseur au démarrage",L"Déplace la montée en régime avant transmission."},
        Knob{L"Débit essence",&c.maximumFuelFlowGps,5.0f,90.0f,L"g/s",L"Limite d’alimentation",L"Limite l’énergie disponible à haut régime."},
        Knob{L"Charge du banc",&c.dynoLoadForceN,0.0f,6000.0f,L"N",L"Frein du dynamomètre",L"Freine les roues pour écouter sous charge."},
        Knob{L"Pente",&c.roadGradePercent,-10.0f,10.0f,L"%",L"Inclinaison de la route",L"De la descente à la reprise en montée."},
    };
}
inline void ResizeEngine(AudioParameters& p,PowertrainConfig& c,int n){
    n=std::clamp(n,1,12);
    auto& order=p.engine.firingOrder;
    bool used[13]{};
    int count=0;
    for(int id:order){
        if(id>=1 && id<=n && !used[id]){
            used[id]=true;
            order[count++]=id;
        }
    }
    for(int id=1;id<=12;id++)if(!used[id])order[count++]=id;
    c.cylinderCount=p.cylinders=n;
}
inline void SyncEngine(AudioParameters& p,PowertrainConfig& c){
    ResizeEngine(p,c,p.cylinders);
    c.engineDisplacementL=p.engine.displacementL;
    c.intakeManifoldVolumeM3=p.intake.plenumVolumeM3;
}
}

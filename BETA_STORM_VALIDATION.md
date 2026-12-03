# BETA — couche de tempête et plafond de vol

## Références
- [On the measurement and prediction of rainfall noise](https://www.sciencedirect.com/science/article/pii/S0003682X20307404): taille, vitesse, fréquence des gouttes et réponse vibratoire du matériau.
- [Empirical models for the structure-borne sound power input from artificial and natural rainfall](https://www.sciencedirect.com/science/article/abs/pii/S0003682X19310667): pluie sur vitrages et toitures automobiles.
- [Prediction of rain noise in buildings using empirical models for artificial and natural rainfall](https://livrepository.liverpool.ac.uk/3103798/): impacts isolés sur plaque de verre horizontale/inclinée.

Toc synthétique amorti, non enregistrement ni simulation de modes mesurés de la verrière. La tempête à 150–160 m est un choix fictionnel de level design, pas une loi météorologique réelle.

## Contrat
Altitude relative au même horizon permanent que le champ BETA. 110–150 m: interpolation lisse de la pluie au maximum et amplification du vecteur vent jusqu'à x4 (même phase et ratio de bourrasques). 150–160 m: pluie maximum même si le réglage au sol est OFF, traînée et rabattement croissants. Plafond du centre de coque à 160 m: décélération verticale selon distance restante puis projection de sécurité, sans rebond; aucun mur visible. Le plafond est appliqué au vaisseau BETA, pas encore aux autres modes de locomotion.

La pluie reste dans le stock de 3072 particules existant. Extinction analytique dans le present existant. Verrière: 24 gouttes simultanées maximum, événements Poisson, 24 voix brèves réutilisées; la quatrième goutte réelle lance le cycle d'essuie-glace (effacement des gouttes au milieu du balayage). Aucun nouveau dispatch ni registre de lumière. Audio de position par panoramique/filtre existant, pas HRTF anatomique individuel. Si les ressources de gouttes/voix saturent, les arrivées excédentaires ne sont pas affichées ou jouées. La météo du pilotage reçoit le dernier échantillon météo publié (un frame de délai).

## Validation
Comparer sol, 110, 130, 150 et 160 m en BETA SUN et NIGHT, pluie au sol OFF puis ON; vérifier plafond en montée rapide, grips relâchés, inclinaison et descente; comparer frametime, spatialisation et cadence irrégulière. Build Windows et Quest non exécutés.

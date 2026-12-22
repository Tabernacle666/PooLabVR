# Ford B700 — groupe motopropulseur et DSP
Sources constructeur :
- Ford 1990 Medium/Heavy Duty Data Book, Engines Diesel p.5 : 170 hp gross/167 net, 403 lb-ft net @ 1800 rpm, 110×110 mm, compression 16.7:1.
- Ford 1990 Medium/Heavy Duty Data Book, Clutch/Driveline/Transmission p.19 : Allison AT-545, 3.45/2.25/1.41/1.00, R 5.02, multiplication diesel 1.72.
- Ford 6.6/7.8 instructor guide : ralenti chaud 700–750 tr/min.
- Fairlady original, ProceduralAudioDSP.cpp : sources de pression, aubes, turbulence/jeu, diffuseur, volute, déséquilibre, convertisseur pompe/turbine, engrènement et carters.
Le bus utilise une adaptation du DSP Fairlady déjà présent dans OASIS, pas un lien vers la bibliothèque originale.
Le rotor intègre un bilan de puissance turbine/compresseur/paliers, le vilebrequin intègre le couple net et le convertisseur transmet le couple suivant le rapport de vitesses. Les huit paramètres acoustiques physiques sont publiés au flux audio sans verrou.
Hypothèses à distinguer des cotes certifiées : masse 10 t, pont 5.86 (rapport proposé au catalogue), K=79 rpm/sqrt(Nm), inerties, rendement et carte simplifiée du turbo Garrett, géométrie des roues/jeux/conduits, nombres d'aubes et de dents, amortissements et radiations. Pas de mesure acoustique de référence ni de carte constructeur Garrett/Allison complète; les marges surge/choke ne sont donc pas inventées. Pas de blow-off essence ni de verrouillage du convertisseur.
Test portable depuis la racine :
g++ -std=c++20 -O2 patches/PATCH-026-F-Series-1994/TestBusPowertrain.cpp src/app/VehicleEngineDsp.cpp -o test_bus && ./test_bus

Le frein moteur en coupure de carburant utilise la pression de compression de l'air (rapport 16.7:1, exposant effectif estimé), et non une combustion artificielle. Les coefficients des huit bandes de turbulence sont calculés par bloc audio de 10 ms. Aucun effet de starter ni carte de surge/choke certifiée n'est fourni par cette adaptation.

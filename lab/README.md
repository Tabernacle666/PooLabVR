# Revue visuelle des assets

Lancer `lab\revue_assets.bat` avec Blender 4.3 ou ultérieur. Si Blender est absent du PATH, définir `BLENDER_EXE` avec le chemin complet vers blender.exe.

Le Ford ouvre la revue, suivi du trailer blanc du PATCH-015. Python 3.12 extrait automatiquement le PATCH-019 dans build/asset-review au premier lancement. La caméra fait un tour en 16 secondes, puis la liste avance. Espace met la revue en pause.

Ajouter un chemin de GLB relatif à la racine du dépôt dans assets.json pour l'insérer dans la revue. Le script affiche l'asset à son échelle de fichier, recentre son emprise et adapte le rayon de la caméra. Il s'agit d'une revue de géométrie dans Blender. Le terrain TERR et le rendu OASIS demandent encore une intégration.

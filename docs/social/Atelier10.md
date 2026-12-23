# Atelier Lara 10

Sur team/social, Pull → Compiler → Jouer ou run.bat après compilation. La compilation utilise les sources C++ Bullet de l’archive locale vérifiée, sans environnement Python au lancement.

X alterne debout, accroupi et couché. Y enregistre la vue et R3 active le vol. Le stick droit Quest commande la hauteur en vol.

Sur Xbox, croix bas et haut pour asseoir ou lever, gauche et droite pour les étapes. LB interrompt la transition. L3 lance la chute. RB maintenu puis clic L3 alterne suspension et gravité. Les grips Quest déplacent les segments les plus proches dans ces deux modes. En suspension, relâcher les deux mains immobilise la pose. La croix quitte la physique. Retour réinitialise.

| Xbox | A | B | LT | RT |
|---|---|---|---|---|
| Seul | A | E | I | O |
| LB | U | OU | MBP | FV |
| RB | L | S | CH | repos |

Menu pendant un visème le verrouille, Menu à nouveau le libère.

Chaque prise produit un fichier .pose.json à côté du PNG dans diagnostics/live. La clé image donne le nom du fichier au moment de la capture. Les coordonnées sont en mètres dans le repère OASIS, Y vertical. Pour reproduire la pose visuelle, utiliser sample et viseme pour sélectionner les primitives puis appliquer skinLocalMirrorZ, dans l’ordre des nœuds à partir de 1, avant la conversion Z de SceneAnimation. Ajouter rootShift à la position de chaque groupe. Les rotations de worldJointDeltaRotation sont relatives à la pose de départ. Les vitesses et les contacts du solveur ne sont pas enregistrés.

Pour régénérer les deux fichiers de données, lancer Blender 4.3 depuis art/social avec blender -b Lara-Marche09.blend -P ../../tools/social/export.py. Le maillage et les poids doivent être publiés ensemble.

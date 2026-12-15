# VÉGÉTATION — deux expériences orthogonales

Invariant local : préserver la représentation réelle, la précision MG2 et la comparabilité des mesures. Le benchmark moteur est une expérience volontaire, pas une forêt définitive. Base moteur : 7cf8c7cb04ea3277049246b030c412b4f3e88148.

- Référence : `run.bat benchmark radius 10 tree med`. Recette moteur d'origine : arbres med, herbe 15 cm, sans fougères/arbustes.
- A : `run.bat benchmark radius 10 tree med-border`. Une cellule botanique de 10 m de chaque côté des routes, avec herbe 15 cm et les modèles existants de fougères/arbustes, sans multiplication de taille ou de densité. Pas d'herbe ou de sous-bois au-delà de cette bande. Retirer les arbres des cellules de bordure après la compétition native ; forêt med inchangée ailleurs. Les couronnes et feuilles peuvent naturellement surplomber la bordure.
- B : `run.bat benchmark radius 10 tree med-border30`. Même implantation A, plus round(30 % du nombre de sprigs) par arbre, ajoutés aux attaches ligneuses existantes en orientations distinctes. Même taille de feuille, même écorce, même enveloppe horizontale de plantation. Les conifères reçoivent des sprigs d'aiguilles supplémentaires. Les recettes A et B partagent le bake des positions ; B a ses propres caches de recettes et de maillage d'arbre.

Le réseau de réception a un pas de 1000 m et une chaussée de 10 m. Le critère sélectionne la première cellule dont le centre est entre 10 et 20 m de l'axe routier. Vue de dessus, répétée :
    
    forêt med | bande 10 m | chaussée 10 m | bande 10 m | forêt med

Il n'y a pas de distance caméra, pas d'axe global favorisé, pas de boîte opaque artificielle. Le chemin de benchmark, les trois vitesses, la précision MG2 et l'isolation moteur restent inchangés.

## Mesures
Le journal planet_vegetation rapporte les compteurs existants par seconde : registre, clusters, références, BLAS, octets CLAS/BLAS, source, cache. Le journal vegetation_source donne les sprigs et triangles source de chaque modèle (y compris les hits du bake). Comparer A vs référence pour le placement des modèles et la quantité résidente, puis B vs A pour le coût marginal du feuillage. Comparer également les GPU ms, VRAM, PTLAS, p95/p99 de présentation et temps d'amorçage existants. A modifie plusieurs familles par la seule hypothèse de disposition ; ses gains éventuels ne peuvent être attribués à la seule occlusion. La sélection MG2 actuelle ne lit pas un masque de visibilité par feuillage : une baisse de résidence par occultation n'est pas garantie. Ne rien optimiser dans le moteur avant ces mesures. Les résultats visuels et la compilation Windows restent à valider.

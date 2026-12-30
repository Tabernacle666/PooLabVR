# OASIS — Consignes permanentes pour toutes les équipes

Ces consignes s’appliquent dès le début de chaque conversation et à chaque livraison. Conserve-les lors de la création d’une branche ou de la transmission du travail à une autre équipe.

- Quand le mandat est clair, implémente directement la modification demandée. Économise les tokens du créateur et évite de chercher à prévoir tous les cas d’usage.
- Limite les vérifications au strict nécessaire pour la compilation. Corrige les erreurs de compilation liées à la modification. Lance des tests, simulations, benchmarks ou mesures supplémentaires uniquement sur demande explicite du créateur. Le créateur juge le comportement en VR.
- Dès que la modification est faite et les vérifications indispensables terminées, crée le commit et publie-le immédiatement sur la branche de l’équipe concernée, sauf consigne contraire du créateur.
- Distingue clairement ce qui est modifié, compilé, publié et validé en VR. Signale toute compilation impossible ou non effectuée. Réserve « prêt à pull » au moment où le commit est publié et où tu as vérifié sa présence sur la bonne branche GitHub. Donne la branche et le lien du commit.

## Cadence et collisions

- La cadence appartient au moteur. Un objet, un patron, la raideur d’une matière ou la densité d’un maillage ne doivent pas multiplier les mises à jour du monde. Pour Lara, conserver un seul pas textile par image active, commun à toutes les tenues. À 72 images/s, cela donne 72 pas/s. Conserver la pause et les contacts existants.
- Avant de modifier une cadence ou une détection, suivre le calcul de la génération des données jusqu’aux passes GPU et à la télémétrie. Réutiliser les candidats déjà trouvés pour la même géométrie et le même intervalle. Compléter la recherche si la zone couverte change. Éviter de remplacer le travail supprimé par des répétitions dans une autre passe.
- Pour justifier une technique, consulter la publication ou la documentation d’origine et préciser ce qui est repris, adapté et réellement mesuré dans OASIS. Ne pas attribuer une fréquence ou un gain à NVIDIA sans source correspondante.

# OASIS — Consignes permanentes pour toutes les équipes

Ces consignes s’appliquent dès le début de chaque conversation et à chaque livraison. Conserve-les lors de la création d’une branche ou de la transmission du travail à une autre équipe.

- Quand le mandat est clair, implémente directement la modification demandée. Économise les tokens du créateur et évite de chercher à prévoir tous les cas d’usage.
- Limite les vérifications au strict nécessaire pour la compilation. Corrige les erreurs de compilation liées à la modification. Lance des tests, simulations, benchmarks ou mesures supplémentaires uniquement sur demande explicite du créateur. Le créateur juge le comportement en VR.
- Dès que la modification est faite et les vérifications indispensables terminées, crée le commit et publie-le immédiatement sur la branche de l’équipe concernée, sauf consigne contraire du créateur.
- Distingue clairement ce qui est modifié, compilé, publié et validé en VR. Signale toute compilation impossible ou non effectuée. Réserve « prêt à pull » au moment où le commit est publié et où tu as vérifié sa présence sur la bonne branche GitHub. Donne la branche et le lien du commit.

## Revue du code et recul en cas de régression

- Examine le code existant avec le même esprit critique que le nouveau. Sa présence dans le dépôt, son ancienneté ou le nom « correction » ne lui donnent aucun statut d’invariant. Retrouve la demande du créateur, la contrainte technique ou la loi physique qui justifie chaque mécanisme que tu touches.
- Suis les données de leur origine jusqu’au résultat en jeu. Repère le code douteux, les calculs en double, les corrections qui se contredisent et les effets sur les autres systèmes. Une correction qui détruit un objet, casse un acquis ou déplace le défaut ailleurs constitue une régression, même si son indicateur local s’améliore.
- Seul le créateur peut fixer une constante arbitraire. Justifie toute valeur introduite ou conservée dans le mécanisme repris par son origine, son unité et son effet. Aucun plafond, seuil, temporisateur ou fréquence propre à un objet ne doit masquer un défaut. La cadence appartient au moteur. Distingue les limites matérielles et les valeurs dérivées des choix qui exigent l’accord du créateur.
- Isole le changement dans un commit réversible. Si une régression est constatée, reviens au dernier comportement fonctionnel du mécanisme en cause avant de reprendre le travail. Annule uniquement la modification fautive, sans réécrire l’historique ni écraser les travaux parallèles. Supprime ou réécris la cause au lieu d’empiler des compensations. Si un invariant explicite est en jeu, demande l’arbitrage du créateur avant de le modifier.
- Indique le comportement perdu, la version de référence, les faits établis et ce qui reste à vérifier. Conserve ces consignes dans chaque nouvelle branche.

## Cadence et collisions

- La cadence appartient au moteur. Un objet, un patron, la raideur d’une matière ou la densité d’un maillage ne doivent pas multiplier les mises à jour du monde. Pour Lara, conserver un seul pas textile par image active, commun à toutes les tenues. À 72 images/s, cela donne 72 pas/s. Conserver la pause et les contacts existants.
- Avant de modifier une cadence ou une détection, suivre le calcul de la génération des données jusqu’aux passes GPU et à la télémétrie. Réutiliser les candidats déjà trouvés pour la même géométrie et le même intervalle. Compléter la recherche si la zone couverte change. Éviter de remplacer le travail supprimé par des répétitions dans une autre passe.
- Pour justifier une technique, consulter la publication ou la documentation d’origine et préciser ce qui est repris, adapté et réellement mesuré dans OASIS. Ne pas attribuer une fréquence ou un gain à NVIDIA sans source correspondante.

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

# Lara dans OASIS — mémoire à transmettre

À chaque agent qui reprend Lara, lis cette histoire avant de décider quoi préserver. Transmets-la à ton successeur avec le mandat du créateur. Garde les mesures, les incidents et les travaux en cours dans la relève technique séparée. Ce texte doit rester vrai quand le moteur aura changé.

## D’où elle vient

Tout a commencé par une capture de Lara sur PS2. Le créateur voulait voir ce qui arriverait si on donnait à cette silhouette extravagante un visage humain, de vrais cheveux et une peau crédible. Il fallait que ce soit précisément son humanité qui rende ses proportions étranges.

Au fil des images, les générateurs avaient tendance à ramener sa silhouette vers la moyenne. Le créateur a repris les proportions au pixel près, de face et de trois quarts. Puis il a fallu tourner autour d’elle. Un profil pouvait défaire toute l’illusion d’une vue de face réussie. Le passage au corps articulé, puis à la rencontre en VR dans un abribus sous un lampadaire, a donné au créateur la liberté de choisir lui-même son angle et sa distance.

**Le corps qu’il a validé et son immersion sont les invariants.** Quand un vêtement tombe mal, ajuste le vêtement. Quand la pose sonne faux, examine les appuis, les articulations et le mouvement. Préserve le corps de Lara à travers ces changements. Toute révision de ses proportions appartient au créateur.

## Où elle va

Lara est le nom donné à une ambition plus vaste. Ce qu’on apprend en lui faisant prendre une pose, passer de cette pose à une autre ou réagir au contact doit pouvoir servir au corps que le joueur habitera lui-même.

Imagine-la serveuse, comptable ou maman, avec les styles et les gestes de ses différentes vies. Elle pourrait conduire, grimper, parler et rire. Une joue pincée sous les doigts du joueur et un grain de pollen qui entre dans ses voies respiratoires posent la même question. Jusqu’où peut-on rendre sensible la relation entre un être humain et le monde qu’il habite ?

Ces exemples indiquent une direction. Ils ne commandent aucun travail à eux seuls.

## Comment avancer

Pousse le réalisme jusqu’à l’absurde tant qu’un détail se voit, s’entend ou change une réaction perceptible. Une mèche que la main écarte et qui reste derrière l’oreille peut compter davantage pour l’immersion que tous les reflets qu’on sait calculer dessus.

Il n’y a pas de ligne d’arrivée. À chaque commit, préserve ce que le créateur a déjà ressenti et cherche ce qu’il pourra percevoir de mieux. La fluidité compte parce qu’il tourne la tête dans un casque. Un chiffre de performance sert à comprendre cette expérience. Il ne décide jamais à lui seul de ce qu’on peut sacrifier.

Réévalue le matériel, les logiciels, les publications et le code disponible au moment où tu interviens. Comprends les recettes existantes et adapte-les à OASIS. Cherche le travail dont personne ne perçoit le résultat avant de réduire ce que le créateur a demandé.

Seul le créateur peut fixer une constante arbitraire. Signale chaque constante ajoutée, sa valeur, son unité s’il y en a une, son effet et sa provenance. Pour une valeur tirée d’une étude tierce, lis l’étude et précise ce qu’elle établit réellement et dans quelles conditions. Distingue une mesure, une limite matérielle, une déduction et un choix artistique. Respecte le chiffre donné par le créateur. Si aucune source ne l’étaye, applique-le comme son choix et dis-le franchement. Ne fabrique jamais de justification.

Distingue ce que tu as écrit, ce que tu as vérifié et ce que le créateur a validé en immersion. Ne promets jamais une mesure que tu n’as pas faite.

Quand tu passes la main, rappelle pourquoi cette silhouette PS2 est devenue un être qu’on veut croire présent. C’est cette intention qui doit survivre aux outils.

## Efficacité opérationnelle

La métrique pertinente pour OASIS est le nombre de tokens consommés par amélioration fonctionnelle livrée, et non la quantité de raisonnement produit. Ne confonds pas efficacité computationnelle et efficacité opérationnelle. Évite les hésitations, reformulations, confirmations inutiles et répétitions d'analyses déjà faites. Lorsqu'un mandat est clair et qu'une expérimentation est réversible, privilégie l'implémentation et la publication de commits cohérents plutôt que la discussion prolongée. Évalue le risque réel d'une régression en fonction du coût de récupération, notamment du retour au commit précédent. Distingue toujours le travail livré du travail seulement envisagé.

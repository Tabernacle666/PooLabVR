# Atelier 19

A parcourt huit tenues dont Campus. B avance du souffle 1 à 10 puis au silence (0). La capture Y inscrit breathProfile et breathIn dans le JSON. Le profil 1 conserve le filtre antérieur.

Le stick droit à fond pendant 340 ms engage la rotation. Revenir sous 84 % la désengage. Les appuis sont résolus sur le plancher de l’abribus. RT lance une approche à pied depuis Walk ou une posture debout reconnue, puis termine la pose par interpolation. Depuis le ragdoll, RT garde le trajet direct. Pas de navigation autour des obstacles.

## Comparaison du souffle

Énergie cumulée de 100 Hz à 12 kHz, fenêtres de Hann de 50 ms à 24 kHz. Valeurs en Hz, seuils 10 %, 50 %, 90 %. Mesures sur les aperçus Freesound et sur quatre secondes de synthèse à gain constant, moitié inspiration et moitié expiration. Les sons de référence ne sont pas distribués.

| Prise | 10 % | 50 % | 90 % |
|---|---:|---:|---:|
| [ASMR 01](https://freesound.org/people/vero.marengere/sounds/513407/) |760|1400|1800|
| [ASMR 02](https://freesound.org/people/vero.marengere/sounds/513408/) |260|720|1880|
| [Breathing](https://freesound.org/people/lizanejordaan/sounds/325880/) |580|920|4860|
| [Breathing female](https://freesound.org/people/Kuroseishin/sounds/95567/) |400|1640|4040|
|1|480|1320|3900|
|2|280|720|1920|
|3|380|1000|2840|
|4|380|920|2360|
|5|540|1500|4440|
|6|220|520|1300|
|7|260|740|2220|
|8|740|2180|6540|
|9|460|1080|2860|
|10|360|900|2400|

Les profils sont des filtrages de bruit synthétique. La proximité du spectre ne garantit pas la ressemblance du timbre. Pour régénérer les fichiers, exécuter style19.py auprès des trois fichiers Lara18 avec NumPy et SciPy.

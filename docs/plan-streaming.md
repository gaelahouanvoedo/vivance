# Ville sans chargement (streaming) : plan

Demandé par le joueur le 2 décembre 2026 (A_FAIRE n° 33). Aujourd'hui, chaque terrain est un écran à part
(`LotScreen`) : passer d'un lieu à l'autre détruit l'écran et en construit un nouveau, derrière l'écran de chargement.

## Ce qui coûte (mesuré dans `afrilife.log`, partie du joueur, 2 décembre 2026)

| Étape | Durée | Pourquoi |
|---|---|---|
| Vue de la ville (`NeighborhoodView`) | ~7 s | tous les décors (arbres 0,4 s, verdure 0,3 s), les 9 lieux, leurs battants, meubles et éléments fixes, les extérieurs des maisons : relus à chaque terrain |
| Personnages de la famille et habitants | 1 à 3 s | corps, tenues, coiffures, accessoires (préparés en arrière-plan pour les habitants seulement) |
| Terrain actif (maison ou lieu) | < 1 s | plan, meubles, navigation, collisions |

## Les étapes

1. **Ville persistante** (fait le 2 décembre 2026) : une seule vue de la ville pour toute la partie
   (`Game::cityView`), gardée d'un écran à l'autre ; changer de terrain ne fait que changer la parcelle « active »
   (`NeighborhoodView::setActiveLot` : sa maison est dessinée par le terrain, ses battants et meubles par la vue du
   terrain) et refaire les sols procéduraux. Le gros du temps de chargement disparaît dès le deuxième terrain.
2. **Préparer la destination pendant le trajet** : dès qu'une course Cab, une promenade ou un trajet est décidé, les
   fichiers du terrain d'arrivée (maison, meubles, personnages qui y sont) sont lus sur un fil de travail
   (`SkinnedModel::prefetch`, déjà utilisé pour les habitants) ; à l'arrivée il ne reste que l'envoi au GPU.
3. **Arriver sans écran de chargement** : le nouveau terrain est construit pendant que l'ancien est encore affiché
   (construction en plusieurs images, `loadingPulse` déjà en place), puis la caméra passe de l'un à l'autre ; l'écran
   de chargement ne reste que pour le premier lancement.
4. **Un seul monde** : le mode vie (personnages, navigation, collisions) garde les terrains voisins chargés et
   simulés ; le personnage marche d'un terrain à l'autre (la promenade en ville existe déjà : `CityWalk`), les
   terrains loin de la caméra sont déchargés (mémoire bornée), la ville est découpée en tuiles.

## Le monde réel (décision du joueur, 2 décembre 2026 : « un jeu réel, pas de simulation d'arrière-plan »)

Aujourd'hui la vie de la ville (`sim/WorldLife`) est abstraite : un habitant est « chez lui », « au parc », ou « en route
jusqu'à 14 h 20 », sans position entre les deux ; autour du terrain affiché, le jeu met en scène des passants et des
voitures qui apparaissent et disparaissent. À remplacer, brique par brique, par un seul monde où chaque personne et
chaque véhicule a toujours une position réelle :

- **A. Véhicules réels** (commencé le 2 décembre 2026) : chaque voiture d'habitant (`person["car"]`) et une flotte de
  Cab permanents (`save["cabs"]` : 6, jusqu'à 12 si tous sont pris) ont une position à tout instant : garés à une place
  gardée, ou en route d'un point à un autre par les routes (`LotScreen::updateCityVehicles`). Ils ne quittent la ville
  que par une route au bord de la carte (travail, école hors carte). Plus aucune voiture de décor.
- **B. Habitants réels** (trajets commencés le 2 décembre 2026 : durée des vrais chemins `WorldContext::pathMeters`,
  marcheurs dessinés à leur vraie place `LotScreen::updateWalkers` ; lieux en plein air voisins `world_life.xml <Outdoor>` :
  habitants à une place libre du lieu `person["world"]["spot"]`, promenade, entrée et départ à pied `LotScreen::updatePresence` ;
  reste : lieux fermés et maisons voisins, aller à sa voiture à pied) :
  chaque habitant a une position continue (dans un bâtiment, sur un trottoir, dans un
  véhicule). Ses décisions (WorldLife) ne donnent plus qu'une destination : il y va vraiment, à pied (`CityWalk`) ou
  en voiture ou en Cab (A), et n'arrive qu'en arrivant ; la durée d'un trajet est celle du chemin. Arrivé dans un lieu
  ou une maison, il y est à un endroit précis et y fait une action précise (le même `LiveMode` que la famille).
- **C. Détail selon la distance, jamais d'arrière-plan** (2 décembre 2026 : marcheurs, voitures et Cab dessinés dans
  toute la ville, en entier, ce qui est hors du champ de la caméra n'étant pas dessiné ; une version légère des
  personnages lointains viendra quand il y aura beaucoup de monde à la fois, avec les gens des autres lieux) : tout le monde vit dans le même monde ; près de la caméra,
  animation complète (os, mains, discussions) ; plus loin, la même position et la même action, mise à jour moins
  souvent et sans animer les os (indispensable pour tenir sur un PC : c'est ce que font GTA ou les quartiers ouverts
  des Sims). Personne ne se téléporte, rien n'apparaît ni ne disparaît.
- **D. Un seul monde chargé** (commencé le 2 décembre 2026 : terrain suivant construit sans écran de chargement
  `Game::showSeamless`, caméra gardée `Stage3D::moveLotCamera` ; fichiers des modèles mis en forme sur un fil de travail
  `SkinnedModel::cookFile`, textures ramenées à 2048 px, clés d'animation partagées `SkinnedModel::Keys`, un habitant
  fabriqué par image ; mesuré : changement de terrain ~0,5 s au lieu de l'écran de chargement, habitant 50 à 300 ms au
  lieu de 1 à 7 s ; suivre quelqu'un `LotScreen::followUid_` ; reste : plusieurs terrains vivants à la fois pour le
  suivre à l'intérieur, assemblage d'un personnage étalé sur plusieurs images) : les terrains se chargent autour de la caméra ; on suit
  n'importe qui d'un terrain à l'autre sans écran de chargement.
- **E. Sauvegarde** : position, trajet et action de chacun, enregistrés et rechargés à l'identique
  (`check-save.ps1`).

Ordre : A, puis B pour les trajets (marcher et conduire réellement), puis B dans les lieux, C, D. C'est le plus gros
chantier du jeu (plusieurs semaines).

Chaque étape est utile seule et garde le jeu jouable ; l'étape 4 est la plus lourde (architecture du mode vie).

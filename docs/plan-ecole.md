# Plan : l'école (enfants et ados) et les études supérieures

État au 24 novembre 2026 : **pas de système scolaire**. La ville a déjà une école, un collège et une université
(bâtiments modélisés, salles de classe, enseignants et directeurs en habitants), mais les enfants et les ados restent à
la maison toute la journée. Seuls existent : les petits boulots d'ado le week-end (`careers.xml`), le métier
d'enseignant et les formations courtes de l'université (`courses.xml`).

Principe : **l'école est le « travail » des enfants**. On réutilise ce qui marche déjà pour les adultes (horloge
unique, départ et retour, absence, besoins pendant la journée, performance, téléphone, registre d'argent), au lieu de
construire un système à part.

## 1. Qui va où

| Âge | Établissement | Horaires (tuning) | Jours |
|---|---|---|---|
| Bébé | — (reste avec un adulte ou la nounou du personnel de maison) | — | — |
| Enfant | École (`ecole`) | 8 h – 15 h | lun – ven, **mercredi après-midi libre** |
| Ado | Collège (`college`) | 8 h – 16 h | lun – ven |
| Jeune adulte | Université (`universite`), **au choix** | selon la filière | lun – ven |

- Inscription **automatique** : un enfant créé ou qui grandit est inscrit à l'établissement de son âge, sans démarche.
  Le joueur peut changer d'établissement dans l'appli (voir 6).
- Passage d'âge à minuit (`TimeSession::growUp`) : enfant -> ado = entrée au collège ; ado -> jeune adulte = fin du
  collège, puis université ou travail (choix du joueur, voir 5).
- Vacances : **grandes vacances** pendant la saison des pluies du jeu (juillet à septembre, déjà dans `weather.xml`),
  petites vacances autour des fêtes de fin d'année. Pendant les vacances, l'horloge des besoins et l'autonomie
  reprennent la main (jeux, sorties, petits boulots).

## 2. Une journée d'école (comme le travail)

- `TimeSession` émet `school_leave`, `school_start`, `school_end` avec l'uid (mêmes événements que `work_*`).
- **Trajet** : un enfant ne prend pas le taxi seul. Le **car scolaire** passe le prendre au trottoir (même mécanique
  que le taxi : `RoadNetwork`, voie côté maison, gratuit ou abonnement mensuel selon le tuning). Un ado peut aussi y
  aller à pied. Un adulte libre peut **l'accompagner** (interaction « Emmener à l'école », lien parent-enfant +).
- **Absent** pendant la classe (`setAway`), besoins réglés par `school.xml` (cantine à midi : la faim ne baisse pas ;
  social monte ; divertissement et énergie baissent).
- **Retour** : il rentre avec des **devoirs** (voir 3) et une humeur selon sa journée (« Bonne journée à l'école »,
  « Puni », « S'est fait un ami »).
- **Uniforme** : tenue d'occasion `school` (`outfits.xml`, comme la tenue de sport du gym), mise et retirée
  automatiquement. Les uniformes sont courants dans les écoles de toute l'Afrique : ce n'est pas un cliché.

## 3. Les notes, le cœur du système

- Une **moyenne sur 20** par élève (système des pays francophones, compréhensible partout), de 0 à 20, qui démarre
  à 12.
- Ce qui la fait bouger chaque jour d'école (réglé dans `school.xml`) :
  - **effort** choisi comme pour le travail : tranquille / normal / à fond (fatigue, divertissement) ;
  - **humeur** au départ (`sim/Emotions`) ;
  - **devoirs** : faits la veille (+), pas faits (-) ;
  - **absences** : maladie (`health.xml`, excusée), « sécher les cours » (ado, non excusée : convocation) ;
  - **besoins** au départ : arriver épuisé ou affamé fait baisser la journée ;
  - **traits** : studieux, curieux, paresseux, distrait… (`traits.xml`).
- **Devoirs** : action « Faire ses devoirs » à un bureau ou une table (durée selon l'âge). Un adulte peut **aider
  aux devoirs** (interaction sociale : la note monte plus, et le lien parent-enfant aussi). Compétence qui monte :
  « Études » (`save["sims"][i]["skills"]`, comme les formations).
- **Bulletin** chaque fin de semaine de jeu (le vendredi soir) : moyenne, appréciation de l'enseignant (texte selon
  la note), rang dans la classe. Message dans l'appli Messages, humeur selon le résultat, et **réaction des
  parents** (féliciter / gronder : interactions sociales).
- Seuils (tuning) : moins de 8 = « Convocation des parents » (rendez-vous ; s'il est manqué, la note baisse encore) ;
  plus de 16 = **tableau d'honneur** (humeur fière, petit cadeau possible).

## 4. Examens de fin de cycle

- Fin de l'école (enfant -> ado) : **certificat d'études**. Fin du collège (ado -> jeune adulte) : **brevet**, puis
  **baccalauréat** (noms génériques, présents dans la plupart des pays francophones ; aucun nom propre à un pays).
- Réussite si la moyenne des dernières semaines dépasse le seuil du tuning ; mention selon la note (assez bien, bien,
  très bien). Le diplôme est enregistré (`save["sims"][i]["diplomas"]`) et s'affiche dans la fiche du personnage.
- Échec au bac : pas de redoublement (le personnage grandit quand même), mais pas d'accès direct à l'université ;
  on peut le **repasser** en candidat libre via une formation (`courses.xml`).

## 5. L'université (jeunes adultes, au choix)

- À l'entrée dans l'âge jeune adulte, le joueur choisit : **travailler** (appli Emploi, comme aujourd'hui) ou
  **étudier**. Il faut le bac.
- Filières (tuning) reliées aux carrières de `careers.xml` : gestion (employé de bureau), lettres (enseignant,
  bibliothécaire), sciences (technicien), sport (coach)…
- **Frais d'inscription** annuels via le `Ledger` (transaction `inscription_universite`, payée par le personnage ou
  un parent), **bourse** si la moyenne du bac est haute (`bank.xml` / Banque).
- Cours la semaine (absent comme au travail), examens en fin de période ; **licence** au bout de N semaines de jeu :
  la carrière liée commence au **3e échelon** (le certificat d'une formation courte donne déjà le 2e).
- Compatible avec un petit boulot le week-end (les emplois `ages="teen"` s'ouvrent aussi aux étudiants).

## 6. L'appli « École » du téléphone (pour les parents et les élèves)

- Une fiche par enfant : établissement, moyenne et courbe, dernier bulletin, absences, devoirs du jour, rendez-vous.
- Actions : prévenir d'une absence (maladie), changer d'effort, payer les frais, inscrire à une activité, changer
  d'établissement.
- Messages de l'enseignant (habitant de l'école, contact dans Messages) : félicitations, mots dans le carnet,
  convocations.

## 7. Argent (à l'échelle de nos prix)

Tout passe par le registre des transactions (identifiant unique : pas de double débit), au compte du payeur des
factures (`bill_payer`) ou d'un parent choisi :

| Dépense | Quand | Tuning |
|---|---|---|
| Frais de scolarité | à la rentrée (début octobre du jeu), par enfant | école publique peu chère ; école privée plus chère (meilleures notes de base, plus d'activités) |
| Fournitures | à la rentrée | montant par âge |
| Uniforme | à l'inscription | une fois par cycle |
| Cantine | mensuel (avec le loyer) | optionnelle : sinon il rentre manger, ou part avec une gamelle préparée (`fridge`) |
| Car scolaire | abonnement mensuel | optionnel |
| Activités périscolaires | mensuel | foot, musique, théâtre, natation (lieux existants) |

Impayé : relance, puis l'enfant est renvoyé jusqu'au paiement (humeur, notes en baisse), sans être bloqué pour toujours.

## 8. Vie sociale

- **Camarades de classe** : des habitants enfants et ados de la ville (`townies.xml`, élèves de l'école et du
  collège), qu'on rencontre à l'école ; ils deviennent des **contacts** (Messages) et peuvent venir à la maison
  (« Inviter un ami après l'école »).
- Le système social existant (`sim/Social`) gère amitié et disputes ; les relations amoureuses entre mineurs ne sont
  pas proposées.
- Activités périscolaires dans les lieux déjà construits : terrain de foot, piscine publique, bibliothèque, musée.

## 9. Visiter l'école (plus tard)

Première version : l'école est un **lieu où l'on disparaît** (comme le travail aujourd'hui). Plus tard, on pourra
**suivre la journée** : l'enfant en classe dans l'école modélisée (rangs de tables, tableau, récréation dans la cour),
la kermesse et la remise des diplômes comme **événements** où les parents se rendent (même mécanique que les sorties
en ville).

## 10. Technique (fichiers prévus)

- `data/tuning/school.xml` : établissements, horaires, jours, vacances, besoins, effort, poids des notes, seuils,
  examens, filières, prix.
- `game/src/sim/School.{hpp,cpp}` : logique pure (inscription, journée, note, bulletin, examens, frais), testée seule
  (`game/tests/school_test.cpp`), comme `Careers.cpp`.
- Sauvegarde : `save["sims"][i]["school"]` = `{ "place", "average", "effort", "homework", "absences", "warnings",
  "enrolled_day", "paid_until" }`, `save["sims"][i]["diplomas"]`.
- `TimeSession` : événements `school_*`, bulletin du vendredi, rentrée, vacances ; `LotScreen::startCommute`
  généralisé (car scolaire).
- Interactions (`interactions.xml`) : « Faire ses devoirs », « Aider aux devoirs », « Emmener à l'école »,
  « Féliciter pour son bulletin », « Gronder pour son bulletin ».
- Interface : appli « École » (`PhoneApps*.cpp`), bulletin en fenêtre, uniforme (`outfits.xml`).
- Guide du joueur : nouveau chapitre `13-l-ecole.md`.

## Ordre de réalisation proposé

1. Logique + tuning + tests (`School`, `school.xml`), inscription automatique, journée d'école (départ, absence,
   retour) avec le car scolaire.
2. Notes, devoirs, aide aux devoirs, bulletin du vendredi, humeurs.
3. Argent (rentrée, cantine, car, activités) et appli « École ».
4. Examens de fin de cycle et diplômes ; université (filières, frais, bourse, licence -> carrières).
5. Camarades de classe et activités ; plus tard, visite de l'école et événements (kermesse, remise des diplômes).

# Animations Mixamo pour Life Afri

Mixamo (mixamo.com, Adobe) propose des animations en capture de mouvement, gratuites avec un compte Adobe.
L'outil `tools/blender/import_mixamo.py` les adapte au squelette de nos personnages (tous âges, toutes tailles)
et écrit `assets/anims/mocap.glb`, chargé par le jeu en priorité sur les animations de base.

## Réglages de téléchargement (pour chaque animation)

| Réglage | Valeur |
|---|---|
| Format | **FBX Binary (.fbx)** |
| Skin | **Without Skin** (fichiers plus légers ; « With Skin » marche aussi : le personnage Mixamo est ignoré) |
| Frames per Second | **30** |
| Keyframe Reduction | **none** |
| In Place (quand la case existe) | **cochée** (le jeu déplace lui-même le personnage) |

Personnage : celui proposé par défaut sur Mixamo convient (le squelette est le même pour tous).

## Liste à télécharger (phase 3 du plan, 27 novembre 2026)

Les 52 gestes déjà dans le jeu ne sont pas à refaire. Sur Mixamo, tapez le texte de la colonne « Chercher » dans la
recherche, prenez l'animation qui porte ce nom (ou la plus proche), réglages ci-dessus, puis **Download**. Gardez le nom
de fichier proposé par Mixamo. Une variante (même geste fait autrement) : téléchargez une 2e animation du même nom, le
fichier devient « … 2.fbx » (renommez-le ainsi s'il ne l'est pas).

**Priorité 1 : gestes de tous les jours (on les voit tout le temps)**

| ☐ | Chercher | Devient | Sert à |
|---|---|---|---|
| ☐ | Stand To Sit | `SitDown` | s'asseoir (chaise, canapé) au lieu d'apparaître assis |
| ☐ | Sit To Stand | `StandUp` | se lever d'un siège |
| ☐ | Getting Up | `GetUp` | sortir du lit |
| ☐ | Descending Stairs | `StairsDown` | descendre l'escalier |
| ☐ | Waving | `Wave` | saluer de la main |
| ☐ | Laughing | `Laugh` | rire en discutant |
| ☐ | Sitting Asleep (ou « sleeping sitting ») | `SitSleep` | s'endormir sur le canapé (déjà demandé par le jeu) |
| ☐ | Happy Idle | `Idle_Happy` | attendre debout, de bonne humeur |
| ☐ | Looking Around | `LookAround` | attendre debout en regardant autour |
| ☐ | Male Idle | `Idle_M` | attente des hommes |

**Priorité 2 : émotions (le visage ne suffit pas)**

| ☐ | Chercher | Devient | Sert à |
|---|---|---|---|
| ☐ | Sad Idle | `Idle_Sad` | triste, debout |
| ☐ | Crying | `Cry` | pleurer (deuil, rupture) |
| ☐ | Angry | `Angry` | en colère, dispute |
| ☐ | Yawn | `Yawn` | fatigué |
| ☐ | Thinking | `Think` | réfléchir (devoirs, choix) |
| ☐ | Bored | `Idle_Bored` | s'ennuyer |
| ☐ | Cheering | `Cheer` | joie (promotion, but marqué, diplôme) |
| ☐ | Sitting Sad (ou « sad sitting ») | `SitSad` | triste, assis |

**Priorité 3 : affection et vie sociale**

| ☐ | Chercher | Devient | Sert à |
|---|---|---|---|
| ☐ | Hugging (ou « hug ») | `Hug` | se prendre dans les bras |
| ☐ | Kiss (ou « kissing ») | `Kiss` | s'embrasser (couple) |
| ☐ | Clapping | `Clap` | applaudir |
| ☐ | Sitting Talking | `SitTalk` | discuter assis |
| ☐ | Sitting Laughing | `WatchTV` | regarder la télé |

**Priorité 4 : variantes (personne ne refait le même geste de la même façon)**

| ☐ | Chercher | Devient |
|---|---|---|
| ☐ | Eating (2e animation) | `Eat_2` |
| ☐ | Drinking (2e animation) | `Drink_2` |
| ☐ | Talking (3e et 4e animations) | `Talk_3`, `Talk_4` |
| ☐ | Sitting Idle (2e et 3e) | `Sit_2`, `Sit_3` |
| ☐ | Female Idle (2e) | `Idle_F_2` |
| ☐ | Waving (2e) | `Wave_2` |

Quand c'est fait, dites-le : l'import (`tools/blender/import_mixamo.py`) refait `assets/anims/mocap.glb`, puis le jeu
est branché sur les nouveaux gestes (émotions, affection, transitions) et contrôlé en images.

## Où les mettre

Dossier `%USERPROFILE%\Downloads\Mixamo animations`. **Pas besoin de renommer** : le script reconnaît les noms de
fichier Mixamo (« Samba Dancing.fbx » devient `Dance`, table `ALIASES` dans `import_mixamo.py`). Un fichier peut
aussi être nommé directement avec son identifiant :

| Fichier | Animation Mixamo à chercher | Utilisée pour |
|---|---|---|
| `Walk.fbx` | « Walking » (In Place) | marcher |
| `Run.fbx` | « Running » | courir |
| `Walk_M.fbx` | « Swagger Walk » | marche des hommes |
| `Walk_F.fbx` | « Female Walking » | marche des femmes |
| `Idle_F.fbx` | « Female Idle » | attente debout des femmes |
| `Talk.fbx` | « Talking » | parler debout |
| `BlowKiss.fbx` | « Blow A Kiss » | geste romantique en conversation |
| `Disappointed.fbx` | « Disappointed » | déçu, en conversation |
| `Shrug.fbx` | « Shrugging » | hausser les épaules, en conversation |
| `Point.fbx` | « Pointing » | montrer du doigt, en conversation |
| `Sit_F.fbx` | « Female Sitting » | assise des femmes (jambes croisées) |
| `StairsUp.fbx` | « Ascending Stairs » | monter un escalier |
| `StairsDown.fbx` | « Descending Stairs » | descendre un escalier |
| `DiveIn.fbx` | « Run To Dive » | course et plongeon dans la mer |
| `PushUp.fbx` | « Push Up » | pompes sur le tapis de sport |
| `Squat.fbx` | « Overhead Squat » | squat à la barre, salle de sport |
| `LiftWeights.fbx` | « Bicep Curl » | soulever des haltères |
| `Idle.fbx` | « Breathing Idle » | debout, au repos |
| `SitDown.fbx` | « Stand To Sit » | s'asseoir (chaise, canapé, bord du lit) |
| `Sit.fbx` | « Sitting Idle » | rester assis |
| `StandUp.fbx` | « Sit To Stand » | se lever d'un siège |
| `LieDown.fbx` | « Lying Down » (ou recherche « laying ») | s'allonger dans le lit |
| `Sleep.fbx` | « Sleeping Idle » (ou « Laying Idle ») | dormir |
| `GetUp.fbx` | « Getting Up » (recherche « get up ») | se lever du lit |
| `Eat.fbx` | « Eating » | manger à table |
| `Cook.fbx` | recherche « cooking » ou « stirring » | cuisiner |
| `Talk.fbx` | « Sitting Talking » | discuter assis |
| `WatchTV.fbx` | « Sitting Laughing » ou « Sitting Clap » | regarder la télé |
| `Type.fbx` | « Typing » | travailler, étudier au bureau |
| `Wave.fbx` | « Waving » | saluer |
| `Dying.fbx` | « Dying » | mort d'un personnage |
| `Dance.fbx` | « Samba Dancing » | danser quand la musique joue |
| `Kick.fbx` | « Strike Forward Jog » | tirer au but (élan + frappe), tirs au but sur le terrain de foot |
| `KeeperDive.fbx` | « Goalkeeper Diving Save » | gardien qui plonge pour arrêter le ballon |
| `KeeperIdle.fbx` | « Goalkeeper Idle » | gardien en attente sur sa ligne |
| `Sing.fbx` | « Singing » | chanter (en dansant, karaoké, sous la douche) |
| `Swim.fbx` | « Swimming » (In Place) | nager dans la mer |
| `SwimIdle.fbx` | « Treading Water » | faire du sur-place dans l'eau |

**Variantes** : « Samba Dancing 2.fbx » (ou « (2) ») devient `Dance_2` ; une variante est tirée chaque fois que le
geste recommence (suite propre à chaque personnage), pour que personne ne refasse sans cesse le même geste de la même
manière.

Variantes à télécharger en priorité (même nom suivi de « 2 », « 3 » : le jeu les prend sans autre réglage) : une autre
façon de manger assis (« Eating 2 »), de s'asseoir à table (« Sitting Idle 2 », « Sitting Idle 3 »), de saluer
(« Waving 2 », « Shaking Hands » pour `ShakeHands_2`), de parler (« Talking 3 », « Talking 4 »), d'attendre debout
(« Idle 2 », « Female Idle 2 », « Male Idle 2 »), de boire (« Drinking 2 ») et de rire (« Laughing »). Suffixe `_M` / `_F`
(`Walk_M`, `Idle_F`) : variante réservée aux hommes / aux femmes, prioritaire pour eux sur la version commune.

Les animations dont le nom commence par `Swim` ne sont pas posées sur le sol : le jeu place le nageur à la
surface de l'eau.

## Adaptation à nos personnages

- Les membres sont d'abord orientés comme ceux de Mixamo au repos (Mixamo est en T, nos personnages en A),
  sinon les bras garderaient un écart d'environ 50° pendant tout le mouvement.
- Le bassin suit le mouvement, mis à l'échelle de la taille de nos jambes.
- Boucles de déplacement (`Walk`, `Run`, `Swim`) : si « In Place » a été oublié, l'avance est retirée
  automatiquement et la vitesse réelle des pas est mesurée (m/s), écrite dans `assets/anims/mocap.json` : le jeu
  déplace le personnage à cette vitesse, les pieds ne glissent pas.
- Gestes qui déplacent le personnage (élan de la frappe, plongeon du gardien, chute) : le déplacement est gardé
  dans l'animation et son décalage final (`offset` : côté, avant, en mètres) est écrit dans `mocap.json`, pour que
  le jeu laisse le personnage là où il a atterri.
- Escaliers : la montée est retirée comme l'avance et mesurée (`rise`, m/s, dans `mocap.json`) ; le jeu élève le
  personnage marche après marche.
- Mains au contact du corps (baiser soufflé, manger, main sur le cœur) : nos bras étant plus courts que ceux du
  mannequin Mixamo, la main est ramenée par IK (épaule, coude, poignet) à la même position par rapport à la tête ou
  à la poitrine ; loin du corps, le geste reste inchangé.
- Animations assises : hauteur des fesses et recul du dos mesurés (`seat` dans `mocap.json`) ; le jeu pose les fesses
  sur l'assise et le dos contre le dossier du meuble (`back` dans `build_catalog.xml`), canapé compris (`places`).
- Phases de vol (course, saut, plongeon) : l'écart entre les pieds et le sol est conservé.
- Contact au sol : dès que le personnage Mixamo touche le sol (debout, à genoux, couché), la peau de notre
  personnage est posée exactement sur le sol, à chaque image (ni enfoncée, ni en lévitation).

Si une animation n'existe pas sous ce nom exact, prends la plus proche (la recherche Mixamo accepte des mots
simples) et garde le nom de fichier du tableau : c'est lui qui compte pour le jeu.

## Ensuite

Dans Blender : Scripting > ouvrir `tools/blender/import_mixamo.py` > Exécuter. Le script adapte chaque fichier
au squelette de nos personnages, puis exporte `assets/anims/mocap.glb`.

## Gestes du quotidien : bibliothèque CMU

Mixamo n'a pas les gestes de la vie courante (se brosser les dents, se laver les mains, manger à table, découper...).
Ils viennent de la **CMU Graphics Lab Motion Capture Database** (utilisation libre, voir `CREDITS.md`), dans la
conversion BVH de Bruce Hahne (miroir : github.com/sfd158/cmu-mocap, index des mouvements :
`cmu-mocap-index-text.txt` ; sujets 79 et 80 : gestes du quotidien).

1. Télécharger les fichiers voulus (`79_81.bvh`...) dans `Téléchargements/CMU mocap`.
2. Leur donner un nom de jeu dans `CMU_CLIPS` (`tools/blender/import_mixamo.py`), par exemple `"79_81": "BrushTeeth"`.
3. Relancer `import_mixamo.py` dans Blender : les fichiers Mixamo puis CMU sont adaptés et exportés ensemble dans
   `assets/anims/mocap.glb`.

Différences gérées par le script : noms d'os (dos en trois os LowerBack / Spine / Spine1, pas de doigts), unité CMU
convertie en mètres (`CMU_SCALE`), 120 images/s ramenées à 30, première image (pose en T) prise comme référence de
hauteur et d'appui des pieds puis retirée, orientation moyenne de l'acteur remise face à l'avant (`mean_heading`).

| Fichier | Geste du jeu | Action |
|---|---|---|
| 79_81 | BrushTeeth | se brosser les dents |
| 79_90 | WashHands | se laver les mains, faire la vaisselle |
| 02_10 | Shower | prendre une douche |
| 79_12 | Eat | manger à table |
| 79_15 | EatSnack | en-cas au frigo |
| 79_38 | Drink | boire |
| 79_13 | Cook | cuisiner (remuer) |
| 79_10 | Chop | préparer à manger (découper) |
| 79_85 | Type | étudier, travailler (assis au bureau) |
| 79_36 | PhoneCall | appeler |
| 79_80 | Texting | écrire un message |
| 79_89 | HoldBaby | coucher le bébé |
| 80_27 | PutDown | ranger au frigo |
| 79_21 | Dress | (changer de tenue, à brancher) |

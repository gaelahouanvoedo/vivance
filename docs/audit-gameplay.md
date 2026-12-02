# Audit du gameplay : ce qui manque au cœur du jeu

Relevé du 2 décembre 2026, d'après le code et le tuning (pas une partie jouée). Vivance a déjà beaucoup de systèmes
(besoins, autonomie, émotions, 78 actions, 44 discussions dont 19 sujets, relations à plusieurs dimensions, souvenirs,
11 carrières, école, banque, bourse, Crushy, ville vivante, 232 meubles). Ce qui manque, ce sont surtout **les boucles
qui donnent un but au joueur jour après jour** : progresser, viser quelque chose, recevoir, réagir aux imprévus.

## Ce que le jeu a, mais qui ne tourne pas

| Système | Ce qui existe | Ce qui manque |
|---|---|---|
| **Compétences** | 10 compétences (cuisine, charisme, créativité, musique, forme, écriture, programmation, danse, bricolage…), exigées par Jobly | elles ne montent **qu'avec l'école et les cours** : cuisiner, lire, faire du sport, jouer du piano ne font rien progresser (`LiveMode` ne touche jamais `skills`) |
| **Rêves (aspirations)** | 10 rêves en 4 étapes avec objectifs vérifiables et un trait en récompense (`aspirations.xml`) | **aucun suivi** : les objectifs ne sont jamais comptés, ni points, ni récompense ; le rêve ne sert qu'aux goûts |
| **Cuisine** | recettes, étapes, portions | ni qualité du plat ni risque d'incendie (prévus dans la feuille de route) |

## Pistes, de la plus importante à la plus lourde

1. **Les compétences progressent en faisant** (M) : chaque action liée à une compétence donne de l'expérience
   (cuisiner → cuisine, lire et écrire → écriture, tapis de course → forme, piano → musique, discuter → charisme…),
   niveaux 1 à 10 annoncés, plus vite si on aime l'activité ou avec le bon trait. Effets visibles : repas meilleurs
   (humeur), discussions qui réussissent mieux (charisme), promotions et embauches (Jobly les exige déjà).
2. **Les rêves suivis pour de vrai** (M) : les objectifs de `aspirations.xml` comptés par la simulation (argent,
   carrière, compétence, amis, actions), une fenêtre « Mon rêve » avec l'étape en cours, des points de satisfaction et
   le trait de récompense à la fin. C'est le but à long terme qui manque le plus.
3. **Envies du moment** (M) : 2 ou 3 petites envies par personnage selon son humeur, ses traits et son rêve
   (« manger un bon plat », « parler de jazz avec quelqu'un », « aller à la plage »), réalisées en jouant, qui
   rapportent humeur et satisfaction. Elles guident le joueur minute par minute.
4. **Recevoir chez soi** (L) : inviter des habitants à la maison, organiser un dîner, une soirée ou un anniversaire,
   avec ses objectifs (servir à manger, faire danser, discuter) et une note de réussite. Aujourd'hui on ne peut que
   sortir ensemble.
5. **Cuisine qui compte** (S, avec la piste 1) : qualité du plat selon la compétence et la recette (humeur « Délicieux »
   ou « Raté »), incendie possible quand on débute, éteint au téléphone ou à l'extincteur.
6. **La maison qui vit** (M) : objets qui s'usent et tombent en panne (douche, frigo, télé), réparés par soi
   (bricolage) ou par un artisan payé ; vaisselle et poubelles, la lessive (A_FAIRE n° 9). Des corvées qui donnent du
   sens au ménage et à la compétence bricolage.
7. **Carrière interactive** (M) : en partant au travail, choisir comment travailler (à fond, normalement, en douceur),
   et des événements de carrière à choix (« Ton patron te demande de rester tard ») qui font monter ou baisser la
   performance. Le travail reste hors écran, mais le joueur y décide quelque chose.
8. **Grandes étapes de vie** (L) : anniversaires et passages d'âge à l'écran (A_FAIRE n° 16), mort, deuil et héritage
   (n° 18 et 25), naissance avec grossesse visible.
9. **Animaux de compagnie** (L) : un chien ou un chat avec ses besoins, ses jeux et son lien au personnage.

Déjà notés dans A_FAIRE et liés au gameplay : autonomie façon Les Sims (n° 12), la suite des discussions (n° 11),
interactions simultanées (n° 26), boutique et livraison des meubles (n° 36), déménagement (n° 37).

## Ordre conseillé

Les pistes 1, 2 et 5 vont ensemble (les compétences nourrissent les rêves et la cuisine) : c'est le meilleur gain pour
le joueur, avec des données déjà prêtes. Puis 3 (envies), qui donne vie à chaque minute, puis 4 (recevoir).

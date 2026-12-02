# Discussions : où en est Vivance face aux Sims 4 et à inZOI

Relevé du 28 novembre 2026 (code : `game/src/sim/Social.*`, `sim/Relations.*`, `data/tuning/social.xml`,
`relations.xml`). Les Sims 4 : jeu de base et extensions courantes. inZOI : d'après ce qui est public de l'accès
anticipé (2025) ; à revérifier en jouant.

## Ce que Vivance a déjà

- 24 interactions, 6 catégories (bavarder, faire connaissance, humour, affection, romance, conflit), 3 tons.
- Réussite calculée : relation, humeur des deux, traits communs, question trop tôt, hygiène, ennui, isolement,
  brouille, jalousie, souvenirs communs.
- Relation à plusieurs dimensions : amitié, romance, confiance, respect, familiarité, jalousie ; paliers nommés.
- Découverte de l'autre : traits, rêve, goûts.
- Souvenirs partagés (16 genres), brouilles et excuses, invitations à sortir, rendez-vous tenus ou manqués,
  prêts entre amis, usure des liens, réputation, ragots de la ville sur Palabre et Agora.
- Discussions autonomes, bulles au-dessus des têtes, gestes animés.

## Les écarts

| Sujet | Les Sims 4 | inZOI | Vivance |
|---|---|---|---|
| Nombre d'interactions | plusieurs centaines | plusieurs centaines | 24 |
| Catégories | amical, drôle, romantique, méchant, malice, plus celles des traits, compétences et métiers | proches des Sims | 6, aucune liée aux traits ou compétences |
| Sujets de conversation | parler de ses centres d'intérêt et goûts (musique, sport…) ; succès si l'autre aime | sujets proposés | aucun : les goûts appris ne servent à rien ensuite |
| Ambiance de la conversation | contexte affiché (amical, gênant, tendu, drôle, romantique) qui oriente la suite | ambiance proche | chaque interaction est isolée, sans contexte |
| Conversations à plusieurs | cercle de 2 à 6 personnes, on rejoint, on s'en va | oui | à deux seulement |
| Émotions | une émotion ouvre des interactions (fâché : vider son sac ; triste : se confier ; charmeur : flirt renforcé) | émotions plus nombreuses, influence forte | l'humeur ne change que la chance |
| Traits et compétences | interactions propres (blagueur, méchant, charisme : vanter, sujet passionnant) | oui | aucune |
| Se présenter | il faut se présenter avant le reste | oui | on peut tout faire avec un inconnu |
| Sentiments durables | sentiments liés à un événement (blessé, coupable, proche, épris…), qui durent | mémoire des actions | souvenirs et brouilles (partiel) |
| Compatibilité amoureuse | attirances et rejets (physique, ambiance, conversation), alchimie | attirance | compatibilité en un seul chiffre |
| Commérages, rumeurs | rumeurs (extensions) | rumeurs et karma qui se répandent dans la ville | Palabre et Agora seulement |
| Pensées visibles | bulles d'icônes | « Smart Zoi » : pensées écrites, décisions guidées par une IA | bulles d'icônes |
| Paroles affichées | simlish et icônes | bribes de texte et icônes | icônes |
| Discussions par message ou appel | oui | oui | oui (Messages, appels) |

## Plan proposé, du plus utile au plus lourd

Fait le 2 décembre 2026 : étapes 1 (sujets : `social.xml <Topics>`, interactions `topic_<goût>`), 2 (ambiance :
`<Vibes>`, `Bond::vibe`, affichée sous le nom) et 3 (se présenter : `introduce`, `stranger`, `Bond::introduced`).

1. **Sujets de conversation** : « Parler de cuisine, musique, sport… » d'après les goûts. Si l'autre aime le sujet,
   gros succès ; s'il le déteste, échec. Les goûts découverts servent enfin. (M)
2. **Ambiance de la conversation** : chaque échange laisse une ambiance (amicale, drôle, gênante, tendue,
   romantique). Elle s'affiche dans la fenêtre et change la chance de la suite. (M)
3. **Se présenter** d'abord avec un inconnu ; plus de questions intimes à la première minute. (S)
4. **Interactions ouvertes par l'émotion et les traits** : fâché, triste, joyeux, charmeur ; blagueur,
   romantique, colérique… Une vingtaine d'interactions nouvelles. (M)
5. **Catégorie Malice** (farces, ragots sur quelqu'un) et ragots qui circulent vraiment entre habitants. (L)
6. **Conversations à plusieurs** : un cercle de 2 à 6 personnes, rejoindre, quitter, l'ambiance du groupe. (L)
7. **Sentiments durables** liés aux événements (blessé, coupable, reconnaissant, épris), qui pèsent sur les
   discussions pendant des jours. Ça prolonge les souvenirs déjà en place. (M)
8. **Compatibilité amoureuse détaillée** : attirances et rejets, alchimie. Va avec le sujet Crushy (A_FAIRE 15d). (M)
9. **Bribes de paroles** au-dessus des têtes (« Tu as vu le match ? »), tirées du sujet et de l'ambiance. (M)

Le plan validé le 27 novembre 2026 gèle les nouvelles fonctionnalités de gameplay jusqu'à sa phase 5. Le joueur
choisit s'il lève le gel pour ce chantier.

# Fortunes de départ des entreprises et des patrons

Règle (décision du joueur, 1er décembre 2026) : la fortune d'une personne = son compte + la part qu'elle possède de ses
entreprises. Valeur d'une entreprise = bénéfice annuel × multiplicateur du secteur (applis ×10 à ×15 : un client de plus
ne coûte presque rien ; lieux ×6 à ×8 : il faut de la place, du personnel, du matériel). Le plus riche de la ville doit
rester rattrapable par le joueur (départ 5 000 ₳, au plus 50 000 ₳) : environ 2 M ₳. Les parts des propriétaires dépendent de leur histoire
(tableau ci-dessous) ; le reste est en Bourse.

Statut : **validé** (le joueur l'a approuvé) · **proposé** (en attente).

| # | Entreprise | Valeur de départ | Pourquoi | Statut |
|---|---|---|---|---|
| 1 | Monéo | 2 500 000 ₳ | tout le monde y a son compte (salaires, loyers, factures) + intérêts des prêts | validé |
| 2 | Blink | 400 000 ₳ | forte croissance, mais encore jeune : sous les 500 000 ₳ (avis du joueur) | validé |
| 3 | Cab | 550 000 ₳ | beaucoup de trajets sans chauffeur, mais les gens aisés ont leur voiture (avis du joueur) | validé |
| 4 | Palabre | 800 000 ₳ | tout le monde l'utilise, mais chacun rapporte peu (publicité) | validé |
| 5 | Vitalis | 600 000 ₳ | abonnés qui paient chaque mois pendant des années | validé |
| 6 | AutoRent | 500 000 ₳ | grosses ventes, mais rares | validé |
| 7 | Bourse | 400 000 ₳ | 1 % de chaque opération ; peu d'investisseurs au départ | validé |
| 8 | Dlivr | 350 000 ₳ | beaucoup de commandes, petits paniers, marge faible | validé |
| 9 | Crushy | 300 000 ₳ | seulement les célibataires | validé |
| 10 | Nomad | 1 000 000 ₳ | le roi de l'immobilier : presque toutes les ventes et locations de la ville passent par lui (avis du joueur) | validé |
| 11 | Jobly | 200 000 ₳ | peu d'embauches dans une petite ville | validé |
| 12 | L'Orbite | 200 000 ₳ | le lieu le plus rentable (boissons, VIP), salle limitée | validé |
| 13 | Le Jardin | 180 000 ₳ | prix hauts, peu de tables, produits chers | validé |
| 14 | Restaurant de la Plage | 150 000 ₳ | prix moyens, beaucoup de monde en saison | validé |
| 15 | Aprentoo | 150 000 ₳ | petit marché (étudiants, reconversions) | validé |
| 16 | Agora | 150 000 ₳ | beaucoup de lecteurs, chacun paie peu | validé |
| 17 | La Terrasse | 130 000 ₳ | comme la Plage, moins de places | validé |
| 18 | Fortunes | 600 000 ₳ | beaucoup de spéculation, influence le marché (avis du joueur : plus de 500 000 ₳) | validé |
| 19 | Salle de gym | 80 000 ₳ | abonnements bon marché, machines limitées | validé |


## Parts des propriétaires (validées)

| Entreprise | Propriétaires | En Bourse |
|---|---|---|
| Monéo | Henri 40 %, Hélène 10 %, Margaux 5 % | 45 % |
| Bourse | Henri 30 % | 70 % |
| Fortunes | Hélène 70 %, Henri 10 % | 20 % |
| Nomad | Nadia 75 %, Olivier 10 % | 15 % |
| Palabre | Chloé 50 %, Yanis 10 %, Nathan 10 % | 30 % |
| Crushy | Yanis 60 %, Chloé 15 % | 25 % |
| Blink | Nathan 85 % | 15 % |
| Jobly | Nathan 90 % | 10 % |
| Cab | Patrick 45 %, Henri 20 %, Sophie 5 % | 30 % |
| Dlivr | Patrick 60 %, Sophie 10 % | 30 % |
| AutoRent | Patrick 70 %, Sophie 10 % | 20 % |
| Agora | Isabelle 55 %, Thomas 10 % | 35 % |
| Vitalis | Benoît 55 %, Amélie 5 % | 40 % |
| Aprentoo | Amélie 70 %, Benoît 10 % | 20 % |
| L'Orbite | Max 80 %, Inès 10 % | 10 % |
| Le Jardin | Antoine 60 %, Claire 20 % | 20 % |
| Restaurant de la Plage | Bruno 50 %, Sandrine 30 % | 20 % |
| La Terrasse | Marc 50 %, Jean 30 % | 20 % |
| Salle de gym | Romain 85 %, Kevin 5 % | 10 % |

Comptes de départ des patrons : Henri 200 000 ₳, Hélène 120 000, Patrick 100 000, Nathan 80 000, Nadia 70 000,
Chloé 60 000, Benoît 50 000, Yanis 40 000, Max 40 000, Antoine 30 000, Isabelle 30 000, Amélie 30 000, Bruno 25 000,
Marc 25 000, Romain 20 000.

Dans le jeu : `data/tuning/stocks.xml` (`value` = capitalisation de départ, cours d'introduction `price`),
`data/tuning/families.xml` (`<Owner share main>`, `Person money`), `sim::ensureFamilies` (person["stakes"]),
`sim/CityEconomy assignOwners` (actions remises d'après les parts), Bourse version 3 (`StockMarket kVersion` : les titres
de l'ancienne cote sont revendus au dernier cours).

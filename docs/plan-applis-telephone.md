# Applis du téléphone : plan complet

Toutes les applis suivent les mêmes règles :
- Elles parlent aux systèmes du jeu : le registre d'argent (`sim/Ledger`), l'horloge (`TimeSession`), les humeurs, le graphe social, les messages et la file d'actions.
- Elles ne sont jamais isolées.
- Les contenus sont dans le tuning XML, les textes dans `data/lang`, et elles ont des tests.
- Elles suivent le design pastel du téléphone (fond #F8F1E9, texte #392C43, accent #A77BC4).
- Elles n'utilisent aucune marque réelle.
- Le guide du joueur est mis à jour en même temps.

## 1. Emploi (« Lilas-sur-Mer Emploi »)
Inspiré de la capture du joueur : des cartes d'offres avec une icône, le premier échelon, le salaire, une description, les horaires, le nombre de jours et un bouton « Postuler, début demain ».

**Offres**
- 9 carrières pour les adultes et 2 emplois du week-end pour les ados (`careers.xml`).
- Chaque carrière a 3 à 5 échelons : un titre et un salaire mensuel en FCFA.
- Le lieu de travail est une parcelle de la ville.
- Les âges admis sont filtrés.

**Embauche**
- Le travail commence le lendemain (`start_day`).
- Les proches félicitent par message, et l'humeur « Nouvel emploi » s'applique.

**Mon emploi**
- Échelon et titre, salaire, jauge de performance, avertissements, horaires, statut du jour, et l'échelle des échelons (atteint, actuel, suivants).

**Effort au travail**
- Trois niveaux : Tranquille, Normal ou À fond.
- Chacun donne un gain de performance différent et a des effets sur les besoins pendant la journée.

**Performance**
- Chaque fin de journée ajoute le gain de l'effort et l'humeur au départ, calculée d'après l'émotion dominante et le besoin le plus bas.
- À 100 points : promotion, avec un salaire plus élevé, l'humeur « Promotion » et des messages des proches.
- Une journée en baisse sous le seuil vaut un avertissement ; au 3e avertissement, c'est le licenciement (humeur « Renvoyé »).

**Congés**
- 2 jours de congé payés par mois, à poser pour le lendemain.
- L'arrêt maladie n'est pas payé et coûte de la performance.
- Démission possible.

**Paie**
- Le dernier jour du mois, au taux de l'échelon atteint, au prorata des jours travaillés (les congés payés comptent).

## 2. Banque (« Lilas-sur-Mer Banque »)
- **Accueil** : grand solde avec un bouton pour le masquer, gain ou dépense du jour, patrimoine (argent + logement possédé + terrains, d'après `Economy::landValue`).
- **Envoyer**
  - À un membre de la famille.
  - À un ami de la ville : virement sortant, l'amitié augmente.
- **Demander** : un message à un proche, qui répond par le graphe social et envoie l'argent s'il accepte.
- **Épargne**
  - Un compte épargne par personne (`save["savings"]`).
  - Intérêts mensuels avec un identifiant de transaction unique.
  - Dépôts et retraits.
- **Historique** : filtres par catégorie (revenus, logement, factures, transport, nourriture, loisirs, virements) et graphique du mois.
- **Raccourci Recharger** : électricité prépayée.
- **Budget du mois** par catégorie : alerte et humeur « Budget dépassé ».
- **Factures à venir** : loyer, électricité, eau et taxe foncière, avec « Payer maintenant ».
- **Objectifs d'épargne** : jauge de progression, humeur « Objectif atteint ».
- **Papiers**
  - Carte d'identité et certificat de résidence, demandés à la mairie (frais).
  - Ils sont exigés pour le micro-crédit.
- **Micro-crédit**
  - Montant et durée au choix ; remboursement mensuel automatique.
  - Le score de confiance monte avec les remboursements à l'heure et baisse avec les retards.

## 3. Palabre (réseau social)
- **Fil**
  - Publications automatiques nées des événements : salaire, promotion, emploi, lieux visités, météo, jeux gagnés.
  - Publications nées des traits et des rôles des habitants.
  - Classement par proximité et fraîcheur ; onglets « Tout le monde » et « Amis ».
- **Réactions des habitants**
  - Les habitants aiment et commentent ; c'est le graphe social qui décide.
  - Effets sur l'amitié et sur les humeurs « Populaire » et « Vexé ».
- **Publier**
  - Choix du sujet, de la photo (portraits, œuvres) et du public.
  - On peut aimer et commenter selon un ton : gentil, drôle ou taquin.
- **Suggestions d'amis** (habitants rencontrés) et badge Social « x amis sur 7 ».
- **Réputation et badges**.
- **Groupes** : les membres publient dans leur groupe.
- **Événements**
  - Participer, puis recevoir un rappel le jour J.
  - Humeur à l'arrivée sur le lieu.
- **Marché** : meubles d'occasion vendus par les habitants, payés par la Banque et livrés à la maison (ajoutés à l'inventaire, à placer).

## 4. Jeux (en plus de l'Awalé et du Quiz)
- **Ludo**
  - Jusqu'à 4 joueurs : la famille et l'ordinateur.
  - Dé, sorties sur 6, captures, cases sûres.
- **Défis du jour** : 3 défis tirés chaque jour (gagner un awalé, 5/6 au quiz…). Récompense : humeur, et une petite somme pour les enfants.
- **Billard (8 billes)** : physique 2D maison (chocs, bandes, poches), visée à la souris, force réglable, ordinateur adversaire.
- **Course de taxi** : 3 voies, obstacles et clients à prendre, en temps réel ; score et record.
- **Mots mêlés** : grille de 10 × 10, listes de mots en français et en anglais par thème.
- **Classements** : records de la famille et scores simulés des habitants.

## 5. Investissement (« Lilas Bourse »)
Inspiré de la capture du joueur, avec des entreprises inventées seulement : aucune marque réelle.
- **Bourse de la ville** : une douzaine d'entreprises inventées (énergie solaire, télécoms, banque, agro, transport, BTP, mode, tech…).
  - Chacune a un logo dessiné (pastille couleur et sigle), un secteur et une volatilité.
- **Cours**
  - Ils bougent chaque heure de jeu : marche aléatoire avec tendance, mais aussi les événements de la ville (météo, saison des pluies pour l'agro, etc.).
  - L'historique sert aux mini-graphiques.
- **Fiche d'entreprise** : graphique sur 7 et 30 jours, variation, dividende annuel.
- **Acheter et vendre**
  - On achète par montant (« dès 1 000 FCFA ») : des fractions d'action sont autorisées.
  - Frais de courtage ; tout passe par le registre.
- **Portefeuille** : valeur, plus-value ou moins-value, répartition.
- **Dividendes** : versés chaque trimestre de jeu.
- **Humeurs** : « Bon placement » et « Krach ».
- **Contrainte** : la Bourse n'est ouverte qu'aux adultes ayant un compte.

## 6. Guide
Inspiré de la capture du joueur : une aide intégrée au téléphone.
- L'assistant du guide présente des sujets : premiers pas, argent et banque, travail, logement, besoins et humeurs, téléphone et applis, lieux de la ville, « Autre question ».
- Chaque sujet ouvre la liste des chapitres de `data/guide/<langue>/`. Le lecteur affiche les titres, les paragraphes et les listes.
- La recherche (champ texte) trouve les passages du guide qui contiennent les mots tapés et propose les chapitres trouvés.

## 7. Livraison de repas (« Lilas-sur-Mer Food »)
Inspiré de la capture du joueur.
- **Onglets**
  - « Commander » : restaurants de la ville et plats africains de `food.xml`.
  - « Courses » : ingrédients et boissons livrés au frigo.
- **Carte** : « Envie de manger ? », restaurants de la ville (Le Jardin, La Terrasse, Restaurant de la Plage…) avec leurs plats, prix, temps de livraison et effets (faim, divertissement).
- **Commander**
  - Paiement par la Banque (le compte du personnage choisi) et frais de livraison.
  - Délai en minutes de jeu ; un livreur en moto (scooter) passe déposer la commande. Le plat arrive dans le frigo en portions, prêt à manger comme un repas cuisiné.
  - Suivi de la commande : préparation, en route, livrée.
- **Courses** : boissons et ingrédients rangés au frigo.
- **Humeur** « Bon repas livré ».

## 8. Contacts (appeler)
D'après la capture du joueur.
- **Favoris en haut** : les proches avec qui la relation est la plus forte. Chacun a une photo (portrait du jeu), son lien (« Répond toujours », « Connaissance »…) et un bouton d'appel violet.
- **Trouver quelqu'un** : champ de recherche par prénom parmi la famille et les habitants rencontrés.
- **Onglets** : « Famille n » et « Amis n ». Sections « Ici » (sur le même terrain) et « Ailleurs », avec le nombre de personnes, puis une ligne par contact : photo, nom, lien (Inconnu, Connaissance, Ami, Meilleur ami, Famille), bouton Écrire.
- **Appeler**
  - Action de la file (`phone_call`) : il sort son téléphone et parle.
  - Le correspondant décroche selon la relation et l'heure (la nuit, un habitant ne répond pas) ; « Répond toujours » pour la famille.
  - Le social et l'amitié montent ; humeur.
  - Un appel manqué laisse un message.
- **Écrire** : ouvre la discussion dans Messages.
- **Inviter à la maison** : un habitant ami accepte selon la relation et l'heure, et arrive à la maison (bientôt : visite sur le terrain).
- **Ajouter en favori** : étoile, gardée dans la sauvegarde.

## 9. Personnel de maison (« Lilas-sur-Mer Services »)
D'après la capture du joueur.
- **Accueil** : « Pas encore de personnel ». On embauche de l'aide pour la maison. La première semaine est payée à l'embauche, puis le salaire part chaque samedi à 9 h, avec les autres factures, par le registre et le payeur des factures.
- **Postes** (`staff.xml`), chacun tenu par un habitant de la ville (prénom, photo de portrait) :
  - Aide ménagère : passe chaque matin ; ménage, lessive et repassage ; la maison reste propre (hygiène, humeur).
  - Cuisinier : un repas chaud au frigo chaque jour, jusqu'à 3 portions ; quand on a faim à la maison.
  - Nounou : s'occupe des bébés et des enfants (leurs besoins baissent moins vite).
  - Jardinier : gazon et massifs entretenus ; humeur « Jardin soigné ».
  - Chauffeur : les trajets en taxi deviennent gratuits pour la famille (voiture du foyer).
- **Fiche** : pastille, nom du poste et du prénom, salaire par semaine, description, avantage (« ✨ … »), bouton Embaucher.
  - Contrainte : il faut avoir un logement. Le studio de la Cour Abricot n'a pas de place pour un cuisinier logé.
- **Mon personnel** : jours de présence, dernière paie et « Renvoyer ». Une paie impayée fait partir l'employé, avec un message.
- **Le personnel vient vraiment** : un habitant entre sur le terrain aux heures de service (comportement « wander » dans la maison) et repart le soir.

## 10. Mon entreprise (« Lilas-sur-Mer Entreprises »)
D'après la capture du joueur.
- **Créer une entreprise**
  - Immatriculation à la mairie : 50 000 FCFA, par le registre. On choisit un nom et un secteur.
  - Les secteurs viennent de `business.xml` : boutique de quartier, maquis (petit restaurant), salon de coiffure, atelier de couture, agence de transport, studio de création. Chacun a un coût de départ et des revenus variables.
- **Clients chaque soir**
  - Le chiffre d'affaires de la journée est calculé à 20 h : demande du secteur, prix choisi, réputation, stock, employés, météo (saison des pluies, harmattan), jour de la semaine.
  - Les charges (loyer du local, salaires, stock) sont débitées par le registre sur le compte de l'entreprise, séparé du compte du personnage.
- **Gestion**
  - Prix : bas, normal ou élevé.
  - Stock à acheter, qui part avec les ventes.
  - Employés : des habitants de la ville embauchés, avec un salaire hebdomadaire.
  - Publicité : affiches et Palabre, qui font monter la réputation.
  - Le gérant travaille dans son entreprise : une journée de travail « au local », qui donne un bonus de ventes.
- **Tableau de bord** : solde de l'entreprise, chiffre du jour et de la semaine (graphique), bénéfice, réputation (étoiles), valeur de l'entreprise.
  - On peut virer le bénéfice vers son compte, ou y remettre de l'argent.
- **Croissance**
  - Agrandir : second local, puis franchise ; les revenus et les charges augmentent.
  - Une fois l'entreprise assez grande, on peut l'introduire à la Bourse de la ville (appli Investissement).
- **Grandes entreprises** : la liste des entreprises de la ville (Bourse) avec leur valeur.
- **Classements** : les entreprises du joueur et celles des habitants, par valeur.
- **Faillite** : un solde négatif plusieurs jours de suite force la fermeture, avec l'humeur « Faillite ».

## 11. Formations (« Cours de Lilas », e-learning des compétences)
D'après la capture du joueur.
- **Bannière**
  - Cours courts de l'université de Lilas-sur-Mer, ouverts à tous (ados et adultes).
  - Chaque leçon est un cours de 45 minutes, suivi des notes et d'un quiz de 7 questions.
  - Quand on réussit un cours, on obtient un certificat et un coup de pouce de carrière.
  - Compteur « Cours aujourd'hui : x/2 » : 2 leçons par jour au maximum.
- **Catalogue** (`courses.xml`) : grille de cartes « Devenir… ».
  - Une carte par métier : employé de bureau, enseignant, commerçant, serveur, agent municipal, technicien, agent d'aéroport, coach, bibliothécaire.
  - Des cartes « Savoir-faire » : cuisine, finances personnelles, couture, musique.
  - Chaque carte affiche une pastille, la progression (0/5), le nombre de leçons et le prix par leçon.
- **Suivre une leçon**
  - Paiement par le registre ; action de la file (« Suivre un cours en ligne », téléphone en main, 45 minutes de jeu) : divertissement en baisse, fatigue.
  - Puis les notes (résumé de la leçon) et un quiz de 7 questions tirées de `courses.xml` / lang. Il faut 5 bonnes réponses sur 7 ; sinon, la leçon est à refaire.
- **Compétences**
  - Chaque leçon réussie fait monter la compétence liée (`save["sims"][i]["skills"]`), ce qui augmente la qualité de cuisine pour la compétence Cuisine.
- **Certificat** : un cours complet donne un certificat, visible dans la fiche du personnage et dans l'appli.
  - Effet sur l'emploi : la carrière correspondante commence au 2e échelon, ou le personnage gagne +20 de performance s'il y travaille déjà.
  - Humeur « Diplômé(e) » et publication sur Palabre.

## 12. Fortunes de Lilas (classement des personnes et des entreprises)
D'après la capture du joueur, sans reprendre de marque existante : le nom est « Fortunes de Lilas ».
- **Ambiance** : écran sombre et doré, « Mis à jour à l'instant », titre en lettres d'or, « Les plus riches de Lilas-sur-Mer · n habitants classés ».
- **Onglets** : « Les plus riches » (personnes) et « Entreprises ».
- **Podium des 3 premiers** : portrait du jeu, nom, niveau (pastille), fortune, couronne pour le premier.
  - Blocs du podium : argent pour le 2e, or pour le 1er, bronze pour le 3e.
- **Liste à partir du 4e** : rang, portrait, nom, niveau, logement et métier, fortune.
- **Barre « Votre rang »** en bas : rang du personnage choisi sur n, et sa fortune.
- **Fortune** = comptes + épargne + logement possédé + terrains + portefeuille de Bourse + valeur de ses entreprises − crédits.
  - Calculée pour la famille du joueur et pour les habitants de la ville.
  - Les habitants ont une fortune simulée d'après leur rôle et leur âge ; elle évolue chaque mois.
- **Entreprises** : entreprises de la Bourse de la ville et entreprises du joueur, classées par valeur.
- **Humeurs** « Dans le top 10 » et « Premier de Lilas ».

## 13. Voitures (achat dans l'appli, pas de lieu)
D'après la capture du joueur.
- **Accueil sans voiture** : illustration, « Pas encore de voiture », bouton « Voir le catalogue ».
- **Catalogue** (`cars.xml`) : modèles inventés, sans aucune marque réelle, de la petite moto taxi à la grande berline de luxe, en passant par la citadine, le SUV et le pick-up.
  - Chaque modèle a une illustration (pastille couleur et icône), un prix en FCFA, une consommation, des places et une catégorie.
  - Filtres par catégorie et par prix.
- **Fiche** : couleurs au choix, essai (description) et « Acheter ».
  - Paiement comptant par la Banque, ou à crédit avec le micro-crédit de la Banque (mensualités).
- **Ma voiture**
  - Garage du foyer (`save["cars"]`) : la voiture choisie remplace le taxi pour les trajets de la famille ; seul le carburant est payé, par trajet.
  - Assurance mensuelle, revente (décote selon l'âge), entretien.
- La voiture compte dans la fortune (Fortunes de Lilas) ; humeur « Nouvelle voiture ».
- **Plus tard** : la voiture visible devant la maison et le mode Conduite.

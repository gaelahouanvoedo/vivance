#pragma once

#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <nlohmann/json.hpp>

#include "build/Blueprint.hpp"
#include "build/BuildCatalog.hpp"
#include "build/Collision.hpp"
#include "build/NavGrid.hpp"
#include "sim/Needs.hpp"
#include "sim/Emotions.hpp"
#include "sim/Social.hpp"
#include "sim/Relations.hpp"
#include "sim/Autonomy.hpp"
#include "Food.hpp"
#include "HeldProps.hpp"

namespace afl {
class ColorMesh;
class SceneRenderer;
class SkinnedModel;
}

namespace afl {
class ColorMeshBuilder;
}

namespace afl::game::sim {
class Personality;
}

namespace afl::game::world {
class CityWalk;
}

namespace afl::game::cas {
struct Appearance;
class Catalog;
class CharacterAssembly;
}

namespace afl::game::live {

// Interaction (data/tuning/interactions.xml) : posture, animation et durée en minutes de jeu.
struct Interaction {
    std::string id;
    std::string posture = "stand";  // stand, sit, lie
    std::string anim = "Use";
    int minutes = 30;
    std::string seat;  // facing / adjacent : assis sur un siège près du meuble (télé, table)
    std::string icon;  // pictogramme (caractère UTF-8 de la police Phosphor) dans la file d'actions
    bool censor = false;   // mosaïque de pudeur pendant l'action (douche, bain, toilettes)
    bool undress = false;  // vêtements retirés pendant l'action, remis à la fin (douche, bain)
    bool inside = false;   // debout dans le meuble (cabine de douche), pas devant
    std::string floor;     // se fait sur ce meuble praticable (piste de danse) : une case libre au hasard dessus
    bool undressBottom = false;  // seulement le bas (toilettes) : pantalon, jupe ; une tenue complète est retirée
    sim::NeedRates needs;  // effets sur les besoins, points par heure de jeu pendant l'action
    bool autonomous = true;  // peut être choisie seule par un personnage (autonomie)
    std::string menu;        // fenêtre de choix avant l'action : dishes, snacks, drinks (food.xml) ; vide : aucune
    std::string opens;       // écran ouvert à son arrivée au meuble (wardrobe : garde-robe du créateur)
    float kw = 0.0f;         // puissance électrique pendant l'action (compteur prépayé)
    float liters = 0.0f;     // eau consommée par utilisation (facture d'eau)
    std::string moodlet;     // modificateur d'humeur quand elle va jusqu'au bout (emotions.xml)
    // Sans meuble : se fait là où il est (appeler, écrire depuis le téléphone) ; prop : objet tenu en main (phone).
    bool anywhere = false;
    std::string prop;
    std::string otherMoodlet;  // modificateur donné à la personne appelée / à qui il écrit
    // Âges qui peuvent la faire (vide : tous) ; care : action faite pour quelqu'un qui peut utiliser le meuble
    // (coucher le bébé : « sleep », le bébé s'endort dans son lit) — permise à ceux à qui le meuble n'est pas réservé.
    std::vector<std::string> ages;
    std::string care;
    // Besoin à remplir : l'action dure jusqu'à ce qu'il soit plein (dormir : l'énergie), minutes devient la durée
    // maximale ; elle s'arrête aussi au bout de min_minutes au plus tôt (pas de réveil au bout de 5 minutes).
    std::string untilFull;
    int minMinutes = 0;
    std::string toggles;  // lamp : allume ou éteint le meuble (la lampe reste allumée après l'action)
    // Avec une autre personne (saluer, discuter debout) : il va jusqu'à elle, elle s'arrête et se tourne vers lui, et
    // tous deux jouent l'animation ensemble.
    bool withPerson = false;
    std::string intro;  // geste joué une fois au début (PickUp : prendre l'en-cas, la boisson), puis anim
    std::string hand = "both";
    std::string water;  // eau qui coule pendant l'action : shower (pommeau), tap (robinet de l'évier, du lavabo)
    std::string activity;  // activité pour la personnalité (goûts, traits : cook, video_games, chat...) ; défaut : id
    int cooldown = 0;        // autonomie : minutes de jeu avant de la refaire seul (sauf besoin dans le rouge)
    float dayBelow = -1.0f;  // autonomie : le jour, seulement si le besoin comblé est sous ce seuil (dormir : épuisé)  // accessoire tenu dans la main droite (r), gauche (l) ou à deux mains (both)
    // stored : seulement s'il reste des parts de plats cuisinés au frigo (prendre son repas) ;
    // carried : seulement avec une assiette en main (manger à table, après l'avoir prise au frigo).
    std::string requirement;
    std::string then;      // action enchaînée après celle-ci (prendre son repas -> manger à table)
    int portions = 0;      // cook : parts produites par la recette (rangées au frigo)
    bool hidden = false;   // jamais proposée dans le menu du meuble (étape d'une séquence : manger à table)
    bool bucket = false;   // sans eau (coupure), possible quand même au seau (toilettes), plus longue
    bool company = false;  // se fait avec quelqu'un (discuter au canapé) : seul, impossible
    bool held = false;     // porté dans les bras de celui qui s'occupe de lui (biberon du bébé) : son corps n'est pas dessiné
    std::string service;   // table : le client s'assoit et attend d'être servi (services.xml, live/Service.cpp)
    bool staff = false;    // étape du service faite par le personnel (prendre la commande, servir, débarrasser)
    std::vector<std::string> anims;  // gestes au choix (danses...) : un au hasard, renouvelé en cours d'action
    std::string spot;  // se fait à cette place nommée du lieu (<lieu>.ambient.json spots), ex. la marque du tireur
    std::string game;  // jeu particulier mené par le moteur : « penalty » (tir au but contre le gardien)
};

struct Interactions {
    std::vector<Interaction> list;
    // Rythme du mode vie (racine du fichier) : tempo de toutes les animations (1 : celui de la capture), allures
    // de marche et de course (m/s, adulte).
    float tempo = 1.2f;
    float walkSpeed = 1.7f;
    float runSpeed = 4.2f;
    // Discussions entre personnes (social.xml, même dossier) : chacune devient aussi une interaction « avec une
    // personne » (posture, animation, durée, besoins), résolue à la fin par sim::SocialGraph.
    sim::SocialTuning social;
    const Interaction* find(const std::string& id) const;
    static Interactions load(const std::filesystem::path& file);
};

// Mode vie d'un terrain : les membres du foyer en 3D, qui marchent (navigation sur le plan) et utilisent les
// meubles (actions des meubles, durée en minutes de jeu). Tout est piloté par l'horloge unique : en pause, plus
// rien ne bouge ; en accéléré, tout va plus vite. L'état (position, action en cours) est enregistré dans la
// sauvegarde (save["live"][terrain]) : recharger la partie retrouve chacun exactement là où il était.
class LiveMode {
public:
    // Journal de la vie (--journal-vie) : chaque décision de l'autonomie, chaque urgence, début et fin des actions,
    // et l'état des besoins à chaque heure de jeu, dans le journal du jeu (afrilife.log), pour régler l'autonomie.
    static void setJournal(bool on);
    LiveMode(SceneRenderer& scene, const std::filesystem::path& root, nlohmann::json& save, std::string lotId,
             const build::BuildCatalog& catalog, const Interactions& interactions, const build::Blueprint& blueprint,
             glm::vec2 origin, std::optional<glm::ivec2> arrival = std::nullopt);
    ~LiveMode();
    LiveMode(const LiveMode&) = delete;
    LiveMode& operator=(const LiveMode&) = delete;

    // Le plan a changé (mode construction) : navigation recalculée, personnages déplacés hors des meubles.
    void setBlueprint(const build::Blueprint& blueprint);
    // Maison partagée (cour commune) : studios des voisins (cases [x0, x1) × [z0, z1), au rez-de-chaussée), fermés.
    void setClosedAreas(std::vector<build::Zone> areas);
    // Portes : ouverture des battants (dessinés par la vue) et portes que les chemins vont franchir (à ouvrir d'avance).
    void setDoorOpenness(std::vector<std::pair<build::Edge, float>> doors) { doorOpen_ = std::move(doors); }
    void setDoorLeaves(std::vector<build::CollisionBox> leaves) { leaves_ = std::move(leaves); }
    // Audit des déplacements (option --audit-deplacements) : depuis l'entrée (case du portail vers le trottoir curb),
    // le corps (cercle de 26 cm, comme en marchant) doit atteindre toutes les cases praticables et l'accès de chaque
    // meuble qui propose une action ; aucun battant de porte grand ouvert ne doit couper une pièce. Une ligne par défaut.
    std::vector<std::string> auditWalk(glm::vec2 curb, const std::vector<build::DoorSwing>& doors) const;
    // Contrôle de la vie (--controle-vie) : état de chaque membre de la famille (position, action et ses minutes de
    // début / fin prévues, marche, ordres en attente, absent, par terre, besoins).
    nlohmann::json healthState() const;
    // Changement d'âge (minuit ou fête d'anniversaire) : corps refait en direct, tenues de son nouvel âge, étincelles.
    void ageUp(const std::string& uid);
    // Décor modélisé (maison, lieu) : emprises d'après la géométrie et rectangles exportés par Blender. Il bloque le
    // corps, et la navigation évite les cases où un corps debout au centre le toucherait.
    void setDecor(std::vector<build::Occupancy> grids, std::vector<build::CollisionBox> boxes);
    std::vector<build::DoorRequest> doorRequests() const;
    // Un plancher à cet endroit, à ce niveau (étage : pièces, balcons, terrasses ; pas le vide au-dessus de la cour).
    bool hasGround(glm::vec2 local, int level) const;
    bool closedCell(int x, int z, int level = 0) const;
    // realSeconds : temps réel ; speed : multiple de la vitesse normale (0 en pause) ; minute : heure du jeu.
    void update(float realSeconds, float speed, long long minute);

    // Commandes du joueur pour le personnage choisi : ajoutées à sa file d'actions (exécutées dans l'ordre, la
    // première dès qu'il est libre). false : file pleine ou action inconnue.
    static constexpr size_t kMaxQueue = 6;
    bool walkTo(glm::vec2 local, int level = 0);  // level : niveau du point visé
    // choice : plat, en-cas ou boisson choisi dans la fenêtre de l'action (food.xml) ; vide si l'action n'en a pas.
    // Travail : il sort jusqu'au bord de la rue (curb, repère du terrain) et y attend son taxi ; atCurb : il y est ;
    // setAway : parti (plus sur le terrain, besoins au rythme du travail) ; comeBack : déposé au bord de la rue, il
    // rentre à la maison. Pendant ce temps, vos ordres pour lui sont refusés (« au travail »).
    // purpose : « work » ou « school » (en uniforme, absence « à l'école », humeur au retour).
    bool leaveHome(const std::string& uid, glm::vec2 curb, const std::string& purpose = "work");
    bool atCurb(const std::string& uid) const;
    void cancelLeave(const std::string& uid);
    // Chemin à pied du dehors du grand portail jusqu'au trottoir du taxi (repère du terrain), par les allées si le
    // portail ne donne pas sur la route : suivi à la sortie, et à l'envers au retour.
    void setStreetWalk(std::vector<glm::vec2> points) { streetWalk_ = std::move(points); }
    // Promenade dans la ville : hors du terrain, on marche sur les trottoirs, les allées et les places, on traverse les
    // rues (world::CityWalk, repère de la maquette). Sans elle, on reste sur le terrain.
    void setCityWalk(const world::CityWalk* walk) { cityWalk_ = walk; }
    // Hors du terrain (dans la rue) : un point du repère du terrain, un personnage.
    bool outsideLot(glm::vec2 local) const;
    bool outside(size_t index) const;
    // Position d'un personnage dans le repère du terrain.
    glm::vec2 positionOf(size_t index) const;
    // Plus rien à faire : ni chemin, ni action, ni ordre en attente.
    bool idle(size_t index) const;
    bool isAway(const std::string& uid) const;
    bool present(size_t index) const;
    bool isHere(const std::string& uid) const;
    // Mode « debug collisions » (F4) : formes de collision (rouge), cases bloquées par le décor (rouge sombre), corps des
    // personnes (cercle jaune) et chemins (vert), dans le repère du monde (origin : coin du terrain ; levelY : hauteur
    // d'un niveau).
    void debugShapes(afl::ColorMeshBuilder& out, glm::vec2 origin, float levelHeight) const;
    std::string awayFor(size_t index) const;   // parti : « work », « school », « outing » (vide sinon)   // sur ce terrain, en personne (pas parti)  // sur ce terrain et libre de partir (ni au travail, ni ailleurs)      // parti travailler (plus sur le terrain)        // il ne part plus : il reste à la maison, libre
    std::vector<std::string> leavingUids() const;    // ceux qui sont en route vers la rue
    // Parti (monté dans le taxi, en route) ; purpose : « work », « school », « outing » (vide : inchangé).
    void setAway(const std::string& uid, const sim::NeedRates& rates, const std::string& purpose = {});
    // Parti sur un autre terrain (rentré du travail chez lui alors que la famille est ailleurs) : plus ici, besoins figés.
    void sendElsewhere(const std::string& uid);
    void comeBack(const std::string& uid, glm::vec2 curb, glm::vec2 facing);
    bool away(int index) const;
    glm::vec2 entry() const { return glm::vec2(doorCell().x, doorCell().z) + 0.5f; }
    bool startAction(int furniture, const std::string& action, const std::string& choice = {});
    // Action sans meuble (anywhere : appel, message) du personnage choisi ; other : prénom de la personne visée.
    bool startAnywhere(const std::string& action, const std::string& other);
    // Travail sur place (sim/Shift) : le personnage reprend le poste d'un membre du personnel du lieu (townies.xml
    // « lieu/poste »), qui s'efface le temps du service ; libre, il retourne à son poste et y fait son geste (anim).
    // false : pas ce poste sur ce terrain. leavePost : fin du service, le personnel revient.
    bool takePost(const std::string& uid, const std::string& slot, const std::string& anim);
    void leavePost(const std::string& uid);
    bool hasPost(const std::string& uid) const;
    std::string displayName(const std::string& uid) const;   // prénom (famille, habitant) ; vide : personne ici
    // Personnes : celle sous le rayon de la souris (-1 : aucune), ce qu'on peut faire avec elle, et l'ordre.
    int personAt(glm::vec3 origin, glm::vec3 direction) const;
    std::vector<std::string> actionsWith(size_t person) const;
    bool startWithPerson(const std::string& action, size_t person);
    // Discussions possibles avec une personne (pour le personnage choisi), dans l'ordre du tuning.
    struct SocialChoice {
        std::string id;
        std::string category;
        std::string tone;      // friendly, awkward, hostile
        bool usable = true;
        std::string reason;    // verrouillée : friendship, romance, known, introduce
        std::string hint;      // sujet de conversation : like / dislike si l'on sait ce que l'autre en pense
    };
    std::vector<SocialChoice> socialChoices(size_t person) const;
    // Hors de chez lui, un besoin vital sans solution sur place (faim, vessie, énergie) : il demande à rentrer.
    struct HomeRequest {
        std::string uid, need;
    };
    std::vector<HomeRequest> takeHomeRequests() { return std::exchange(homeRequests_, {}); }
    // Ambiance de la conversation du moment entre le personnage choisi et cette personne (vide : aucune).
    std::string conversationVibe(size_t person) const;
    // Relations du personnage index avec chacun des autres : lien familial, amitié, romance, ce qu'il sait d'eux.
    struct BondView {
        size_t person = 0;           // personnage présent ; kAbsent : pas sur ce terrain (voir uid)
        static constexpr size_t kAbsent = static_cast<size_t>(-1);
        std::string uid;             // identifiant de l'autre (présent ou non)
        std::string family;          // perspective familiale (parent, child, sibling, spouse...), vide : aucune
        float friendship = 0.0f;     // -100 à 100
        float romance = 0.0f;        // 0 à 100
        float trust = 0.0f;          // -100 à 100
        float respect = 0.0f;        // -100 à 100
        float familiarity = 0.0f;    // 0 à 100
        float jealousy = 0.0f;       // 0 à 100
        std::string friendshipLevel;
        std::string romanceLevel;
        std::vector<std::string> facts;  // « trait:cheerful », « like:cooking »...
        int unknown = 0;                 // faits encore à découvrir
    };
    std::vector<BondView> bonds(size_t index) const;
    // Bulles au-dessus des personnes qui discutent : point au-dessus de la tête (monde) et pictogramme de la
    // catégorie ; speaking : c'est à lui de parler (ils parlent à tour de rôle).
    struct Bubble {
        glm::vec3 position{0.0f};
        std::string icon;
        bool speaking = false;
    };
    std::vector<Bubble> bubbles() const;
    const FoodCatalog& food() const { return food_; }
    const Interaction* interaction(const std::string& id) const { return interactions_.find(id); }
    const Interactions& interactions() const { return interactions_; }
    const sim::NeedsTuning& needsTuning() const { return needsTuning_; }
    // File du personnage choisi : 0 = action en cours (ou trajet vers elle), 1.. = actions en attente.
    struct QueueEntry {
        std::string action;  // identifiant d'interaction ; « walk » : aller à un endroit
        bool current = false;
        float progress = -1.0f;   // action en cours : avancement 0..1 (-1 : pas encore commencée, ou trajet)
        long long remaining = 0;  // minutes de jeu restantes (action en cours)
        std::string choice;       // plat, boisson... choisi dans la fenêtre de l'action
    };
    std::vector<QueueEntry> queue(size_t index) const;
    std::string iconOf(const std::string& action) const;  // pictogramme d'une entrée de la file
    void cancel(size_t position = 0);  // annule l'action à cette position de la file du personnage choisi
    // Messages pour le joueur (« La place est prise »...) : nom du personnage et clé de texte.
    struct Notice {
        std::string who;
        std::string key;
        std::string other;   // l'autre personne du message ({other}), si besoin
    };
    std::vector<Notice> takeNotices();
    // Résultats des discussions (pour les messages au joueur).
    struct SocialNotice {
        std::string who;
        std::string other;
        std::string interaction;
        bool success = false;
        bool tooEarly = false;
        float friendship = 0.0f;
        std::string fact;
    };
    std::vector<SocialNotice> takeSocialNotices() { return std::exchange(socialNotices_, {}); }
    // Actions allées jusqu'au bout depuis le dernier appel (identifiant du personnage, action) : l'écran en tire les
    // effets qui ne dépendent pas du mode vie (devoirs faits : sim/School).
    struct Completed {
        std::string uid;
        std::string action;
    };
    std::vector<Completed> takeCompleted() { return std::exchange(completed_, {}); }
    // Écrans à ouvrir (un personnage arrivé à l'armoire : « wardrobe ») : écran et membre (index dans save["sims"]).
    struct ScreenRequest {
        std::string screen;
        size_t member = 0;
    };
    std::vector<ScreenRequest> takeScreenRequests() { return std::exchange(screenRequests_, {}); }
    void select(size_t index);
    size_t selected() const { return selected_; }
    size_t count() const { return familyCount_; }  // la famille (les PNJ viennent après)
    // Tout le monde dort (ou est étendu par terre) : le temps peut filer (vitesse « nuit »).
    // Personne d'éveillé à la maison (endormis, évanouis ou au travail) : le temps peut filer.
    bool everyoneAsleep() const;
    bool everyoneAway() const;  // toute la famille est au travail
    // Panneau de débogage de l'autonomie (développement) : besoins et paliers, action, dernière décision (scores de
    // chaque action, ce qui bloque les autres).
    std::vector<std::string> debugLines(size_t index) const;
    std::string name(size_t index) const;
    std::string activity(size_t index) const;  // action en cours (« sleep »...), « walk » ou vide
    size_t member(size_t index) const;         // index dans save["sims"]
    std::string uid(size_t index) const;       // identifiant du personnage (comptes, relations)
    // Un geste d'argent (virement, invitation) rapproche un peu deux personnes.
    void befriend(const std::string& a, const std::string& b, float friendship);

    // Contrôle direct (vue à l'épaule) : direction voulue pour le personnage choisi, repère du terrain (x, z),
    // longueur 0 à 1 ; run : courir. Appelé à chaque image (0 : pas de commande). Bouger interrompt l'action en
    // cours ; la file d'actions attend qu'on lâche les touches.
    void steer(glm::vec2 move, bool run);
    int furnitureAhead() const;  // meuble juste devant le personnage choisi (-1 : aucun), pour la touche d'action
    // Effets du temps qu'il fait sur les besoins de tous (chaleur : on se salit et on se fatigue plus vite).
    void setAmbientNeeds(sim::NeedRates rates) { ambientNeeds_ = std::move(rates); }
    // Factures : puissance des appareils en marche (kW), eau consommée depuis le dernier appel (litres) ; coupures
    // (courant : télé, jeux... impossibles ; eau : douche, toilettes... impossibles).
    double kwInUse() const;
    double takeWaterUse() { return std::exchange(waterUsed_, 0.0); }
    void setCuts(bool power, bool water) { powerCut_ = power; waterCut_ = water; }
    // Émotions : temps qu'il fait (modificateurs conditionnels) ; modificateur donné par le jeu (salaire, coupure...)
    // à un personnage (par son prénom) ou à tous (who vide).
    void setWeather(std::string sky) { weatherNow_ = std::move(sky); }
    void addMoodlet(const std::string& id, const std::string& who = {});
    // État vivant de la famille sur ce terrain (contrôle --controle-sauvegarde) : position, action, posture, objet porté,
    // parti / ailleurs, trajet en cours... ce que le joueur voit et doit retrouver après avoir rechargé.
    nlohmann::json runtimeState() const;
    // Relations vivantes (sim/Relations) : un souvenir naît entre a et b (enregistré, humeur des deux s'ils sont là,
    // message au joueur) ; réglages lus dans data/tuning/relations.xml.
    void remember(const std::string& a, const std::string& b, const std::string& kind);
    const sim::RelationsTuning& relationsTuning() const { return relationsTuning_; }
    // Tous les besoins de ce personnage remis à 100 (téléconsultation de l'appli Santé) ; false s'il n'est pas ici.
    bool refillNeeds(const std::string& uid);
    // Éclairage du terrain : lampes allumées et plafonniers des pièces (le soir, darkness 0 le jour à 1 la nuit).
    // Rien pendant une coupure de courant : la maison est dans le noir.
    struct Light {
        glm::vec3 position{0.0f};
        float radius = 4.0f;
        glm::vec3 color{1.0f};
    };
    // maxLevel : étage affiché ; seules ses lumières éclairent (pas à travers les planchers, ni d'un étage caché).
    std::vector<Light> lights(float darkness, int maxLevel = 1000) const;
    bool lampOn(int furniture) const { return std::ranges::find(lampsOn_, furniture) != lampsOn_.end(); }
    const std::vector<int>& lampsOn() const { return lampsOn_; }
    // Meubles dont quelqu'un se sert en ce moment (arrivé, action en cours) : rang dans le plan ; la vue ouvre leurs
    // pièces mobiles (portes du réfrigérateur).
    std::vector<int> furnitureInUse() const;
    bool powerCut() const { return powerCut_; }  // coupure de courant : aucune lampe ne brille
    // Frigo du foyer sur ce terrain : parts des plats cuisinés (une recette = 8 parts), enregistrées avec le terrain.
    struct Stored {
        std::string dish;
        int portions = 0;
    };
    const std::vector<Stored>& stock() const { return stock_; }
    // Plat livré (appli Livraison) ou préparé par le cuisinier : des portions de plus au frigo.
    void addPortions(const std::string& dish, int portions) { storePortions(dish, portions); }
    struct MoodView {
        std::string emotion;                // émotion dominante (« fine » : bien)
        std::string color;                  // sa couleur (« #F2B84B »)
        std::vector<std::string> moodlets;  // modificateurs actifs, les plus forts d'abord
    };
    MoodView mood(size_t index) const;

    // Meuble sous un point du terrain (-1 : aucun) et ses actions.
    int furnitureAt(glm::vec2 local, int level = 0) const;
    std::vector<std::string> actionsFor(int furniture) const;

    struct Actor {
        cas::CharacterAssembly* body;
        glm::mat4 transform;
        int level = 0;  // niveau où il se trouve (caché si l'on regarde un étage plus bas)
        int person = -1;  // index de la personne (contour au survol)
    };
    int levelOf(size_t index) const;  // niveau du personnage
    std::vector<Actor> actors() const;  // la famille présente, puis les habitants du lieu (PNJ)
    // Habitant de la ville (PNJ) : rôle (owner, server...) ; vide pour la famille.
    // Relations (aussi modifiées par les messages du téléphone ; enregistrées avec le mode vie).
    sim::SocialGraph& social() { return social_; }
    const sim::SocialGraph& social() const { return social_; }
    std::string roleOf(size_t index) const;
    bool isTownie(size_t index) const;
    // Personnes de passage (le livreur) : un habitant temporaire, piloté par l'écran, qui ne fait pas partie de la
    // famille. Repère local du terrain (m) ; elles ne sont pas enregistrées dans la sauvegarde.
    bool addVisitor(const std::string& uid, const nlohmann::json& look, glm::vec2 local, float heading);
    nlohmann::json randomLook(const std::string& sex, const std::string& age, unsigned seed) const;   // apparence tirée au hasard
    // Personne montée hors du terrain, debout au repos (photo d'un habitant qu'on n'a pas croisé) : rien n'est ajouté
    // au terrain ; nullptr sans catalogue.
    std::unique_ptr<cas::CharacterAssembly> portraitBody(const std::string& uid, const nlohmann::json& look);
    // Une fois le terrain chargé : les habitants de passage (passants, chauffeurs, habitants qui arrivent) ne sont
    // fabriqués que quand leurs fichiers sont prêts (préparés en arrière-plan, cas::CharacterAssembly::prepare) ;
    // d'ici là leur ajout échoue et l'écran réessaie (pas de gel du jeu). Pendant le chargement : tout de suite.
    void setDeferTownies(bool on) { deferTownies_ = on; }
    // Fichiers de cette apparence prêts (préparation lancée sinon) : photo d'un habitant.
    bool lookReady(const nlohmann::json& look) const;
    void removeVisitor(const std::string& uid);
    // --- Vie de la ville (sim/WorldLife) sur ce terrain
    // Habitant de la ville présent ici (il fait ses courses, mange, se promène) : il entre par l'entrée du terrain
    // (entering) ou y est déjà, se promène dans le lieu, puis repart quand sa sortie est finie (residentLeave).
    bool addResident(const std::string& uid, const nlohmann::json& look, bool entering, const std::vector<std::string>& uses = {});
    void residentLeave(const std::string& uid);
    std::vector<std::string> residents() const;
    // Passant anonyme dans les rues autour du terrain : l'écran le mène de trottoir en trottoir (walkVisitorPath).
    bool addPasserby(const std::string& uid, const nlohmann::json& look, glm::vec2 local);
    // Chauffeur d'une voiture qui passe (taxi, circulation) : il n'existe qu'assis dans sa voiture (seatInCar).
    bool addDriver(const std::string& uid, const nlohmann::json& look);
    // Assis dans une voiture : seat = place dans le monde (origine sur l'assise, -Z : vers l'avant de la voiture),
    // posée à chaque image tant que la voiture roule ; nullopt : il n'y est plus (descendu, voiture partie).
    void seatInCar(const std::string& uid, const std::optional<glm::mat4>& seat);
    // Membre de la famille qui arrive d'un autre lieu (sorti seul, sim/WorldLife) : du trottoir à l'entrée, avec les
    // besoins qu'il a maintenant (needs).
    bool arriveFromElsewhere(const std::string& uid, glm::vec2 curb, const nlohmann::json& needs);
    // Goûts et caractère d'un membre de la famille (activité -> bonus) : ses choix hors de l'écran.
    std::map<std::string, float> tastesOf(const std::string& uid) const;
    // Réputation (sim/WorldLife) : effet d'une rencontre réussie / ratée avec un habitant, d'un accident en public, d'une
    // mauvaise odeur ; part de la réputation qui donne l'amitié d'une première rencontre.
    struct ReputationTuning {
        float chatGood = 1.0f, chatBad = -2.0f, accident = -6.0f, filthy = -1.0f, firstMeet = 0.25f;
    };
    void setReputationTuning(const ReputationTuning& tuning) { reputation_ = tuning; }
    // Assis (sur son scooter) à cet endroit, à cette hauteur d'assise, tourné vers heading.
    void rideVisitor(const std::string& uid, glm::vec2 local, float heading, float seatY);
    // Marche jusqu'à ce point (chemin sur le terrain, portails compris) ; false : pas de chemin.
    bool walkVisitor(const std::string& uid, glm::vec2 local);
    void walkVisitorStraight(const std::string& uid, glm::vec2 local);   // en ligne droite, sur le trottoir
    void walkVisitorPath(const std::string& uid, const std::vector<glm::vec2>& points);   // par ces points (autour du terrain)
    bool visitorWalking(const std::string& uid) const;
    // On lui parle, ou quelqu'un vient lui parler : un passant ne repart pas (l'écran ne lui donne pas de trajet).
    bool visitorBusy(const std::string& uid) const;
    glm::vec2 visitorPos(const std::string& uid) const;
    void visitorCarry(const std::string& uid, const std::string& item);   // « delivery_bag » : le sac de livraison
    void visitorGesture(const std::string& uid, const std::string& anim, float seconds);   // se baisser pour poser...
    // Corps affiché d'une personne et position de sa tête (repère du modèle, échelle comprise) : portraits des habitants.
    cas::CharacterAssembly* bodyOf(size_t index) const;
    std::optional<glm::vec3> headOf(size_t index) const;
    // Prénom et nom (« Karim Afolabi ») : la famille porte le nom de la famille (ou le sien).
    std::string fullName(size_t index) const;
    size_t people() const { return sims_.size(); }  // famille + habitants présents
    // Accessoires animés des actions : écran de télé allumé, assiette garnie, poêle et vapeur en cuisine.
    struct Prop {
        const ColorMesh* mesh;
        glm::mat4 transform;
        glm::vec4 tint;  // alpha < 1 : dessiné en transparence
        const SkinnedModel* model = nullptr;  // modèle 3D (plat, verre : assets/food) au lieu d'un volume simple
    };
    std::vector<Prop> props() const;
    // ---- Service à table (services.xml, live/Service.cpp) : clients assis qui attendent, personnel qui prend la
    // commande, porte l'assiette, débarrasse. Les tickets sont l'état réel du service (sauvegardé avec le terrain).
    struct ServiceTicket {
        int id = 0;
        std::string customer;     // uid du client
        std::string staff;        // uid du serveur qui s'en occupe (vide : personne pour l'instant)
        std::string servedBy;     // uid du serveur qui lui a apporté son assiette
        std::string dish;
        // waiting (assis, attend le serveur) -> cooking (commande prise) -> ready (assiette sur le comptoir) -> carried
        // (en route vers la table) -> eating -> dirty (assiette sale sur la table) -> clearing (rapportée au comptoir).
        std::string state = "waiting";
        int table = -1;
        long long created = 0, readyAt = 0;
        glm::vec3 plate{0.0f};    // assiette sale : où elle est restée sur la table (monde)
        glm::vec2 seat{0.0f};     // la place du client (repère du terrain) : le serveur débarrasse de là
        float plateYaw = 0.0f;
    };
    struct ServiceEvent {
        std::string kind;         // paid (repas fini et payé), left (parti sans être servi)
        std::string customer, staff, dish;
        long long price = 0, tip = 0;
        int waited = 0;           // minutes entre son arrivée à table et son assiette
    };
    const std::vector<ServiceTicket>& serviceTickets() const { return tickets_; }
    std::vector<ServiceEvent> takeServiceEvents() { return std::exchange(serviceEvents_, {}); }
    bool serviceOpen() const;          // un comptoir de service et du personnel présent
    int servicePatience() const { return serviceTuning_.patience; }
    // Le joueur fait passer ce ticket en premier pour ce serveur (il y va dès qu'il est libre).
    void servicePriority(const std::string& staff, int ticket);
    // Mosaïque de pudeur : pour chaque personnage sous la douche, au bain ou aux toilettes, des points du corps
    // (monde) que la mosaïque doit couvrir.
    std::vector<std::vector<glm::vec3>> censorZones() const;
    // Repère au sol sous le personnage choisi (monde).
    glm::vec3 selectedFeet() const;
    // Hauteur des yeux du personnage choisi, debout, assis ou couché (monde) : ce que suit la caméra à l'épaule.
    glm::vec3 selectedFocus() const;
    // Où est cette personne (famille, habitant, passant ; pieds, monde) ; vide : elle n'est pas (ou plus) dessinée ici.
    std::optional<glm::vec3> focusOf(const std::string& uid) const;
    // Besoins d'un personnage pour le panneau : valeur (0 à 100) et évolution actuelle (points par heure de jeu).
    struct NeedView {
        std::string id;
        float value = 0.0f;
        float trend = 0.0f;
    };
    std::vector<NeedView> needs(size_t index) const;

    void store();

private:
    struct Sim;
    glm::vec3 world(glm::vec2 local, float y = 0.0f) const;
    glm::mat4 transformOf(const Sim& sim) const;
    void begin(Sim& sim, long long minute);
    // Commande de la file : une action sur un meuble, ou aller à un endroit (action vide).
    struct Order {
        std::string action;
        int furniture = -1;
        glm::vec2 walk{0.0f};
        bool autonomous = false;  // choisie seule par le personnage : un ordre du joueur l'interrompt
        std::string choice;       // plat, en-cas, boisson (food.xml)
        int level = 0;            // niveau du point visé (« aller ici »)
    };
    FoodCatalog food_;
    // Modèles des plats et boissons (assets/food), chargés à la première utilisation ; nullptr : pas de modèle.
    mutable std::map<std::string, std::unique_ptr<SkinnedModel>> foodModels_;
    const SkinnedModel* foodModel(const std::string& id) const;
    // Accessoires tenus en main (assets/props/<id>.glb, tools/blender/build_props.py), chargés à la première utilisation.
    std::filesystem::path root_;
    std::filesystem::path townLibrary_, townMocap_;
    bool deferTownies_ = false;
    int townBuiltThisFrame_ = 0;   // habitants fabriqués depuis la dernière image : un seul par image (pas d'à-coup cumulé)
    std::vector<glm::vec2> streetWalk_;   // du portail au trottoir (voir setStreetWalk)
    const world::CityWalk* cityWalk_ = nullptr;  // la ville à pied (voir setCityWalk)
    // Point de la rue juste devant le passage de cette case du bord du terrain (portail, ou bord sans clôture).
    glm::vec2 doorstepOf(const build::Cell& exit) const;
    // Chemin qui sort du terrain, traverse la ville ou y rentre (au moins une extrémité dehors) ; false : impossible.
    bool walkAcross(Sim& sim, glm::vec2 goal, int level);   // animations des habitants (pour les personnes de passage)
    mutable std::map<std::string, std::unique_ptr<SkinnedModel>> propModels_;
    const SkinnedModel* propModel(const std::string& id) const;
    // Effets de l'action en cours sur les besoins (ceux du plat choisi s'il y en a un) et durée d'une commande.
    sim::NeedRates activityRates(const Sim& sim) const;
    int minutesOf(const std::string& action, const std::string& choice) const;
    int plannedMinutes(const Sim& sim, const Interaction& in, const std::string& choice) const;  // durée prévue pour lui
    std::string bestChoice(const Sim& sim, const std::string& action) const;  // autonomie : le choix le plus utile
    void chooseAutonomously(Sim& sim);  // autonomie : l'action la plus utile pour ses besoins, ajoutée à sa file
    // Autonomie : discuter avec quelqu'un de libre ; needy (social bas) : aussi quelqu'un d'assis (télé, table), plus loin.
    bool chatWithSomeone(Sim& sim, bool needy = false);
    // Social bas sans personne à qui parler ici : il appelle un proche (false : personne à appeler).
    bool callSomeone(Sim& sim);
    // Quelqu'un pour discuter au canapé avec lui : libre, ou déjà assis à ce meuble (nullptr : personne).
    const Sim* companionFor(const Sim& sim, int furniture) const;
    const Sim* byUidConst(const std::string& uid) const;
    long long fadeDay_ = -1;  // dernier jour où l'usure des liens a été appliquée
    void morningRoutine(Sim& sim);      // au lever le matin : toilettes, dents, douche, petit-déjeuner
    std::string needsLine(const Sim& sim) const;  // « faim 54 énergie 71 ... » (journal)
    std::string clockText() const;                 // « J3 14:05 » (journal)
    sim::SocialGraph social_;           // relations entre les personnes (enregistrées : save["social"])
    sim::SocialPerson personOf(const Sim& sim) const;
    std::string familyLink(const Sim& a, const Sim& b) const;  // lien familial de a envers b
    void resolveSocial(Sim& sim);       // fin d'une discussion lancée par sim : réussite, relation, faits appris
    void yieldToPlayer(Sim& sim);
    bool unavailable(const Sim& sim);  // au travail ou en partance : l'ordre est refusé (avec un message)
    Sim* byUid(const std::string& uid);
    // Au travail sur place, libre : il retourne à son poste (chemin jusqu'à la case libre la plus proche, puis le poste).
    void goToPost(Sim& sim);
    build::Cell doorCell() const;       // ordre du joueur : il abandonne ce qu'il avait choisi seul
    bool helps(const Sim& sim, const std::string& need) const;
    bool fills(const sim::NeedRates& rates, const std::string& need) const;  // comble vraiment (gain net suffisant)  // ce qu'il fait (ou va faire) comble-t-il ce besoin ?
    // Place nette pour une urgence : l'ordre du joueur en cours est remis en tête de file, ce qu'il faisait seul abandonné.
    void makeRoom(Sim& sim);
    // Besoin vital à zéro : malaise, endormi par terre, accident (needs.xml AtZero).
    void zeroNeeds(Sim& sim, long long minute);
    // Faim critique : il va seul prendre une part au frigo (sinon un en-cas) ; false : rien à manger ici.
    bool feedSelf(Sim& sim);
    // Fatigué (énergie critique, ou la nuit) : il va seul au lit le plus proche (le jour, à défaut, somnoler sur un siège).
    bool restSelf(Sim& sim, bool night);
    // Vessie critique : il va seul aux toilettes les plus proches ; false : aucune ici.
    bool relieveSelf(Sim& sim);
    // Hygiène critique : il va se laver seul (douche, bain, sinon lavabo) ; false : rien ici.
    bool washSelf(Sim& sim);
    bool homeworkSelf(Sim& sim);  // élève rentré de l'école avec des devoirs : il s'y met seul (fin d'après-midi)
    std::vector<Completed> completed_;
    // Effets de l'action en cours sans les goûts ni la lassitude (activityRates les ajoute au divertissement).
    sim::NeedRates baseRates(const Sim& sim) const;
    // Le meuble le plus proche qui lui propose cette action et où il peut la faire tout de suite (-1 : aucun).
    int nearestFor(const Sim& sim, const std::string& action) const;
    // Les bébés : un adulte ou un ado libre leur donne le biberon quand ils ont faim, les couche le soir ou fatigués ;
    // personne de libre et épuisé : le bébé va seul dans son lit.
    void careForBabies();
    bool respondTo(Sim& sim, const std::string& need);  // urgence : interrompt et va s'en occuper (false : pas de solution)
    // Décision : ce qui comble ce besoin et peut commencer tout de suite (place libre, chemin, eau, courant...),
    // du plus utile au moins utile. urgent : sans délai entre deux fois, la distance compte moins.
    struct Option {
        int furniture = -1;
        std::string action;
        std::string choice;
        float score = 0.0f;
    };
    std::vector<Option> optionsFor(const Sim& sim, const std::string& need, bool urgent) const;
    bool feasible(const Sim& sim, int furniture, const Interaction& in) const;
    std::string blockedReason(const Sim& sim, int furniture, const Interaction& in) const;  // vide : possible
    std::vector<sim::Offer> offersFor(const Sim& sim, const std::string& need, bool urgent) const;
    void traceDecision(Sim& sim, const std::string& need, bool urgent, const std::string& picked) const;
    sim::PersonalityProfile profileOf(const cas::Appearance& look) const;
    std::unique_ptr<sim::Personality> personality_;  // goûts et traits (noms, actions liées, affinités)
    sim::NeedsTuning needsTuning_;
    long long lastMinute_ = -1;
    std::mt19937 random_{std::random_device{}()};
    // Démarre une commande (trajet puis action) ; renvoie la clé du message d'échec, vide si elle démarre.
    std::string launch(Sim& sim, const Order& order);
    void startNext(Sim& sim);  // personnage libre : première commande réalisable de sa file
    bool busy(const Sim& sim) const;
    // Personnes debout (arrêtées ou en marche) : cases qu'elles occupent, sauf sim ; movingToo : aussi celles qui
    // marchent (sinon seulement celles arrêtées).
    std::vector<build::Cell> occupiedCells(const Sim& sim, bool movingToo) const;
    // Personne debout juste devant sim sur son trajet (nullptr : la voie est libre).
    const Sim* blocker(const Sim& sim, glm::vec2 heading) const;
    // Quelqu'un qui ne fait rien, planté dans le passage d'un marcheur : il fait un pas de côté (hors de son chemin).
    void stepAside(Sim& idle, const Sim& walker);
    void reroute(Sim& sim, bool aroundMoving);  // nouveau chemin vers la même destination, en évitant les gens
    int freeBedSlot(const Sim& sim, int furniture) const;  // place libre du lit (-1 : pris)
    // Âges : ce personnage peut-il faire cette action sur ce meuble (lit de bébé : les bébés y dorment, les autres
    // les y couchent) ? Personne dont il s'occupe (le bébé à coucher), nullptr : personne.
    bool allowed(const Sim& sim, const build::FurnitureType* type, const Interaction& in) const;
    Sim* caredFor(const Sim& carer, int furniture, const Interaction& in) const;
    std::vector<std::string> actionsFor(const Sim& sim, int furniture) const;
    void finish(Sim& sim);
    void spawn(std::optional<glm::ivec2> arrival);
    int seatFor(int target, const std::string& mode, const build::Cell& from) const;
    bool serves(int seat, int target, const std::string& mode) const;  // ce siège sert-il ce meuble (table, télé) ?
    int targetFor(int seat, const std::string& action) const;          // depuis un siège : la table, la télé (-1 : aucune)
    float swingAngle(const Sim& sim) const;  // balançoire : angle de l'enfant et de son siège
    glm::mat4 furnitureFrame(int index) const;  // centre de l'emprise et orientation du meuble (monde)
    // Coucher en plusieurs étapes : tenue de nuit, assis au bord, drap soulevé, allongé ; puis l'inverse au réveil.
    void advanceStage(Sim& sim, float dt, long long minute, std::string& anim);
    void advanceSwim(Sim& sim, float dt, long long minute, std::string& anim);  // plonger, nager, ressortir
    glm::mat4 standTransform(const Sim& sim, float spin = 0.0f) const;
    // Assis au bord du lit / couché dessus, calés sur les mesures de l'animation clip (capture de mouvement) :
    // chaque animation place son propre corps au même endroit, les enchaînements ne sautent pas.
    // atEnd : pose de la dernière image du geste (sinon la première).
    glm::mat4 edgeTransform(const Sim& sim, const std::string& clip = "Sit", bool atEnd = false) const;
    glm::mat4 lieTransform(const Sim& sim, const std::string& clip = "Sleep", bool atEnd = false) const;
    float clipTime(const Sim& sim, const std::string& clip, bool atEnd) const;
    bool transitionCaptured(const Sim& sim, const std::string& clip) const;  // geste capturé avec ses deux mesures
    float stageDuration(const Sim& sim, const std::string& clip, float fallback) const;
    void loadOutfits(const std::filesystem::path& file);
    void buildPropMeshes();
    glm::ivec2 cellOf(glm::vec2 local) const;
    build::Cell onLot(glm::vec2 local, int level) const;  // case du terrain d'où partir (même depuis le trottoir)
    build::Cell cellAt(glm::vec2 local, int level) const { const glm::ivec2 c = cellOf(local); return {c.x, c.y, level}; }
    // Niveaux : hauteur du sol d'un niveau, et du sol sous un point (marches d'escalier comprises), en m.
    float levelY(int level) const;
    float groundY(glm::vec2 local, int level) const;
    // Sol sous un pied : giron de la marche (marche par marche) dans un escalier, sinon le sol du niveau.
    float treadY(glm::vec2 local, int level) const;
    // Niveau d'arrivée d'un pas de la case « from » vers la case voisine (x, z) : on change de niveau en haut d'un
    // escalier (dernière marche <-> case de sortie à l'étage).
    int stepLevel(const build::Cell& from, glm::ivec2 to) const;
    void follow(Sim& sim, const std::vector<build::Cell>& route);  // chemin de cases -> points de passage
    // Corps qui marche (cercle, épaules comprises) : une seule taille pour la navigation, les collisions et l'audit.
    static constexpr float kBodyRadius = 0.24f;
    // Point de passage d'une case : son centre, ou le point le plus proche où le corps tient (décor serré) ; une case où
    // il ne tient nulle part est fermée par rebuildNav.
    glm::vec2 anchorOf(const build::Cell& c) const;
    // Le corps va-t-il de a à b en glissant le long des formes, comme en marchant (collision_.resolve) ?
    bool bodyWalks(glm::vec2 a, glm::vec2 b, int level, const std::vector<build::CollisionBox>* extra = nullptr) const;
    std::vector<glm::vec2> anchors_;  // par case (index de NavGrid) ; NaN : le centre

    SceneRenderer& scene_;
    nlohmann::json& save_;
    std::string lotId_;
    const build::BuildCatalog& catalog_;
    const Interactions& interactions_;
    build::Blueprint blueprint_;
    std::unique_ptr<build::NavGrid> nav_;
    // Collisions réelles (murs, meubles) : le corps ne traverse rien ; trajets lissés en ligne droite quand c'est libre.
    build::CollisionWorld collision_;
    std::vector<std::pair<build::Edge, float>> doorOpen_;  // ouverture des battants (0 fermé, 1 ouvert), par la vue
    std::vector<build::CollisionBox> leaves_;               // battants à leur angle du moment (formes de collision)
    std::vector<build::Occupancy> decorGrids_;              // décor modélisé, d'après sa géométrie
    std::vector<build::CollisionBox> decorBoxes_;           // décor des lieux (rectangles exportés par Blender)
    // Porte du plan franchie en allant de a à b (cases voisines), s'il y en a une.
    std::optional<build::Edge> doorBetween(glm::vec2 a, glm::vec2 b, int level) const;
    float doorOpenness(const build::Edge& e) const;
    std::vector<build::Zone> closedAreas_;  // logements des voisins
    void rebuildNav();
    std::unique_ptr<cas::Catalog> cas_;
    glm::vec2 origin_;
    std::vector<std::unique_ptr<Sim>> sims_;
    // Habitants de la ville (PNJ) présents dans ce lieu : des personnages comme la famille (on les voit, on leur parle,
    // ils marchent), à la fin de sims_ (après la famille), sans besoins ni sauvegarde de position ; leur fiche (nom,
    // âge, poste) est dans save["townies"] (live/Townies.cpp, data/tuning/townies.xml).
    size_t familyCount_ = 0;
    void loadTownies(const std::filesystem::path& root, const std::filesystem::path& library, const std::filesystem::path& mocap);
    void townieStep(Sim& sim);  // PNJ libre : son comportement (promenade, poste)
    ReputationTuning reputation_;
    // Personne de la ville qui n'est pas de la famille (livreur, habitant, passant) : corps, animations, besoins neutres.
    std::unique_ptr<Sim> townPerson(const std::string& uid, const nlohmann::json& look, const std::string& role);
    size_t selected_ = 0;
    long long minute_ = 0;
    float time_ = 0.0f;  // secondes de jeu écoulées (animation des accessoires)
    std::unique_ptr<ColorMesh> tvImage_;
    std::unique_ptr<ColorMesh> plate_;
    std::unique_ptr<ColorMesh> pan_;
    std::unique_ptr<ColorMesh> steam_;
    std::unique_ptr<ColorMesh> ripple_;  // ride à la surface de l'eau (piscine)
    std::unique_ptr<ColorMesh> drop_;  // trait d'eau (douche, robinet)
    struct SleepLook {
        std::string sex, outfit, top, bottom, shoes;
    };
    std::vector<SleepLook> sleepLooks_;
    std::vector<SleepLook> swimLooks_;
    // seed : 0 = la première tenue qui va ; sinon une des tenues qui vont, toujours la même pour ce seed (maillots).
    const SleepLook* fittingLook(const std::vector<SleepLook>& looks, const cas::Appearance& look, size_t seed = 0) const;
    // Maillot de bain prêt et tenue du lieu (sport au gym) : famille comme habitants de passage.
    void dressForPlace(Sim& sim, const cas::Appearance& look);
    // Habitant venu pour une activité (world_life.xml use) : une action du lieu, au meuble qui la propose ; false : aucune.
    bool residentUse(Sim& sim);
    std::vector<SleepLook> schoolLooks_;  // uniformes (occasion school : élèves, pour aller en classe)  // maillots de bain (occasion swim ; top="-" : torse nu)
    // Tenues de lieu (occasion avec lots="...") : portées pendant toute la visite de ces lieux (tenue de sport au gym).
    std::map<std::string, std::vector<SleepLook>> placeLooks_;  // identifiant du lieu -> tenues
    // Animations assises : dessous des fesses au-dessus de l'origine du personnage et recul du dos derrière elle
    // (m, corps de référence), mesurés par tools/blender/import_mixamo.py (assets/anims/mocap.json).
    struct SeatFit {
        float below = 0.0f;  // bassin -> dessous des fesses
        float back = 0.0f;   // bassin -> dos (vers l'arrière)
    };
    std::map<std::string, SeatFit> seatFits_;
    std::map<std::string, float> clipSpeeds_;
    std::map<std::string, glm::vec2> clipOffsets_;
    // Places nommées du lieu (<lieu>.ambient.json spots) : x, z (cases du terrain), hauteur (assise, estrade), cap.
    std::map<std::string, glm::vec4> spots_;
    // Penalty : le ballon (au point de penalty au repos ; en vol après la frappe), et l'issue du tir en cours.
    struct Ball {
        glm::vec3 home{0.0f};
        glm::vec3 from{0.0f};
        glm::vec3 to{0.0f};
        glm::vec3 pos{0.0f};
        float t = -1.0f;        // < 0 : au repos ; sinon secondes de vol
        float flight = 0.6f;
        bool saved = false;
        float restAt = 0.0f;    // retour au point de penalty
    } ball_;
    bool hasBall_ = false;
    std::unique_ptr<ColorMesh> ballMesh_;
    std::unique_ptr<ColorMesh> swingSeat_;  // siège de balançoire et ses cordes (se balance avec l'enfant)
    void updatePenalty(Sim& sim, float dt, std::string& anim);
    // Places dans un élément fixe d'un lieu (cabines des douches de la piscine : <lieu>.fixtures.json « stands ») :
    // par meuble, position (repère du terrain, cases) et cap.
    std::map<int, std::vector<glm::vec3>> stands_;
    void loadStands(const std::filesystem::path& root);
    glm::vec3 standOf(const Sim& sim) const;  // sa place dans le meuble (x, z, cap)  // geste qui déplace (plongeon) : décalage final du bassin (gauche, devant ; m)
    // Animations couchées (déjà allongées) : dessous du corps, bout de la tête depuis l'origine, centre en largeur
    // (m, corps de référence) et sens de la tête (+1 : vers -Z, la tête de lit).
    struct LieFit {
        float below = 0.0f;  // bassin -> dessous du corps
        float crown = 0.0f;  // os de la tête -> sommet du crâne
        int toward = 1;
    };
    std::map<std::string, LieFit> lieFits_;
    bool lyingCaptured(const Sim& sim) const;
    void undress(Sim& sim, bool bottomOnly = false);  // douche, bain : vêtements retirés (finish les remet)  // son animation de sommeil est une capture déjà couchée  // boucles de déplacement : vitesse des pas (m/s, corps de référence)
    void loadSeatFits(const std::filesystem::path& file);
    int freePlace(const Sim& sim, int furniture) const;  // place assise libre la plus proche (-1 : toutes prises)
    std::vector<Notice> notices_;
    std::vector<SocialNotice> socialNotices_;
    std::vector<ScreenRequest> screenRequests_;
    sim::NeedRates ambientNeeds_;  // effets de la météo (s'ajoutent à ceux de l'action en cours)
    double waterUsed_ = 0.0;
    sim::EmotionsTuning emotionsTuning_;
    // Service à table : réglage, tickets, événements pour l'écran (paiements, clients partis).
    struct ServiceTuning {
        std::string counter;                 // élément fixe du comptoir (restaurant_counter)
        std::vector<std::string> staffRoles; // rôles du personnel de salle (townies.xml)
        int patience = 40, prep = 8;
        float tip = 0.2f;
    } serviceTuning_;
    std::vector<ServiceTicket> tickets_;
    std::vector<ServiceEvent> serviceEvents_;
    int nextTicket_ = 1;
    int counter_ = -1;
    void loadServices(const std::filesystem::path& root);
    bool isStaff(const Sim& sim) const;
    ServiceTicket* ticket(int id);
    std::pair<glm::vec2, float> counterSpot(const Sim& staff) const;
    bool serviceWork(Sim& sim);                         // personnel libre : la prochaine étape du service
    bool walkThenDo(Sim& sim, glm::vec2 spot, int level, float face, const std::string& action, const std::string& choice);
    void openTicket(Sim& customer);                     // client assis à table (« dine »)
    void serviceCompleted(Sim& sim);                    // une étape du service (ou le repas, l'attente) arrivée au bout
    void serviceInterrupted(Sim& sim);                  // arrêtée avant la fin (ordre du joueur, départ)
    void serviceTick();                                 // assiettes prêtes, clients partis
    void serviceProps(std::vector<Prop>& out) const;    // assiettes sur le comptoir, assiettes sales sur les tables
    bool tableDirty(int table) const;
    sim::RelationsTuning relationsTuning_;   // souvenirs, brouilles, paliers (sim/Relations ; état dans save_["relations"])
    // Paliers franchis (meilleurs amis, ennemis, amoureux) : un souvenir. Vide : tous les liens de la famille.
    void noticeRelationLevels(const std::vector<std::pair<std::string, std::string>>& pairs = {});
    std::string weatherNow_ = "sunny";
    // Conséquences d'un besoin à zéro : s'effondrer (énergie), malaise (faim), accident (vessie) ; flaques laissées.
    void reward(Sim& sim);  // action menée à son terme : son modificateur d'humeur
    struct Puddle {
        glm::vec2 pos;
        int level = 0;
        long long until = 0;
    };
    // Taches au sol (décalques) : laissées par la vie de la maison (repas renversé, éclaboussures de cuisine, accident),
    // sauvegardées avec le terrain (save["stains"][terrain]) ; l'action « Nettoyer » les efface (les maniaques s'y
    // mettent seuls). kind : food, grease, water.
    struct Stain {
        std::string kind;
        glm::vec2 pos{0.0f};
        int level = 0;
        float size = 0.3f;   // rayon (m)
        float rot = 0.0f;
        long long born = 0;
    };
    std::vector<Stain> stains_;
    std::vector<HomeRequest> homeRequests_;   // demandes de rentrer à la maison (LotScreen les traite)
    std::map<std::string, long long> warnUntil_;  // « uid:besoin » -> avertissement « rien ici » pas avant
    std::map<std::string, long long> nextTidy_;   // uid -> prochaine minute où il peut décider seul de nettoyer
    void addStain(const std::string& kind, glm::vec2 pos, int level, float size);
    void setupLooks(Sim& sim, const cas::Appearance& look);   // tenues de jour, de nuit, d'école, du lieu
    int cleanStains(const Sim& sim);               // efface les taches autour de lui ; renvoie leur nombre
    std::vector<Puddle> puddles_;
    std::unique_ptr<ColorMesh> puddle_;
    glm::mat4 floorLieTransform(const Sim& sim) const;  // couché par terre, là où il est (évanoui, épuisé)
    bool powerCut_ = false;
    std::vector<int> lampsOn_;  // meubles allumés (rang dans le plan), enregistrés avec le terrain
    // Plats cuisinés rangés au frigo (parts restantes) ; manger = prendre une part, l'emporter à table.
    std::vector<Stored> stock_;
    Stored* stored(const std::string& dish);
    void storePortions(const std::string& dish, int portions);
    // Colis de livraison (save["parcels"] : {dish, portions, kind, x, z, picked, carrier}) : pris, rangé, ou reposé.
    void stowParcel(Sim& sim);
    void dropParcel(Sim& sim);
    bool parcelsStored_ = false;
public:
    bool takeParcelsStored() { return std::exchange(parcelsStored_, false); }
private:
    bool takePortion(const std::string& dish);
    int fridgeFor(const Sim& sim) const;  // le frigo le plus proche (meuble qui propose une action « stored »), -1 : aucun
    // Préhension : objets tenus (data/tuning/props.xml, live/HeldProps.hpp). L'objet tenu est choisi et placé avant
    // l'animation du corps (d'après la pose de l'image précédente), ses formes de contact sont données aux mains : les
    // doigts s'arrêtent à sa surface ; dessiné ensuite exactement là (props).
    std::map<std::string, GripTuning> grips_;
    mutable std::map<const void*, PropRig> rigs_;  // gréement de chaque modèle d'objet (lu une fois)
    const PropRig& rigOf(const SkinnedModel& model) const;
    // Objet tenu par ce personnage à cet instant : identifiant de prise (props.xml), modèle, main ('l', 'r', 'b').
    struct HeldChoice {
        std::string grip;
        const SkinnedModel* model = nullptr;
        char hand = 'r';
    };
    std::optional<HeldChoice> heldChoice(const Sim& sim) const;
    void updateGrip(Sim& sim, float dt);  // objet placé, doigts refermés dessus (fondu de 0,25 s)
    // Repère du personnage en mètres (sans son échelle) : monde = bodyFrame * repère du modèle en mètres.
    glm::mat4 bodyFrame(const Sim& sim) const;
    // Repère de la paume (repère du personnage en mètres) dans la pose affichée ; nullopt : squelette sans doigts.
    std::optional<glm::mat4> palmMeters(const Sim& sim, char side) const;
    // Transformation (monde) de l'objet tenu dans la pose affichée, s'il y en a un.
    std::optional<glm::mat4> heldTransform(const Sim& sim) const;
    // Assiette posée sur la table devant celui qui mange (monde) et son orientation (radians), s'il mange à table.
    std::optional<std::pair<glm::vec3, float>> mealPlace(const Sim& sim) const;
    // Main droite guidée par l'action (repère du modèle) : la cuillère tourne dans la marmite, la fourchette va de
    // l'assiette à la bouche. Rien pour les autres actions.
    std::optional<glm::vec3> handTarget(const Sim& sim) const;
    bool waterCut_ = false;
    std::string blockedBy(const Interaction& in) const;  // clé du message si une coupure l'empêche (vide : possible)
    glm::vec2 steer_{0.0f};
    bool steerRun_ = false;
    bool canStand(const Sim& sim, glm::vec2 from, glm::vec2 to) const;
    bool canStandAt(glm::vec2 local, int level) const;  // case libre pour se tenir debout (terrain, pas un meuble)
    float gait(Sim& sim, const std::string& anim) const;  // allure (m/s) et cadence de l'animation de marche / course  // place libre pour le corps (murs, meubles, gens)
    bool drive(Sim& sim, float seconds, std::string& anim);              // contrôle direct ; false : pas de commande
};

} // namespace afl::game::live

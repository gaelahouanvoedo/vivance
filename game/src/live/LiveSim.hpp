#pragma once

#include <optional>// Définition interne d'un personnage du mode vie (famille ou habitant de la ville), partagée par LiveMode.cpp et
// Townies.cpp. Ne pas inclure ailleurs.
#include <array>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "LiveMode.hpp"
#include "cas/Appearance.hpp"
#include "cas/CharacterAssembly.hpp"
#include "sim/Emotions.hpp"
#include "sim/Needs.hpp"
#include "sim/Personality.hpp"

namespace afl::game::live {

struct LiveMode::Sim {
    size_t member = 0;
    // Habitant de la ville (PNJ) : pas de la famille ; son rôle et son comportement (townies.xml).
    bool townie = false;
    int stand = -1;                // dans un élément à plusieurs places (cabines de douche) : la sienne
    std::string lastName;          // nom de famille (habitant : sa fiche ; famille : celui de la famille)
    std::string role;
    std::string behavior;          // wander : se promène ; post : à son poste derrière un élément fixe
    glm::vec2 postA{0.0f};         // poste : bouts de la zone où il se tient
    glm::vec2 postB{0.0f};
    float face = 0.0f;             // poste : tourné vers les clients
    long long townWait = 0;
    std::vector<std::string> uses;  // habitant de passage : actions de l'activité qui l'amène (world_life.xml use)
    std::vector<std::string> spotAnims;  // à sa place (behavior spot) : gestes en alternance
    float seatY = 0.45f;
    // Penalty en cours (tireur) : temps écoulé, frappe partie, côté visé, issue annoncée ; gardien : plongeon forcé.
    float penTime = 0.0f;
    bool penShot = false;
    bool penTold = false;
    std::string forcedAnim;
    float forcedUntil = -1.0f;
    bool seated = true;            // assis à sa place (behavior seat)
    // Zone où il se promène (cases [x0, x1) × [z0, z1)) : townies.xml area = zone nommée du lieu ; sans : tout le lieu.
    std::optional<glm::ivec4> area;
    bool roams = false;            // assis, il se lève souvent faire un tour (townies.xml wander="true")
    int trips = 0;                 // étapes de sa promenade avant de retourner s'asseoir
    glm::vec2 seatPos{0.0f};       // sa place           // assis à une place du lieu (behavior seat) : hauteur de l'assise        // minute de jeu de son prochain déplacement
    // Personnel du lieu : son poste (townies.xml « lieu/poste ») et l'endroit où l'on travaille à ce poste (debout, tourné
    // vers les clients). Un personnage de la famille qui vient y travailler le reprend (takePost) : il s'efface le temps
    // du service.
    std::string staffSlot;
    glm::vec2 workPos{0.0f};
    float workFace = 0.0f;
    int workLevel = 0;
    // Famille, au travail sur place (sim/Shift) : son poste, le geste qu'il y fait, le membre du personnel remplacé ;
    // libre, il y retourne de lui-même (pas de loisirs pendant le service, seulement les besoins pressants).
    struct Post {
        glm::vec2 pos{0.0f};
        float face = 0.0f;
        int level = 0;
        std::string anim;
        std::string replaced;
        long long retry = 0;   // chemin introuvable : pas de nouvel essai avant cette minute
    };
    std::optional<Post> post;
    // Personnel de service : le ticket dont il s'occupe (live/Service.cpp) ; priority : celui que le joueur veut d'abord.
    int job = -1;
    int priority = -1;
    std::string uid;
    std::string name;
    std::unique_ptr<cas::CharacterAssembly> body;
    float height = 1.6f;    // m
    std::string age = "young_adult";  // baby, child, teen, young_adult, adult, elder
    glm::vec2 pos{0.0f};    // repère local du terrain (m)
    int level = 0;          // niveau où il se trouve (sur un escalier : celui du bas)
    float heading = 0.0f;   // rotation autour de Y (0 : regarde +Z)
    // Points de passage : position et niveau atteint en y arrivant (on change de niveau en haut d'un escalier).
    struct Waypoint {
        glm::vec2 at{0.0f};
        int level = 0;
    };
    std::vector<Waypoint> path;
    size_t next = 0;
    // action demandée (en route vers le meuble)
    int pendingFurniture = -1;
    int pendingTarget = -1;  // meuble visé quand on s'assoit ailleurs (la télé, la table)
    std::string pendingAction;
    // action en cours
    std::string action;
    std::string posture;
    std::string anim;
    int furniture = -1;
    int target = -1;  // meuble utilisé depuis un siège (télé regardée, table où l'on mange)
    int slot = 0;  // place sur un lit double, ou sur un canapé (index dans FurnitureType::places)
    int pendingSlot = -1;  // place réservée en chemin (siège, côté du lit) : personne d'autre ne la prend
    bool walking = false;  // trajet commandé « aller ici » en cours
    float waited = 0.0f;   // secondes passées à attendre qu'une personne libère le passage
    float stuck = 0.0f;    // secondes à pousser contre un obstacle sans avancer (au-delà : détour, puis il passe)
    float rerouted = 0.0f; // secondes depuis le dernier détour (évite de recalculer à chaque image)
    float released = 10.0f;  // secondes depuis la dernière commande au clavier (contrôle direct)
    float stride = 1.0f;     // cadence de l'animation de marche / course (voir gait)
    std::deque<Order> queue;  // actions en attente, après celle en cours
    bool autonomousNow = false;  // l'action en cours (ou le trajet vers elle) a été choisie seule
    std::string choice;          // plat, en-cas, boisson de l'action en cours (food.xml)
    std::string pendingChoice;   // celui de l'action vers laquelle il marche
    std::string dish;            // le plat qu'il mange (assiette posée devant lui à table)
    std::string carrying;        // assiette prise au frigo, en main jusqu'à la table (plat) ; vide : mains libres
    std::array<float, 4> grip{}; // doigts / pouce refermés : main gauche, puis main droite (fondu vers la cible)
    float reach = 0.0f;          // bras amenés sur l'objet tenu à deux mains (fondu)
    float handReach = 0.0f;      // main droite guidée par l'action : remuer, porter la fourchette (fondu)
    // Objet tenu à cet instant (LiveMode::updateGrip) : modèle, main ('l', 'r', 'b' : les deux), et sa
    // place : dans le repère de la paume (inPalm, il suit la main) ou dans le repère du personnage en mètres.
    const SkinnedModel* heldModel = nullptr;
    char heldHand = 'r';
    bool heldInPalm = false;
    glm::mat4 heldLocal{1.0f};
    std::array<glm::vec3, 2> reachAt{};   // poignets amenés sur l'objet (repère du modèle), main gauche, main droite
    std::array<bool, 2> reachSide{};      // mains concernées (gardées pendant le fondu de sortie)
    std::array<std::optional<glm::mat3>, 2> reachPalm;  // orientation voulue des paumes (points d'attache de l'objet)
    // Assis dans une voiture qui roule (chauffeur, passager d'un taxi) : sa transformation dans le monde, posée par
    // l'écran à chaque image (LiveMode::seatInCar) ; il est dessiné là, assis, même absent du terrain.
    std::optional<glm::mat4> carSeat;
    // Travail : il sort jusqu'à la rue (leaving), y attend son taxi (atCurb), puis n'est plus sur le terrain (away) :
    // ni dessiné, ni choisi pour discuter, ses besoins évoluent avec les effets du travail (workRates).
    bool leaving = false;
    bool atCurb = false;
    // Ailleurs : resté sur un autre terrain (la maison pendant que les autres sortent, ou l'inverse) : pas ici.
    bool elsewhere = false;
    glm::vec2 curb{0.0f};  // où l'attend son taxi
    bool away = false;
    std::string awayFor = "work";  // « work » ou « school » : texte « au travail » / « à l'école », humeur au retour
    bool inUniform = false;        // parti en uniforme (rhabillé avec sa tenue du jour au retour)
    sim::NeedRates workRates;
    glm::vec3 lastHand{0.0f};    // sa dernière cible (repère du modèle), gardée pendant le fondu de sortie
    sim::Needs needs;            // faim, énergie... (enregistrés avec le personnage)
    float idleMinutes = 0.0f;    // minutes de jeu sans rien faire (autonomie)
    long long nextRelief = 0;    // vessie critique : pas de nouvelle tentative d'aller aux toilettes avant cette minute
    std::map<std::string, long long> greeted;  // personne saluée -> jour de jeu (saluer deux fois le même jour ne compte plus)
    long long nextPlay = 0;      // bébé qui s'ennuie : pas de nouvel appel pour jouer avec lui avant cette minute
    std::map<std::string, int> streak;  // action -> fois d'affilée (chacune moins de weary_minutes après la précédente)
    long long nextHomework = 0;  // devoirs : pas de nouvelle tentative avant cette minute
    long long nextWash = 0;      // hygiène critique (ou bain du bébé) : pas de nouvelle tentative avant cette minute
    long long nextChange = 0;    // bébé : pas de nouvel appel pour changer sa couche avant cette minute
    long long nextRest = 0;      // fatigué (ou bébé à coucher) : pas de nouvelle tentative de coucher avant cette minute
    long long nextFeed = 0;     // faim critique (ou bébé affamé) : pas de nouvelle tentative de repas avant cette minute
    float retryWait = 0.0f;     // urgence restée sans solution : minutes de jeu avant de réessayer
    sim::Mood mood;              // modificateurs d'humeur (enregistrés avec le personnage)
    long long collapsedUntil = 0;  // par terre (épuisé, malaise) jusqu'à cette minute (0 : debout)
    std::string collapse;        // energy (s'est endormi par terre), hunger (malaise)
    long long startMinute = 0;
    float ageFx = 0.0f;          // secondes restantes du moment « il a grandi » (étincelles, danse de joie)
    long long endMinute = 0;
    glm::vec2 standPos{0.0f};  // où il se relève
    float animTime = 0.0f;
    float introTime = 0.0f;  // secondes de jeu depuis le début de l'action (geste d'ouverture)
    bool initiator = false;  // discussion : c'est lui qui l'a engagée
    std::map<std::string, long long> lastDone;  // action -> minute de jeu où elle a été menée à son terme
    long long wakeNotBefore = 0;  // couché la nuit : pas réveillé (reposé) avant le matin, sauf besoin vital
    bool morningDue = false;       // vient de se lever le matin : routine à faire
    sim::PersonalityProfile profile;  // bonus par activité (goûts, traits) pour l'autonomie
    std::string lastAutonomous;       // dernière action faite seul (pénalité de répétition)
    std::vector<std::string> decision;  // dernière décision de l'autonomie (panneau de débogage)
    // Sur un lit : « asleep » (allongé : dormir, sieste, se détendre) ; vide : action simple.
    std::string stage;
    float stageTime = 0.0f;
    bool forNight = false;   // dormir, sieste : tenue de nuit avant de s'allonger (se détendre : non)
    cas::Appearance dayLook;
    cas::Appearance nightLook;
    bool inNightwear = false;
    cas::Appearance schoolLook;  // uniforme de l'école (occasion school), s'il y en a un pour son âge
    cas::Appearance swimLook;   // maillot de bain (piscine), pieds nus
    bool inSwimwear = false;
    bool bare = false;  // vêtements retirés (douche, bain), sous la mosaïque
    bool snapPose = false;  // prochaine pose sans fondu (réveil : il est debout à côté du lit, d'un coup)
    // Nager (piscine) : position dans l'eau, couloir de nage (d'un bout à l'autre du bassin), sens ; éclaboussure.
    glm::vec2 swimPos{0.0f};
    glm::vec2 swimA{0.0f};
    glm::vec2 swimB{0.0f};
    bool swimToB = true;
    float splashAt = -100.0f;
    glm::vec2 splashPos{0.0f};
};

} // namespace afl::game::live

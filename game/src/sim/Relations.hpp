#pragma once

// Relations vivantes (data/tuning/relations.xml) : ce qui reste entre deux personnes au-delà des jauges d'amitié et de
// romance (sim/Social). Logique pure, testée (game/tests/relations_test.cpp). État : save["relations"] :
// - memories {« a|b » : [{kind, day, params}]} : souvenirs partagés (le plus récent en dernier) ; ils pèsent sur la
//   réussite des discussions (regard) ;
// - grudges {« qui>contre qui » : jour de fin} : il en veut à l'autre (discussions bien plus difficiles), jusqu'à des
//   excuses réussies ou la fin de la brouille ;
// - levels {« a|b » : palier} : dernier palier remarqué (devenir meilleurs amis, ennemis, tomber amoureux) ;
// - appointments [] : invitations à sortir (un habitant propose un lieu et une heure ; acceptée, c'est un rendez-vous :
//   tenu si l'invité y est à l'heure, manqué sinon).

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

class SocialGraph;
struct SocialTuning;

struct MemoryKind {
    std::string id;          // texte : memory.<id>
    float weight = 0.0f;     // bonus (ou malus) de réussite des discussions qu'il laisse
    std::string moodlet;     // humeur au moment où il naît (emotions.xml), pour les deux
    std::string icon;        // pictogramme (code Phosphor)
};

struct RelationsTuning {
    int maxMemories = 12;          // souvenirs gardés par paire (les plus anciens s'effacent)
    float regardCap = 15.0f;       // le poids des souvenirs est borné à ±regard_cap
    std::vector<MemoryKind> memories;
    // Brouille : après une dispute (discussion hostile qui « réussit »), l'autre en veut à celui qui l'a blessé, avec
    // cette chance, pendant grudge_days jours ; des excuses ratées la prolongent d'un jour.
    float grudgeChance = 0.6f;
    int grudgeDays = 2;
    // Invitations : un habitant ami (amitié ≥ invite_min) propose une sortie, avec invite_chance par heure entre
    // ask_from et ask_to ; rendez-vous le jour même entre meet_from et meet_to (heure pile), tenu si l'invité est sur le
    // lieu dans les window minutes qui suivent ; un rendez-vous à la fois par personne.
    float inviteMin = 30.0f;
    float inviteChance = 0.04f;
    int askFrom = 9, askTo = 16;
    int meetFrom = 18, meetTo = 21;
    int window = 120;
    std::vector<std::string> activities;   // sorties proposées (world_life.xml Activity)
    float keptFriendship = 8.0f;
    float missedFriendship = -10.0f;
    int lateHour = 22;                      // passé cette heure dehors : le conjoint s'inquiète
    // Prêts entre amis (<Debts>) : échéance en jours, jours de grâce, chance de rembourser (amitié positive / sinon).
    int debtDays = 7;
    int debtGrace = 3;
    float debtHonest = 0.9f;
    float debtHonestLow = 0.5f;
    const MemoryKind* memory(const std::string& id) const;
    static RelationsTuning load(const std::filesystem::path& file);
};

struct Memory {
    std::string kind;
    long long day = 0;
    std::map<std::string, std::string> params;   // {place}...
};

struct Appointment {
    std::string id;
    std::string owner;       // l'invité (membre de la famille)
    std::string contact;     // celui qui invite (habitant)
    std::string lot;         // où
    std::string activity;    // quoi (world_life.xml Activity)
    long long day = 0;
    int hour = 19;
    std::string status = "pending";   // pending (sans réponse), accepted, declined, kept, missed, expired
    long long start() const { return (day - 1) * 1440 + static_cast<long long>(hour) * 60; }
};

// Ce qui s'est passé (messages, humeurs, publications).
struct RelationEvent {
    std::string kind;        // memory, kept, missed, expired
    std::string a, b;        // les deux personnes (kept / missed : l'invité, puis celui qui invite)
    std::string memory;      // souvenir créé (kind memory)
    Appointment appointment; // kept, missed, expired
};

class Relations {
public:
    explicit Relations(nlohmann::json& save);

    // Souvenirs partagés.
    void remember(const RelationsTuning& tuning, const std::string& a, const std::string& b, const std::string& kind, long long day,
                  const std::map<std::string, std::string>& params = {});
    std::vector<Memory> memories(const std::string& a, const std::string& b) const;   // du plus ancien au plus récent
    bool has(const std::string& a, const std::string& b, const std::string& kind) const;
    // Bonus de réussite que les souvenirs de a et b donnent à leurs discussions (borné).
    float regard(const RelationsTuning& tuning, const std::string& a, const std::string& b) const;
    // Toutes les personnes avec qui uid a des souvenirs (pour SocialPerson::regard).
    std::map<std::string, float> regards(const RelationsTuning& tuning, const std::string& uid) const;

    // Brouilles (holder en veut à other).
    void holdGrudge(const std::string& holder, const std::string& other, long long untilDay);
    bool grudge(const std::string& holder, const std::string& other, long long day) const;
    long long grudgeUntil(const std::string& holder, const std::string& other) const;
    void forgive(const std::string& holder, const std::string& other);
    std::vector<std::string> grudgesOf(const std::string& holder, long long day) const;   // contre qui il est fâché

    // Paliers remarqués : renvoie les souvenirs nés d'un nouveau palier (meilleurs amis, ennemis, amoureux) pour les
    // paires données (les liens de ces personnes dans le graphe).
    std::vector<RelationEvent> noticeLevels(const RelationsTuning& tuning, const SocialTuning& social, const SocialGraph& graph,
                                            const std::vector<std::pair<std::string, std::string>>& pairs, long long day);

    // Invitations et rendez-vous.
    struct Candidate {
        std::string uid;
        float friendship = 0.0f;
    };
    struct Place {
        std::string activity, lot;
        int open = 0, close = 24;
    };
    // Une heure de jeu pour owner (de ask_from à ask_to) : peut-être une invitation d'un de ses amis (pas fâché contre
    // lui, sans autre rendez-vous ce jour-là) vers un lieu ouvert à l'heure proposée.
    std::optional<Appointment> maybeInvite(const RelationsTuning& tuning, const std::string& owner, const std::vector<Candidate>& friends,
                                           const std::vector<Place>& places, long long minute, std::mt19937& rng);
    std::optional<Appointment> find(const std::string& id) const;
    std::optional<Appointment> pendingFrom(const std::string& owner, const std::string& contact) const;   // invitation sans réponse
    bool answer(const std::string& id, bool accept);
    std::vector<Appointment> appointments(const std::string& owner) const;   // à venir (acceptés), du plus proche au plus loin
    // Rendez-vous de la minute : here(owner, lot) dit si l'invité y est. Tenus (souvenir « outing », amitié +kept),
    // manqués (« stood_up », amitié missed), invitations restées sans réponse expirées.
    std::vector<RelationEvent> settle(const RelationsTuning& tuning, SocialGraph& graph, long long minute,
                                      const std::function<bool(const std::string&, const std::string&)>& here);

private:
    nlohmann::json& state();
    const nlohmann::json& state() const;
    static std::string pair(const std::string& a, const std::string& b);
    nlohmann::json& save_;
};

} // namespace afl::game::sim

#pragma once

#include <filesystem>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "Needs.hpp"

namespace afl::game::sim {

// Discussions et relations entre personnages (data/tuning/social.xml), dans l'esprit des jeux de simulation de vie :
// des interactions rangées par catégorie (bavarder, faire connaissance, humour, affection, romance, conflit), chacune
// avec un ton (amical, gênant, hostile) ; leur réussite dépend de la relation, de l'humeur des deux, de leurs traits
// communs et du moment (une question trop personnelle trop tôt tombe à plat). Elles font évoluer l'amitié (-100 à
// 100) et la romance (0 à 100), et font découvrir l'autre (ses traits, son rêve, ses goûts). Logique pure : le mode
// vie fournit les personnes et le tirage au sort.

struct SocialLevel {
    std::string id;     // stranger, acquaintance, friend... (textes : social.level.<id>)
    float min = 0.0f;   // à partir de cette valeur
};

struct SocialCategory {
    std::string id;     // chitchat, know, humor, affection, romance, conflict (textes : social.category.<id>)
    std::string icon;   // pictogramme (caractère UTF-8 de la police Phosphor)
};

struct SocialInteraction {
    std::string id;
    std::string category;
    std::string tone = "friendly";  // friendly, awkward, hostile
    std::string anim = "Talk";
    int minutes = 10;
    float success = 70.0f;        // chance de base (%)
    float friendship = 4.0f;      // gagné en cas de réussite
    float romance = 0.0f;
    float failFriendship = -3.0f;  // en cas d'échec
    float failRomance = 0.0f;
    // Confiance et respect gagnés (réussite) ou perdus (échec) ; non précisés dans social.xml : selon le ton
    // (SocialTuning::toneEffects).
    float trust = 0.0f;
    float respect = 0.0f;
    float failTrust = 0.0f;
    float failRespect = 0.0f;
    float minFriendship = -100.0f;  // en dessous : proposée mais verrouillée
    float minRomance = 0.0f;
    float tooEarly = -1000.0f;     // en dessous de cette amitié, question trop personnelle : grosse pénalité
    bool baby = false;             // possible avec un bébé (les autres ne le sont pas)
    bool romantic = false;         // réservée à un couple possible (homme et femme adultes, hors famille)
    std::string reveals;           // ce qu'on apprend de l'autre : trait, aspiration, like, dislike
    NeedRates needs;               // effets sur les besoins des deux pendant la discussion
    bool autonomous = false;       // peut être lancée seule par un personnage libre
    int cooldown = 0;              // seule : minutes de jeu avant de la refaire (se saluer : une fois par demi-journée)
    std::string activity = "chat";  // activité pour la personnalité (traits : chat, joke, comfort, argue...)
    std::string moodlet;           // modificateur d'humeur en cas de réussite (emotions.xml)
    std::string failMoodlet;
    std::vector<std::string> actorAges;   // âges de celui qui parle (vide : tous) : aider aux devoirs, adultes
    std::vector<std::string> targetAges;  // âges de l'autre (vide : tous)
    std::string targetFlag;               // proposée seulement si l'autre a cet état (SocialPerson::flags : homework...)
    // Sujet de conversation (social.xml <Topics>) : le goût dont on parle (préférence). Si l'autre l'aime, gros
    // succès ; s'il le déteste, échec ; on apprend alors ce goût.
    std::string topic;
    bool stranger = false;   // possible avant de s'être présentés (se saluer, la météo, se présenter)
    bool introduce = false;  // « Se présenter » : réussie, ils se connaissent
};

// Ambiance d'une conversation (social.xml <Vibes>) : laissée par le dernier échange entre deux personnes, elle dure
// `minutes` minutes de jeu et ajoute `bonus` (catégorie -> points de chance) aux échanges suivants.
struct SocialVibe {
    std::string id;   // friendly, funny, romantic, awkward, tense (textes : social.vibe.<id>)
    std::map<std::string, float> bonus;
};

struct SocialTuning {
    std::vector<SocialLevel> friendshipLevels;  // triés par seuil croissant
    std::vector<SocialLevel> romanceLevels;
    std::vector<SocialCategory> categories;
    std::vector<SocialInteraction> interactions;
    // Hygiène de celui qui parle (social.xml <Hygiene>) : sous smelly, chance - smelly_penalty et amitié gagnée
    // × gain_scale ; sous filthy, chance - filthy_penalty (et les habitants refusent de lui parler).
    float smelly = 15.0f;
    float smellyPenalty = 20.0f;
    float filthy = 5.0f;
    float filthyPenalty = 40.0f;
    float gainScale = 0.5f;
    float bored = 10.0f;         // social.xml <Boredom> : divertissement sous ce seuil, il est grincheux
    float boredPenalty = 10.0f;
    float lonely = 2.0f;         // social presque à zéro : isolé, maladroit
    float lonelyPenalty = 10.0f;
    // Liens négligés (social.xml <Fade>) : sans contact depuis after_days jours, l'amitié baisse de per_day par jour
    // (family_per_day en famille), jamais sous floor fois son plus haut niveau.
    int fadeAfterDays = 7;
    float fadePerDay = 1.0f;
    float fadeFamilyPerDay = 0.3f;
    float fadeFloor = 0.5f;
    float grudgePenalty = 35.0f;   // social.xml <Grudge penalty> : l'autre est fâché contre celui qui parle
    // social.xml <Jealousy> : un proche dont la romance atteint « romance » voit l'autre flirter ailleurs : jalousie
    // + gain, confiance - trust_loss ; la jalousie baisse de decay par jour ; chaque point retire penalty % de chance
    // aux discussions romantiques entre eux.
    float jealousyRomance = 30.0f;
    float jealousyGain = 25.0f;
    float jealousyTrustLoss = 8.0f;
    float jealousyDecay = 5.0f;
    float jealousyPenalty = 0.4f;
    // social.xml <Familiarity> : gagnée par minute de discussion (per_minute, au plus max_per_talk), perdue par jour
    // sans contact (decay, après Fade after_days).
    float familiarityPerMinute = 0.25f;
    float familiarityMaxPerTalk = 4.0f;
    float familiarityDecay = 0.5f;
    // Sujets de conversation : chance de base, bonus si l'autre aime le sujet, pénalité s'il le déteste, bonus si celui
    // qui parle l'aime aussi (il en parle avec passion).
    float topicLiked = 30.0f;
    float topicDisliked = 35.0f;
    float topicPassion = 8.0f;
    std::vector<SocialVibe> vibes;
    int vibeMinutes = 60;
    const SocialVibe* vibe(const std::string& id) const;
    const SocialInteraction* find(const std::string& id) const;
    std::string friendshipLevel(float value) const;
    std::string romanceLevel(float value) const;  // vide sous le premier seuil
    static SocialTuning load(const std::filesystem::path& file);
};

// Ce que le jeu sait d'une personne (sa fiche du créateur et son humeur du moment).
struct SocialPerson {
    std::string uid;
    std::string sex;      // F, M
    std::string age;      // baby ... elder
    std::string emotion;  // émotion dominante (emotions.xml)
    std::vector<std::string> traits;
    std::string aspiration;
    std::map<std::string, int> preferences;  // +1 aime, -1 déteste
    float hygiene = 100.0f;  // besoin hygiène (0 à 100) : sentir mauvais gâche la conversation
    float fun = 100.0f;      // besoin divertissement : qui s'ennuie à mourir est grincheux
    float social = 100.0f;   // besoin social : isolé, il devient maladroit
    // États du moment qui ouvrent des discussions (école : homework = devoirs à faire, report_good / report_bad =
    // bulletin de la semaine à commenter).
    std::vector<std::string> flags;   // aussi « grudge:<uid> » : il en veut à cette personne (sim/Relations)
    // Ce qu'il garde de ses souvenirs avec chacun (uid -> bonus de réussite, sim/Relations::regard).
    std::map<std::string, float> regard;
};

// Lien entre deux personnes (symétrique) : amitié, romance, ce que chacun a appris de l'autre.
struct Bond {
    float friendship = 0.0f;
    float romance = 0.0f;
    // Relations à plusieurs dimensions : confiance (-100 à 100 : excuses, aide, promesses tenues ; disputes et
    // trahisons la font chuter), respect (-100 à 100 : aide, compliments ; insultes, moqueries), familiarité (0 à 100 :
    // le temps passé ensemble, s'efface sans contact), jalousie (0 à 100 : un proche vu flirter avec quelqu'un d'autre ;
    // retombe jour après jour).
    float trust = 0.0f;
    float respect = 0.0f;
    float familiarity = 0.0f;
    float jealousy = 0.0f;
    int talks = 0;
    long long lastDay = -1;   // dernier jour de jeu où ils ont eu affaire l'un à l'autre (-1 : inconnu)
    bool introduced = false;  // ils se sont présentés (avant : seulement les échanges légers)
    std::string vibe;         // ambiance laissée par leur dernier échange (SocialVibe), jusqu'à vibeUntil (minute)
    long long vibeUntil = 0;
    float peak = 0.0f;        // plus haut niveau d'amitié atteint (l'usure ne descend pas sous sa moitié)
    std::map<std::string, std::vector<std::string>> known;  // uid -> faits appris par lui sur l'autre
};

// Faits qu'on peut apprendre sur quelqu'un : « trait:cheerful », « aspiration:chef », « like:cooking »...
std::vector<std::string> factsAbout(const SocialPerson& person);

struct SocialAvailability {
    bool shown = true;    // faux : pas du tout proposée (romance impossible entre eux)
    bool usable = true;   // faux : proposée mais verrouillée (reason : social.locked.<reason>)
    std::string reason;
};

struct SocialOutcome {
    bool success = false;
    float chance = 0.0f;       // chance qui a été tirée (%)
    float friendship = 0.0f;   // variations appliquées
    float romance = 0.0f;
    float trust = 0.0f;
    float respect = 0.0f;
    std::string fact;          // fait appris (vide : rien de nouveau)
    bool tooEarly = false;     // question trop personnelle pour leur relation
    std::string vibe;          // ambiance laissée par cet échange
};

class SocialGraph {
public:
    Bond& bond(const std::string& a, const std::string& b);
    const Bond* find(const std::string& a, const std::string& b) const;
    // family : lien familial de a envers b (parent, child, sibling, partner, spouse...), vide : aucun.
    static bool romanceAllowed(const SocialPerson& a, const SocialPerson& b, const std::string& family);
    SocialAvailability available(const SocialTuning& tuning, const SocialInteraction& in, const SocialPerson& actor,
                                 const SocialPerson& target, const std::string& family) const;
    float chance(const SocialTuning& tuning, const SocialInteraction& in, const SocialPerson& actor,
                 const SocialPerson& target) const;
    // Un témoin (watcher) voit actor flirter avec un autre : jaloux s'il a une romance avec actor (seuil du tuning).
    // Renvoie vrai si la jalousie est montée.
    bool witnessRomance(const SocialTuning& tuning, const std::string& watcher, const std::string& actor);
    // roll : tirage entre 0 et 1 (réussite si roll * 100 < chance). Le lien est mis à jour.
    SocialOutcome resolve(const SocialTuning& tuning, const SocialInteraction& in, const SocialPerson& actor,
                          const SocialPerson& target, float roll);
    nlohmann::json toJson() const;
    static SocialGraph fromJson(const nlohmann::json& data);
    // Toutes les paires qui ont un lien (les deux identifiants).
    std::vector<std::pair<std::string, std::string>> pairs() const {
        std::vector<std::pair<std::string, std::string>> out;
        for (const auto& [k, b] : bonds_) {
            if (const auto bar = k.find('|'); bar != std::string::npos) out.emplace_back(k.substr(0, bar), k.substr(bar + 1));
        }
        return out;
    }
    // Jour de jeu courant : tout lien touché (bond) est daté de ce jour.
    void setDay(long long day) { today_ = day; }
    // Minute de jeu courante : durée des ambiances de conversation.
    void setNow(long long minute) { now_ = minute; }
    // Ambiance du moment entre deux personnes (vide : aucune, ou passée).
    std::string vibe(const std::string& a, const std::string& b) const;
    // Usure des liens négligés, une fois par jour ; family(clé « a|b ») : vrai si c'est un lien de famille.
    template <typename Family>
    void fade(const SocialTuning& tuning, long long day, Family family) {
        for (auto& [k, b] : bonds_) {
            if (b.lastDay < 0) b.lastDay = day;
            b.peak = std::max(b.peak, b.friendship);
            b.jealousy = std::max(0.0f, b.jealousy - tuning.jealousyDecay);
            if (day - b.lastDay > tuning.fadeAfterDays) b.familiarity = std::max(0.0f, b.familiarity - tuning.familiarityDecay);
            if (b.friendship <= 0.0f || day - b.lastDay <= tuning.fadeAfterDays) continue;
            const float floor = b.peak * tuning.fadeFloor;
            const float step = family(k) ? tuning.fadeFamilyPerDay : tuning.fadePerDay;
            if (b.friendship > floor) b.friendship = std::max(floor, b.friendship - step);
        }
    }

private:
    long long today_ = -1;
    long long now_ = 0;
    static std::string key(const std::string& a, const std::string& b);
    std::map<std::string, Bond> bonds_;
};

} // namespace afl::game::sim

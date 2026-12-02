#pragma once

#include <filesystem>
#include <map>
#include <random>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "sim/Social.hpp"

namespace afl::game::sim {

// Messages entre les personnages (appli Messages du téléphone) : les proches et les habitants rencontrés écrivent
// d'eux-mêmes selon leur relation, leur rôle, l'heure et ce qui arrive ; on répond par des choix qui jouent sur la
// relation ; un message laissé sans réponse coûte un peu d'amitié. Tuning : data/tuning/messages.xml ; textes :
// msg.<id>, reply.<kind>.<id>, react.<kind>.good / bad, react.ignored, opener.<id>, opener.<id>.answer.good / bad.

// Réponse possible à un message (selon le genre du message) ou première phrase qu'on envoie (opener).
struct MessageChoice {
    std::string id;
    std::string tone = "friendly";   // friendly, neutral, hostile, tender
    float success = 80.0f;           // chance de base (%), plus l'amitié / 5
    float friendship = 3.0f;         // en cas de réussite
    float romance = 0.0f;
    float failFriendship = -2.0f;    // en cas d'échec
    std::string needs;               // opener : romance (relation amoureuse), close (proche), vide : tous
};

// Message qu'un contact peut envoyer.
struct MessageTemplate {
    std::string id;                  // texte : msg.<id>
    std::string kind = "question";   // question, news, joke, affection, invite, info, worry (réponses possibles)
    std::string trigger = "idle";    // idle (au fil du temps), salary, rent_overdue, new_job, storm
    std::string relation = "any";    // any, family, acquaintance, friend, close, romance
    std::string role;                // rôle d'habitant (owner, teacher...) ; vide : tous ; « - » : pas les habitants
    int hourFrom = 8;
    int hourTo = 22;                 // inclus
    float weight = 1.0f;
};

struct MessagingTuning {
    float hourlyChance = 0.05f;      // chance par heure de jeu qu'un contact écrive (multipliée par la relation)
    int cooldownMinutes = 360;       // entre deux messages spontanés d'un même contact
    int ignoreAfterMinutes = 1440;   // sans réponse au-delà : vexé
    float ignorePenalty = 3.0f;
    int replyDelayMin = 4;           // la réaction du contact arrive après ce délai (minutes de jeu)…
    int replyDelayMax = 35;
    std::map<std::string, float> relationRate;   // multiplicateur par relation
    std::vector<MessageTemplate> templates;
    std::map<std::string, std::vector<MessageChoice>> replies;   // genre -> réponses
    std::vector<MessageChoice> openers;
    const MessageTemplate* find(const std::string& id) const;
    static MessagingTuning load(const std::filesystem::path& file);
};

struct ChatMessage {
    bool mine = false;               // envoyé par le propriétaire du téléphone
    std::string key;                 // clé de texte
    long long minute = 0;
    std::map<std::string, std::string> params;
};

// Fil entre le propriétaire du téléphone (owner) et un contact.
struct Thread {
    std::string owner, contact;
    std::vector<ChatMessage> messages;
    int unread = 0;
    std::string pending;             // message du contact qui attend une réponse (id du modèle)
    long long pendingSince = 0;
    long long quietUntil = 0;        // pas de nouveau message spontané avant
    std::string reactionKey;         // réaction du contact à venir (clé), envoyée quand il est en ligne
    long long reactionAt = 0;
};

struct Contact {
    std::string uid;
    std::string name;                // prénom (paramètre {name} des textes)
    std::string role;                // rôle d'habitant ; vide : la famille
    std::string relation;            // family, acquaintance, friend, close, romance
    bool online = true;
};

// Relation d'après le lien (paliers) ; famille : « family », sauf le couple : « romance ».
std::string relationOf(const Bond* bond, bool family);

class Messenger {
public:
    struct Incoming {
        std::string owner, contact, name;
    };

    // Une minute de jeu pour un propriétaire : réactions dues, messages laissés sans réponse, nouveaux messages
    // spontanés ou liés aux événements (events : salary, rent_overdue, new_job, storm). Renvoie les messages reçus.
    std::vector<Incoming> tick(const MessagingTuning& tuning, long long minute, int hour, const std::string& owner,
                               const std::vector<Contact>& contacts, const std::vector<std::string>& events,
                               SocialGraph& graph, std::mt19937& rng);
    // Le propriétaire répond au message en attente (choiceId d'une réponse de son genre) ; roll : tirage 0..1.
    bool reply(const MessagingTuning& tuning, const std::string& owner, const std::string& contact,
               const std::string& choiceId, long long minute, SocialGraph& graph, float roll, std::mt19937& rng);
    // Le propriétaire écrit le premier (opener).
    bool write(const MessagingTuning& tuning, const std::string& owner, const Contact& contact, const std::string& openerId,
               long long minute, SocialGraph& graph, float roll, std::mt19937& rng);
    // Message préparé par le jeu (invitation à une sortie, « tu n'es pas venu ») : texte textKey avec ses paramètres
    // ({place}, {hour}...) ; awaitsReply : il attend une réponse du genre du modèle templateId.
    void post(const std::string& owner, const std::string& contact, const std::string& templateId, const std::string& textKey,
              const std::map<std::string, std::string>& params, long long minute, bool awaitsReply);
    // Réponses possibles au message en attente, ou premières phrases permises (si rien n'attend).
    std::vector<MessageChoice> choices(const MessagingTuning& tuning, const std::string& owner, const Contact& contact) const;

    Thread& thread(const std::string& owner, const std::string& contact);
    const Thread* find(const std::string& owner, const std::string& contact) const;
    std::vector<const Thread*> threadsOf(const std::string& owner) const;  // les plus récents d'abord
    void markRead(const std::string& owner, const std::string& contact);
    int unread(const std::string& owner) const;

    nlohmann::json toJson() const;
    static Messenger fromJson(const nlohmann::json& data);

private:
    void receive(Thread& t, const std::string& key, long long minute, const std::string& name);
    std::map<std::string, Thread> threads_;   // « owner|contact »
};

} // namespace afl::game::sim

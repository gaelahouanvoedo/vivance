#pragma once

#include <filesystem>
#include <map>
#include <random>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "sim/Social.hpp"

namespace afl::game::sim {

// Palabre, le réseau social de la ville (appli du téléphone). Tout est piloté par data/tuning/posts.xml ; textes
// post.<modèle>, comment.<ton>.<n>, group.<id>, event.<id> dans data/lang. L'état vit dans save["palabre"].
//  - publications automatiques nées des événements du jeu (salaire, promotion, victoire, sortie...) et des rôles
//    des habitants (la serveuse parle de son service, le pilote de son vol) ;
//  - le joueur publie (sujet, photo, public), aime, commente selon un ton ;
//  - les habitants aiment et commentent selon le lien qu'ils ont avec l'auteur ; amitié et humeurs en dépendent ;
//  - groupes par centre d'intérêt, événements de la ville avec participation, marché de meubles d'occasion.

struct FeedTemplate {
    std::string id;
    std::string trigger = "idle";      // idle (au fil du temps) ou un événement : salary, promoted, new_job, game_win...
    std::vector<std::string> roles;    // rôles d'habitants qui peuvent l'écrire (vide : tout le monde)
    std::string topic;                 // daily, work, food, sport, music, city, family, money, games
    std::string group;                 // publication de groupe
};
struct FeedTopic {
    std::string id, icon;
};
struct FeedGroup {
    std::string id, icon, topic;
    std::vector<std::string> roles;    // habitants membres d'office
};
struct CityEvent {
    std::string id, icon, lot;
    unsigned weekdays = 0;             // bits : lundi = 0
    int hour = 18;
    int hours = 3;                     // durée
    std::string host;                  // rôle de l'organisateur
};
struct FeedTuning {
    std::vector<FeedTemplate> templates;
    std::vector<FeedTopic> topics;     // sujets proposés au joueur
    std::vector<FeedGroup> groups;
    std::vector<CityEvent> events;
    float idlePostsPerDay = 6.0f;      // publications spontanées des habitants par jour
    float reactPerHour = 0.6f;         // chance par heure qu'un lecteur réagisse à une publication récente
    float commentShare = 0.35f;        // part des réactions qui sont des commentaires
    int popularLikes = 5;              // publication « populaire » (humeur) à partir de ce nombre de j'aime
    float likeFriendship = 0.5f;       // amitié gagnée par un j'aime
    float commentFriendship = 1.5f;    // par un commentaire gentil ou drôle
    float teaseFriendship = -2.0f;     // par une taquinerie mal prise
    int friendsBadge = 7;              // badge « Bien entouré » : ce nombre d'amis
    int maxPosts = 150;
    // Marché d'occasion
    int marketListings = 6;
    int marketDays = 3;                // renouvelé tous les n jours
    float marketMin = 0.55f;           // prix en part du prix neuf
    float marketMax = 0.8f;
    static FeedTuning load(const std::filesystem::path& file);
    const FeedTemplate* find(const std::string& id) const;
    const CityEvent* event(const std::string& id) const;
    const FeedGroup* group(const std::string& id) const;
};

struct FeedComment {
    std::string author, name, key, tone;   // key : texte (comment.<ton>.<n>)
    long long minute = 0;
};
struct FeedPost {
    std::string id;
    std::string author, name, role;      // role vide : la famille du joueur
    std::string key;                     // texte (post.<modèle> ou post.player.<sujet>)
    nlohmann::json params = nlohmann::json::object();
    std::string topic, photo, audience = "all", group;
    long long minute = 0;
    bool player = false;                 // écrite par le joueur
    std::vector<std::string> likes;
    std::vector<FeedComment> comments;
};

// Une personne du réseau (famille ou habitant connu de la sauvegarde).
struct FeedPerson {
    std::string uid, name, role;
    bool family = false;
};

struct FeedNotice {
    std::string kind;     // like, comment, tease, popular
    std::string owner;    // auteur de la publication
    std::string who;      // prénom de celui qui réagit
    std::string post;
};

struct MarketListing {
    std::string id, furniture, seller, sellerName;
    long long price = 0;
};

class SocialFeed {
public:
    // Publication (identifiant unique) ; renvoie son id.
    std::string publish(const FeedTuning& tuning, FeedPost post);
    // Publication automatique d'un modèle pour une personne (déclencheur trigger) ; vide si aucun modèle ne convient.
    std::string autoPost(const FeedTuning& tuning, const std::string& trigger, const FeedPerson& author, long long minute,
                         const nlohmann::json& params, std::mt19937& rng);
    // Une heure de jeu : publications spontanées des habitants, réactions (j'aime, commentaires) aux publications
    // récentes selon les liens ; renvoie ce que la famille doit savoir (réactions à ses publications).
    std::vector<FeedNotice> hour(const FeedTuning& tuning, long long minute, const std::vector<FeedPerson>& people,
                                 const std::vector<std::string>& family, SocialGraph& graph, std::mt19937& rng);
    // Fil vu par viewer : tab « all » (tout le monde) ou « friends » (famille, amis et suivis) ; group : seulement ce
    // groupe. Classé par fraîcheur et proximité.
    std::vector<const FeedPost*> feed(const std::string& viewer, const std::string& tab, const std::string& group,
                                      const SocialGraph& graph, long long minute) const;
    bool like(const FeedTuning& tuning, const std::string& postId, const std::string& uid, SocialGraph& graph);  // bascule
    bool liked(const std::string& postId, const std::string& uid) const;
    // Commentaire du joueur (ton : kind, funny, tease) ; une taquinerie passe ou vexe selon l'amitié (roll 0..1).
    bool comment(const FeedTuning& tuning, const std::string& postId, const FeedPerson& who, const std::string& tone, long long minute,
                 SocialGraph& graph, float roll);
    const FeedPost* find(const std::string& id) const;
    // Réputation : j'aime + 2 x commentaires reçus sur ses publications.
    int reputation(const std::string& uid) const;
    int postsBy(const std::string& uid) const;
    // Suivre / ne plus suivre un habitant (les suivis apparaissent dans « Amis »).
    void follow(const std::string& owner, const std::string& uid, bool on);
    bool follows(const std::string& owner, const std::string& uid) const;
    // Groupes rejoints.
    void join(const std::string& owner, const std::string& group, bool on);
    bool member(const std::string& owner, const std::string& group) const;
    // Événements : participation (jour de l'événement) ; rappel et récompense une seule fois.
    void attend(const std::string& owner, const std::string& event, long long day, bool on);
    bool attending(const std::string& owner, const std::string& event, long long day) const;
    bool markDone(const std::string& owner, const std::string& event, long long day, const std::string& what);  // false : déjà fait
    // Prochaines dates d'un événement à partir d'un jour (jour 1 : lundi).
    static std::vector<long long> nextDays(const CityEvent& e, long long fromDay, int count);

    nlohmann::json toJson() const;
    static SocialFeed fromJson(const nlohmann::json& data);

private:
    FeedPost* findMutable(const std::string& id);
    std::vector<FeedPost> posts_;      // les plus anciennes d'abord
    long long counter_ = 0;
    std::map<std::string, std::vector<std::string>> follows_;   // owner -> uids
    std::map<std::string, std::vector<std::string>> groups_;    // owner -> groupes
    std::map<std::string, std::vector<std::string>> going_;     // owner -> « event@jour »
    std::map<std::string, std::vector<std::string>> done_;      // owner -> « event@jour@quoi »
};

// Marché d'occasion : annonces de la période (déterministes : mêmes annonces tant que la période dure), sans celles
// déjà vendues (save["palabre"]["sold"]). furniture : (identifiant, prix neuf) des meubles vendables.
std::vector<MarketListing> marketListings(const FeedTuning& tuning, long long day, const std::vector<std::pair<std::string, long long>>& furniture,
                                          const std::vector<FeedPerson>& sellers, const nlohmann::json& sold);

} // namespace afl::game::sim

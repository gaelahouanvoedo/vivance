#include "sim/SocialFeed.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>

#include <pugixml.hpp>

namespace afl::game::sim {
namespace {

std::vector<std::string> words(const char* text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}
unsigned parseDays(const char* text) {
    static constexpr const char* kDays[] = {"lun", "mar", "mer", "jeu", "ven", "sam", "dim"};
    unsigned mask = 0;
    for (const std::string& d : words(text)) {
        for (unsigned i = 0; i < 7; ++i) {
            if (d == kDays[i]) mask |= 1u << i;
        }
    }
    return mask;
}
void addFriendship(SocialGraph& graph, const std::string& a, const std::string& b, float delta) {
    if (a.empty() || b.empty() || a == b) return;
    Bond& bond = graph.bond(a, b);
    bond.friendship = std::clamp(bond.friendship + delta, -100.0f, 100.0f);
}
float friendshipOf(const SocialGraph& graph, const std::string& a, const std::string& b) {
    const Bond* bond = graph.find(a, b);
    return bond ? bond->friendship : 0.0f;
}
bool contains(const std::vector<std::string>& list, const std::string& v) {
    return std::ranges::find(list, v) != list.end();
}
// Commentaires possibles par ton (comment.<ton>.1..3).
constexpr int kCommentVariants = 3;

} // namespace

FeedTuning FeedTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) throw std::runtime_error("Palabre : tuning illisible " + file.string());
    FeedTuning t;
    const auto root = doc.child("Palabre");
    if (const auto r = root.child("Rates")) {
        t.idlePostsPerDay = r.attribute("idle_posts_per_day").as_float(t.idlePostsPerDay);
        t.reactPerHour = r.attribute("react_per_hour").as_float(t.reactPerHour);
        t.commentShare = r.attribute("comment_share").as_float(t.commentShare);
        t.popularLikes = r.attribute("popular_likes").as_int(t.popularLikes);
        t.likeFriendship = r.attribute("like_friendship").as_float(t.likeFriendship);
        t.commentFriendship = r.attribute("comment_friendship").as_float(t.commentFriendship);
        t.teaseFriendship = r.attribute("tease_friendship").as_float(t.teaseFriendship);
        t.friendsBadge = r.attribute("friends_badge").as_int(t.friendsBadge);
        t.maxPosts = r.attribute("max_posts").as_int(t.maxPosts);
    }
    for (auto p : root.child("Posts").children("Post")) {
        t.templates.push_back({p.attribute("id").as_string(), p.attribute("trigger").as_string("idle"), words(p.attribute("roles").as_string()),
                               p.attribute("topic").as_string("daily"), p.attribute("group").as_string()});
    }
    for (auto p : root.child("Topics").children("Topic")) t.topics.push_back({p.attribute("id").as_string(), p.attribute("icon").as_string()});
    for (auto g : root.child("Groups").children("Group")) {
        t.groups.push_back({g.attribute("id").as_string(), g.attribute("icon").as_string(), g.attribute("topic").as_string(),
                            words(g.attribute("roles").as_string())});
    }
    for (auto e : root.child("Events").children("Event")) {
        t.events.push_back({e.attribute("id").as_string(), e.attribute("icon").as_string(), e.attribute("lot").as_string(),
                            parseDays(e.attribute("days").as_string()), e.attribute("hour").as_int(18), e.attribute("hours").as_int(3),
                            e.attribute("host").as_string()});
    }
    if (const auto m = root.child("Market")) {
        t.marketListings = m.attribute("listings").as_int(t.marketListings);
        t.marketDays = std::max(1, m.attribute("days").as_int(t.marketDays));
        t.marketMin = m.attribute("min").as_float(t.marketMin);
        t.marketMax = m.attribute("max").as_float(t.marketMax);
    }
    return t;
}

const FeedTemplate* FeedTuning::find(const std::string& id) const {
    const auto it = std::ranges::find(templates, id, &FeedTemplate::id);
    return it != templates.end() ? &*it : nullptr;
}
const CityEvent* FeedTuning::event(const std::string& id) const {
    const auto it = std::ranges::find(events, id, &CityEvent::id);
    return it != events.end() ? &*it : nullptr;
}
const FeedGroup* FeedTuning::group(const std::string& id) const {
    const auto it = std::ranges::find(groups, id, &FeedGroup::id);
    return it != groups.end() ? &*it : nullptr;
}

// ------------------------------------------------------------------ publications
std::string SocialFeed::publish(const FeedTuning& tuning, FeedPost post) {
    post.id = "p" + std::to_string(++counter_);
    posts_.push_back(std::move(post));
    if (static_cast<int>(posts_.size()) > tuning.maxPosts) posts_.erase(posts_.begin(), posts_.end() - tuning.maxPosts);
    return posts_.back().id;
}

std::string SocialFeed::autoPost(const FeedTuning& tuning, const std::string& trigger, const FeedPerson& author, long long minute,
                                 const nlohmann::json& params, std::mt19937& rng) {
    std::vector<const FeedTemplate*> fits;
    for (const FeedTemplate& t : tuning.templates) {
        if (t.trigger != trigger) continue;
        if (!t.roles.empty() && !contains(t.roles, author.family ? std::string("family") : author.role)) continue;
        fits.push_back(&t);
    }
    if (fits.empty()) return {};
    const FeedTemplate* t = fits[std::uniform_int_distribution<size_t>(0, fits.size() - 1)(rng)];
    FeedPost post;
    post.author = author.uid;
    post.name = author.name;
    post.role = author.role;
    post.key = "post." + t->id;
    post.params = params;
    post.topic = t->topic;
    post.group = t->group;
    post.minute = minute;
    return publish(tuning, std::move(post));
}

std::vector<FeedNotice> SocialFeed::hour(const FeedTuning& tuning, long long minute, const std::vector<FeedPerson>& people,
                                         const std::vector<std::string>& family, SocialGraph& graph, std::mt19937& rng) {
    std::vector<FeedNotice> out;
    std::uniform_real_distribution<float> roll(0.0f, 1.0f);
    const int hourOfDay = static_cast<int>((minute / 60) % 24);
    // Publications spontanées des habitants (de 7 h à 23 h).
    std::vector<const FeedPerson*> townies;
    for (const FeedPerson& p : people) {
        if (!p.family) townies.push_back(&p);
    }
    if (!townies.empty() && hourOfDay >= 7 && hourOfDay <= 23 && roll(rng) < tuning.idlePostsPerDay / 17.0f) {
        const FeedPerson& author = *townies[std::uniform_int_distribution<size_t>(0, townies.size() - 1)(rng)];
        autoPost(tuning, "idle", author, minute, nlohmann::json::object(), rng);
    }
    // Réactions aux publications des dernières 48 heures.
    if (hourOfDay < 7) return out;
    for (FeedPost& post : posts_) {
        if (minute - post.minute > 48 * 60) continue;
        for (const FeedPerson& reader : people) {
            if (reader.uid == post.author || reader.family) continue;   // la famille, c'est le joueur qui la fait réagir
            if (!graph.find(reader.uid, post.author)) continue;          // on ne réagit qu'aux gens qu'on connaît vraiment
            if (roll(rng) >= tuning.reactPerHour / 8.0f) continue;
            const float f = friendshipOf(graph, reader.uid, post.author);
            const bool authorIsFamily = contains(family, post.author);
            // Plus le lien est fort, plus on réagit.
            if (f < -10.0f || roll(rng) > 0.25f + std::max(0.0f, f) / 100.0f) continue;
            if (roll(rng) < tuning.commentShare) {
                const std::string tone = f < 0.0f ? "tease" : roll(rng) < 0.5f ? "kind" : "funny";
                const int n = std::uniform_int_distribution<int>(1, kCommentVariants)(rng);
                post.comments.push_back({reader.uid, reader.name, "comment.npc." + tone + "." + std::to_string(n), tone, minute});
                if (authorIsFamily) {
                    addFriendship(graph, reader.uid, post.author, tone == "tease" ? tuning.teaseFriendship : tuning.commentFriendship);
                    out.push_back({tone == "tease" ? "tease" : "comment", post.author, reader.name, post.id});
                }
            } else if (!contains(post.likes, reader.uid)) {
                post.likes.push_back(reader.uid);
                if (authorIsFamily) {
                    addFriendship(graph, reader.uid, post.author, tuning.likeFriendship);
                    out.push_back({"like", post.author, reader.name, post.id});
                    if (static_cast<int>(post.likes.size()) == tuning.popularLikes) out.push_back({"popular", post.author, reader.name, post.id});
                }
            }
        }
    }
    return out;
}

std::vector<const FeedPost*> SocialFeed::feed(const std::string& viewer, const std::string& tab, const std::string& group,
                                              const SocialGraph& graph, long long minute) const {
    std::vector<std::pair<float, const FeedPost*>> scored;
    const auto followed = follows_.find(viewer);
    for (const FeedPost& p : posts_) {
        if (!group.empty() ? p.group != group : !p.group.empty()) continue;
        const float f = p.author == viewer ? 100.0f : friendshipOf(graph, viewer, p.author);
        const bool isFollowed = followed != follows_.end() && contains(followed->second, p.author);
        const bool close = p.role.empty() || f >= 30.0f || isFollowed || p.author == viewer;
        if (tab == "friends" && !close) continue;
        if (p.audience == "friends" && !close) continue;
        // Fraîcheur (une demi-journée vaut 10 points) + proximité + intérêt (réactions).
        const float age = static_cast<float>(minute - p.minute) / 60.0f;
        const float score = -age / 1.2f + std::max(0.0f, f) * 0.15f + static_cast<float>(p.likes.size() + 2 * p.comments.size()) * 0.8f +
                            (isFollowed ? 6.0f : 0.0f);
        scored.push_back({score, &p});
    }
    std::ranges::stable_sort(scored, [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<const FeedPost*> out;
    for (const auto& [s, p] : scored) out.push_back(p);
    return out;
}

FeedPost* SocialFeed::findMutable(const std::string& id) {
    const auto it = std::ranges::find(posts_, id, &FeedPost::id);
    return it != posts_.end() ? &*it : nullptr;
}
const FeedPost* SocialFeed::find(const std::string& id) const {
    const auto it = std::ranges::find(posts_, id, &FeedPost::id);
    return it != posts_.end() ? &*it : nullptr;
}

bool SocialFeed::like(const FeedTuning& tuning, const std::string& postId, const std::string& uid, SocialGraph& graph) {
    FeedPost* p = findMutable(postId);
    if (!p || p->author == uid) return false;
    const auto it = std::ranges::find(p->likes, uid);
    if (it != p->likes.end()) {
        p->likes.erase(it);
        return false;
    }
    p->likes.push_back(uid);
    addFriendship(graph, uid, p->author, tuning.likeFriendship);
    return true;
}

bool SocialFeed::liked(const std::string& postId, const std::string& uid) const {
    const FeedPost* p = find(postId);
    return p && contains(p->likes, uid);
}

bool SocialFeed::comment(const FeedTuning& tuning, const std::string& postId, const FeedPerson& who, const std::string& tone, long long minute,
                         SocialGraph& graph, float roll) {
    FeedPost* p = findMutable(postId);
    if (!p) return false;
    const int n = 1 + static_cast<int>(roll * kCommentVariants) % kCommentVariants;
    p->comments.push_back({who.uid, who.name, "comment." + tone + "." + std::to_string(n), tone, minute});
    if (p->author == who.uid) return true;
    if (tone == "tease") {
        // Une taquinerie passe entre amis (et rapproche), vexe les autres.
        const bool ok = friendshipOf(graph, who.uid, p->author) >= 40.0f || roll < 0.25f;
        addFriendship(graph, who.uid, p->author, ok ? tuning.commentFriendship : tuning.teaseFriendship);
        return ok;
    }
    addFriendship(graph, who.uid, p->author, tuning.commentFriendship);
    return true;
}

int SocialFeed::reputation(const std::string& uid) const {
    int r = 0;
    for (const FeedPost& p : posts_) {
        if (p.author == uid) r += static_cast<int>(p.likes.size() + 2 * p.comments.size());
    }
    return r;
}

int SocialFeed::postsBy(const std::string& uid) const {
    return static_cast<int>(std::ranges::count(posts_, uid, &FeedPost::author));
}

namespace {
void toggle(std::map<std::string, std::vector<std::string>>& map, const std::string& owner, const std::string& value, bool on) {
    auto& list = map[owner];
    const auto it = std::ranges::find(list, value);
    if (on && it == list.end()) list.push_back(value);
    if (!on && it != list.end()) list.erase(it);
}
bool has(const std::map<std::string, std::vector<std::string>>& map, const std::string& owner, const std::string& value) {
    const auto it = map.find(owner);
    return it != map.end() && contains(it->second, value);
}
} // namespace

void SocialFeed::follow(const std::string& owner, const std::string& uid, bool on) { toggle(follows_, owner, uid, on); }
bool SocialFeed::follows(const std::string& owner, const std::string& uid) const { return has(follows_, owner, uid); }
void SocialFeed::join(const std::string& owner, const std::string& group, bool on) { toggle(groups_, owner, group, on); }
bool SocialFeed::member(const std::string& owner, const std::string& group) const { return has(groups_, owner, group); }
void SocialFeed::attend(const std::string& owner, const std::string& event, long long day, bool on) {
    toggle(going_, owner, event + "@" + std::to_string(day), on);
}
bool SocialFeed::attending(const std::string& owner, const std::string& event, long long day) const {
    return has(going_, owner, event + "@" + std::to_string(day));
}
bool SocialFeed::markDone(const std::string& owner, const std::string& event, long long day, const std::string& what) {
    const std::string key = event + "@" + std::to_string(day) + "@" + what;
    if (has(done_, owner, key)) return false;
    done_[owner].push_back(key);
    if (done_[owner].size() > 200) done_[owner].erase(done_[owner].begin());
    return true;
}

std::vector<long long> SocialFeed::nextDays(const CityEvent& e, long long fromDay, int count) {
    std::vector<long long> out;
    for (long long d = fromDay; static_cast<int>(out.size()) < count && d < fromDay + 60; ++d) {
        if (e.weekdays & (1u << static_cast<unsigned>((d - 1) % 7))) out.push_back(d);
    }
    return out;
}

// ------------------------------------------------------------------ sauvegarde
nlohmann::json SocialFeed::toJson() const {
    nlohmann::json posts = nlohmann::json::array();
    for (const FeedPost& p : posts_) {
        nlohmann::json comments = nlohmann::json::array();
        for (const FeedComment& c : p.comments) comments.push_back({{"author", c.author}, {"name", c.name}, {"key", c.key}, {"tone", c.tone}, {"minute", c.minute}});
        posts.push_back({{"id", p.id}, {"author", p.author}, {"name", p.name}, {"role", p.role}, {"key", p.key}, {"params", p.params},
                         {"topic", p.topic}, {"photo", p.photo}, {"audience", p.audience}, {"group", p.group}, {"minute", p.minute},
                         {"player", p.player}, {"likes", p.likes}, {"comments", comments}});
    }
    return {{"posts", posts}, {"counter", counter_}, {"follows", follows_}, {"groups", groups_}, {"going", going_}, {"done", done_}};
}

SocialFeed SocialFeed::fromJson(const nlohmann::json& data) {
    SocialFeed f;
    if (!data.is_object()) return f;
    f.counter_ = data.value("counter", 0LL);
    for (const auto& p : data.value("posts", nlohmann::json::array())) {
        FeedPost post;
        post.id = p.value("id", std::string());
        post.author = p.value("author", std::string());
        post.name = p.value("name", std::string());
        post.role = p.value("role", std::string());
        post.key = p.value("key", std::string());
        post.params = p.value("params", nlohmann::json::object());
        post.topic = p.value("topic", std::string());
        post.photo = p.value("photo", std::string());
        post.audience = p.value("audience", std::string("all"));
        post.group = p.value("group", std::string());
        post.minute = p.value("minute", 0LL);
        post.player = p.value("player", false);
        post.likes = p.value("likes", std::vector<std::string>{});
        for (const auto& c : p.value("comments", nlohmann::json::array())) {
            post.comments.push_back({c.value("author", std::string()), c.value("name", std::string()), c.value("key", std::string()),
                                     c.value("tone", std::string()), c.value("minute", 0LL)});
        }
        f.posts_.push_back(std::move(post));
    }
    using Map = std::map<std::string, std::vector<std::string>>;
    f.follows_ = data.value("follows", Map{});
    f.groups_ = data.value("groups", Map{});
    f.going_ = data.value("going", Map{});
    f.done_ = data.value("done", Map{});
    return f;
}

// ------------------------------------------------------------------ marché d'occasion
std::vector<MarketListing> marketListings(const FeedTuning& tuning, long long day, const std::vector<std::pair<std::string, long long>>& furniture,
                                          const std::vector<FeedPerson>& sellers, const nlohmann::json& sold) {
    std::vector<MarketListing> out;
    if (furniture.empty()) return out;
    const long long period = (day - 1) / tuning.marketDays;
    std::mt19937 rng(static_cast<unsigned>(period * 7919 + 17));
    std::vector<size_t> order(furniture.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::ranges::shuffle(order, rng);
    std::uniform_real_distribution<float> share(tuning.marketMin, tuning.marketMax);
    std::vector<const FeedPerson*> townies;
    for (const FeedPerson& p : sellers) {
        if (!p.family) townies.push_back(&p);
    }
    for (int i = 0; i < tuning.marketListings && i < static_cast<int>(order.size()); ++i) {
        const auto& [id, price] = furniture[order[static_cast<size_t>(i)]];
        MarketListing l;
        l.id = "m" + std::to_string(period) + "-" + std::to_string(i);
        l.furniture = id;
        l.price = static_cast<long long>(std::lround(static_cast<double>(price) * share(rng) / 500.0)) * 500;
        if (!townies.empty()) {
            const FeedPerson* s = townies[static_cast<size_t>(rng() % townies.size())];
            l.seller = s->uid;
            l.sellerName = s->name;
        }
        if (sold.is_array() && std::ranges::find(sold, nlohmann::json(l.id)) != sold.end()) continue;
        out.push_back(std::move(l));
    }
    return out;
}

} // namespace afl::game::sim

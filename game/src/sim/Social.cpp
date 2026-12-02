#include "sim/Social.hpp"

#include <algorithm>
#include <sstream>

#include <pugixml.hpp>

#include "afl/core/Error.hpp"

namespace afl::game::sim {
namespace {

std::string iconChar(const std::string& hex) {
    // « e16e » -> caractère UTF-8 de la zone privée (police d'icônes).
    unsigned code = 0;
    std::istringstream(hex) >> std::hex >> code;
    std::string out;
    if (code < 0x800) {
        out += static_cast<char>(0xC0 | (code >> 6));
        out += static_cast<char>(0x80 | (code & 0x3F));
    } else {
        out += static_cast<char>(0xE0 | (code >> 12));
        out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (code & 0x3F));
    }
    return out;
}

std::vector<SocialLevel> levels(pugi::xml_node node) {
    std::vector<SocialLevel> out;
    for (auto l : node.children("Level")) out.push_back({l.attribute("id").as_string(), l.attribute("min").as_float()});
    std::ranges::sort(out, {}, &SocialLevel::min);
    return out;
}

std::string levelOf(const std::vector<SocialLevel>& list, float value) {
    std::string id;
    for (const SocialLevel& l : list) {
        if (value >= l.min) id = l.id;
    }
    return id;
}

bool adult(const std::string& age) { return age == "young_adult" || age == "adult" || age == "elder"; }

// Humeur : de bonne humeur on discute mieux ; tendu, en colère ou triste, beaucoup moins.
float moodBonus(const std::string& emotion) {
    if (emotion == "happy" || emotion == "playful" || emotion == "energized" || emotion == "inspired" || emotion == "serene") return 8.0f;
    if (emotion == "angry" || emotion == "tense") return -15.0f;
    if (emotion == "sad" || emotion == "embarrassed" || emotion == "uncomfortable" || emotion == "scared") return -8.0f;
    return 0.0f;
}

} // namespace

const SocialInteraction* SocialTuning::find(const std::string& id) const {
    const auto it = std::ranges::find(interactions, id, &SocialInteraction::id);
    return it != interactions.end() ? &*it : nullptr;
}

std::string SocialTuning::friendshipLevel(float value) const { return levelOf(friendshipLevels, value); }
std::string SocialTuning::romanceLevel(float value) const { return levelOf(romanceLevels, value); }

SocialTuning SocialTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    const auto root = doc.child("Social");
    SocialTuning out;
    out.friendshipLevels = levels(root.child("Friendship"));
    out.romanceLevels = levels(root.child("Romance"));
    const auto hygiene = root.child("Hygiene");
    out.smelly = hygiene.attribute("smelly").as_float(15.0f);
    out.smellyPenalty = hygiene.attribute("smelly_penalty").as_float(20.0f);
    out.filthy = hygiene.attribute("filthy").as_float(5.0f);
    out.filthyPenalty = hygiene.attribute("filthy_penalty").as_float(40.0f);
    out.gainScale = std::clamp(hygiene.attribute("gain_scale").as_float(0.5f), 0.0f, 1.0f);
    const auto boredom = root.child("Boredom");
    out.bored = boredom.attribute("bored").as_float(10.0f);
    out.boredPenalty = boredom.attribute("bored_penalty").as_float(10.0f);
    out.lonely = boredom.attribute("lonely").as_float(2.0f);
    out.lonelyPenalty = boredom.attribute("lonely_penalty").as_float(10.0f);
    out.grudgePenalty = std::max(0.0f, root.child("Grudge").attribute("penalty").as_float(out.grudgePenalty));
    const auto jealousy = root.child("Jealousy");
    out.jealousyRomance = jealousy.attribute("romance").as_float(out.jealousyRomance);
    out.jealousyGain = std::max(0.0f, jealousy.attribute("gain").as_float(out.jealousyGain));
    out.jealousyTrustLoss = std::max(0.0f, jealousy.attribute("trust_loss").as_float(out.jealousyTrustLoss));
    out.jealousyDecay = std::max(0.0f, jealousy.attribute("decay").as_float(out.jealousyDecay));
    out.jealousyPenalty = std::max(0.0f, jealousy.attribute("penalty").as_float(out.jealousyPenalty));
    const auto familiarity = root.child("Familiarity");
    out.familiarityPerMinute = std::max(0.0f, familiarity.attribute("per_minute").as_float(out.familiarityPerMinute));
    out.familiarityMaxPerTalk = std::max(0.0f, familiarity.attribute("max_per_talk").as_float(out.familiarityMaxPerTalk));
    out.familiarityDecay = std::max(0.0f, familiarity.attribute("decay").as_float(out.familiarityDecay));
    const auto fade = root.child("Fade");
    out.fadeAfterDays = std::max(1, fade.attribute("after_days").as_int(7));
    out.fadePerDay = std::max(0.0f, fade.attribute("per_day").as_float(1.0f));
    out.fadeFamilyPerDay = std::max(0.0f, fade.attribute("family_per_day").as_float(0.3f));
    out.fadeFloor = std::clamp(fade.attribute("floor").as_float(0.5f), 0.0f, 1.0f);
    const auto vibes = root.child("Vibes");
    out.vibeMinutes = std::max(1, vibes.attribute("minutes").as_int(out.vibeMinutes));
    for (auto v : vibes.children("Vibe")) {
        SocialVibe vibe{v.attribute("id").as_string(), {}};
        std::istringstream list(v.attribute("bonus").as_string());
        for (std::string pair; list >> pair;) {
            const auto colon = pair.find(':');
            if (colon != std::string::npos) vibe.bonus[pair.substr(0, colon)] = std::stof(pair.substr(colon + 1));
        }
        out.vibes.push_back(std::move(vibe));
    }
    for (auto c : root.child("Categories").children("Category")) {
        out.categories.push_back({c.attribute("id").as_string(), iconChar(c.attribute("icon").as_string("e16e"))});
    }
    for (auto n : root.children("Interaction")) {
        SocialInteraction in;
        in.id = n.attribute("id").as_string();
        in.category = n.attribute("category").as_string("chitchat");
        in.tone = n.attribute("tone").as_string("friendly");
        in.anim = n.attribute("anim").as_string("Talk");
        in.minutes = std::max(1, n.attribute("minutes").as_int(10));
        in.success = std::clamp(n.attribute("success").as_float(70.0f), 0.0f, 100.0f);
        in.friendship = n.attribute("friendship").as_float(4.0f);
        in.romance = n.attribute("romance").as_float(0.0f);
        in.failFriendship = n.attribute("fail_friendship").as_float(-3.0f);
        in.failRomance = n.attribute("fail_romance").as_float(0.0f);
        // Confiance et respect : selon le ton, sauf s'ils sont précisés (excuses, aide aux devoirs, insultes...).
        const bool hostile = in.tone == "hostile", awkward = in.tone == "awkward";
        in.trust = n.attribute("trust").as_float(hostile ? -4.0f : awkward ? 0.5f : 1.5f);
        in.respect = n.attribute("respect").as_float(hostile ? -3.0f : awkward ? 0.0f : 0.5f);
        in.failTrust = n.attribute("fail_trust").as_float(hostile ? -2.0f : 0.0f);
        in.failRespect = n.attribute("fail_respect").as_float(hostile ? -1.0f : awkward ? -2.0f : -0.5f);
        in.minFriendship = n.attribute("min_friendship").as_float(-100.0f);
        in.minRomance = n.attribute("min_romance").as_float(0.0f);
        in.tooEarly = n.attribute("too_early").as_float(-1000.0f);
        in.romantic = n.attribute("romantic").as_bool(false);
        in.baby = n.attribute("baby").as_bool(false);
        in.reveals = n.attribute("reveals").as_string("");
        in.autonomous = n.attribute("autonomous").as_bool(false);
        in.cooldown = std::max(0, n.attribute("cooldown").as_int(0));
        in.activity = n.attribute("activity").as_string("chat");
        in.moodlet = n.attribute("moodlet").as_string("");
        in.failMoodlet = n.attribute("fail_moodlet").as_string("");
        for (const char* attr : {"actor_ages", "target_ages"}) {
            std::istringstream list(n.attribute(attr).as_string());
            for (std::string a; list >> a;) (attr[0] == 'a' ? in.actorAges : in.targetAges).push_back(a);
        }
        in.targetFlag = n.attribute("target_flag").as_string("");
        in.stranger = n.attribute("stranger").as_bool(false);
        in.introduce = n.attribute("introduce").as_bool(false);
        std::istringstream effects(n.attribute("needs").as_string());
        for (std::string pair; effects >> pair;) {
            const auto colon = pair.find(':');
            if (colon != std::string::npos) in.needs[pair.substr(0, colon)] = std::stof(pair.substr(colon + 1));
        }
        out.interactions.push_back(std::move(in));
    }
    // Sujets de conversation : une interaction « Parler de … » par goût listé (topic_<goût>).
    const auto topics = root.child("Topics");
    out.topicLiked = topics.attribute("liked").as_float(out.topicLiked);
    out.topicDisliked = topics.attribute("disliked").as_float(out.topicDisliked);
    out.topicPassion = topics.attribute("passion").as_float(out.topicPassion);
    for (auto t : topics.children("Topic")) {
        SocialInteraction in;
        in.topic = t.attribute("pref").as_string();
        in.id = "topic_" + in.topic;
        in.category = "topics";
        in.anim = t.attribute("anim").as_string(topics.attribute("anim").as_string("Talk"));
        in.minutes = std::max(1, topics.attribute("minutes").as_int(15));
        in.success = topics.attribute("success").as_float(55.0f);
        in.friendship = topics.attribute("friendship").as_float(6.0f);
        in.failFriendship = topics.attribute("fail_friendship").as_float(-4.0f);
        in.trust = 1.5f;
        in.respect = 0.5f;
        in.failRespect = -0.5f;
        in.tooEarly = topics.attribute("too_early").as_float(-1000.0f);
        in.activity = "chat";
        in.moodlet = topics.attribute("moodlet").as_string("good_chat");
        in.failMoodlet = topics.attribute("fail_moodlet").as_string("awkward_chat");
        std::istringstream effects(topics.attribute("needs").as_string("social:90 fun:20"));
        for (std::string pair; effects >> pair;) {
            const auto colon = pair.find(':');
            if (colon != std::string::npos) in.needs[pair.substr(0, colon)] = std::stof(pair.substr(colon + 1));
        }
        out.interactions.push_back(std::move(in));
    }
    return out;
}

const SocialVibe* SocialTuning::vibe(const std::string& id) const {
    const auto it = std::ranges::find(vibes, id, &SocialVibe::id);
    return it != vibes.end() ? &*it : nullptr;
}

std::vector<std::string> factsAbout(const SocialPerson& person) {
    std::vector<std::string> out;
    for (const std::string& t : person.traits) out.push_back("trait:" + t);
    if (!person.aspiration.empty()) out.push_back("aspiration:" + person.aspiration);
    for (const auto& [id, value] : person.preferences) out.push_back(std::string(value > 0 ? "like:" : "dislike:") + id);
    return out;
}

std::string SocialGraph::key(const std::string& a, const std::string& b) { return a < b ? a + "|" + b : b + "|" + a; }

Bond& SocialGraph::bond(const std::string& a, const std::string& b) {
    Bond& out = bonds_[key(a, b)];
    if (today_ >= 0) out.lastDay = today_;  // ils viennent d'avoir affaire l'un à l'autre
    return out;
}

std::string SocialGraph::vibe(const std::string& a, const std::string& b) const {
    const Bond* bond = find(a, b);
    return bond && now_ < bond->vibeUntil ? bond->vibe : std::string();
}

const Bond* SocialGraph::find(const std::string& a, const std::string& b) const {
    const auto it = bonds_.find(key(a, b));
    return it != bonds_.end() ? &it->second : nullptr;
}

bool SocialGraph::romanceAllowed(const SocialPerson& a, const SocialPerson& b, const std::string& family) {
    // Règle du jeu : un homme et une femme, adultes, pas de la même famille (sauf s'ils forment déjà un couple).
    if (!adult(a.age) || !adult(b.age) || a.sex == b.sex || a.sex.empty() || b.sex.empty()) return false;
    return family.empty() || family == "partner" || family == "fiance" || family == "spouse";
}

SocialAvailability SocialGraph::available(const SocialTuning&, const SocialInteraction& in, const SocialPerson& actor,
                                          const SocialPerson& target, const std::string& family) const {
    SocialAvailability out;
    // Un bébé ne lance pas de discussion ; avec lui, seulement ce qui est fait pour lui (parler doucement, chatouiller).
    if (actor.age == "baby" || (target.age == "baby") != in.baby) {
        out.shown = false;
        out.usable = false;
        return out;
    }
    const auto has = [](const std::vector<std::string>& list, const std::string& v) { return std::ranges::find(list, v) != list.end(); };
    // « grudge » : l'autre en veut à celui qui parle (flag « grudge:<uid> » de sa fiche) ; les autres flags sont simples.
    const std::string flag = in.targetFlag == "grudge" ? "grudge:" + actor.uid : in.targetFlag;
    if ((!in.actorAges.empty() && !has(in.actorAges, actor.age)) || (!in.targetAges.empty() && !has(in.targetAges, target.age)) ||
        (!flag.empty() && !has(target.flags, flag))) {
        out.shown = false;
        out.usable = false;
        return out;
    }
    if (in.romantic && !romanceAllowed(actor, target, family)) {
        out.shown = false;
        out.usable = false;
        return out;
    }
    const Bond* b = find(actor.uid, target.uid);
    const float friendship = b ? b->friendship : 0.0f;
    const float romance = b ? b->romance : 0.0f;
    const bool introduced = !family.empty() || (b && b->introduced);
    if (in.introduce && introduced) {   // déjà présentés : plus besoin
        out.shown = false;
        out.usable = false;
        return out;
    }
    if (!introduced && !in.stranger && !in.introduce) {
        out.usable = false;
        out.reason = "introduce";
    } else if (friendship < in.minFriendship) {
        out.usable = false;
        out.reason = "friendship";
    } else if (romance < in.minRomance) {
        out.usable = false;
        out.reason = "romance";
    } else if (!in.reveals.empty()) {
        // Plus rien à apprendre de ce côté-là : la question est inutile.
        const auto facts = factsAbout(target);
        const std::string prefix = in.reveals + ":";
        const std::vector<std::string> empty;
        const auto& known = b && b->known.contains(actor.uid) ? b->known.at(actor.uid) : empty;
        const bool left = std::ranges::any_of(facts, [&](const std::string& f) {
            return f.rfind(prefix, 0) == 0 && std::ranges::find(known, f) == known.end();
        });
        if (!left) {
            out.usable = false;
            out.reason = "known";
        }
    }
    return out;
}

float SocialGraph::chance(const SocialTuning& tuning, const SocialInteraction& in, const SocialPerson& actor,
                          const SocialPerson& target) const {
    const Bond* b = find(actor.uid, target.uid);
    const float friendship = b ? b->friendship : 0.0f;
    const float romance = b ? b->romance : 0.0f;
    float c = in.success;
    c += friendship * 0.2f;                                   // une bonne relation aide, une mauvaise nuit
    if (in.romantic) c += romance * 0.2f;
    if (b) {
        c += b->trust * 0.1f + b->respect * 0.05f + b->familiarity * 0.05f;   // confiance, respect, habitude
        if (in.romantic) c -= b->jealousy * tuning.jealousyPenalty;           // jaloux : il n'a pas le cœur à flirter
    }
    c += moodBonus(actor.emotion) * 0.5f + moodBonus(target.emotion);  // l'humeur de l'autre compte le plus
    int shared = 0;
    for (const std::string& t : actor.traits) shared += std::ranges::count(target.traits, t) > 0 ? 1 : 0;
    c += 6.0f * static_cast<float>(shared);                   // des points communs
    if (friendship < in.tooEarly) c -= 35.0f;                 // trop tôt pour une telle question
    if (actor.hygiene < tuning.filthy) c -= tuning.filthyPenalty;        // il sent très mauvais
    else if (actor.hygiene < tuning.smelly) c -= tuning.smellyPenalty;   // il sent mauvais
    if (actor.fun < tuning.bored) c -= tuning.boredPenalty;                // il s'ennuie : grincheux
    if (actor.social < tuning.lonely) c -= tuning.lonelyPenalty;           // isolé depuis trop longtemps : maladroit
    // Ce que l'autre garde de leurs souvenirs communs (sim/Relations) ; fâché, il n'écoute plus (sauf des excuses).
    if (const auto it = target.regard.find(actor.uid); it != target.regard.end()) c += it->second;
    if (in.targetFlag != "grudge" && std::ranges::find(target.flags, "grudge:" + actor.uid) != target.flags.end()) c -= tuning.grudgePenalty;
    // Sujet de conversation : ce que l'autre en pense compte plus que tout ; celui qui l'aime en parle avec passion.
    if (!in.topic.empty()) {
        if (const auto it = target.preferences.find(in.topic); it != target.preferences.end()) {
            c += it->second > 0 ? tuning.topicLiked : it->second < 0 ? -tuning.topicDisliked : 0.0f;
        }
        if (const auto it = actor.preferences.find(in.topic); it != actor.preferences.end() && it->second > 0) c += tuning.topicPassion;
    }
    // Ambiance de leur conversation : une bonne ambiance porte la suite, une ambiance tendue la plombe.
    if (b && !b->vibe.empty() && now_ < b->vibeUntil) {
        if (const SocialVibe* v = tuning.vibe(b->vibe)) {
            if (const auto it = v->bonus.find(in.category); it != v->bonus.end()) c += it->second;
            else if (const auto all = v->bonus.find("all"); all != v->bonus.end()) c += all->second;
        }
    }
    return std::clamp(c, 5.0f, 95.0f);
}

SocialOutcome SocialGraph::resolve(const SocialTuning& tuning, const SocialInteraction& in, const SocialPerson& actor,
                                   const SocialPerson& target, float roll) {
    SocialOutcome out;
    out.chance = chance(tuning, in, actor, target);
    out.success = roll * 100.0f < out.chance;
    Bond& b = bond(actor.uid, target.uid);
    out.tooEarly = b.friendship < in.tooEarly;
    out.friendship = out.success ? in.friendship : in.failFriendship;
    if (out.success && actor.hygiene < tuning.smelly) out.friendship *= tuning.gainScale;  // on l'écoute, de loin
    out.romance = out.success ? in.romance : in.failRomance;
    b.friendship = std::clamp(b.friendship + out.friendship, -100.0f, 100.0f);
    b.romance = std::clamp(b.romance + out.romance, 0.0f, 100.0f);
    out.trust = out.success ? in.trust : in.failTrust;
    out.respect = out.success ? in.respect : in.failRespect;
    b.trust = std::clamp(b.trust + out.trust, -100.0f, 100.0f);
    b.respect = std::clamp(b.respect + out.respect, -100.0f, 100.0f);
    b.familiarity = std::clamp(b.familiarity + std::min(tuning.familiarityMaxPerTalk, tuning.familiarityPerMinute * static_cast<float>(in.minutes)),
                               0.0f, 100.0f);
    ++b.talks;
    if (in.introduce && out.success) b.introduced = true;
    // L'ambiance que laisse cet échange : dispute réussie, tendue ; raté (ou gênant), gênante ; sinon selon le genre.
    out.vibe = !out.success || in.tone == "awkward" ? (in.tone == "hostile" ? "tense" : "awkward")
             : in.tone == "hostile"                 ? "tense"
             : in.category == "humor"               ? "funny"
             : in.category == "romance"             ? "romantic"
                                                    : "friendly";
    if (tuning.vibe(out.vibe)) {
        b.vibe = out.vibe;
        b.vibeUntil = now_ + tuning.vibeMinutes;
    } else {
        out.vibe.clear();
    }
    // Sujet de conversation : on apprend ce que l'autre en pense (il aime, ou il déteste et le fait savoir).
    if (!in.topic.empty()) {
        if (const auto it = target.preferences.find(in.topic); it != target.preferences.end() && it->second != 0) {
            const std::string f = std::string(it->second > 0 ? "like:" : "dislike:") + in.topic;
            auto& known = b.known[actor.uid];
            if (std::ranges::find(known, f) == known.end()) {
                known.push_back(f);
                out.fact = f;
            }
        }
    }
    if (out.success && !in.reveals.empty()) {
        // Un fait encore inconnu de ce genre (le premier dans l'ordre de sa fiche) : on l'apprend.
        auto& known = b.known[actor.uid];
        const std::string prefix = in.reveals + ":";
        for (const std::string& f : factsAbout(target)) {
            if (f.rfind(prefix, 0) != 0 || std::ranges::find(known, f) != known.end()) continue;
            known.push_back(f);
            out.fact = f;
            break;
        }
    }
    return out;
}

bool SocialGraph::witnessRomance(const SocialTuning& tuning, const std::string& watcher, const std::string& actor) {
    if (watcher == actor) return false;
    const auto it = bonds_.find(key(watcher, actor));
    if (it == bonds_.end() || it->second.romance < tuning.jealousyRomance) return false;
    Bond& b = it->second;
    b.jealousy = std::min(100.0f, b.jealousy + tuning.jealousyGain);
    b.trust = std::max(-100.0f, b.trust - tuning.jealousyTrustLoss);
    return true;
}

nlohmann::json SocialGraph::toJson() const {
    nlohmann::json out = nlohmann::json::object();
    for (const auto& [k, b] : bonds_) {
        out[k] = {{"friendship", b.friendship}, {"romance", b.romance}, {"talks", b.talks}, {"known", b.known},
                  {"last_day", b.lastDay}, {"peak", b.peak}, {"trust", b.trust}, {"respect", b.respect},
                  {"familiarity", b.familiarity}, {"jealousy", b.jealousy}, {"introduced", b.introduced}};
        if (!b.vibe.empty()) {
            out[k]["vibe"] = b.vibe;
            out[k]["vibe_until"] = b.vibeUntil;
        }
    }
    return out;
}

SocialGraph SocialGraph::fromJson(const nlohmann::json& data) {
    SocialGraph g;
    if (!data.is_object()) return g;
    for (const auto& [k, v] : data.items()) {
        Bond b;
        b.friendship = std::clamp(v.value("friendship", 0.0f), -100.0f, 100.0f);
        b.romance = std::clamp(v.value("romance", 0.0f), 0.0f, 100.0f);
        b.talks = v.value("talks", 0);
        b.trust = std::clamp(v.value("trust", 0.0f), -100.0f, 100.0f);
        b.respect = std::clamp(v.value("respect", 0.0f), -100.0f, 100.0f);
        // Anciennes parties : la familiarité part du nombre de discussions déjà eues.
        b.familiarity = std::clamp(v.value("familiarity", static_cast<float>(b.talks) * 2.0f), 0.0f, 100.0f);
        b.jealousy = std::clamp(v.value("jealousy", 0.0f), 0.0f, 100.0f);
        b.lastDay = v.value("last_day", -1LL);
        // Anciennes parties : ceux qui se sont déjà parlé (ou ont un lien) se connaissent.
        b.introduced = v.value("introduced", b.talks > 0 || b.friendship != 0.0f || b.romance > 0.0f);
        b.vibe = v.value("vibe", std::string());
        b.vibeUntil = v.value("vibe_until", 0LL);
        b.peak = std::max(v.value("peak", 0.0f), b.friendship);
        if (v.contains("known") && v["known"].is_object()) {
            for (const auto& [uid, list] : v["known"].items()) {
                if (list.is_array()) b.known[uid] = list.get<std::vector<std::string>>();
            }
        }
        g.bonds_[k] = std::move(b);
    }
    return g;
}

} // namespace afl::game::sim

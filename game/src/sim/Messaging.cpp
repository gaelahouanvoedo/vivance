#include "sim/Messaging.hpp"

#include <algorithm>
#include <stdexcept>

#include <pugixml.hpp>

namespace afl::game::sim {

namespace {

MessageChoice choiceOf(const pugi::xml_node& n) {
    MessageChoice c;
    c.id = n.attribute("id").as_string();
    c.tone = n.attribute("tone").as_string("friendly");
    c.success = n.attribute("success").as_float(80.0f);
    c.friendship = n.attribute("friendship").as_float(3.0f);
    c.romance = n.attribute("romance").as_float(0.0f);
    c.failFriendship = n.attribute("fail_friendship").as_float(-2.0f);
    c.needs = n.attribute("requires").as_string();
    return c;
}

bool matches(const MessageTemplate& t, const Contact& c) {
    if (!t.role.empty() && t.role != c.role) return false;
    const std::string& r = c.relation;
    if (t.relation == "any") return true;
    if (t.relation == "family") return r == "family" || (r == "romance" && c.role.empty());
    if (t.relation == "romance") return r == "romance";
    if (t.relation == "acquaintance") return r == "acquaintance" || r == "friend" || r == "close";
    if (t.relation == "friend") return r == "friend" || r == "close" || (r == "romance" && !c.role.empty());
    if (t.relation == "close") return r == "close" || r == "romance";
    return false;
}

bool inHours(const MessageTemplate& t, int hour) {
    return t.hourFrom <= t.hourTo ? (hour >= t.hourFrom && hour <= t.hourTo) : (hour >= t.hourFrom || hour <= t.hourTo);
}

void applyBond(Bond& b, float friendship, float romance) {
    b.friendship = std::clamp(b.friendship + friendship, -100.0f, 100.0f);
    b.romance = std::clamp(b.romance + romance, 0.0f, 100.0f);
}

std::string key(const std::string& owner, const std::string& contact) { return owner + "|" + contact; }

} // namespace

const MessageTemplate* MessagingTuning::find(const std::string& id) const {
    const auto it = std::ranges::find_if(templates, [&](const MessageTemplate& t) { return t.id == id; });
    return it != templates.end() ? &*it : nullptr;
}

MessagingTuning MessagingTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) throw std::runtime_error("Messages : tuning illisible " + file.string());
    MessagingTuning t;
    const pugi::xml_node root = doc.child("Messaging");
    t.hourlyChance = root.attribute("hourly_chance").as_float(t.hourlyChance);
    t.cooldownMinutes = root.attribute("cooldown_minutes").as_int(t.cooldownMinutes);
    t.ignoreAfterMinutes = root.attribute("ignore_after_minutes").as_int(t.ignoreAfterMinutes);
    t.ignorePenalty = root.attribute("ignore_penalty").as_float(t.ignorePenalty);
    t.replyDelayMin = root.attribute("reply_delay_min").as_int(t.replyDelayMin);
    t.replyDelayMax = root.attribute("reply_delay_max").as_int(t.replyDelayMax);
    for (pugi::xml_node r : root.child("Rates").children("Rate")) t.relationRate[r.attribute("relation").as_string()] = r.attribute("value").as_float(1.0f);
    for (pugi::xml_node m : root.child("Messages").children("Message")) {
        MessageTemplate tpl;
        tpl.id = m.attribute("id").as_string();
        tpl.kind = m.attribute("kind").as_string("question");
        tpl.trigger = m.attribute("trigger").as_string("idle");
        tpl.relation = m.attribute("relation").as_string("any");
        tpl.role = m.attribute("role").as_string();
        tpl.hourFrom = m.attribute("from").as_int(8);
        tpl.hourTo = m.attribute("to").as_int(22);
        tpl.weight = m.attribute("weight").as_float(1.0f);
        t.templates.push_back(std::move(tpl));
    }
    for (pugi::xml_node k : root.child("Replies").children("Kind")) {
        auto& list = t.replies[k.attribute("id").as_string()];
        for (pugi::xml_node c : k.children("Reply")) list.push_back(choiceOf(c));
    }
    for (pugi::xml_node o : root.child("Openers").children("Opener")) t.openers.push_back(choiceOf(o));
    return t;
}

std::string relationOf(const Bond* bond, bool family) {
    const float romance = bond ? bond->romance : 0.0f;
    const float friendship = bond ? bond->friendship : 0.0f;
    if (romance >= 30.0f) return "romance";
    if (family) return "family";
    if (friendship >= 55.0f) return "close";
    if (friendship >= 25.0f) return "friend";
    return "acquaintance";
}

Thread& Messenger::thread(const std::string& owner, const std::string& contact) {
    Thread& t = threads_[key(owner, contact)];
    t.owner = owner;
    t.contact = contact;
    return t;
}

const Thread* Messenger::find(const std::string& owner, const std::string& contact) const {
    const auto it = threads_.find(key(owner, contact));
    return it != threads_.end() ? &it->second : nullptr;
}

std::vector<const Thread*> Messenger::threadsOf(const std::string& owner) const {
    std::vector<const Thread*> out;
    for (const auto& [k, t] : threads_) {
        if (t.owner == owner && !t.messages.empty()) out.push_back(&t);
    }
    std::ranges::sort(out, [](const Thread* a, const Thread* b) { return a->messages.back().minute > b->messages.back().minute; });
    return out;
}

void Messenger::markRead(const std::string& owner, const std::string& contact) {
    if (const auto it = threads_.find(key(owner, contact)); it != threads_.end()) it->second.unread = 0;
}

int Messenger::unread(const std::string& owner) const {
    int n = 0;
    for (const auto& [k, t] : threads_) {
        if (t.owner == owner) n += t.unread;
    }
    return n;
}

void Messenger::receive(Thread& t, const std::string& textKey, long long minute, const std::string&) {
    t.messages.push_back({false, textKey, minute, {}});
    ++t.unread;
    if (t.messages.size() > 80) t.messages.erase(t.messages.begin());
}

void Messenger::post(const std::string& owner, const std::string& contact, const std::string& templateId, const std::string& textKey,
                     const std::map<std::string, std::string>& params, long long minute, bool awaitsReply) {
    Thread& t = thread(owner, contact);
    t.messages.push_back({false, textKey, minute, params});
    ++t.unread;
    if (t.messages.size() > 80) t.messages.erase(t.messages.begin());
    if (awaitsReply) {
        t.pending = templateId;
        t.pendingSince = minute;
    }
}

std::vector<Messenger::Incoming> Messenger::tick(const MessagingTuning& tuning, long long minute, int hour, const std::string& owner,
                                                 const std::vector<Contact>& contacts, const std::vector<std::string>& events,
                                                 SocialGraph& graph, std::mt19937& rng) {
    std::vector<Incoming> out;
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    auto send = [&](const Contact& c, const MessageTemplate& tpl) {
        Thread& t = thread(owner, c.uid);
        receive(t, "msg." + tpl.id, minute, c.name);
        t.pending = tpl.id;
        t.pendingSince = minute;
        t.quietUntil = minute + tuning.cooldownMinutes;
        out.push_back({owner, c.uid, c.name});
    };
    auto pick = [&](const std::string& trigger, const Contact& c) -> const MessageTemplate* {
        std::vector<const MessageTemplate*> ok;
        float total = 0.0f;
        for (const MessageTemplate& tpl : tuning.templates) {
            if (tpl.trigger != trigger || !matches(tpl, c) || !inHours(tpl, hour)) continue;
            ok.push_back(&tpl);
            total += tpl.weight;
        }
        if (ok.empty()) return nullptr;
        float r = unit(rng) * total;
        for (const MessageTemplate* tpl : ok) {
            r -= tpl->weight;
            if (r <= 0.0f) return tpl;
        }
        return ok.back();
    };
    for (const Contact& c : contacts) {
        Thread& t = thread(owner, c.uid);
        // La réaction du contact à une réponse arrive quand il est en ligne.
        if (!t.reactionKey.empty() && minute >= t.reactionAt && c.online) {
            receive(t, std::exchange(t.reactionKey, std::string()), minute, c.name);
            out.push_back({owner, c.uid, c.name});
        }
        // Laissé sans réponse : vexé, il le dit.
        if (!t.pending.empty() && minute - t.pendingSince > tuning.ignoreAfterMinutes) {
            applyBond(graph.bond(owner, c.uid), -tuning.ignorePenalty, 0.0f);
            t.pending.clear();
            if (c.online) {
                receive(t, "react.ignored", minute, c.name);
                out.push_back({owner, c.uid, c.name});
            }
        }
    }
    // Événements : un contact concerné écrit tout de suite (s'il est en ligne et n'attend pas déjà une réponse).
    for (const std::string& event : events) {
        std::vector<const Contact*> order;
        for (const Contact& c : contacts) order.push_back(&c);
        std::ranges::shuffle(order, rng);
        for (const Contact* c : order) {
            Thread& t = thread(owner, c->uid);
            if (!c->online || !t.pending.empty()) continue;
            if (const MessageTemplate* tpl = pick(event, *c)) {
                send(*c, *tpl);
                break;
            }
        }
    }
    // Au fil du temps : chaque contact en ligne peut écrire (chance par minute selon la relation).
    for (const Contact& c : contacts) {
        Thread& t = thread(owner, c.uid);
        if (!c.online || !t.pending.empty() || !t.reactionKey.empty() || minute < t.quietUntil) continue;
        const auto rate = tuning.relationRate.find(c.relation);
        const float chance = tuning.hourlyChance * (rate != tuning.relationRate.end() ? rate->second : 1.0f) / 60.0f;
        if (unit(rng) >= chance) continue;
        if (const MessageTemplate* tpl = pick("idle", c)) send(c, *tpl);
    }
    return out;
}

bool Messenger::reply(const MessagingTuning& tuning, const std::string& owner, const std::string& contact,
                      const std::string& choiceId, long long minute, SocialGraph& graph, float roll, std::mt19937& rng) {
    Thread& t = thread(owner, contact);
    const MessageTemplate* tpl = tuning.find(t.pending);
    if (!tpl) return false;
    const auto list = tuning.replies.find(tpl->kind);
    if (list == tuning.replies.end()) return false;
    const auto choice = std::ranges::find_if(list->second, [&](const MessageChoice& c) { return c.id == choiceId; });
    if (choice == list->second.end()) return false;
    Bond& bond = graph.bond(owner, contact);
    const float chance = std::clamp(choice->success + bond.friendship / 5.0f, 5.0f, 95.0f);
    const bool success = roll * 100.0f < chance;
    applyBond(bond, success ? choice->friendship : choice->failFriendship, success ? choice->romance : 0.0f);
    t.messages.push_back({true, "reply." + tpl->kind + "." + choice->id, minute, {}});
    t.pending.clear();
    t.reactionKey = "react." + tpl->kind + "." + choice->id + (success ? ".good" : ".bad");
    t.reactionAt = minute + std::uniform_int_distribution<int>(tuning.replyDelayMin, tuning.replyDelayMax)(rng);
    return true;
}

std::vector<MessageChoice> Messenger::choices(const MessagingTuning& tuning, const std::string& owner, const Contact& contact) const {
    const Thread* t = find(owner, contact.uid);
    if (t && !t->pending.empty()) {
        if (const MessageTemplate* tpl = tuning.find(t->pending)) {
            if (const auto it = tuning.replies.find(tpl->kind); it != tuning.replies.end()) return it->second;
        }
        return {};
    }
    if (t && !t->reactionKey.empty()) return {};  // on attend sa réponse
    std::vector<MessageChoice> out;
    for (const MessageChoice& o : tuning.openers) {
        if (o.needs == "romance" && contact.relation != "romance") continue;
        if (o.needs == "close" && contact.relation != "close" && contact.relation != "romance" && contact.relation != "family") continue;
        out.push_back(o);
    }
    return out;
}

bool Messenger::write(const MessagingTuning& tuning, const std::string& owner, const Contact& contact, const std::string& openerId,
                      long long minute, SocialGraph& graph, float roll, std::mt19937& rng) {
    const auto allowed = choices(tuning, owner, contact);
    const auto choice = std::ranges::find_if(allowed, [&](const MessageChoice& c) { return c.id == openerId; });
    Thread& t = thread(owner, contact.uid);
    if (choice == allowed.end() || !t.pending.empty()) return false;
    Bond& bond = graph.bond(owner, contact.uid);
    const float chance = std::clamp(choice->success + bond.friendship / 5.0f, 5.0f, 95.0f);
    const bool success = roll * 100.0f < chance;
    applyBond(bond, success ? choice->friendship : choice->failFriendship, success ? choice->romance : 0.0f);
    t.messages.push_back({true, "opener." + choice->id, minute, {}});
    t.reactionKey = "opener." + choice->id + (success ? ".good" : ".bad");
    t.reactionAt = minute + std::uniform_int_distribution<int>(tuning.replyDelayMin, tuning.replyDelayMax)(rng);
    t.quietUntil = std::max(t.quietUntil, minute + tuning.cooldownMinutes / 2);
    return true;
}

nlohmann::json Messenger::toJson() const {
    nlohmann::json out = nlohmann::json::array();
    for (const auto& [k, t] : threads_) {
        if (t.messages.empty() && t.reactionKey.empty()) continue;
        nlohmann::json msgs = nlohmann::json::array();
        for (const ChatMessage& m : t.messages) {
            nlohmann::json one = {{"mine", m.mine}, {"key", m.key}, {"minute", m.minute}};
            if (!m.params.empty()) one["params"] = m.params;
            msgs.push_back(std::move(one));
        }
        out.push_back({{"owner", t.owner}, {"contact", t.contact}, {"messages", msgs}, {"unread", t.unread}, {"pending", t.pending},
                       {"pending_since", t.pendingSince}, {"quiet_until", t.quietUntil}, {"reaction", t.reactionKey},
                       {"reaction_at", t.reactionAt}});
    }
    return out;
}

Messenger Messenger::fromJson(const nlohmann::json& data) {
    Messenger m;
    if (!data.is_array()) return m;
    for (const auto& j : data) {
        Thread& t = m.thread(j.value("owner", std::string()), j.value("contact", std::string()));
        for (const auto& msg : j.value("messages", nlohmann::json::array())) {
            t.messages.push_back({msg.value("mine", false), msg.value("key", std::string()), msg.value("minute", 0LL),
                                  msg.value("params", std::map<std::string, std::string>{})});
        }
        t.unread = j.value("unread", 0);
        t.pending = j.value("pending", std::string());
        t.pendingSince = j.value("pending_since", 0LL);
        t.quietUntil = j.value("quiet_until", 0LL);
        t.reactionKey = j.value("reaction", std::string());
        t.reactionAt = j.value("reaction_at", 0LL);
    }
    return m;
}

} // namespace afl::game::sim

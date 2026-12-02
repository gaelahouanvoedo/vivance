#include "sim/MiniGames.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>

#include <pugixml.hpp>

namespace afl::game::sim {

// ================================================================== Course de taxi
void TaxiRun::start() {
    *this = TaxiRun();
    running_ = true;
}

void TaxiRun::steer(int direction) {
    if (!running_ || over_) return;
    lane_ = std::clamp(lane_ + (direction < 0 ? -1 : 1), 0, kLanes - 1);
}

void TaxiRun::update(float seconds, std::mt19937& rng) {
    if (!running_ || over_) return;
    seconds = std::min(seconds, 0.1f);
    distance_ += speed_ * seconds;
    speed_ = std::min(1.4f, speed_ + 0.02f * seconds);
    for (Thing& t : things_) t.y += speed_ * seconds;
    // Choc ou client au niveau du taxi (0,85 à 1,0).
    for (Thing& t : things_) {
        if (t.taken || t.lane != lane_ || t.y < 0.82f || t.y > 1.0f) continue;
        if (t.client) {
            t.taken = true;
            ++clients_;
        } else {
            over_ = true;
            running_ = false;
        }
    }
    std::erase_if(things_, [](const Thing& t) { return t.y > 1.15f || t.taken; });
    // Nouvelles voitures et nouveaux clients ; jamais les trois voies bouchées à la même hauteur.
    spawn_ -= seconds;
    if (spawn_ <= 0.0f) {
        spawn_ = std::uniform_real_distribution<float>(0.45f, 0.9f)(rng) / (speed_ / 0.45f);
        const int lane = std::uniform_int_distribution<int>(0, kLanes - 1)(rng);
        const bool client = std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) < 0.3f;
        int blocked = 0;
        for (const Thing& t : things_) blocked += !t.client && t.y < 0.25f ? 1 : 0;
        if (client || blocked < kLanes - 1) things_.push_back({lane, -0.1f, client, false});
    }
}

// ================================================================== Mots mêlés
WordTuning WordTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) throw std::runtime_error("Mots mêlés : tuning illisible " + file.string());
    WordTuning t;
    const auto root = doc.child("Words");
    t.size = root.attribute("size").as_int(t.size);
    t.words = root.attribute("words").as_int(t.words);
    for (auto th : root.children("Theme")) {
        WordList list;
        list.id = th.attribute("id").as_string();
        std::istringstream fr(th.attribute("fr").as_string()), en(th.attribute("en").as_string());
        for (std::string w; fr >> w;) list.fr.push_back(w);
        for (std::string w; en >> w;) list.en.push_back(w);
        t.themes.push_back(std::move(list));
    }
    return t;
}

std::string WordSearch::normalize(const std::string& word) {
    // Lettres accentuées du français (UTF-8 sur deux octets) ramenées à leur lettre de base.
    static const std::map<std::string, char> kAccents = {
        {"à", 'A'}, {"â", 'A'}, {"ä", 'A'}, {"é", 'E'}, {"è", 'E'}, {"ê", 'E'}, {"ë", 'E'}, {"î", 'I'}, {"ï", 'I'},
        {"ô", 'O'}, {"ö", 'O'}, {"ù", 'U'}, {"û", 'U'}, {"ü", 'U'}, {"ç", 'C'}, {"É", 'E'}, {"È", 'E'}, {"À", 'A'}};
    std::string out;
    for (size_t i = 0; i < word.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(word[i]);
        if (c >= 0x80 && i + 1 < word.size()) {
            const auto it = kAccents.find(word.substr(i, 2));
            if (it != kAccents.end()) out += it->second;
            ++i;
            continue;
        }
        if (std::isalpha(c)) out += static_cast<char>(std::toupper(c));
    }
    return out;
}

bool WordSearch::generate(const std::vector<std::string>& words, int size, int count, std::mt19937& rng) {
    size_ = size;
    grid_.assign(static_cast<size_t>(size * size), '.');
    placed_.clear();
    std::vector<std::string> pool;
    for (const auto& w : words) {
        const std::string n = normalize(w);
        if (static_cast<int>(n.size()) >= 3 && static_cast<int>(n.size()) <= size) pool.push_back(n);
    }
    std::ranges::shuffle(pool, rng);
    constexpr int kDirs[8][2] = {{0, 1}, {1, 0}, {1, 1}, {-1, 1}, {0, -1}, {-1, 0}, {-1, -1}, {1, -1}};
    std::uniform_int_distribution<int> cell(0, size - 1), dir(0, 7);
    for (const std::string& w : pool) {
        if (static_cast<int>(placed_.size()) >= count) break;
        for (int attempt = 0; attempt < 200; ++attempt) {
            const int d = dir(rng);
            const int dr = kDirs[d][0], dc = kDirs[d][1];
            const int r = cell(rng), c = cell(rng);
            const int len = static_cast<int>(w.size());
            const int er = r + dr * (len - 1), ec = c + dc * (len - 1);
            if (er < 0 || er >= size || ec < 0 || ec >= size) continue;
            bool fits = true;
            for (int k = 0; k < len && fits; ++k) {
                const char g = grid_[static_cast<size_t>((r + dr * k) * size + c + dc * k)];
                fits = g == '.' || g == w[static_cast<size_t>(k)];
            }
            if (!fits) continue;
            for (int k = 0; k < len; ++k) grid_[static_cast<size_t>((r + dr * k) * size + c + dc * k)] = w[static_cast<size_t>(k)];
            placed_.push_back({w, r, c, dr, dc, false});
            break;
        }
    }
    std::uniform_int_distribution<int> letter(0, 25);
    for (char& g : grid_) {
        if (g == '.') g = static_cast<char>('A' + letter(rng));
    }
    return !placed_.empty();
}

int WordSearch::select(int r1, int c1, int r2, int c2) {
    for (size_t i = 0; i < placed_.size(); ++i) {
        Placed& p = placed_[i];
        if (p.found) continue;
        const int len = static_cast<int>(p.word.size());
        const int er = p.r + p.dr * (len - 1), ec = p.c + p.dc * (len - 1);
        const bool forward = r1 == p.r && c1 == p.c && r2 == er && c2 == ec;
        const bool backward = r2 == p.r && c2 == p.c && r1 == er && c1 == ec;
        if (forward || backward) {
            p.found = true;
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool WordSearch::done() const {
    return !placed_.empty() && std::ranges::all_of(placed_, &Placed::found);
}

int WordSearch::foundCount() const {
    return static_cast<int>(std::ranges::count_if(placed_, &Placed::found));
}

bool WordSearch::inFound(int r, int c) const {
    for (const Placed& p : placed_) {
        if (!p.found) continue;
        for (int k = 0; k < static_cast<int>(p.word.size()); ++k) {
            if (p.r + p.dr * k == r && p.c + p.dc * k == c) return true;
        }
    }
    return false;
}

// ================================================================== défis et classements
ChallengeTuning ChallengeTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) throw std::runtime_error("Défis : tuning illisible " + file.string());
    ChallengeTuning t;
    const auto root = doc.child("Challenges");
    t.perDay = root.attribute("per_day").as_int(t.perDay);
    t.kidReward = root.attribute("kid_reward").as_llong(t.kidReward);
    for (auto c : root.children("Challenge")) {
        t.list.push_back({c.attribute("id").as_string(), c.attribute("game").as_string(), c.attribute("stat").as_string("win"),
                          c.attribute("target").as_int(1)});
    }
    return t;
}

std::vector<Challenge> dailyChallenges(const ChallengeTuning& tuning, long long day) {
    std::vector<Challenge> pool = tuning.list;
    std::mt19937 rng(static_cast<unsigned>(day * 2654435761u));
    std::ranges::shuffle(pool, rng);
    // Pas deux défis du même jeu le même jour.
    std::vector<Challenge> out;
    for (const Challenge& c : pool) {
        if (static_cast<int>(out.size()) >= tuning.perDay) break;
        if (std::ranges::any_of(out, [&](const Challenge& o) { return o.game == c.game; })) continue;
        out.push_back(c);
    }
    return out;
}

int challengeProgress(const nlohmann::json& save, long long day, const Challenge& c) {
    const auto daily = save.value("games", nlohmann::json::object()).value("daily", nlohmann::json::object());
    if (daily.value("day", 0LL) != day) return 0;
    return daily.value("progress", nlohmann::json::object()).value(c.id, 0);
}

bool challengeDone(const nlohmann::json& save, long long day, const Challenge& c) {
    return challengeProgress(save, day, c) >= c.target;
}

std::vector<std::string> recordGame(nlohmann::json& save, const ChallengeTuning& tuning, long long day, const std::string& game,
                                    bool win, int score) {
    auto& g = save["games"][game];
    if (!g.is_object()) g = nlohmann::json::object();
    g["played"] = g.value("played", 0) + 1;
    if (win) g["wins"] = g.value("wins", 0) + 1;
    g["best"] = std::max(g.value("best", 0), score);
    auto& daily = save["games"]["daily"];
    if (!daily.is_object() || daily.value("day", 0LL) != day) daily = {{"day", day}, {"progress", nlohmann::json::object()}};
    std::vector<std::string> done;
    for (const Challenge& c : dailyChallenges(tuning, day)) {
        if (c.game != game && c.game != "any") continue;
        const int before = daily["progress"].value(c.id, 0);
        if (before >= c.target) continue;
        int now = before;
        if (c.stat == "play") now = before + 1;
        else if (c.stat == "win" && win) now = before + 1;
        else if (c.stat == "score") now = std::max(before, score);
        daily["progress"][c.id] = now;
        if (now >= c.target) done.push_back(c.id);
    }
    return done;
}

std::vector<LeaderRow> leaderboard(const nlohmann::json& save, const std::string& game,
                                   const std::vector<std::pair<std::string, std::string>>& townies, int size) {
    std::vector<LeaderRow> rows;
    const auto best = save.value("games", nlohmann::json::object()).value(game, nlohmann::json::object()).value("best_by", nlohmann::json::object());
    for (auto it = best.begin(); it != best.end(); ++it) rows.push_back({it.key(), it->get<int>(), true});
    // Habitants : un score stable tiré de leur identifiant et du jeu (ordre de grandeur du jeu).
    const int scale = game == "taxi" ? 2500 : game == "quiz" ? 6 : game == "words" ? 900 : 12;
    for (const auto& [uid, name] : townies) {
        const auto h = std::hash<std::string>{}(uid + "/" + game);
        rows.push_back({name, static_cast<int>(h % static_cast<size_t>(scale + 1)), false});
    }
    std::ranges::stable_sort(rows, [](const LeaderRow& a, const LeaderRow& b) { return a.score > b.score; });
    if (static_cast<int>(rows.size()) > size) rows.resize(static_cast<size_t>(size));
    return rows;
}

} // namespace afl::game::sim

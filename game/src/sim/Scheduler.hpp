#pragma once

#include <functional>
#include <string>
#include <vector>

namespace afl::game::sim {

// Jours de la semaine (bits) : lundi = bit 0 ... dimanche = bit 6.
constexpr unsigned kMonday = 1u << 0;
constexpr unsigned kWorkWeek = 0b0011111;  // lundi -> vendredi
constexpr unsigned kEveryDay = 0b1111111;

// Événements programmés à une heure de jeu : début et fin du travail, loyers, ouverture des commerces...
// run() est appelé une fois par minute de jeu franchie (jamais par image). Chaque occurrence reçoit un
// identifiant unique (« <id>-j<jour> » ou « <id>-m<mois> ») : les systèmes s'en servent pour ne jamais
// appliquer deux fois le même événement (paiements via le registre des transactions).
class Scheduler {
public:
    using Action = std::function<void(long long minute, const std::string& occurrence)>;

    explicit Scheduler(int daysPerMonth = 30) : daysPerMonth_(daysPerMonth) {}

    // Tous les jours cochés dans weekdays, à hour:minute.
    void daily(std::string id, int hour, int minute, unsigned weekdays, Action action);
    // Chaque mois, le jour dayOfMonth (1..daysPerMonth), à hour:minute.
    void monthly(std::string id, int dayOfMonth, int hour, int minute, Action action);
    void run(long long minute) const;

private:
    struct Entry {
        std::string id;
        int minuteOfDay = 0;
        unsigned weekdays = kEveryDay;
        int dayOfMonth = 0;  // 0 : quotidien
        Action action;
    };
    std::vector<Entry> entries_;
    int daysPerMonth_;
};

} // namespace afl::game::sim

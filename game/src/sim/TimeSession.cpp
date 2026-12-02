#include <algorithm>
#include "TimeSession.hpp"

#include "Ledger.hpp"

#include <cmath>
#include <utility>

namespace afl::game::sim {

std::string TimeSession::simId(const nlohmann::json& sim) {
    return sim.value("uid", std::string());
}

TimeSession::TimeSession(nlohmann::json& save, const TimeTuning& tuning, const Careers& careers,
                         const AgingTuning& aging)
    : save_(save), tuning_(tuning), careers_(careers), aging_(aging), clock_(static_cast<long long>(tuning.startHour) * 60),
      scheduler_(tuning.daysPerMonth) {
    clock_.setTuning(tuning_);
    if (const auto time = save_.find("time"); time != save_.end() && time->is_object()) {
        clock_.fromJson(*time);
    } else {
        // Ancienne partie sans heure : elle reprend au matin de son jour enregistré.
        clock_ = GameClock((save_.value("day", 1LL) - 1) * GameClock::kMinutesPerDay + tuning_.startHour * 60LL);
        clock_.setTuning(tuning_);
    }
    // Chaque membre du foyer reçoit un identifiant stable (salaires, relations, historique).
    if (auto sims = save_.find("sims"); sims != save_.end() && sims->is_array()) {
        int next = 1;
        for (auto& sim : *sims) {
            while (true) {
                const std::string candidate = "sim-" + std::to_string(next);
                bool used = false;
                for (const auto& other : *sims) used |= other.value("uid", std::string()) == candidate;
                if (!used) break;
                ++next;
            }
            if (!sim.contains("uid")) sim["uid"] = "sim-" + std::to_string(next++);
            // Début de l'âge actuel (vieillissement) : le jour où la famille entre dans le temps du jeu.
            if (!sim.contains("age_since_day")) sim["age_since_day"] = clock_.day();
        }
    }
    // Banque : un compte par habitant (ados et adultes), de l'argent de poche pour les enfants.
    ensureAccounts(save_);
    for (const Career& career : careers_.list) {
        // Départ de la maison : le trajet avant l'heure d'embauche (même jour ; une embauche avant le trajet part à minuit).
        const int leave = std::max(0, career.startHour * 60 + career.startMinute - career.commute);
        scheduler_.daily("depart-" + career.id, leave / 60, leave % 60, career.workdays,
                         [this, &career](long long, const std::string&) { leaveForWork(career); });
        scheduler_.daily("travail-" + career.id, career.startHour, career.startMinute, career.workdays,
                         [this, &career](long long, const std::string&) { startWork(career); });
        scheduler_.daily("fin-" + career.id, career.endHour, career.endMinute, career.workdays,
                         [this, &career](long long, const std::string& occurrence) { endWork(career, occurrence); });
    }
    scheduler_.daily("anniversaires", 0, 0, kEveryDay, [this](long long, const std::string&) { growUp(); });
    scheduler_.monthly("loyer", 1, 0, 0, [this](long long, const std::string& occurrence) { chargeRent(occurrence); });
    // Paie : le dernier jour du mois à 18 h, pour les jours travaillés dans le mois.
    scheduler_.monthly("paie", tuning_.daysPerMonth, 18, 0, [this](long long, const std::string& occurrence) { payDay(occurrence); });
    store();
}

void TimeSession::setSpeed(GameSpeed speed) {
    clock_.setSpeed(speed);
    store();
}

void TimeSession::tick(double realSeconds) {
    if (clock_.update(realSeconds, [this](long long minute) { onMinute(minute); }) > 0) store();
}

void TimeSession::advanceTo(long long minute) {
    if (minute <= clock_.totalMinutes()) return;
    clock_.advance(minute - clock_.totalMinutes(), [this](long long m) { onMinute(m); });
    store();
}

void TimeSession::onMinute(long long minute) {
    scheduler_.run(minute);
    // Fin des activités périscolaires : l'élève rentre (comme une fin de classe).
    if (auto sims = save_.find("sims"); school_ && sims != save_.end()) {
        for (auto& sim : *sims) {
            if (!sim.contains("activity_until") || minute < sim.value("activity_until", 0LL)) continue;
            const std::string place = sim.value("school", nlohmann::json::object()).value("place", std::string());
            notices_.push_back({"school_end", sim.value("first_name", std::string()), sim.value("activity_grade", 0LL), place, simId(sim)});
            sim.erase("activity_until");
            sim.erase("activity_grade");
        }
    }
    if (utilities_) {
        // Factures du foyer : électricité consommée minute par minute (frigo, lumières, appareils en marche),
        // factures d'eau, échéances et taxe foncière au début de chaque journée.
        utilities_->consume(1.0 / 60.0, kwInUse_);
        const long long day = minute / GameClock::kMinutesPerDay + 1;
        if (minute % GameClock::kMinutesPerDay == 0) utilities_->onDay(day, tuning_.daysPerMonth);
        for (const auto& n : utilities_->takeNotices()) notices_.push_back({n.kind, "", n.amount});
    }
}

void TimeSession::attachBank(const BankTuning& tuning) {
    scheduler_.monthly("banque", 1, 7, 0, [this, &tuning](long long, const std::string&) {
        for (const BankNotice& n : bankMonth(save_, tuning, month())) {
            std::string who;
            for (const auto& sim : save_.value("sims", nlohmann::json::array())) {
                if (sim.value("uid", std::string()) == n.uid) who = sim.value("first_name", std::string());
            }
            notices_.push_back({n.kind, who, n.amount, {}, n.uid});
        }
    });
}

void TimeSession::attachUtilities(const UtilitiesTuning& tuning) {
    // Seulement pour une famille qui a un logement (avant d'emménager, pas de compteur).
    const auto home = save_.find("home");
    if (home == save_.end() || !home->is_object() || home->value("tenure", std::string()).empty()) return;
    utilities_ = std::make_unique<Utilities>(save_, tuning);
}

void TimeSession::store() {
    save_["time"] = clock_.toJson();
    save_["day"] = clock_.day();  // résumé des parties (« Jour 3 »)
}

std::vector<TimeSession::Notice> TimeSession::takeNotices() {
    return std::exchange(notices_, {});
}

void TimeSession::leaveForWork(const Career& career) {
    auto sims = save_.find("sims");
    if (sims == save_.end()) return;
    for (auto& sim : *sims) {
        if (sim.value("job", std::string()) != career.id || sim.value("at_work", false)) continue;
        if (!worksOn(sim, clock_.day())) continue;  // pas encore embauché, en congé ou malade
        notices_.push_back({"work_leave", sim.value("first_name", std::string()), 0, {}, sim.value("uid", std::string())});
    }
}

void TimeSession::startWork(const Career& career) {
    auto sims = save_.find("sims");
    if (sims == save_.end()) return;
    for (auto& sim : *sims) {
        if (sim.value("job", std::string()) != career.id) continue;
        if (clock_.day() < sim.value("career", nlohmann::json::object()).value("start_day", 0LL)) continue;
        if (const std::string off = dayOff(sim, clock_.day()); !off.empty()) {
            // Congé payé : la journée compte pour la paie. Arrêt maladie : non payé, et la performance baisse.
            if (off == "leave") {
                auto& worked = sim["worked"];
                if (!worked.is_object() || worked.value("month", 0LL) != month()) worked = {{"month", month()}, {"days", 0}, {"last", ""}};
                const std::string occurrence = "conge-" + std::to_string(clock_.day());
                if (worked.value("last", std::string()) != occurrence) {
                    worked["days"] = worked.value("days", 0) + 1;
                    worked["last"] = occurrence;
                }
            } else {
                auto& c = sim["career"];
                if (c.value("sick_counted", 0LL) != clock_.day()) {
                    c["sick_counted"] = clock_.day();
                    const WorkdayResult r = sickDay(sim, career, careers_.work);
                    if (r.outcome != WorkOutcome::None) workOutcome(sim, career, r);
                }
            }
            continue;
        }
        sim["at_work"] = true;
        notices_.push_back({"work_start", sim.value("first_name", std::string()), 0, {}, sim.value("uid", std::string())});
    }
}

void TimeSession::endWork(const Career& career, const std::string& occurrence) {
    auto sims = save_.find("sims");
    if (sims == save_.end()) return;
    for (auto& sim : *sims) {
        if (sim.value("job", std::string()) != career.id || !sim.value("at_work", false)) continue;
        sim["at_work"] = false;
        // Journée de travail comptée pour la paie du mois ; rejouer la même minute (rechargement) ne la compte pas deux
        // fois : la dernière journée comptée est mémorisée par son identifiant.
        auto& worked = sim["worked"];
        if (!worked.is_object() || worked.value("month", 0LL) != month()) worked = {{"month", month()}, {"days", 0}, {"last", ""}};
        if (worked.value("last", std::string()) != occurrence) {
            worked["days"] = worked.value("days", 0) + 1;
            worked["last"] = occurrence;
            notices_.push_back({"work_end", sim.value("first_name", std::string()), 0, {}, sim.value("uid", std::string())});
            const WorkdayResult r = endWorkday(sim, career, careers_.work);   // performance, promotion, avertissement
            if (r.outcome != WorkOutcome::None) workOutcome(sim, career, r);
            continue;
        }
        notices_.push_back({"work_end", sim.value("first_name", std::string()), 0, {}, sim.value("uid", std::string())});
    }
}

void TimeSession::workOutcome(const nlohmann::json& sim, const Career& career, const WorkdayResult& r) {
    const char* kind = r.outcome == WorkOutcome::Promoted ? "promoted" : r.outcome == WorkOutcome::Warned ? "work_warning" : "fired";
    notices_.push_back({kind, sim.value("first_name", std::string()), r.outcome == WorkOutcome::Promoted ? career.payAt(r.level) : 0,
                        career.id + ":" + std::to_string(r.level), sim.value("uid", std::string())});
}

void TimeSession::payDay(const std::string& occurrence) {
    auto sims = save_.find("sims");
    if (sims == save_.end()) return;
    for (auto& sim : *sims) {
        const Career* career = careers_.find(sim.value("job", std::string()));
        if (!career || career->payAt(careerLevel(sim)) <= 0) continue;
        const auto worked = sim.value("worked", nlohmann::json::object());
        const int days = worked.value("month", 0LL) == month() ? worked.value("days", 0) : 0;
        const int planned = std::max(1, career->workdaysIn(month(), tuning_.daysPerMonth));
        if (days <= 0) continue;
        // Au prorata des jours travaillés (un mois complet : le salaire entier), arrondi à 100 FCFA.
        const long long pay = std::min(days, planned) * career->payAt(careerLevel(sim)) / planned / 100 * 100;
        // Identifiant = paie du mois + personnage : jamais versée deux fois.
        const auto result = applyTransaction(
            save_, {occurrence + "-" + simId(sim), "salaire",
                    "Salaire du mois : " + career->name + " (" + sim.value("first_name", std::string()) + ")", career->place, pay,
                    simId(sim)});  // sur le compte de celui qui travaille
        if (result == LedgerResult::Applied) notices_.push_back({"salary", sim.value("first_name", std::string()), pay});
    }
}

void TimeSession::chargeRent(const std::string& occurrence) {
    auto home = save_.find("home");
    if (home == save_.end() || !home->is_object() || home->value("tenure", std::string()) != "tenant") return;
    const long long rent = home->value("rent", 0LL);
    // Le mois d'entrée est déjà payé (avance versée à l'emménagement).
    if (rent <= 0 || month() <= home->value("paid_through_month", 0LL)) return;
    // Payé par le payeur des factures (réglé dans l'appli Banque).
    const auto result = applyTransaction(save_, {occurrence, "loyer", "Loyer du mois " + std::to_string(month()),
                                                 home->value("lot", std::string()), -rent, billPayer(save_)});
    if (result == LedgerResult::Applied) {
        (*home)["paid_through_month"] = month();
        (*home)["rent_overdue"] = false;
        notices_.push_back({"rent", "", rent});
    } else if (result == LedgerResult::InsufficientFunds) {
        (*home)["rent_overdue"] = true;
        notices_.push_back({"rent_overdue", "", rent - balance(save_, billPayer(save_))});
    }
}

void TimeSession::growUp() {
    // À minuit : chaque personnage qui a passé le nombre de journées prévu dans son âge passe au suivant.
    auto sims = save_.find("sims");
    if (sims == save_.end()) return;
    const long long today = clock_.day();
    for (auto& sim : *sims) {
        const std::string age = sim.value("age", std::string("young_adult"));
        const int days = aging_.daysIn(age, lifespan_);
        const std::string next = aging_.next(age);
        if (days <= 0 || next.empty()) continue;
        if (today - sim.value("age_since_day", today) < days) continue;
        // Examens de fin de cycle en quittant l'âge (certificat d'études, baccalauréat).
        if (school_) {
            for (const ExamResult& r : takeExams(sim, *school_, age, false, today)) {
                notices_.push_back({r.passed ? "school_exam_pass" : "school_exam_fail", sim.value("first_name", std::string()),
                                    static_cast<long long>(std::lround(r.average * 10.0f)), r.exam + ":" + r.mention, simId(sim)});
            }
        }
        sim["age"] = next;
        sim["age_since_day"] = today;
        notices_.push_back({"grew_up", sim.value("first_name", std::string()), 0, next, simId(sim)});
    }
    // Habitants de la ville (PNJ) : ils vieillissent de même ; seniors depuis assez longtemps, ils s'éteignent (leur
    // poste sera repris : data/tuning/townies.xml, succession).
    auto townies = save_.find("townies");
    if (townies == save_.end() || !townies->is_array()) return;
    for (auto& t : *townies) {
        if (!t.value("alive", true)) continue;
        const std::string age = t.value("age", std::string("young_adult"));
        const long long since = t.value("age_since_day", today);
        if (const std::string next = aging_.next(age); !next.empty()) {
            const int days = aging_.daysIn(age, lifespan_);
            if (days > 0 && today - since >= days) {
                t["age"] = next;
                t["age_since_day"] = today;
            }
            continue;
        }
        if (const int end = aging_.deathAfter(lifespan_); end > 0 && today - since >= end) {
            t["alive"] = false;
            t["died_day"] = today;
            notices_.push_back({"townie_died", t.value("first_name", std::string()) + " " + t.value("last_name", std::string()), 0,
                                t.value("role", std::string()), t.value("uid", std::string())});
        }
    }
}

// ================================================================== école

void TimeSession::attachSchool(const SchoolTuning& tuning) {
    school_ = &tuning;
    for (const Establishment& e : tuning.establishments) {
        const int leave = std::max(0, e.start - e.commute);
        scheduler_.daily("ecole-depart-" + e.id, leave / 60, leave % 60, e.days,
                         [this, &e](long long, const std::string&) { leaveForSchool(e); });
        scheduler_.daily("ecole-debut-" + e.id, e.start / 60, e.start % 60, e.days,
                         [this, &e](long long, const std::string&) { startSchool(e); });
        // Fin de la classe : plus tôt les demi-journées (mercredi après-midi libre).
        if (const unsigned full = e.days & ~e.halfDays) {
            scheduler_.daily("ecole-fin-" + e.id, e.end / 60, e.end % 60, full, [this, &e](long long, const std::string&) { endSchool(e); });
        }
        if (const unsigned half = e.days & e.halfDays) {
            scheduler_.daily("ecole-demi-" + e.id, e.halfEnd / 60, e.halfEnd % 60, half,
                             [this, &e](long long, const std::string&) { endSchool(e); });
        }
    }
    scheduler_.daily("ecole-matin", 0, 5, kEveryDay, [this](long long, const std::string&) { schoolMorning(); });
    scheduler_.daily("ecole-bulletin", tuning.reportHour, 0, 1u << tuning.reportWeekday,
                     [this](long long, const std::string&) { schoolReports(); });
    scheduler_.monthly("ecole-mois", 1, 8, 30, [this](long long, const std::string& occurrence) { schoolMonth(occurrence); });
    schoolMorning();  // partie ouverte en cours de journée : inscriptions et frais à jour tout de suite
}

std::string TimeSession::feePayer(const nlohmann::json& sim, long long amount) const {
    // Un étudiant adulte paie ce qu'il peut ; sinon le payeur des factures du foyer.
    const std::string uid = simId(sim);
    const std::string age = sim.value("age", std::string());
    if ((age == "young_adult" || age == "adult") && balance(save_, uid) >= amount) return uid;
    return billPayer(save_);
}

bool TimeSession::payFees(nlohmann::json& sim, const std::vector<Fee>& fees) {
    long long due = 0;
    for (const Fee& f : fees) {
        if (!hasTransaction(save_, f.id)) due += f.amount;
    }
    if (due <= 0) return true;
    const std::string payer = feePayer(sim, due);
    if (balance(save_, payer) < due) return false;  // tout ou rien : pas de rentrée à moitié payée
    const std::string place = sim.value("school", nlohmann::json::object()).value("place", std::string());
    for (const Fee& f : fees) applyTransaction(save_, {f.id, f.kind, f.label, place, -f.amount, payer});
    notices_.push_back({"school_fees", sim.value("first_name", std::string()), due, {}, simId(sim)});
    return true;
}

void TimeSession::schoolMorning() {
    auto sims = save_.find("sims");
    if (!school_ || sims == save_.end()) return;
    const long long today = clock_.day();
    const long long year = school_->schoolYear(today);
    const bool holidayNow = school_->holiday(today);
    const bool holidayBefore = today > 1 && school_->holiday(today - 1);
    for (auto& sim : *sims) {
        const std::string name = sim.value("first_name", std::string());
        if (enrollForAge(sim, *school_, today) && enrolled(sim)) {
            notices_.push_back({"school_enrolled", name, 0, sim["school"].value("place", std::string()), simId(sim)});
        }
        // Créateur : un enfant créé en CE ou en CM, un ado en second cycle (avec sa série) : il a déjà passé ces jours
        // dans son âge.
        const std::string age = sim.value("age", std::string());
        if (sim.contains("start_level")) {
            const int days = aging_.daysIn(age, lifespan_);
            sim["age_since_day"] = sim.value("age_since_day", today) - levelStart(*school_, sim.value("start_level", std::string()), days);
            if (enrolled(sim) && sim.contains("start_series")) sim["school"]["series_wish"] = sim["start_series"];
            sim.erase("start_level");
            sim.erase("start_series");
        }
        if (!enrolled(sim)) continue;
        // Classe ou cycle du jour ; orientation en entrant au second cycle.
        if (const int days = aging_.daysIn(age, lifespan_); days > 0) {
            const std::string before = sim["school"].value("level", std::string());
            const std::string series = updateLevel(sim, *school_, today - sim.value("age_since_day", today), days);
            const std::string after = sim["school"].value("level", std::string());
            if (!before.empty() && after != before) notices_.push_back({"school_level", name, 0, after, simId(sim)});
            if (!series.empty()) notices_.push_back({"school_oriented", name, 0, series, simId(sim)});
        }
        // Examens de mi-parcours (brevet), à la moitié de l'âge.
        if (const int days = aging_.daysIn(age, lifespan_); days > 1 && today - sim.value("age_since_day", today) == days / 2) {
            for (const ExamResult& r : takeExams(sim, *school_, age, true, today)) {
                notices_.push_back({r.passed ? "school_exam_pass" : "school_exam_fail", name,
                                    static_cast<long long>(std::lround(r.average * 10.0f)), r.exam + ":" + r.mention, simId(sim)});
            }
        }
        // Frais de l'année : à la rentrée (ou à l'inscription) ; impayés : renvoyé jusqu'au paiement, retenté chaque matin.
        if (sim["school"].value("paid_year", -1000LL) != year) {
            const bool wasUnpaid = expelled(sim);
            const auto fees = yearlyFees(sim, *school_, year);
            if (payFees(sim, fees)) {
                markPaid(sim, year);
                if (wasUnpaid) notices_.push_back({"school_readmitted", name, 0, {}, simId(sim)});
            } else if (!wasUnpaid) {
                long long due = 0;
                for (const Fee& f : fees) due += f.amount;
                markUnpaid(sim, true);
                notices_.push_back({"school_unpaid", name, due, {}, simId(sim)});
            }
        }
        if (holidayNow && !holidayBefore) notices_.push_back({"school_holidays", name, 0, {}, simId(sim)});
        if (!holidayNow && holidayBefore) notices_.push_back({"school_back", name, 0, {}, simId(sim)});
    }
}

void TimeSession::schoolMonth(const std::string& occurrence) {
    auto sims = save_.find("sims");
    if (!school_ || sims == save_.end()) return;
    for (auto& sim : *sims) {
        if (!enrolled(sim)) continue;
        const auto fees = monthlyFees(sim, *school_, month());
        if (fees.empty() || payFees(sim, fees)) continue;
        // Pas assez d'argent : les options du mois sont suspendues (il rentre manger, va à pied, arrête l'activité).
        auto& s = sim["school"];
        s["canteen"] = false;
        s["bus"] = false;
        s.erase("activity");
        notices_.push_back({"school_options_cut", sim.value("first_name", std::string()), 0, occurrence, simId(sim)});
    }
}

void TimeSession::leaveForSchool(const Establishment& e) {
    auto sims = save_.find("sims");
    if (!school_ || sims == save_.end()) return;
    for (auto& sim : *sims) {
        if (!enrolled(sim) || sim["school"].value("place", std::string()) != e.id || sim.value("at_school", false)) continue;
        if (!attendsOn(sim, *school_, clock_.day())) continue;  // vacances, absent, renvoyé, ou il sèche
        notices_.push_back({"school_leave", sim.value("first_name", std::string()), 0, e.id, simId(sim)});
    }
}

void TimeSession::startSchool(const Establishment& e) {
    auto sims = save_.find("sims");
    if (!school_ || sims == save_.end()) return;
    for (auto& sim : *sims) {
        if (!enrolled(sim) || sim["school"].value("place", std::string()) != e.id) continue;
        if (!attendsOn(sim, *school_, clock_.day())) continue;
        sim["at_school"] = true;
        notices_.push_back({"school_start", sim.value("first_name", std::string()), 0, e.id, simId(sim)});
    }
}

void TimeSession::endSchool(const Establishment& e) {
    auto sims = save_.find("sims");
    if (!school_ || sims == save_.end()) return;
    const long long today = clock_.day();
    for (auto& sim : *sims) {
        if (!enrolled(sim) || sim["school"].value("place", std::string()) != e.id) continue;
        const std::string name = sim.value("first_name", std::string());
        if (absenceOn(sim, today) == "skip" && !school_->holiday(today)) {  // séché : la journée compte quand même
            skippedDay(sim, *school_, today);
            notices_.push_back({"school_skipped", name, 0, {}, simId(sim)});
            continue;
        }
        if (!sim.value("at_school", false)) continue;
        sim["at_school"] = false;
        std::vector<std::string> traits;
        for (const auto& t : sim.value("traits", nlohmann::json::array())) {
            if (t.is_string()) traits.push_back(t.get<std::string>());
        }
        const SchoolDay day = endSchoolDay(sim, *school_, traits, today);
        // Activité périscolaire (pas le soir) : il y reste après la classe, puis rentre (onMinute : activity_until).
        if (const Activity* act = e.evening ? nullptr : school_->activity(sim["school"].value("activity", std::string())); act && !sim["school"].value("unpaid", false)) {
            sim["activity_until"] = clock_.totalMinutes() + act->minutes;
            sim["activity_grade"] = static_cast<long long>(std::lround(day.grade * 10.0f));
            notices_.push_back({"school_activity", name, 0, act->id, simId(sim)});
        } else {
            notices_.push_back({"school_end", name, static_cast<long long>(std::lround(day.grade * 10.0f)), e.id, simId(sim)});
        }
        if (day.studied) {
            if (const auto r = graduate(sim, *school_, today)) {
                notices_.push_back({r->passed ? "school_degree" : "school_degree_fail", name,
                                    static_cast<long long>(std::lround(r->average * 10.0f)), r->exam + ":" + r->mention, simId(sim)});
            }
        }
    }
}

void TimeSession::schoolReports() {
    auto sims = save_.find("sims");
    if (!school_ || sims == save_.end()) return;
    for (auto& sim : *sims) {
        const auto report = weeklyReport(sim, *school_, clock_.day());
        if (!report) continue;
        const char* outcome = report->outcome == ReportOutcome::Honor ? "honor" : report->outcome == ReportOutcome::Meeting ? "meeting" : "none";
        notices_.push_back({"school_report", sim.value("first_name", std::string()), static_cast<long long>(std::lround(report->average * 10.0f)),
                            report->comment + ":" + std::to_string(report->rank) + ":" + outcome, simId(sim)});
    }
}

} // namespace afl::game::sim

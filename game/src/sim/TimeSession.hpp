#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "Aging.hpp"
#include "Careers.hpp"
#include "Banking.hpp"
#include "GameClock.hpp"
#include "Scheduler.hpp"
#include "School.hpp"
#include "Utilities.hpp"

#include <memory>

namespace afl::game::sim {

// Le temps d'une partie : l'horloge unique, le planificateur et les systèmes qui en dépendent (travail,
// loyer), branchés sur la sauvegarde. L'heure, la vitesse et l'état des personnages (au travail ou non)
// sont écrits dans la sauvegarde à chaque minute : recharger une partie reprend exactement au même point.
// Tous les paiements passent par le registre des transactions, avec l'identifiant de l'événement :
// un salaire ou un loyer n'est jamais versé ni prélevé deux fois, même si une minute est rejouée.
class TimeSession {
public:
    TimeSession(nlohmann::json& save, const TimeTuning& tuning, const Careers& careers, const AgingTuning& aging);

    void setNormalRate(double minutesPerRealSecond) { clock_.setNormalRate(minutesPerRealSecond); }
    void setSpeed(GameSpeed speed);
    void setBoost(double multiplier) { clock_.setBoost(multiplier); }  // tout le foyer dort
    // Durée de vie (options) : short, normal, long, off.
    void setLifespan(std::string lifespan) { lifespan_ = std::move(lifespan); }
    // Temps réel écoulé depuis la dernière image.
    void tick(double realSeconds);
    // Saute jusqu'à une minute de jeu (trajet en taxi...) en franchissant toutes les minutes intermédiaires.
    void advanceTo(long long minute);
    const GameClock& clock() const { return clock_; }
    long long month() const { return monthOf(clock_.day(), tuning_.daysPerMonth); }
    int dayOfMonth() const { return sim::dayOfMonth(clock_.day(), tuning_.daysPerMonth); }
    int daysPerMonth() const { return tuning_.daysPerMonth; }

    // Ce qui s'est passé (affiché en bulles par l'écran) : salaire versé, loyer payé ou impayé...
    struct Notice {
        std::string kind;  // « salary », « rent », « rent_overdue », « work_start », « grew_up »
        std::string who;   // prénom du personnage concerné (vide pour le foyer)
        long long amount = 0;
        std::string detail;  // nouvel âge (grew_up)
        std::string uid;     // identifiant du personnage (work_leave, work_start, work_end)
    };
    std::vector<Notice> takeNotices();

    // Identifiant stable d'un membre du foyer (créé à la première ouverture de la partie).
    static std::string simId(const nlohmann::json& sim);

    // Factures du foyer (électricité prépayée, eau, taxe foncière) : branchées sur l'horloge, elles avancent même
    // loin de la maison. kwInUse : appareils en marche (mode vie) ; useWater : litres consommés.
    void attachUtilities(const UtilitiesTuning& tuning);
    Utilities* utilities() { return utilities_.get(); }
    // Banque (épargne, crédits) : intérêts et mensualités le 1er du mois à 7 h (annonces interest, loan_*).
    void attachBank(const BankTuning& tuning);
    // École, collège, université : départs, classe, bulletins du vendredi, examens, frais (annonces school_*).
    void attachSchool(const SchoolTuning& tuning);
    const SchoolTuning* school() const { return school_; }
    void setKwInUse(double kw) { kwInUse_ = kw; }
    void useWater(double liters) {
        if (utilities_) utilities_->useWater(liters);
    }

private:
    void onMinute(long long minute);
    void store();
    void leaveForWork(const Career& career);
    void startWork(const Career& career);
    void endWork(const Career& career, const std::string& occurrence);
    void chargeRent(const std::string& occurrence);
    void payDay(const std::string& occurrence);
    // Promotion, avertissement ou licenciement : une annonce (detail = « <métier>:<échelon> », amount = nouveau salaire).
    void workOutcome(const nlohmann::json& sim, const Career& career, const WorkdayResult& r);  // salaire du mois, dernier jour à 18 h
    void growUp();
    // École (attachSchool).
    void leaveForSchool(const Establishment& e);
    void startSchool(const Establishment& e);
    void endSchool(const Establishment& e);
    void schoolMorning();  // inscriptions, examens de mi-parcours, vacances, frais de l'année (relances)
    void schoolReports();
    void schoolMonth(const std::string& occurrence);
    bool payFees(nlohmann::json& sim, const std::vector<Fee>& fees);
    std::string feePayer(const nlohmann::json& sim, long long amount) const;
    const SchoolTuning* school_ = nullptr;

    nlohmann::json& save_;
    TimeTuning tuning_;
    const Careers& careers_;
    const AgingTuning& aging_;
    std::string lifespan_ = "normal";
    GameClock clock_;
    Scheduler scheduler_;
    std::vector<Notice> notices_;
    std::unique_ptr<Utilities> utilities_;
    double kwInUse_ = 0.0;
};

} // namespace afl::game::sim

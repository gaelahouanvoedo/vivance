#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "Careers.hpp"
#include "School.hpp"
#include "Ventures.hpp"

namespace afl::game::sim {

// Recrutement (appli Emploi, façon réseau professionnel) : on postule à une offre, le recruteur répond quelques heures plus
// tard (aux heures de bureau). Il embauche si l'on a les compétences exigées par le métier (careers.xml requires), ou un
// diplôme / certificat du domaine ; sinon il refuse en disant ce qui manque. Les compétences s'acquièrent dans l'appli Cours
// (certificats, sim/Ventures) et à l'université (licence le jour, cours du soir pour les adultes, sim/School).
// État : save["sims"][i]["applications"] = [{career, sent, answer, status: pending|accepted|rejected|withdrawn, level, gaps}].

struct SkillGap {
    std::string skill;
    int need = 0;
    int have = 0;
};

// Ce que vaut un personnage pour un métier.
struct Assessment {
    bool qualified = false;
    int startLevel = 0;              // échelon d'arrivée (certificat / formation : 2e, licence : 3e), borné par le métier
    std::string via;                 // ce qui le qualifie : « skills », « certificate », « training », « degree » ou « open »
    std::vector<SkillGap> gaps;      // compétences exigées, avec son niveau (manquantes si qualified est faux)
};
Assessment assess(const nlohmann::json& member, const Career& career, const SchoolTuning& school, const CourseTuning& courses);

enum class ApplyResult { Sent, AlreadyPending, AlreadyEmployed, NotAdmitted };
// Envoie une candidature (minute de jeu now) ; la réponse est fixée maintenant (entre answerMin et answerMax heures, ramenée
// aux heures de bureau), le verdict sera rendu à ce moment-là d'après ce qu'il vaut alors.
ApplyResult sendApplication(nlohmann::json& member, const Career& career, const HiringTuning& hiring, long long now);
// Candidature en attente pour ce métier ?
bool pendingFor(const nlohmann::json& member, const std::string& career);

struct Answer {
    std::string uid;
    std::string name;
    std::string career;
    bool accepted = false;
    int startLevel = 0;
    std::vector<SkillGap> gaps;
};
// Réponses arrivées à la minute now (une par candidature, une seule fois). Une embauche retire les autres candidatures du
// même personnage. L'appelant fait l'embauche (sim::hire, échelon startLevel) et prévient le joueur.
std::vector<Answer> dueAnswers(nlohmann::json& save, const Careers& careers, const SchoolTuning& school, const CourseTuning& courses,
                               long long now);

// Minute (depuis le début du jeu) de la réponse à une candidature envoyée à now.
long long answerTime(const HiringTuning& hiring, long long now, const std::string& seed);

} // namespace afl::game::sim

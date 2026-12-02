#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// eGov, le portail des démarches de Lilas-sur-Mer (data/tuning/egov.xml ; sur le modèle d'un vrai portail de service
// public) : un catalogue de démarches par thème, chacune avec ses frais, son délai de traitement et ses conditions ; une
// demande reçoit un numéro de dossier, passe « déposée » puis « en traitement », et le document est délivré à l'heure
// dite (numéro, date, validité). Les documents servent ailleurs : carte d'identité exigée pour un crédit Monéo, pour
// ouvrir un compte Blink et pour immatriculer une entreprise. Logique pure, testée (game/tests/apps_test.cpp).
// État : save["egov"] = {next (compteur des numéros), requests [{no, uid, proc, submitted, ready_at, state}],
// docs {uid: {doc: {no, issued_day, expires_day}}}} ; la carte d'identité et le certificat de résidence sont aussi
// inscrits là où Monéo les lit (save["bank"][uid]["docs"]).

struct Procedure {
    std::string id, theme, icon, doc;   // doc : document délivré
    long long fee = 0;                  // centièmes d'ance
    int hours = 24;                     // délai de traitement (heures de jeu)
    std::vector<std::string> ages;      // âges qui peuvent la demander
    std::string needsDoc;               // document exigé avant (carte d'identité : l'acte de naissance)
    std::string condition;              // « home » (avoir un logement), « married » (être marié)
    int validDays = 0;                  // 0 : sans limite
};

struct EGovTuning {
    std::string prefix = "LSM";
    std::vector<Procedure> procedures;
    const Procedure* procedure(const std::string& id) const;
    const Procedure* forDocument(const std::string& doc) const;
    static EGovTuning load(const std::filesystem::path& file);
};

// Ce qu'il faut savoir du demandeur (le jeu le calcule : logement, mariage).
struct Applicant {
    std::string uid, age;
    bool hasHome = false;
    bool married = false;
};

enum class RequestResult { Submitted, AlreadyValid, AlreadyPending, WrongAge, NeedsDocument, NeedsHome, NotMarried, InsufficientFunds, Unknown };
// Dépôt d'une demande : conditions vérifiées, frais payés par le demandeur (registre), numéro de dossier.
// payer : qui paie les frais (vide : le demandeur ; un enfant n'a pas de compte, un adulte paie pour lui).
RequestResult submitRequest(nlohmann::json& save, const EGovTuning& tuning, const Applicant& who, const std::string& proc,
                            long long minute, const std::string& payer = {});
// Les demandes arrivées à échéance sont traitées : le document est délivré. Retourne les demandes délivrées ({no, uid, proc}).
std::vector<nlohmann::json> processRequests(nlohmann::json& save, const EGovTuning& tuning, long long minute);
// État d'une demande pour l'affichage : submitted (moins d'une heure), processing, ready.
std::string requestState(const nlohmann::json& request, long long minute);
// Document en cours de validité (délivré et pas expiré).
bool hasDocument(const nlohmann::json& save, const std::string& uid, const std::string& doc, long long day);
nlohmann::json documentOf(const nlohmann::json& save, const std::string& uid, const std::string& doc);
// Documents demandés autrefois dans Monéo (avant eGov) : repris avec un numéro.
void importBankDocuments(nlohmann::json& save, const EGovTuning& tuning);

} // namespace afl::game::sim

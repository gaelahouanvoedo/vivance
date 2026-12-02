// Applis du téléphone (suite) : Bourse, Contacts, Livraison, Guide, Personnel de maison, Mon entreprise, Formations,
// Fortunes de Lilas, Voitures. Logique pure dans sim/ (StockMarket, Household, Ventures), ici l'interface et
// l'horloge (tickLife : cours, paie du personnel, assurances, livraisons, ventes des entreprises).
#include "Game.hpp"
#include "IconText.hpp"
#include "SaveSystem.hpp"
#include "Screens.hpp"
#include "build/BuildCatalog.hpp"
#include "cas/NameBank.hpp"
#include "i18n/Localization.hpp"
#include "i18n/WorldText.hpp"
#include "live/LiveMode.hpp"
#include "sim/CityCouples.hpp"
#include "sim/Banking.hpp"
#include "sim/Ledger.hpp"
#include "sim/MiniGames.hpp"
#include "sim/WorldLife.hpp"
#include "world/NeighborhoodView.hpp"
#include "UiEvents.hpp"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <cmath>
#include <fstream>
#include <random>
#include <sstream>

#include <RmlUi/Core.h>

#define AFL_EVENT [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)

namespace afl::game {
namespace {

std::string arg(const Rml::VariantList& args, size_t i) {
    return args.size() > i ? args[i].Get<std::string>() : std::string();
}
std::string pct(double ratio) {
    return std::to_string(static_cast<int>(std::clamp(ratio, 0.0, 1.0) * 100.0)) + "%";
}
std::string signedPercent(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%+.2f %%", v * 100.0);
    std::string s = buf;
    std::ranges::replace(s, '.', ',');
    return s;
}
std::string dpText(double v) {
    return std::to_string(static_cast<int>(std::lround(v))) + "dp";
}
std::string lower(const std::string& text) {
    // Minuscules sans accents (comparaisons de la recherche).
    std::string n = sim::WordSearch::normalize(text);
    std::string out;
    for (const char c : n) out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}
// Markdown du guide -> texte affichable (gras, liens, code retirés).
std::string plain(std::string s) {
    for (const char* m : {"**", "`"}) {
        for (size_t p; (p = s.find(m)) != std::string::npos;) s.erase(p, std::strlen(m));
    }
    for (size_t open; (open = s.find('[')) != std::string::npos;) {
        const size_t close = s.find("](", open);
        const size_t end = close == std::string::npos ? std::string::npos : s.find(')', close);
        if (end == std::string::npos) break;
        s = s.substr(0, open) + s.substr(open + 1, close - open - 1) + s.substr(end + 1);
    }
    return s;
}
// Prénom d'une personne de la ville qui n'a pas de fiche (personnel proposé, livreur) : tiré de la banque de noms
// (data/tuning/names.xml), toujours le même pour la même clé.
std::string bankFirstName(const std::filesystem::path& root, const std::string& key) {
    static const cas::NameBank names(root);
    const auto seed = std::hash<std::string>{}(key);
    std::mt19937 rng(static_cast<uint32_t>(seed));
    return names.firstName(seed % 2 == 0 ? "F" : "M", rng);
}
const char* kCarColors[] = {"#F8F1E9", "#392C43", "#A77BC4", "#E87BB0", "#6FB7E0", "#5DBB7E", "#F2C94C", "#D9534F"};
// Sujets du guide : chapitres de data/guide/<langue>/.
struct GuideTopic {
    const char* id;
    const char* icon;
    std::vector<const char*> files;
};
const std::vector<GuideTopic>& guideTopics() {
    static const std::vector<GuideTopic> kTopics = {
        {"start", "e6a2", {"01-bien-demarrer", "02-creer-sa-famille"}},
        {"money", "e588", {"04-argent", "12-le-telephone"}},
        {"work", "e0ee", {"10-le-temps", "12-le-telephone"}},
        {"home", "e2c4", {"03-choisir-son-logement", "05-construire-et-meubler"}},
        {"life", "e2a8", {"11-le-mode-vie", "13-l-ecole"}},
        {"phone", "e1e0", {"12-le-telephone"}},
        {"city", "e102", {"06-sortir-en-ville", "07-lilas-sur-mer"}},
        {"other", "e3e8", {"09-questions-frequentes", "08-options-et-sauvegardes"}},
    };
    return kTopics;
}
} // namespace

// ================================================================== liaisons
void LotScreen::bindMoreApps(Rml::DataModelConstructor& model) {
    if (auto s = model.RegisterStruct<StockRow>()) {
        s.RegisterMember("id", &StockRow::id);
        s.RegisterMember("ticker", &StockRow::ticker);
        s.RegisterMember("name", &StockRow::name);
        s.RegisterMember("sector", &StockRow::sector);
        s.RegisterMember("price", &StockRow::price);
        s.RegisterMember("change", &StockRow::change);
        s.RegisterMember("color", &StockRow::color);
        s.RegisterMember("h1", &StockRow::h1);
        s.RegisterMember("h2", &StockRow::h2);
        s.RegisterMember("h3", &StockRow::h3);
        s.RegisterMember("h4", &StockRow::h4);
        s.RegisterMember("h5", &StockRow::h5);
        s.RegisterMember("h6", &StockRow::h6);
        s.RegisterMember("h7", &StockRow::h7);
        s.RegisterMember("h8", &StockRow::h8);
        s.RegisterMember("up", &StockRow::up);
    }
    model.RegisterArray<std::vector<StockRow>>();
    model.Bind("stock_rows", &stockRows_);
    model.Bind("app_tab", &appTab_);
    model.Bind("app_sel", &appSel_);
    model.Bind("app_search", &appSearch_);
    model.Bind("app_title", &appTitle_);
    model.Bind("app_sub", &appSub_);
    model.Bind("app_value", &appValue_);
    model.Bind("app_value2", &appValue2_);
    model.Bind("app_note", &appNote_);
    model.Bind("app_color", &appColor_);
    model.Bind("app_width", &appWidth_);
    model.Bind("app_flag", &appFlag_);
    model.Bind("app_flag2", &appFlag2_);
    model.Bind("blink_installed", &blinkInstalled_);
    model.Bind("app_rows", &appRows_);
    model.Bind("app_rows2", &appRows2_);
    model.Bind("app_rows3", &appRows3_);
    model.Bind("app_chart", &appChart_);
    model.Bind("app_chips", &appChips_);
    model.Bind("app_chips2", &appChips2_);
    model.Bind("app_chips3", &appChips3_);
    model.Bind("course_phase", &coursePhase_);
    model.Bind("life_a", &lifeA_);
    model.Bind("life_b", &lifeB_);
    model.Bind("life_c", &lifeC_);
    model.Bind("life_width", &lifeWidth_);
    // Toutes les actions de ces applis : more(action, argument) ; l'appli ouverte décide.
    model.BindEventCallback("more", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& args) {
        // Recherche tapée : le texte de l'événement (la variable liée app_search n'est mise à jour qu'après).
        if (arg(args, 0) == "search") {
            if (const auto typed = ui::changedValue(event)) appSearch_ = *typed;
        }
        moreAction(arg(args, 0), arg(args, 1));
    });
}

bool LotScreen::hasHomeLot() const {
    return save_.contains("home") && save_["home"].is_object() && !save_["home"].value("tenure", std::string()).empty();
}

long long LotScreen::personWorth(const std::string& uid) const {
    // Fortune d'un membre : comptes, épargne, objectifs, actions, entreprises, moins les dettes ; le payeur des factures
    // porte aussi la maison possédée et les voitures ; les terrains vont à celui qui les a achetés.
    long long w = sim::balance(save_, uid) + sim::savings(save_, uid) + sim::goalsTotal(save_, uid) - sim::debt(save_, uid) -
                  sim::mortgageLeft(save_, uid) +
                  sim::portfolioValue(save_, stockTuning_, uid) + sim::blinkWorth(save_, blinkTuning_, uid);
    if (time_ && city_) {
        const auto& lots = city_->neighborhood().lots;
        if (uid == sim::billPayer(save_)) {
            const auto home = save_.value("home", nlohmann::json::object());
            if (home.value("tenure", std::string()) == "owner") {
                if (const auto it = std::ranges::find(lots, home.value("lot", std::string()), &world::Lot::id); it != lots.end()) w += it->price;
            }
            w += sim::carsValue(save_, householdTuning_, time_->month());
        }
        for (const auto& p : save_.value("properties", nlohmann::json::array())) {
            if (p.value("owner", std::string()) != uid) continue;
            if (const auto it = std::ranges::find(lots, p.value("lot", std::string()), &world::Lot::id); it != lots.end()) {
                w += game_.economy().landValue(it->price, time_->month());
            }
        }
    }
    return w;
}

// ================================================================== horloge des applis
void LotScreen::tickLife() {
    if (!time_ || !live_) return;
    tickRecruiting();   // réponses des recruteurs (appli Emploi)
    tickWorldLife();    // la ville vit (famille restée ailleurs, habitants)
    tickRelations();    // invitations des amis, rendez-vous, conjoint inquiet
    tickShifts();       // travail sur place : prise de poste, demandes du service
    sim::updateBlink(save_, blinkTuning_, time_->clock().totalMinutes() / 60, time_->daysPerMonth());   // cryptos, intérêts
    tickEGov();         // démarches eGov arrivées à échéance : documents délivrés
    schoolVisit();      // convocation des parents : honorée quand un parent est à l'école
    const long long now = time_->clock().totalMinutes();
    const long long day = time_->clock().day();
    const int hour = time_->clock().hour();
    // Livraisons arrivées (chaque minute) : plats au frigo de la maison, paniers dans la réserve.
    const auto arrived = sim::takeArrived(save_, now);
    const std::string homeLot = hasHomeLot() ? save_["home"].value("lot", std::string()) : std::string();
    for (const auto& o : arrived) {
        if (lotId_ == homeLot) startDelivery(o);
        else handOver(o);
    }
    const long long hourIndex = now / 60;
    if (hourIndex == lifeHour_) {
        if (!arrived.empty() && phoneOpen_ && phoneApp_ == "food") refreshMoreApp();
        return;
    }
    lifeHour_ = hourIndex;
    // Bourse : les cours de l'heure ; dividendes du trimestre.
    sim::updatePrices(save_, stockTuning_, hourIndex, time_->daysPerMonth());
    // Faillites du jour : Agora en parle ; un membre de la famille actionnaire perd ses titres.
    if (save_.contains("stocks") && save_["stocks"].contains("failures") && save_["stocks"]["failures"].is_array()) {
        for (const auto& f : save_["stocks"]["failures"]) {
            const std::string id = f.value("id", std::string());
            const std::string owner = f.value("owner", std::string());
            reportNews("company_bankrupt", {{"id", id + ":" + std::to_string(f.value("day", 0LL))}, {"company", i18n::tr("stock." + id + ".name")},
                                            {"owner", owner.empty() ? i18n::tr("news.none") : sim::residentName(save_, owner)}});
            for (const auto& [uid, value] : f.value("lost", nlohmann::json::object()).items()) {
                say(i18n::tr("stocks.bankrupt_lost", {{"name", familyName(uid)}, {"company", i18n::tr("stock." + id + ".name")},
                                                      {"amount", game_.economy().format(value.get<long long>())}}));
            }
        }
        save_["stocks"].erase("failures");
    }
    const long long month = time_->month();
    if (lastDividendMonth_ != month) {
        lastDividendMonth_ = month;
        if (const long long d = sim::payDividends(save_, stockTuning_, month, time_->clock().day(), time_->daysPerMonth()); d > 0) {
            say(i18n::tr("stocks.dividends", {{"amount", game_.economy().format(d)}}));
        }
        // Obligations : coupons du mois, remboursements à l'échéance, défauts d'un émetteur sans trésorerie.
        for (const auto& e : sim::payBonds(save_, stockTuning_, month)) {
            const std::string issuer = stockTuning_.bond(e.id) ? stockTuning_.bond(e.id)->issuer : std::string();
            say(i18n::tr("bonds.toast." + e.kind, {{"amount", game_.economy().format(e.amount)},
                                                    {"issuer", issuer == "ville" ? i18n::tr("bonds.city") : i18n::tr("stock." + issuer + ".name")}}));
        }
    }
    const std::string payer = sim::billPayer(save_);
    // Assurance des voitures, le mois venu.
    sim::payInsurance(save_, householdTuning_, month, payer);
    auto& done = save_["staff_day"];   // (relevés du jour : classement des fortunes)
    if (!done.is_object() || done.value("day", 0LL) != day) done = {{"day", day}};
    // Fortunes : dans le top 10 de la ville (une fois par jour).
    if (hour == 18 && done.value("fortune", false) == false) {
        done["fortune"] = true;
        moreAction("_fortune_check", "");
    }
    tickLifeApps();
    if (phoneOpen_) refreshMoreApp();
}

// ================================================================== actions
void LotScreen::moreAction(const std::string& action, const std::string& a) {
    if (!time_ || !live_) return;
    if (phoneApp_ == "agora") {   // Agora : seulement les onglets (NewsApp.cpp)
        if (action == "tab") appTab_ = a;
        refreshNews();
        return;
    }
    if (phoneApp_ == "egov" && action != "tab") {   // eGov : démarches (EGovApp.cpp)
        egovAction(action, a);
        return;
    }
    if ((phoneApp_ == "blink" || phoneApp_ == "store") && action != "tab") {   // BlinkApp.cpp
        blinkAction(action, a);
        return;
    }
    if (isSchoolApp(phoneApp_) && action != "tab") {  // applis École, Collège, Université (SchoolApp.cpp)
        schoolAction(action, a);
        return;
    }
    const auto& eco = game_.economy();
    const std::string me = actorUid();
    const std::string myName = live_->name(live_->selected());
    auto& member = save_["sims"][live_->member(live_->selected())];
    const std::string age = member.value("age", std::string("adult"));
    const long long now = time_->clock().totalMinutes();
    const long long day = time_->clock().day();
    const long long month = time_->month();
    const int hour = time_->clock().hour();
    const i18n::Params who{{"name", myName}};
    bool persist = true;
    if (action == "tab") {
        appTab_ = a;
        appSel_.clear();
        persist = false;
    } else if (action == "sel") {
        appSel_ = a;
        persist = false;
    } else if (action == "search") {
        persist = false;
        if (phoneApp_ == "guide") appTab_ = appSearch_.size() >= 2 ? "search" : "topics";
    } else if (action == "_fortune_check") {
        // Classement du soir : humeur « Dans le top 10 » ou « Premier de Lilas ».
        std::vector<sim::FortuneRow> rows;
        for (const auto& m : save_.value("sims", nlohmann::json::array())) rows.push_back({m.value("uid", std::string()), m.value("first_name", std::string()), {}, {}, personWorth(m.value("uid", std::string())), 1, true});
        for (const auto& t : save_.value("townies", nlohmann::json::array())) {
            if (t.value("alive", true)) rows.push_back({t.value("uid", std::string()), {}, {}, {}, sim::residentWorth(t), 1, false});
        }
        for (const auto& p : save_.value("world", nlohmann::json::object()).value("people", nlohmann::json::array())) {
            rows.push_back({p.value("uid", std::string()), {}, {}, {}, sim::residentWorth(p), 1, false});
        }
        rows = sim::rankFortunes(rows);
        // Photo du soir : la variation affichée par Utajiri se compte depuis ce relevé.
        nlohmann::json snapshot = nlohmann::json::object();
        for (const auto& r : rows) snapshot[r.uid] = r.worth;
        save_["fortunes_prev"] = std::move(snapshot);
        for (size_t i = 0; i < rows.size() && i < 10; ++i) {
            if (rows[i].family) live_->addMoodlet(i == 0 ? "richest" : "top_ten", rows[i].name);
        }
        return;
    }
    else if (phoneApp_ == "health" || phoneApp_ == "dating" || phoneApp_ == "realty" || phoneApp_ == "taxi" || phoneApp_ == "weather" || phoneApp_ == "services") {
        lifeAction(action, a);
        return;
    }
    // ---------------------------------------------------------- Guide
    else if (phoneApp_ == "guide") {
        persist = false;
        if (action == "pick" && appTab_ == "topics") {
            guideTopic_ = a;
            appTab_ = "topic";
        } else if (action == "pick" || action == "chapter") {
            appSel_ = a;
            appTab_ = "chapter";
        }
    }
    // ---------------------------------------------------------- Bourse
    else if (phoneApp_ == "stocks") {
        const bool allowed = sim::accountKind(age) == sim::AccountKind::Bank && age != "teen";
        if (action == "amount") {
            stockAmount_ = static_cast<size_t>(std::stoul(a));
            persist = false;
        } else if (action == "period") {
            stockPeriod_ = a;
            persist = false;
        } else if (!allowed) {
            say(i18n::tr("stocks.adults_only", who));
            return;
        } else if (action == "buy" && !stockTuning_.amounts.empty()) {
            const long long amount = stockTuning_.amounts[stockAmount_ % stockTuning_.amounts.size()];
            const auto r = sim::buy(save_, stockTuning_, me, appSel_, amount, sim::newTransactionId("achat_action"));
            say(i18n::tr(r == sim::TradeResult::Done ? "stocks.bought" : "phone.not_enough",
                         {{"name", myName}, {"amount", eco.format(amount)}, {"company", i18n::tr("stock." + appSel_ + ".name")}}));
        } else if (action == "sell") {
            const auto r = sim::sell(save_, stockTuning_, me, appSel_, a == "half" ? 0.5 : 1.0, sim::newTransactionId("vente_action"));
            if (r == sim::TradeResult::Done) say(i18n::tr("stocks.sold", {{"name", myName}, {"company", i18n::tr("stock." + appSel_ + ".name")}}));
        } else if (action == "bond_buy") {   // une obligation au nominal
            const auto r = sim::buyBond(save_, stockTuning_, me, a, 1, time_->month(), sim::newTransactionId("achat_obligation"));
            const sim::BondIssue* b = stockTuning_.bond(a);
            say(i18n::tr(r == sim::TradeResult::Done ? "bonds.bought" : "phone.not_enough",
                         {{"name", myName}, {"amount", eco.format(b ? b->nominal : 0)}}));
        } else if (action == "bond_sell") {
            if (sim::sellBond(save_, stockTuning_, me, static_cast<size_t>(std::stoul(a)), sim::newTransactionId("vente_obligation")) == sim::TradeResult::Done) {
                say(i18n::tr("bonds.sold", {{"name", myName}}));
            }
        }
    }
    // ---------------------------------------------------------- Contacts
    else if (phoneApp_ == "contacts") {
        std::string name;
        float friendship = 0.0f;
        bool family = false;
        for (const auto& c : contactsOf(me, hour)) {
            if (c.uid == a) {
                name = c.name;
                family = c.role.empty();
            }
        }
        if (const sim::Bond* b = live_->social().find(me, a)) friendship = b->friendship;
        if (action == "star") {
            auto& fav = save_["contacts_fav"][me];
            if (!fav.is_array()) fav = nlohmann::json::array();
            const auto it = std::ranges::find(fav, nlohmann::json(a));
            if (it != fav.end()) fav.erase(it);
            else fav.push_back(a);
        } else if (action == "write") {
            chatContact_ = a;
            phoneApp_ = "chat";
            refreshPhone();
            return;
        } else if (action == "call") {
            // La famille décroche, sauf en dormant, au travail ou en classe ; un habitant dort la nuit, et répond selon
            // votre amitié.
            const bool night = hour < 7 || hour >= 22;
            std::string busy;   // « asleep », « at_work »
            if (family) {
                for (size_t i = 0; i < live_->count(); ++i) {
                    if (live_->uid(i) != a) continue;
                    if (live_->activity(i) == "sleep" || live_->activity(i) == "nap") busy = "asleep";
                    else if (live_->isAway(a) && live_->awayFor(i) != "outing") busy = "at_work";
                }
            }
            const bool answers = busy.empty() && (family || (!night && (friendship >= 10.0f || std::uniform_real_distribution<float>(0.0f, 1.0f)(msgRng_) < 0.5f)));
            if (!answers) {
                say(i18n::tr(busy == "at_work" ? "contacts.at_work" : busy == "asleep" || night ? "contacts.asleep" : "contacts.missed", {{"name", name}}));
            } else if (live_->startAnywhere("phone_call", name)) {
                if (!family) live_->befriend(me, a, 2.0f);
                phoneOpen_ = false;
                phoneApp_.clear();
            } else {
                say(i18n::tr("live.toast.queue_full"));
            }
        } else if (action == "invite") {
            // Un habitant invité vient vraiment à la maison (sim/WorldLife : il s'y rend) ; le personnel des lieux
            // travaille, il ne peut pas venir.
            const bool resident = sim::worldPerson(save_, a) != nullptr;
            const bool ok = !family && resident && hasHomeLot() && hour >= 9 && hour < 21 && friendship >= 30.0f;
            say(i18n::tr(ok ? "contacts.invite_coming" : !resident && !family ? "contacts.invite_busy" : "contacts.invite_no", {{"name", name}}));
            if (ok) {
                live_->befriend(me, a, 1.0f);
                meetAt(a, save_["home"].value("lot", std::string()), time_->clock().totalMinutes() + 30, 180);
            }
        } else {
            persist = false;
        }
    }
    // ---------------------------------------------------------- Livraison
    else if (phoneApp_ == "food" && action == "order") {
        if (!hasHomeLot()) {
            say(i18n::tr("food.no_home"));
            return;
        }
        const sim::DeliveryItem* item = householdTuning_.item(a);
        const auto r = sim::placeOrder(save_, householdTuning_, a, me, now, sim::newTransactionId("livraison"));
        if (r == sim::OrderResult::Ordered && item) {
            say(i18n::tr("food.ordered", {{"item", i18n::tr("delivery." + a)}, {"minutes", std::to_string(item->minutes)}}));
            appTab_ = "orders";
        } else {
            say(i18n::tr("phone.not_enough", who));
        }
    }
    // ---------------------------------------------------------- Formations
    else if (phoneApp_ == "courses") {
        const sim::Course* course = courseTuning_.find(action == "open" ? a : courseOpen_);
        if (action == "open" && course) {
            if (age == "baby" || age == "child") {
                say(i18n::tr("courses.too_young", who));
                return;
            }
            if (sim::certified(member, course->id)) {
                say(i18n::tr("courses.already", who));
                return;
            }
            if (sim::lessonsToday(member, day) >= courseTuning_.perDay) {
                say(i18n::tr("courses.limit", who));
                return;
            }
            if (sim::applyTransaction(save_, {sim::newTransactionId("formation"), "formation", "Cours : " + course->id, course->id, -course->price, me}) !=
                sim::LedgerResult::Applied) {
                say(i18n::tr("phone.not_enough", who));
                return;
            }
            live_->startAnywhere("take_course", "");
            courseOpen_ = course->id;
            courseQuiz_ = sim::lessonQuiz(courseTuning_, *course, msgRng_);
            coursePhase_ = "notes";
        } else if (action == "quiz") {
            coursePhase_ = "quiz";
            courseIndex_ = 0;
            courseScore_ = 0;
            courseAnswered_ = -1;
            std::ranges::shuffle(courseOrder_, msgRng_);
        } else if (action == "answer" && courseAnswered_ < 0) {
            courseAnswered_ = std::stoi(a);
            if (courseOrder_[static_cast<size_t>(courseAnswered_)] == 1) ++courseScore_;
        } else if (action == "next" && course) {
            courseAnswered_ = -1;
            std::ranges::shuffle(courseOrder_, msgRng_);
            if (++courseIndex_ >= courseQuiz_.size()) {
                const auto r = sim::finishLesson(member, courseTuning_, *course, courseScore_, day);
                coursePhase_ = "result";
                appNote_ = i18n::tr(r == sim::LessonResult::Certified ? "courses.certified" : r == sim::LessonResult::Passed ? "courses.passed" : "courses.failed",
                                    {{"name", myName}, {"score", std::to_string(courseScore_)}, {"total", std::to_string(courseQuiz_.size())},
                                     {"course", i18n::tr("course." + course->id + ".name")}});
                if (r == sim::LessonResult::Certified) {
                    live_->addMoodlet("graduated", myName);
                    palabreEvent(me, "graduated", nlohmann::json::object(), 1.0f);
                    // Coup de pouce de carrière : +20 de performance si l'on exerce déjà ce métier.
                    if (!course->career.empty() && member.value("job", std::string()) == course->career) {
                        member["career"]["performance"] = std::min(careers_.work.promoteAt - 1.0f, member["career"].value("performance", 0.0f) + 20.0f);
                    }
                }
            }
        } else if (action == "done") {
            coursePhase_.clear();
        }
    }
    // ---------------------------------------------------------- Voitures
    else if (phoneApp_ == "cars") {
        if (action == "filter") {
            carFilter_ = a;
            persist = false;
        } else if (action == "color") {
            carColor_ = a;
            persist = false;
        } else if (action == "buy") {
            const sim::CarModel* model = householdTuning_.car(appSel_);
            const auto r = sim::buyCar(save_, householdTuning_, appSel_, model ? model->color : std::string(kCarColors[0]), me, month,
                                       sim::newTransactionId("voiture"));
            if (r == sim::CarResult::Done) {
                say(i18n::tr("cars.bought", {{"name", myName}, {"car", i18n::tr("car." + appSel_ + ".name")}}));
                live_->addMoodlet("new_car", myName);
                appSel_.clear();
                appTab_ = "mine";
            } else {
                say(i18n::tr("phone.not_enough", who));
            }
        } else if (action == "active") {
            auto& cars = save_["cars"];
            for (size_t i = 0; i < cars.size(); ++i) cars[i]["active"] = std::to_string(i) == a;
        } else if (action == "sell") {
            if (sim::carLocation(save_, std::stoul(a)) == "road") say(i18n::tr("cars.on_road", who));   // elle roule : pas maintenant
            else if (sim::sellCar(save_, householdTuning_, std::stoul(a), me, month, sim::newTransactionId("revente"))) say(i18n::tr("cars.sold", who));
        }
    } else {
        persist = false;
    }
    fundsLabel_ = eco.format(funds());
    if (persist) {
        storeLive();
        game_.saves().write(save_);
    }
    refreshPhone();
    refresh();
}

std::string LotScreen::ownerName(const std::string& company) const {
    const std::string uid = sim::companyOwner(save_, company);
    if (uid.empty()) return {};
    for (const auto& p : save_.value("world", nlohmann::json::object()).value("people", nlohmann::json::array())) {
        if (p.value("uid", std::string()) != uid) continue;
        const std::string last = p.value("last_name", std::string());
        return p.value("first_name", std::string()) + (last.empty() ? std::string() : " " + last);
    }
    return {};
}

// ================================================================== vues
void LotScreen::refreshMoreApp() {
    if (phoneApp_ == "agora") {
        refreshNews();
        return;
    }
    if (phoneApp_ == "egov") {
        refreshEGov();
        return;
    }
    if (phoneApp_ == "blink" || phoneApp_ == "store") {
        refreshBlinkApp();
        if (model_) {
            for (const char* v : {"app_tab", "app_sel", "app_title", "app_sub", "app_value", "app_value2", "app_note", "app_flag", "app_flag2",
                                  "app_rows", "app_rows2", "app_rows3", "app_chips", "app_chips2", "blink_installed"}) {
                model_.DirtyVariable(v);
            }
        }
        return;
    }
    if (isSchoolApp(phoneApp_)) {
        refreshSchoolApp();
        if (model_) {
            for (const char* v : {"app_tab", "app_sel", "app_title", "app_sub", "app_value", "app_value2", "app_note", "app_color", "app_width", "app_flag",
                                  "app_flag2", "app_rows", "app_rows2", "app_rows3", "app_chart", "app_chips", "app_chips2", "app_chips3"}) {
                model_.DirtyVariable(v);
            }
        }
        return;
    }
    if (phoneApp_ == "health" || phoneApp_ == "dating" || phoneApp_ == "realty" || phoneApp_ == "taxi" || phoneApp_ == "weather" || phoneApp_ == "services") {
        refreshLifeApp();
        return;
    }
    static const char* kApps[] = {"stocks", "contacts", "food", "guide", "courses", "fortunes", "cars"};
    if (std::ranges::none_of(kApps, [&](const char* x) { return phoneApp_ == x; }) || !time_ || !live_) return;
    const auto& eco = game_.economy();
    const std::string me = actorUid();
    const auto& member = save_["sims"][live_->member(live_->selected())];
    const long long day = time_->clock().day();
    const long long month = time_->month();
    const int hour = time_->clock().hour();
    appRows_.clear();
    appRows2_.clear();
    appRows3_.clear();
    appChart_.clear();
    appChips_.clear();
    appChips2_.clear();
    appChips3_.clear();
    stockRows_.clear();
    appTitle_.clear();
    appSub_.clear();
    appNote_.clear();
    appValue_.clear();
    appValue2_.clear();
    appFlag_ = appFlag2_ = false;

    if (phoneApp_ == "stocks") {
        if (appTab_.empty()) appTab_ = "market";
        sim::updatePrices(save_, stockTuning_, time_->clock().totalMinutes() / 60, time_->daysPerMonth());
        const long long value = sim::portfolioValue(save_, stockTuning_, me);
        const long long cost = sim::portfolioCost(save_, me);
        appValue_ = eco.format(value);
        appFlag_ = value >= cost;
        appValue2_ = (value >= cost ? "+" : "−") + eco.format(std::llabs(value - cost)) + " (" + signedPercent(cost > 0 ? static_cast<double>(value) / static_cast<double>(cost) - 1.0 : 0.0) + ")";
        appNote_ = i18n::tr("stocks.cash", {{"amount", eco.format(sim::balance(save_, me))}});
        for (size_t i = 0; i < stockTuning_.amounts.size(); ++i) {
            appChips_.push_back({std::to_string(i), eco.format(stockTuning_.amounts[i]), i == stockAmount_ % stockTuning_.amounts.size()});
        }
        for (const sim::Company& c : stockTuning_.companies) {
            const auto cl = sim::closes(save_, c.id);
            std::vector<double> last(cl.end() - std::min<ptrdiff_t>(8, static_cast<ptrdiff_t>(cl.size())), cl.end());
            while (last.size() < 8) last.insert(last.begin(), last.empty() ? c.price : last.front());
            const auto [lo, hi] = std::ranges::minmax(last);
            std::array<std::string, 8> h;
            for (size_t k = 0; k < 8; ++k) h[k] = dpText(4.0 + (hi > lo ? (last[k] - lo) / (hi - lo) : 0.5) * 16.0);
            const double ch = sim::change(save_, stockTuning_, c.id, 1);
            stockRows_.push_back({c.id, c.ticker, i18n::tr("stock." + c.id + ".name"), i18n::tr("stocks.sector." + c.sector),
                                  eco.format(static_cast<long long>(std::llround(sim::price(save_, stockTuning_, c.id)))), signedPercent(ch), c.color,
                                  h[0], h[1], h[2], h[3], h[4], h[5], h[6], h[7], ch >= 0.0});
        }
        if (!appSel_.empty()) {
            if (const sim::Company* c = stockTuning_.find(appSel_)) {
                const int days = stockPeriod_ == "7" ? 7 : 30;
                appTitle_ = i18n::tr("stock." + c->id + ".name");
                appSub_ = i18n::tr("stock." + c->id + ".desc");
                const auto cl = sim::closes(save_, c->id);
                std::vector<double> last(cl.end() - std::min<ptrdiff_t>(days, static_cast<ptrdiff_t>(cl.size())), cl.end());
                if (!last.empty()) {
                    const auto [lo, hi] = std::ranges::minmax(last);
                    for (size_t k = 0; k < last.size(); ++k) {
                        appChart_.push_back({{}, {}, {}, {}, {}, {}, dpText(6.0 + (hi > lo ? (last[k] - lo) / (hi - lo) : 0.5) * 60.0), {},
                                             k == 0 || last[k] >= last[k - 1]});
                    }
                }
                appChips2_ = {{"7", i18n::tr("stocks.days7"), days == 7}, {"30", i18n::tr("stocks.days30"), days == 30}};
                const double p = sim::price(save_, stockTuning_, c->id);
                appRows3_.push_back({{}, {}, i18n::tr("stocks.price"), {}, eco.format(static_cast<long long>(std::llround(p)))});
                appRows3_.push_back({{}, {}, i18n::tr("stocks.change", {{"days", std::to_string(days)}}), {}, signedPercent(sim::change(save_, stockTuning_, c->id, days))});
                // Ce qui fait le cours : les ventes réelles de l'entreprise, sa trésorerie, son dernier dividende.
                const long long today = time_->clock().day();
                appRows3_.push_back({{}, {}, i18n::tr("stocks.sales7"), {}, eco.format(sim::salesOver(save_, c->id, today, 7))});
                appRows3_.push_back({{}, {}, i18n::tr("stocks.cash_company"), {}, eco.format(sim::companyCash(save_, c->id))});
                if (const std::string owner = ownerName(c->id); !owner.empty()) {
                    appRows3_.push_back({{}, {}, i18n::tr("stocks.owner"), {}, owner + " · " + std::to_string(std::lround(c->ownerShare * 100.0)) + " %"});
                }
                const double dps = save_.value("stocks", nlohmann::json::object()).value("dps", nlohmann::json::object()).value(c->id, 0.0);
                appRows3_.push_back({{}, {}, i18n::tr("stocks.dividend"), {},
                                     dps > 0.0 ? eco.format(static_cast<long long>(std::llround(dps * 100.0))) + " " + i18n::tr("stocks.per100")
                                               : i18n::tr("stocks.none_yet")});
                if (!sim::calibrated(save_, c->id)) appRows3_.push_back({{}, {}, i18n::tr("stocks.status"), {}, i18n::tr("stocks.calibrating")});
                for (const sim::Holding& hd : sim::holdings(save_, me)) {
                    if (hd.id != c->id) continue;
                    appRows3_.push_back({{}, {}, i18n::tr("stocks.yours"), {}, eco.format(static_cast<long long>(std::llround(hd.shares * p)))});
                    appFlag2_ = true;
                }
                appColor_ = c->color;
            }
        }
        // Obligations : l'offre (taux, durée, émetteur et sa trésorerie) et celles qu'il détient.
        if (appTab_ == "bonds") {
            const auto issuerName = [&](const std::string& issuer) {
                const sim::Company* c = stockTuning_.find(issuer);
                return issuer == "ville" ? i18n::tr("bonds.city") : c ? i18n::tr("stock." + c->id + ".name") : issuer;
            };
            const auto issuerTicker = [&](const std::string& issuer) {
                const sim::Company* c = stockTuning_.find(issuer);
                return issuer == "ville" ? std::string("VIL") : c ? c->ticker : std::string();
            };
            const auto issuerColor = [&](const std::string& issuer) {
                const sim::Company* c = stockTuning_.find(issuer);
                return issuer == "ville" ? std::string("#7A6A82") : c ? c->color : std::string("#A77BC4");
            };
            for (const sim::BondIssue& b : stockTuning_.bonds) {
                appRows_.push_back({b.id, issuerTicker(b.issuer), issuerName(b.issuer),
                                    i18n::tr("bonds.terms", {{"rate", signedPercent(b.coupon).substr(1)}, {"months", std::to_string(b.months)}}),
                                    eco.format(b.nominal),
                                    b.issuer == "ville" ? i18n::tr("bonds.guaranteed") : i18n::tr("bonds.cash", {{"amount", eco.format(sim::companyCash(save_, b.issuer))}}),
                                    issuerColor(b.issuer), {}, true});
            }
            for (const sim::BondHolding& bh : sim::bondHoldings(save_, me)) {
                const sim::BondIssue* b = stockTuning_.bond(bh.id);
                if (!b) continue;
                appRows2_.push_back({std::to_string(bh.index), issuerTicker(b->issuer), issuerName(b->issuer),
                                     i18n::tr(bh.defaulted ? "bonds.defaulted" : "bonds.until", {{"month", std::to_string(bh.maturity + 1)}}),
                                     eco.format(b->nominal * bh.units), signedPercent(b->coupon).substr(1), issuerColor(b->issuer), {}, !bh.defaulted});
            }
        }
        for (const sim::Holding& hd : sim::holdings(save_, me)) {
            if (appTab_ == "bonds") break;
            const sim::Company* c = stockTuning_.find(hd.id);
            if (!c) continue;
            const long long v = static_cast<long long>(std::llround(hd.shares * sim::price(save_, stockTuning_, hd.id)));
            appRows2_.push_back({hd.id, c->ticker, i18n::tr("stock." + c->id + ".name"),
                                 i18n::tr("stocks.invested", {{"amount", eco.format(hd.cost)}}), eco.format(v),
                                 signedPercent(hd.cost > 0 ? static_cast<double>(v) / static_cast<double>(hd.cost) - 1.0 : 0.0), c->color, {}, v >= hd.cost});
        }
    } else if (phoneApp_ == "contacts") {
        if (appTab_.empty()) appTab_ = "family";
        const auto contacts = contactsOf(me, hour);
        const auto fav = save_.value("contacts_fav", nlohmann::json::object()).value(me, nlohmann::json::array());
        const std::string q = lower(appSearch_);
        int families = 0, friends = 0, here = 0, away = 0;
        std::vector<std::pair<float, const sim::Contact*>> byFriendship;
        for (const auto& c : contacts) {
            const sim::Bond* b = live_->social().find(me, c.uid);
            byFriendship.push_back({c.role.empty() ? 200.0f : b ? b->friendship : 0.0f, &c});
            (c.role.empty() ? families : friends) += 1;
        }
        std::ranges::stable_sort(byFriendship, [](const auto& x, const auto& y) { return x.first > y.first; });
        const auto rowOf = [&](const sim::Contact& c) {
            const bool starred = std::ranges::find(fav, nlohmann::json(c.uid)) != fav.end();
            const std::string rel = c.role.empty() ? i18n::tr("contacts.always") : i18n::tr("contacts.rel." + c.relation);
            return BankRow{c.uid, c.name.empty() ? "?" : c.name.substr(0, 1), c.name,
                           c.role.empty() ? rel : roleText(c.role) + " · " + rel, {}, c.online ? "on" : "off", {}, contactPhoto(c.uid),
                           starred};
        };
        // Favoris : les étoilés, sinon les deux liens les plus forts.
        for (const auto& [f, c] : byFriendship) {
            if (std::ranges::find(fav, nlohmann::json(c->uid)) != fav.end()) appRows_.push_back(rowOf(*c));
        }
        for (const auto& [f, c] : byFriendship) {
            if (appRows_.size() >= 2) break;
            if (std::ranges::none_of(appRows_, [&](const BankRow& r) { return r.id == c->uid; })) appRows_.push_back(rowOf(*c));
        }
        for (const auto& c : contacts) {
            if ((appTab_ == "family") != c.role.empty()) continue;
            if (!q.empty() && lower(c.name).find(q) == std::string::npos) continue;
            // Ici : sur ce terrain (la famille présente, ou un habitant dont le poste est dans ce lieu).
            bool isHere = false;
            for (size_t i = 0; i < live_->count(); ++i) isHere |= live_->uid(i) == c.uid && !live_->away(static_cast<int>(i));
            for (const auto& t : save_.value("townies", nlohmann::json::array())) {
                isHere |= t.value("uid", std::string()) == c.uid && t.value("slot", std::string()).rfind(lotId_ + "/", 0) == 0;
            }
            (isHere ? appRows2_ : appRows3_).push_back(rowOf(c));
            (isHere ? here : away) += 1;
        }
        appChips_ = {{"family", i18n::tr("contacts.tab.family", {{"n", std::to_string(families)}}), appTab_ == "family"},
                     {"friends", i18n::tr("contacts.tab.friends", {{"n", std::to_string(friends)}}), appTab_ == "friends"}};
        appValue_ = i18n::tr("contacts.here", {{"n", std::to_string(here)}});
        appValue2_ = i18n::tr("contacts.away", {{"n", std::to_string(away)}});
    } else if (phoneApp_ == "food") {
        if (appTab_.empty()) appTab_ = "order";
        appValue_ = i18n::tr("food.fee", {{"amount", eco.format(householdTuning_.deliveryFee)}});
        appNote_ = i18n::tr("food.pantry", {{"n", std::to_string(save_.value("pantry", 0))}});
        appFlag_ = hasHomeLot();
        // Sahani : adresse de livraison (le logement), recherche dans la carte, plats avec photo, suivi des commandes.
        appTitle_.clear();
        if (hasHomeLot() && city_) {
            for (const world::Lot& lot : city_->neighborhood().lots) {
                if (lot.id == save_["home"].value("lot", std::string())) appTitle_ = i18n::placeText(lot, "name");
            }
        }
        const std::string wanted = lower(appSearch_);
        for (const sim::DeliveryItem& item : householdTuning_.menu) {
            if ((appTab_ == "order") != (item.kind == "meal")) continue;
            const std::string title = i18n::tr("delivery." + item.id);
            std::string place;
            if (city_) {
                for (const world::Lot& lot : city_->neighborhood().lots) {
                    if (lot.id == item.place) place = i18n::placeText(lot, "name");
                }
            }
            if (!wanted.empty() && lower(title).find(wanted) == std::string::npos && lower(place).find(wanted) == std::string::npos) continue;
            const auto image = game_.root() / "assets" / "ui" / "food" / (item.dish + ".png");
            appRows_.push_back({item.id, iconChar(item.icon), title,
                                item.kind == "meal" ? place : i18n::tr("delivery." + item.id + ".desc"), eco.format(item.price),
                                item.kind == "meal" ? i18n::tr("food.meal_meta", {{"n", std::to_string(item.portions)}, {"minutes", std::to_string(item.minutes)}})
                                                    : i18n::tr("food.basket_meta", {{"minutes", std::to_string(item.minutes)}}),
                                {}, item.kind == "meal" && std::filesystem::exists(image) ? image.generic_string() : std::string()});
        }
        // Commandes : étape (préparée, en route, livrée), temps restant, livreur, photo du plat.
            const long long now = time_->clock().totalMinutes();
        const auto orders = save_.value("orders", nlohmann::json::array());
        for (auto it = orders.rbegin(); it != orders.rend(); ++it) {
            const std::string status = sim::orderStatus(*it, now);
            const long long arrives = it->value("arrives", 0LL);
            const long long total = std::max(1LL, arrives - it->value("ordered", 0LL));
            const long long spent = std::clamp(now - it->value("ordered", 0LL), 0LL, total);
            const std::string itemId = it->value("item", std::string());
            const std::string dish = it->value("dish", std::string());
            const auto image = game_.root() / "assets" / "ui" / "food" / (dish + ".png");
            // Le drone qui livre : son immatriculation (Dlivr livre par drone, LotScreen::advanceDrone).
            char tag[16];
            std::snprintf(tag, sizeof tag, "DL-%04u", static_cast<unsigned>(std::hash<std::string>{}(it->value("id", std::string()) + itemId) % 10000u));
            const std::string courier = tag;
            const std::string eta = status == "delivered"
                                        ? i18n::tr("food.eta.done", {{"time", std::to_string((arrives / 60) % 24) + " h " + (arrives % 60 < 10 ? "0" : "") + std::to_string(arrives % 60)}})
                                        : i18n::tr("food.eta.in", {{"minutes", std::to_string(std::max(1LL, arrives - now))}});
            appRows2_.push_back({courier, iconChar(status == "delivered" ? "e182" : status == "on_the_way" ? "e112" : "e262"),
                                 i18n::tr("delivery." + itemId), i18n::tr("food.status." + status), eta, status,
                                 pct(static_cast<double>(spent) / static_cast<double>(total)),
                                 !dish.empty() && std::filesystem::exists(image) ? image.generic_string() : std::string(), status == "delivered"});
        }
    } else if (phoneApp_ == "guide") {
        if (appTab_.empty()) appTab_ = "topics";
        const auto dir = game_.root() / "data" / "guide" / (std::filesystem::exists(game_.root() / "data" / "guide" / i18n::current().language()) ? i18n::current().language() : std::string("fr"));
        const auto titleOf = [&](const std::string& file) {
            std::ifstream in(dir / (file + ".md"));
            std::string line;
            while (std::getline(in, line)) {
                if (line.rfind("# ", 0) == 0) return plain(line.substr(2));
            }
            return file;
        };
        if (appTab_ == "topics") {
            for (const auto& t : guideTopics()) appRows_.push_back({t.id, iconChar(t.icon), i18n::tr(std::string("guide.topic.") + t.id), {}, {}, {}, {}, {}, false});
        } else if (appTab_ == "topic") {
            for (const auto& t : guideTopics()) {
                if (t.id != guideTopic_) continue;
                for (const char* f : t.files) appRows_.push_back({f, iconChar("e0e6"), titleOf(f), {}, {}, {}, {}, {}, false});
            }
        } else if (appTab_ == "chapter") {
            std::ifstream in(dir / (appSel_ + ".md"));
            for (std::string line; std::getline(in, line);) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty() || line.rfind("|---", 0) == 0) continue;
                std::string kind = "p";
                std::string text = line;
                if (line.rfind("### ", 0) == 0) { kind = "h3"; text = line.substr(4); }
                else if (line.rfind("## ", 0) == 0) { kind = "h2"; text = line.substr(3); }
                else if (line.rfind("# ", 0) == 0) { kind = "h1"; text = line.substr(2); }
                else if (line.rfind("- ", 0) == 0 || line.rfind("  - ", 0) == 0) { kind = "li"; text = line.substr(line.find("- ") + 2); }
                else if (line[0] == '|') {
                    kind = "tr";
                    std::string cells;
                    std::istringstream cs(line);
                    for (std::string cell; std::getline(cs, cell, '|');) {
                        cell.erase(0, cell.find_first_not_of(' '));
                        cell.erase(cell.find_last_not_of(' ') + 1);
                        if (!cell.empty()) cells += (cells.empty() ? "" : "  ·  ") + cell;
                    }
                    text = cells;
                } else if (line.rfind("  ", 0) == 0 && !appRows2_.empty()) {
                    appRows2_.back().title += " " + plain(line.substr(line.find_first_not_of(' ')));
                    continue;
                }
                appRows2_.push_back({{}, {}, plain(text), {}, {}, kind});
            }
            appTitle_ = titleOf(appSel_);
        } else if (appTab_ == "search") {
            std::vector<std::string> words;
            // Mots de la recherche (lettres seulement, sans accents).
            const std::string raw = appSearch_;
            std::string cur;
            for (const char ch : raw + " ") {
                if (std::isspace(static_cast<unsigned char>(ch))) {
                    if (lower(cur).size() >= 2) words.push_back(lower(cur));
                    cur.clear();
                } else {
                    cur += ch;
                }
            }
            std::vector<std::string> files;
            for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                if (entry.path().extension() == ".md" && entry.path().stem().string() != "00-sommaire") files.push_back(entry.path().stem().string());
            }
            std::ranges::sort(files);
            for (const std::string& f : files) {
                std::ifstream in(dir / (f + ".md"));
                for (std::string line; std::getline(in, line) && appRows3_.size() < 20;) {
                    if (line.size() < 8) continue;
                    const std::string l = lower(line);
                    if (words.empty() || !std::ranges::all_of(words, [&](const std::string& w) { return l.find(w) != std::string::npos; })) continue;
                    std::string snippet = plain(line);
                    snippet.erase(0, snippet.find_first_not_of(" -#|"));
                    if (snippet.size() > 150) snippet = snippet.substr(0, 147) + "…";
                    appRows3_.push_back({f, iconChar("e0e6"), titleOf(f), snippet});
                }
            }
            appNote_ = i18n::tr("guide.results", {{"n", std::to_string(appRows3_.size())}});
        }
    } else if (phoneApp_ == "courses") {
        appValue_ = i18n::tr("courses.today", {{"n", std::to_string(sim::lessonsToday(member, day))}, {"max", std::to_string(courseTuning_.perDay)}});
        for (const sim::Course& c : courseTuning_.courses) {
            const int done = sim::lessonsDone(member, c.id);
            appRows_.push_back({c.id, iconChar(c.icon), i18n::tr("course." + c.id + ".name"), i18n::tr("course." + c.id + ".kind"),
                                std::to_string(std::min(done, c.lessons)) + "/" + std::to_string(c.lessons),
                                i18n::tr("courses.price", {{"n", std::to_string(c.lessons)}, {"amount", eco.format(c.price)}}), {}, {}, sim::certified(member, c.id)});
            if (!c.skill.empty() && sim::skill(member, c.skill) > 0) {
                appChips2_.push_back({c.skill, i18n::tr("skill." + c.skill) + " " + std::to_string(sim::skill(member, c.skill)) + "/10", false});
            }
        }
        if (const sim::Course* c = courseTuning_.find(courseOpen_); c && !coursePhase_.empty()) {
            appTitle_ = i18n::tr("courses.lesson", {{"course", i18n::tr("course." + c->id + ".name")}, {"n", std::to_string(sim::lessonsDone(member, c->id) + 1)}});
            if (coursePhase_ == "notes") {
                for (const std::string& q : courseQuiz_) {
                    // Au programme de la leçon : les sujets, sans les réponses (le quiz est un QCM à 4 choix).
                    appRows2_.push_back({{}, iconChar("e3e8"), i18n::tr("course." + c->id + "." + q + ".q")});
                }
            } else if (coursePhase_ == "quiz" && courseIndex_ < courseQuiz_.size()) {
                const std::string q = courseQuiz_[courseIndex_];
                appSub_ = i18n::tr("course." + c->id + "." + q + ".q");
                appValue2_ = i18n::tr("quiz.progress", {{"n", std::to_string(courseIndex_ + 1)}, {"total", std::to_string(courseQuiz_.size())}}) + " · " +
                             i18n::tr("quiz.score", {{"score", std::to_string(courseScore_)}});
                for (int p = 0; p < 4; ++p) {
                    const int answer = courseOrder_[static_cast<size_t>(p)];
                    std::string state;
                    if (courseAnswered_ >= 0 && answer == 1) state = "right";
                    else if (courseAnswered_ == p) state = "wrong";
                    appRows3_.push_back({std::to_string(p), {}, i18n::tr("course." + c->id + "." + q + ".a" + std::to_string(answer)), {}, {}, state});
                }
                appFlag_ = courseAnswered_ >= 0;
            }
        }
    } else if (phoneApp_ == "fortunes") {
        if (appTab_.empty()) appTab_ = "people";
        std::vector<sim::FortuneRow> rows;
        if (appTab_ == "people") {
            const auto home = save_.value("home", nlohmann::json::object());
            std::string homeName;
            if (city_) {
                for (const world::Lot& lot : city_->neighborhood().lots) {
                    if (lot.id == home.value("lot", std::string())) homeName = i18n::placeText(lot, "name");
                }
            }
            for (const auto& m : save_.value("sims", nlohmann::json::array())) {
                const std::string a = m.value("age", std::string());
                if (a == "baby") continue;
                const sim::Career* job = careers_.find(m.value("job", std::string()));
                rows.push_back({m.value("uid", std::string()), m.value("first_name", std::string()),
                                job ? i18n::tr("career." + job->id + ".name") : std::string(), homeName, personWorth(m.value("uid", std::string())), 1, true});
            }
            for (const auto& t : save_.value("townies", nlohmann::json::array())) {
                if (!t.value("alive", true)) continue;
                // Personnel des lieux : sa vraie fortune (salaire, épargne, patrimoine : sim/CityEconomy).
                const std::string last = t.value("last_name", std::string());
                rows.push_back({t.value("uid", std::string()), t.value("first_name", std::string()) + (last.empty() ? std::string() : " " + last),
                                i18n::tr("townie.role." + t.value("role", std::string())) + " · " + i18n::tr("fortunes.source." + sim::wealthSource(t)), {},
                                sim::residentWorth(t), 1, false});
            }
            // Tous les habitants de Lilas-sur-Mer (vie de la ville) : leur épargne réelle.
            for (const auto& p : save_.value("world", nlohmann::json::object()).value("people", nlohmann::json::array())) {
                const std::string job = p.value("profession", std::string());
                rows.push_back({p.value("uid", std::string()), p.value("first_name", std::string()) + (p.contains("last_name") ? " " + p.value("last_name", std::string()) : std::string()),
                                (job.empty() ? std::string() : i18n::tr("world.job." + job) + " · ") + i18n::tr("fortunes.source." + sim::wealthSource(p)), {},
                                sim::residentWorth(p), 1, false});
            }
        } else {
            // Entreprises cotées : leur capitalisation (cours × actions), et à qui elles appartiennent.
            for (const sim::Company& s : stockTuning_.companies) {
                const long long cap = sim::marketCap(save_, stockTuning_, s.id);   // 0 pendant les premiers jours de cotation
                const std::string owner = ownerName(s.id);
                rows.push_back({s.id, i18n::tr("stock." + s.id + ".name"),
                                i18n::tr("stocks.sector." + s.sector) + (owner.empty() ? std::string() : " · " + i18n::tr("fortunes.owner", {{"name", owner}})), {},
                                cap, 1, false});
            }
        }
        rows = sim::rankFortunes(rows);
        const auto prev = save_.value("fortunes_prev", nlohmann::json::object());
        const std::string query = lower(appSearch_);
        size_t shown = 0;
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& r = rows[i];
            const std::string detail = r.role.empty() ? r.home : (r.home.empty() ? r.role : r.home + " · " + r.role);
            // Variation depuis le relevé du soir précédent (personnes seulement).
            std::string change = "—", trend;
            if (appTab_ == "people" && prev.contains(r.uid)) {
                const long long before = prev.value(r.uid, 0LL);
                const long long delta = r.worth - before;
                if (delta != 0 && before > 0) {
                    const double pct = static_cast<double>(delta) * 100.0 / static_cast<double>(before);
                    char buf[32];
                    std::snprintf(buf, sizeof buf, "%s%.1f %%", delta > 0 ? "+" : "", pct);
                    std::string text = buf;
                    std::ranges::replace(text, '.', ',');
                    change = text;
                    trend = delta > 0 ? "up" : "down";
                }
            }
            // Photo : celle de la personne ; logo pour une entreprise cotée (les entreprises du joueur n'en ont pas).
            std::string photo = appTab_ == "people" ? contactPhoto(r.uid) : std::string();
            if (appTab_ != "people" && stockTuning_.find(r.uid)) photo = "../../assets/ui/companies/" + r.uid + ".png";
            // Entreprise cotée encore en calibrage : pas de capitalisation à afficher (en bas de la liste).
            const bool listing = appTab_ != "people" && stockTuning_.find(r.uid) && r.worth <= 0;
            BankRow row{std::to_string(i + 1), r.name.empty() ? "?" : r.name.substr(0, 1), r.name, detail,
                        listing ? i18n::tr("fortunes.listing") : eco.format(r.worth), change, trend, photo, r.family};
            const bool match = query.empty() || lower(r.name).find(query) != std::string::npos || lower(detail).find(query) != std::string::npos;
            if (match) {
                bool visible = true;
                if (query.empty() && i < 3) appRows_.push_back(row);
                else if (shown++ < 60) appRows2_.push_back(row);
                else visible = false;
                // Habitant jamais croisé : sa photo est prise (une par image) puis gardée avec la sauvegarde.
                if (visible && appTab_ == "people" && !r.family && row.photo.empty()) wantPhoto(r.uid);
            }
            if (appTab_ == "people" && r.uid == me) {
                appValue_ = i18n::tr("fortunes.rank", {{"n", std::to_string(i + 1)}, {"total", std::to_string(rows.size())}});
                appValue2_ = eco.format(r.worth);
                appSub_ = contactPhoto(me);
            }
        }
        appNote_ = i18n::tr(appTab_ == "people" ? "fortunes.count" : "fortunes.count_companies", {{"n", std::to_string(rows.size())}});
        appTitle_ = i18n::tr("fortunes.updated", {{"day", std::to_string(day)}, {"hour", std::to_string(hour)}});
    } else if (phoneApp_ == "cars") {
        if (appTab_.empty()) appTab_ = save_.value("cars", nlohmann::json::array()).empty() ? "catalog" : "mine";
        const auto cars = save_.value("cars", nlohmann::json::array());
        for (size_t i = 0; i < cars.size(); ++i) {
            const sim::CarModel* m = householdTuning_.car(cars[i].value("model", std::string()));
            if (!m) continue;
            appRows_.push_back({std::to_string(i), iconChar(m->icon), i18n::tr("car." + m->id + ".name"),
                                i18n::tr(sim::carInsured(cars[i]) ? "cars.mine_detail" : "cars.mine_uninsured",
                                         {{"value", eco.format(sim::carValue(householdTuning_, cars[i], month))}, {"insurance", eco.format(m->insurance)}}),
                                i18n::tr("cars.cat." + m->category), {}, m->color, "../../assets/ui/cars/" + m->id + ".png", cars[i].value("active", false)});
        }
        for (const char* f : {"all", "sport", "convertible", "offroad", "luxury", "suv", "sedan", "electric", "pickup", "city", "moto"}) {
            appChips_.push_back({f, i18n::tr(std::string("cars.cat.") + f), carFilter_ == f});
        }
        // Showroom : les plus prestigieuses d'abord.
        std::vector<sim::CarModel> showroom = householdTuning_.cars;
        std::ranges::stable_sort(showroom, [](const sim::CarModel& x, const sim::CarModel& y) { return x.price > y.price; });
        for (const sim::CarModel& m : showroom) {
            if (carFilter_ != "all" && m.category != carFilter_) continue;
            // Photo de studio de la voiture (tools/blender/render_autorent_cars.py -> assets/ui/cars/<id>.png).
            appRows2_.push_back({m.id, iconChar(m.icon), i18n::tr("car." + m.id + ".name"),
                                 i18n::tr("cars.cat." + m.category) + " · " + i18n::tr("cars.seats", {{"n", std::to_string(m.seats)}}),
                                 eco.format(m.price), {}, m.color, "../../assets/ui/cars/" + m.id + ".png"});
        }
        if (const sim::CarModel* m = householdTuning_.car(appSel_)) {
            appTitle_ = i18n::tr("car." + m->id + ".name");
            appSub_ = i18n::tr("car." + m->id + ".desc");
            appValue_ = eco.format(m->price);
            appColor_ = m->color;
            appNote_ = "../../assets/ui/cars/" + m->id + ".png";
            appValue2_ = i18n::tr("cars.cat." + m->category);
            appRows3_.push_back({{}, {}, i18n::tr("cars.spec.seats"), {}, std::to_string(m->seats)});
            appRows3_.push_back({{}, {}, i18n::tr("cars.spec.fuel"), {}, std::to_string(static_cast<int>(m->consumption * 10) / 10) + "," +
                                                                            std::to_string(static_cast<int>(m->consumption * 10) % 10) + " L / 100 km"});
            appRows3_.push_back({{}, {}, i18n::tr("cars.spec.insurance"), {}, eco.format(m->insurance)});
            appRows3_.push_back({{}, {}, i18n::tr("cars.spec.resale"), {}, eco.format(static_cast<long long>(static_cast<double>(m->price) * householdTuning_.carResaleStart))});
        }
    }
    if (model_) {
        for (const char* v : {"stock_rows", "app_tab", "app_sel", "app_search", "app_title", "app_sub", "app_value", "app_value2", "app_note", "app_color",
                              "app_width", "app_flag", "app_flag2", "app_rows", "app_rows2", "app_rows3", "app_chart", "app_chips", "app_chips2", "app_chips3",
                              "course_phase"}) {
            model_.DirtyVariable(v);
        }
    }
}

} // namespace afl::game

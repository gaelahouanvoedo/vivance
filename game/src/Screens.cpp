#include "Screens.hpp"
#include "FamilyShowcase.hpp"
#include "Game.hpp"
#include "i18n/Localization.hpp"

#include <random>

#include <RmlUi/Core.h>

#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"

namespace afl::game {

using EventArgs = const Rml::VariantList&;
#define AFL_EVENT [this](Rml::DataModelHandle, Rml::Event&, EventArgs args)

// ================================================================== Screen
namespace {

// Joue le son de clic quand l'élément cliqué, ou l'un de ses parents, porte une action
// (data-event-click) et n'est pas désactivé.
class ClickSound final : public Rml::EventListener {
public:
    explicit ClickSound(Game& game) : game_(game) {}
    void ProcessEvent(Rml::Event& event) override {
        for (Rml::Element* e = event.GetTargetElement(); e; e = e->GetParentNode()) {
            if (e->HasAttribute("data-event-click")) {
                if (!e->IsClassSet("disabled")) game_.playClick();
                return;
            }
        }
    }

private:
    Game& game_;
};

} // namespace

Screen::Screen(Game& game, std::string modelName) : game_(game), modelName_(std::move(modelName)) {}

Screen::~Screen() {
    close();
}

void Screen::close() {
    // Appelé quand l'écran est encore entier (Game, avant de le détruire) : la mise à jour qui décharge le document lit
    // encore ses données (listes liées au modèle). Depuis le destructeur de la base, elles seraient déjà détruites.
    if (closed_) return;
    closed_ = true;
    Rml::Context* context = game_.context();
    if (document_) {
        document_->RemoveEventListener(Rml::EventId::Click, clickSound_.get());
        document_->Close();
        document_ = nullptr;
    }
    context->Update();  // décharge réellement le document avant de retirer son modèle
    context->RemoveDataModel(modelName_);
}

Rml::DataModelConstructor Screen::beginModel() {
    Rml::DataModelConstructor constructor = game_.context()->CreateDataModel(modelName_);
    if (!constructor) {
        fail("Modèle de données d'interface en double : " + modelName_);
    }
    model_ = constructor.GetModelHandle();
    return constructor;
}

void Screen::open(const std::string& documentName) {
    documentName_ = documentName;
    const auto path = game_.document(documentName);
    document_ = game_.context()->LoadDocument(path.string());
    if (!document_) {
        fail("Écran d'interface introuvable ou invalide : " + path.string());
    }
    clickSound_ = std::make_unique<ClickSound>(game_);
    document_->AddEventListener(Rml::EventId::Click, clickSound_.get());
    document_->Show();
}

void Screen::languageChanged() {
    if (!document_) return;  // écran sans document (contenus absents) : rien à retraduire
    retranslate();
    // Le document est remplacé : l'ancien se ferme à la prochaine mise à jour du contexte, le nouveau
    // se lie au même modèle de données (valeurs, sélections et saisies en cours conservées).
    document_->RemoveEventListener(Rml::EventId::Click, clickSound_.get());
    document_->Close();
    document_ = nullptr;
    open(documentName_);
    refresh();
}

// ================================================================== Menu principal
MainMenuScreen::MainMenuScreen(Game& game) : Screen(game, "menu") {
    game_.releaseCityView();   // plus de partie en cours : la ville gardée est rendue (mémoire)
    const auto saves = game_.saves().list();
    if (!saves.empty()) {
        latest_ = saves.front();
        hasSave_ = true;
        family_ = latest_->familyName;
        // La dernière famille jouée remplace le personnage par défaut sur l'estrade.
        try {
            showcase_ = std::make_unique<FamilyShowcase>(
                game_, game_.saves().load(latest_->path).value("sims", nlohmann::json::array()));
        } catch (const std::exception& e) {
            AFL_WARN("Famille du menu non chargée : {}", e.what());
        }
    }
    version_ = game_.version();
    retranslate();

    auto model = beginModel();
    model.Bind("has_save", &hasSave_);
    model.Bind("family", &family_);
    model.Bind("summary", &summary_);
    model.Bind("version", &version_);
    model.BindEventCallback("continue", AFL_EVENT {
        if (latest_) {
            game_.show<NeighborhoodScreen>(game_.saves().load(latest_->path));
        }
    });
    model.BindEventCallback("load", AFL_EVENT {
        if (hasSave_) {
            game_.show<LoadGameScreen>();
        }
    });
    model.BindEventCallback("new_game", AFL_EVENT { game_.show<CreateCharacterScreen>(); });
    model.BindEventCallback("options", AFL_EVENT { game_.openSettings(); });
    model.BindEventCallback("quit", AFL_EVENT { game_.requestQuit(); });
    open("main_menu.rml");
}

MainMenuScreen::~MainMenuScreen() = default;

void MainMenuScreen::onEscape() {
    game_.requestQuit();
}

void MainMenuScreen::retranslate() {
    summary_ = latest_ ? householdSummary(latest_->day, game_.economy().format(latest_->money)) : std::string();
}

// ================================================================== Charger une partie
LoadGameScreen::LoadGameScreen(Game& game) : Screen(game, "load") {
    auto model = beginModel();
    if (auto row = model.RegisterStruct<Row>()) {
        row.RegisterMember("family", &Row::family);
        row.RegisterMember("summary", &Row::summary);
        row.RegisterMember("date", &Row::date);
    }
    model.RegisterArray<std::vector<Row>>();
    model.Bind("saves", &rows_);
    model.Bind("selected", &selected_);
    model.Bind("delete_label", &deleteLabel_);
    model.BindEventCallback("select", AFL_EVENT {
        const int index = args.empty() ? -1 : args[0].Get<int>();
        if (index != selected_) {
            confirmDelete_ = false;
            deleteLabel_ = i18n::tr("load.delete");
        }
        selected_ = index;
        refresh();
    });
    model.BindEventCallback("load", AFL_EVENT {
        if (selected_ >= 0) {
            game_.show<NeighborhoodScreen>(game_.saves().load(saves_[static_cast<size_t>(selected_)].path));
        }
    });
    model.BindEventCallback("remove", AFL_EVENT {
        if (selected_ < 0) {
            return;
        }
        if (!confirmDelete_) {  // 1er clic : confirmation
            confirmDelete_ = true;
            deleteLabel_ = i18n::tr("load.delete_confirm");
        } else {
            game_.saves().remove(saves_[static_cast<size_t>(selected_)].path);
            reload();
        }
        refresh();
    });
    model.BindEventCallback("back", AFL_EVENT { onEscape(); });
    reload();
    open("load_game.rml");
}

void LoadGameScreen::reload() {
    saves_ = game_.saves().list();
    selected_ = saves_.empty() ? -1 : 0;
    confirmDelete_ = false;
    refreshRows();
}

void LoadGameScreen::refreshRows() {
    rows_.clear();
    for (const auto& save : saves_) {
        rows_.push_back({save.familyName, householdSummary(save.day, game_.economy().format(save.money)),
                         i18n::tr("load.modified", {{"date", formatDate(save.updatedAt)}})});
    }
    deleteLabel_ = i18n::tr(confirmDelete_ ? "load.delete_confirm" : "load.delete");
}

void LoadGameScreen::retranslate() {
    refreshRows();  // la partie choisie et la confirmation en cours sont conservées
}

void LoadGameScreen::onEscape() {
    game_.show<MainMenuScreen>();
}

// ================================================================== Nouvelle famille
// ---------------------------------------------------------------- chargement
namespace {
constexpr int kLoadingTips = 8;  // loading.tip.1 ... loading.tip.8 (data/lang)
}

LoadingScreen::LoadingScreen(Game& game, const std::string& messageKey, std::function<std::unique_ptr<Screen>()> next)
    : Screen(game, "loading"), messageKey_(messageKey), next_(std::move(next)) {
    static std::mt19937 rng{std::random_device{}()};
    tipIndex_ = std::uniform_int_distribution<int>(1, kLoadingTips)(rng);
    retranslate();
    auto model = beginModel();
    model.Bind("message", &message_);
    model.Bind("tip", &tip_);
    open("loading.rml");
}

void LoadingScreen::retranslate() {
    message_ = i18n::tr(messageKey_);
    tip_ = i18n::tr("loading.tip." + std::to_string(tipIndex_));
}

void LoadingScreen::tick() {
    // Deux images affichées (le document est mis en page puis présenté), puis la construction de l'écran demandé.
    if (++frames_ == 3 && next_) game_.showFactory(std::move(next_));
}

void Game::showLoadingFactory(std::string messageKey, std::function<std::unique_ptr<Screen>()> next) {
    pending_ = [this, messageKey = std::move(messageKey), next = std::move(next)]() -> std::unique_ptr<Screen> {
        return std::make_unique<LoadingScreen>(*this, messageKey, next);
    };
}

NewFamilyScreen::NewFamilyScreen(Game& game) : Screen(game, "new_family") {
    auto model = beginModel();
    model.Bind("family_name", &familyName_);
    model.Bind("error", &error_);
    model.BindEventCallback("start", AFL_EVENT {
        auto name = familyName_;
        name.erase(0, name.find_first_not_of(' '));
        name.erase(name.find_last_not_of(' ') + 1);
        if (name.empty()) {
            error_ = i18n::tr("new_family.error");
            refresh();
            return;
        }
        game_.show<NeighborhoodScreen>(game_.saves().create(name, nlohmann::json::array(), game_.economy().startingFunds));
    });
    model.BindEventCallback("back", AFL_EVENT { onEscape(); });
    open("new_family.rml");
}

void NewFamilyScreen::onEscape() {
    game_.show<MainMenuScreen>();
}

void NewFamilyScreen::retranslate() {
    if (!error_.empty()) error_ = i18n::tr("new_family.error");
}

} // namespace afl::game

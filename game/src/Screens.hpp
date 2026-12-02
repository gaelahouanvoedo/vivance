#pragma once

#include <functional>
#include <map>
#include <set>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <deque>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <nlohmann/json.hpp>
#include <RmlUi/Core/DataModelHandle.h>

#include "SaveSystem.hpp"
#include "i18n/Localization.hpp"

#include "cas/Appearance.hpp"
#include "sim/Relationships.hpp"
#include "world/Neighborhood.hpp"
#include "world/SkyTuning.hpp"
#include "world/RoadNetwork.hpp"
#include "sim/Transport.hpp"
#include "sim/Careers.hpp"
#include "sim/GameClock.hpp"
#include "sim/TimeSession.hpp"
#include "sim/Weather.hpp"
#include "sim/Messaging.hpp"
#include "sim/FourInRow.hpp"
#include "sim/Quiz.hpp"
#include "sim/Banking.hpp"
#include "sim/SocialFeed.hpp"
#include "sim/Ludo.hpp"
#include "sim/Billiards.hpp"
#include "sim/MiniGames.hpp"
#include "sim/StockMarket.hpp"
#include "sim/Blink.hpp"
#include "sim/EGov.hpp"
#include "sim/News.hpp"
#include "sim/CityCouples.hpp"
#include "sim/Household.hpp"
#include "sim/Ventures.hpp"
#include "sim/LifeApps.hpp"
#include "sim/WorldLife.hpp"
#include "sim/CityEconomy.hpp"
#include "sim/Relations.hpp"
#include "Stage3D.hpp"
#include "build/Blueprint.hpp"
#include "build/Collision.hpp"

union SDL_Event;

namespace Rml {
class ElementDocument;
class EventListener;
}

namespace afl {
class ColorMesh;
class SkinnedModel;
}

namespace afl::game {

class Game;
namespace world {
class NeighborhoodView;
class CityWalk;
}
namespace cas {
class Catalog;
class CharacterAssembly;
}
namespace build {
struct BuildCatalog;
class LotView;
}
namespace live {
class LiveMode;
struct Interactions;
}

// Écran = un document RML (data/ui/*.rml) + son modèle de données C++.
class Screen {
public:
    Screen(Game& game, std::string modelName);
    virtual ~Screen();
    Screen(const Screen&) = delete;
    Screen& operator=(const Screen&) = delete;

    virtual void onEscape() {}
    virtual bool onEvent(SDL_Event&) { return false; }
    virtual void tick() {}  // appelé à chaque image
    // Écran de chargement : il reste affiché (anneau animé) pendant que l'écran suivant se construit.
    virtual bool staysDuringNext() const { return false; }
    Rml::ElementDocument* document() const { return document_; }
    // Ferme le document et retire le modèle de données ; à appeler avant de détruire l'écran (voir Screen::close).
    void close();
    // Langue changée dans les options : textes produits en C++ recalculés (retranslate), puis document
    // rechargé pour retraduire ses jetons [[clé]]. Le modèle de données et l'état du joueur sont conservés.
    void languageChanged();

protected:
    Rml::DataModelConstructor beginModel();
    void open(const std::string& documentName);
    void refresh() { model_.DirtyAllVariables(); }
    // Recalcule les textes que l'écran a produits en C++ (libellés, messages) dans la langue active.
    virtual void retranslate() {}

    Game& game_;
    std::unique_ptr<Rml::EventListener> clickSound_;
    std::string modelName_;
    std::string documentName_;
    Rml::DataModelHandle model_;
    Rml::ElementDocument* document_ = nullptr;
    bool closed_ = false;
};

class FamilyShowcase;

class MainMenuScreen final : public Screen {
public:
    explicit MainMenuScreen(Game& game);
    ~MainMenuScreen() override;
    void onEscape() override;

private:
    void retranslate() override;

    std::optional<SaveSummary> latest_;
    bool hasSave_ = false;
    std::string family_;
    std::string summary_;
    std::string version_;
    std::unique_ptr<FamilyShowcase> showcase_;  // la famille de la dernière partie, sur l'estrade
};

class LoadGameScreen final : public Screen {
public:
    explicit LoadGameScreen(Game& game);
    void onEscape() override;

    struct Row {
        std::string family;
        std::string summary;
        std::string date;
    };

private:
    void reload();
    void refreshRows();
    void retranslate() override;

    std::vector<SaveSummary> saves_;
    std::vector<Row> rows_;
    int selected_ = -1;
    bool confirmDelete_ = false;
    std::string deleteLabel_;
};

// Écran de chargement (comme entre deux lieux dans les jeux de simulation de vie) : logo, message, astuce, anneau
// animé. Il s'affiche quelques images, puis l'écran demandé est construit (l'image reste visible pendant ce temps).
class LoadingScreen final : public Screen {
public:
    LoadingScreen(Game& game, const std::string& messageKey, std::function<std::unique_ptr<Screen>()> next);
    void tick() override;
    bool staysDuringNext() const override { return true; }

private:
    void retranslate() override;

    std::string messageKey_;
    std::string message_;
    std::string tip_;
    int tipIndex_ = 1;
    int frames_ = 0;
    std::function<std::unique_ptr<Screen>()> next_;
};

class NewFamilyScreen final : public Screen {
public:
    explicit NewFamilyScreen(Game& game);
    void onEscape() override;

private:
    void retranslate() override;

    std::string familyName_;
    std::string error_;
};

namespace cas {
class Catalog;
class CharacterAssembly;
class NameBank;
}
namespace sim {
class Personality;
}

class CreateCharacterScreen final : public Screen {
public:
    explicit CreateCharacterScreen(Game& game);
    // Modifier la famille d'une partie existante : ✓ met à jour cette partie.
    CreateCharacterScreen(Game& game, nlohmann::json save);
    // Garde-robe (« Changer de tenue » à l'armoire) : ouvert sur les vêtements de ce membre ; ✓ enregistre et revient
    // dans la maison (returnLot), Échap revient sans rien changer.
    CreateCharacterScreen(Game& game, nlohmann::json save, size_t member, std::string returnLot);
    ~CreateCharacterScreen() override;
    void onEscape() override;
    bool onEvent(SDL_Event& event) override;
    void tick() override;

    struct GridItem {
        std::string id;
        std::string label;
        std::string thumb;
        std::string color;
        bool selected = false;
    };
    struct SliderRow {
        std::string id;
        std::string label;
        std::string icon;
        float value = 0.0f;
    };
    struct AspirationCard {
        std::string id;
        std::string name;
        std::string description;
        std::string color;
        std::string icon;
        std::string bonus;
        std::string reward;
        bool locked = false;
        bool selected = false;
    };
    struct PreferenceRow {
        std::string id;
        std::string name;
        int state = 0;
    };
    struct TraitChip {
        std::string id;
        std::string name;
        std::string description;
        bool selected = false;
        bool blocked = false;
    };
    struct Theme {
        std::string id;
        std::string name;
    };
    struct RelationOption {
        std::string type;
        std::string label;
        bool selected = false;
        bool allowed = true;
    };
    struct RelationRow {
        int index = 0;
        std::string name;
        std::string initial;
        std::string info;
        std::string color;
        std::string sentence;
        std::vector<RelationOption> options;
    };
    struct MemberPreview {
        std::string initial;
        std::string name;
        std::string info;
        std::string color;
        std::string photo;  // chemin de la photo du membre, vide s'il n'en a pas
    };
    struct HouseholdRow {
        std::string path;
        std::string name;
        std::string info;
        std::vector<MemberPreview> members;
    };
    struct AgeChip {
        std::string id;
        std::string label;
    };
    struct MemberChip {
        std::string initial;
        std::string color;
        bool selected = false;
        std::string name;
        std::string photo;  // portrait (chemin relatif à data/ui), vide tant qu'il n'existe pas
    };

private:
    cas::Appearance& look() { return members_[static_cast<size_t>(current_)]; }
    void change(const std::function<void(cas::Appearance&)>& mutate, const std::string& action = {});
    void showMember();
    void refreshAll();
    void refreshItems();
    void refreshSliders();
    void refreshMembers();
    void refreshAges();
    void dressFor(cas::Appearance& a) const;
    // Reprend une famille enregistrée (foyer ou partie) : membres, liens, photos.
    void applyFamily(const nlohmann::json& data, const std::function<std::filesystem::path(size_t)>& photoOf);
    std::optional<nlohmann::json> editing_;  // partie modifiée (sinon : nouvelle partie)
    void undoStep();
    void redoStep();
    void applyAge(const std::string& age);
    void selectCategory(const std::string& category);
    void refreshPersonality();
    void refreshRelations();
    void pruneRelations();
    nlohmann::json membersJson();
    void loadHousehold(const std::string& path);
    cas::Appearance randomSim(const std::string& sex = {}, const std::string& age = {});
    void applyFocus();
    void loadPersonality();  // données de personnalité (textes dans la langue active)
    void refreshLibrary();   // fenêtre « Mes foyers »
    void retranslate() override;

    std::unique_ptr<cas::Catalog> catalog_;
    std::unique_ptr<cas::NameBank> names_;
    std::unique_ptr<sim::Personality> personality_;
    std::unique_ptr<cas::CharacterAssembly> character_;
    std::mt19937 rng_{std::random_device{}()};
    std::vector<cas::Appearance> members_;
    std::vector<std::vector<cas::Appearance>> undo_;
    std::vector<std::vector<cas::Appearance>> redo_;
    int current_ = 0;
    std::string lastAction_;
    bool confirmQuit_ = false;
    std::string returnLot_;  // garde-robe : terrain où revenir (vide : création / modification de la famille)
    bool dragging_ = false;

    // Données liées à l'interface
    std::string firstName_;
    std::string familyName_;
    std::string sex_ = "F";
    std::string age_ = "young_adult";
    std::vector<AgeChip> ages_;
    std::string tab_ = "body";
    std::string category_ = "identity";
    std::string categoryLabel_;
    std::string categoryIcon_;
    std::string categorySubtitle_;
    bool isGrid_ = true;
    bool hasSeparates_ = false;
    std::string nameOrder_ = "first_last";  // option : ordre des champs Prénom / Nom
    std::string group_ = "identity";            // famille de catégories : look, style, mind
    std::map<std::string, std::string> lastCategory_;  // dernière catégorie ouverte par famille
    std::string ageLabel_;
    // Fortune de départ (nouvelle famille) : montant de chaque adulte en FCFA (même ordre que members_ ; -1 = pas encore
    // réglé, part égale des fonds par défaut). Le total du foyer ne dépasse pas economy.xml StartingFunds max ; chacun
    // a son propre compte, ouvert avec ce montant à la création de la partie.
    std::vector<long long> fundsShares_;
    bool fundsVisible_ = false;
    std::string fundsLabel_, fundsTotal_;
    bool fundsCanAdd_ = false, fundsCanRemove_ = false;
    long long& fundsShare(size_t member);
    long long fundsHousehold();
    void refreshFunds();
    // Diplôme de départ (nouvelle famille, ados et adultes) : le plus haut diplôme (cas::Appearance::diploma), les
    // précédents sont acquis aussi ; licence : une filière de school.xml.
    std::vector<std::string> degreeMajors_;
    std::vector<AgeChip> diplomaLevels_, diplomaMajors_, diplomaSeries_, diplomaDomains_;
    // Diplômes de départ (data/tuning/diplomas.xml) : compétences données par chaque diplôme (« certificat », « brevet »,
    // « bac_<série> », « licence_<filière> »), séries du bac, série du bac qui mène à chaque filière.
    std::map<std::string, std::map<std::string, int>> diplomaSkills_;
    std::vector<std::string> bacSeries_, certDomains_;
    std::map<std::string, std::string> majorBac_;
    std::string diplomaSerie_, diplomaDomain_, diplomaSkillsText_;
    std::map<std::string, int> startingSkills(const std::string& diploma) const;
    bool diplomaVisible_ = false;
    // Enfants : la classe (CP, CE, CM) ; ados : le cycle et, au second cycle, la série (school.xml Level / Orientation).
    std::map<std::string, std::vector<std::string>> classesByAge_;   // âge -> niveaux, dans l'ordre
    std::map<std::string, bool> classWithSeries_;
    std::vector<AgeChip> classLevels_, classSeries_;
    std::string classLevel_, classSerie_;
    bool classVisible_ = false;
    std::string diplomaLevel_, diplomaMajor_;
    void refreshDiploma();
    // Photos des membres (même ordre que members_) : fichier PNG et apparence photographiée.
    struct Portrait {
        std::filesystem::path file;
        std::string look;  // apparence au moment de la photo (sans le prénom)
    };
    std::vector<Portrait> portraits_;
    std::string portraitPending_;     // apparence en attente de photo (vide : rien en cours)
    uint64_t portraitChangedAt_ = 0;  // dernier changement d'apparence (photo différée pendant les réglages)
    uint64_t portraitSerial_ = 0;     // noms de fichiers uniques (le cache d'images de l'interface)
    void updatePortraits();
    std::filesystem::path portraitDirectory() const;
    std::string gridFilter_ = "all";  // grille Coiffure : all, ou un style (short, medium, long, curly, tied)
    struct GridFilter {
        std::string id, label;
    };
    std::vector<GridFilter> gridFilters_;  // styles qui ont au moins une coiffure pour ce personnage
    std::string accessoryZone_ = "glasses";  // catégorie Accessoires : zone affichée (cas::kAccessoryZones)
    bool showGridFilter_ = false;  // contenus récents : haut et bas séparés
    bool showHelp_ = false;
    bool canUndo_ = false;
    bool canRedo_ = false;
    std::string error_;
    std::string quitLabel_;
    bool canAdd_ = true;
    bool canRemove_ = false;
    std::vector<GridItem> items_;
    std::vector<GridItem> skinChips_;  // teintes de peau du panneau Corps
    std::vector<GridItem> clothColors_;  // couleurs d'un vêtement (catégories Haut, Bas, Tenue, Chaussures, Chapeau)
    std::vector<SliderRow> sliders_;
    std::vector<MemberChip> chips_;
    std::vector<sim::Relation> relations_;
    std::vector<RelationRow> relationRows_;
    int relationTarget_ = -1;  // membre avec qui on définit le lien (onglet Liens)
    std::vector<HouseholdRow> households_;
    bool showLibrary_ = false;
    bool showSave_ = false;
    std::string saveName_;
    std::string toast_;
    std::string shownToast_;  // message affiché et instant d'apparition (disparition automatique)
    uint64_t toastShownAt_ = 0;
    std::vector<AspirationCard> aspirations_;
    std::vector<PreferenceRow> preferenceRows_;
    std::vector<Theme> themes_;
    std::string theme_ = "activities";
    std::string preferenceCount_;
    std::string preferenceError_;
    std::vector<Theme> traitGroups_;
    std::vector<TraitChip> traitChips_;
    std::vector<TraitChip> chosenTraits_;
    std::string traitGroup_ = "emotional";
    std::string traitCount_;

    // ---- Tatouages (CasTattoos.cpp) : liste du membre, zone, motif, encre, placement.
public:
    struct TattooRow {
        int index = 0;
        std::string thumb;
        std::string label;  // zone
        bool selected = false;
    };
    struct TattooOption {
        std::string id;
        std::string label;
        std::string thumb;
        std::string color;
        bool selected = false;
    };

private:
    void bindTattoos(Rml::DataModelConstructor& model);
    void refreshTattoos();
    void focusTattooZone();                 // tourne le personnage vers la zone du tatouage choisi
    void changeTattoo(const std::function<void(cas::Tattoo&)>& edit, const std::string& action = {});
    void applyLook();                       // montre le membre sur le personnage 3D (aperçu sans vêtements compris)
    bool previewingSkin() const;            // aperçu sans vêtements actif (pas de photo du membre pendant ce temps)
    std::vector<TattooRow> tattooRows_;
    std::vector<TattooOption> tattooZones_;
    std::vector<TattooOption> tattooDesigns_;
    std::vector<TattooOption> tattooInks_;
    std::vector<SliderRow> tattooSliders_;  // valeurs de 0 à 1 (bornes de la zone)
    int tattooIndex_ = -1;                  // tatouage choisi dans la liste du membre
    std::string tattooZone_ = "upperarm_l"; // zone proposée pour le prochain tatouage
    bool tattooAllowed_ = false;
    bool tattooCanAdd_ = false;
    bool tattooUndress_ = true;             // aperçu sans vêtements
    bool tattooWrap_ = false;               // motif choisi = bracelet (pas de rotation)
    std::string tattooCount_;
};

// Mode construction d'un terrain : pièces, murs, portes, fenêtres et meubles sur une grille de 1 m.
// Chaque action est payée avec les fonds de la famille, annulable (Ctrl+Z / Ctrl+Y) et enregistrée.
class LotScreen final : public Screen {
public:
    // Murs à l'ouverture du terrain (développement : --murs-hauts pour vérifier les portes avec leurs battants).
    static std::string& defaultWallMode() {
        static std::string mode = "cutaway";
        return mode;
    }
public:
    LotScreen(Game& game, nlohmann::json save, std::string lotId);
    ~LotScreen() override;
    void onEscape() override;
    bool onEvent(SDL_Event& event) override;
    void tick() override;

    struct FurnitureChoice {
        std::string id;
        std::string name;
        std::string price;
        std::string category;
        std::string icon;  // icône de son rayon
        bool selected = false;
        std::string photo;  // vignette du meuble (coloris choisi pour celui qui est choisi) ; vide : icône
    };
    // Coloris du meuble choisi (pastilles sous le catalogue).
    struct VariantChoice {
        std::string id;
        std::string color;
        std::string label;
        bool selected = false;
    };
    struct FurnitureTab {
        std::string id;
        std::string label;
        std::string icon;  // caractère de l'icône (UTF-8)
    };
    // Portes et fenêtres (modèles), peintures et sols : choix de la palette.
    struct FinishChoice {
        std::string id;
        std::string kind;   // door, window, paint, floor
        std::string name;
        std::string price;
        std::string color;  // pastille de couleur (peintures, sols)
        bool selected = false;
    };
    // Mode vie : membres du foyer (sélection, action en cours) et menu d'actions d'un meuble.
    struct LiveMember {
        int index = 0;
        std::string name;
        std::string photo;
        std::string activity;
        bool selected = false;
        std::string mood;       // émotion dominante (« Joyeux »)
        std::string moodColor;  // sa couleur
    };
    struct MoodletChip {
        std::string label;
    };
    // Discussion : catégories (onglets) et interactions proposées avec la personne cliquée.
    struct SocialTab {
        std::string id;
        std::string icon;
        std::string label;
    };
    struct SocialItem {
        std::string id;
        std::string category;
        std::string label;
        std::string tone;    // friendly, awkward, hostile
        bool usable = true;
        std::string reason;  // pourquoi c'est verrouillé
    };
    // Bulle au-dessus d'une personne qui discute (position à l'écran, en pixels).
    // Musique d'un lieu (cabine du DJ...) : notes animées au-dessus (<lieu>.ambient.json).
    struct MusicSource {
        glm::vec3 position{0.0f};  // repère du monde
        int level = 0;
    };
    std::vector<MusicSource> music_;
    struct NoteView {
        std::string left;
        std::string top;
        std::string icon;
        std::string opacity;
        std::string size;
    };
    std::vector<NoteView> notes_;
    struct BubbleView {
        std::string left;
        std::string top;
        std::string icon;
        bool speaking = false;
    };
    // Fenêtre des relations : une carte par personne.
    struct RelationCard {
        std::string uid;
        std::string name;
        std::string photo;
        std::string family;       // « Épouse », « Frère »... ou vide
        std::string level;        // « Ami », « Connaissance »...
        std::string friendship;   // largeur de la jauge (« 62% » : -100 à 100 ramené à 0-100 %)
        bool negative = false;    // relation mauvaise (jauge rouge)
        std::string romance;      // palier romantique, vide : aucun
        std::string romanceWidth;
        // Autres dimensions : largeur des jauges (« 62% ») ; confiance et respect de -100 à 100 ramenés à 0-100 %.
        std::string trustWidth, respectWidth, familiarityWidth, jealousyWidth;
        bool distrust = false;    // confiance négative (jauge rouge)
        bool contempt = false;    // respect négatif
        bool jealous = false;     // jalousie > 0 : jauge montrée
        std::string facts;        // ce qu'il sait de l'autre
        std::string unknown;      // « 3 choses à découvrir »
        std::string memories;     // derniers souvenirs partagés (sim/Relations)
        std::string grudge;       // « Vous en veut » (brouille), vide sinon
        std::string date;         // prochain rendez-vous avec lui, vide sinon
        // Fiche de la personne (clic sur sa vignette) : âge, métier, logement, couple.
        std::string age, job, home, couple;
    };
    struct JobCard {
        std::string id;
        std::string name;
        std::string hours;
        std::string days;
        std::string pay;
        bool current = false;
    };
    struct ActionChoice {
        std::string id;
        std::string label;
    };
    // Téléphone : une ligne d'application (prévision, message, membre de la famille, recharge).
    struct PhoneLine {
        std::string id;     // identifiant de l'action (montant de recharge...)
        std::string title;
        std::string detail;
    };
    // Appli Messages : une ligne par contact, les bulles d'une discussion, les réponses possibles.
    struct ChatRow {
        std::string contact, name, role, last, time, photo, initial;
        int unread = 0;
        bool online = false;
    };
    struct ChatBubble {
        bool mine = false;
        std::string text, time;
    };
    struct ChatChoice {
        std::string id, text;
    };
    // Quatre en ligne : une case de la grille (de gauche à droite, rangée du haut d'abord).
    struct FourCell {
        int who = -1;        // -1 vide, 0 vous, 1 l'ordinateur
        bool legal = false;  // sa colonne peut recevoir un jeton (à vous de jouer)
        bool win = false;    // fait partie de l'alignement gagnant
    };
    // Appli Emploi : cartes d'offres, échelons de la carrière.
    struct JobOffer {
        std::string id, icon, name, first, pay, desc, hours, days;
        bool current = false;
        std::string req, hint, state;   // compétences exigées (et les siennes), où les apprendre ; state : open, ok, missing, pending
    };
    // Appli Emploi : une candidature (en attente, acceptée, refusée) et la réponse du recruteur.
    struct JobApp {
        std::string id, icon, name, status, detail, state;
    };
    struct LadderRow {
        std::string title, pay, state;   // state : done, current, next
    };
    // Appli Banque : une ligne générique (factures, budget, objectifs, historique, papiers, crédits, personnes).
    struct BankRow {
        std::string id, icon, title, detail, amount, action, width, photo;
        bool flag = false;
    };
    struct BankChip {
        std::string id, label;
        bool active = false;
        std::string icon;   // icône (caractère Phosphor), facultative : raccourcis de Tukki
    };
    // Palabre : une publication du fil.
    struct PostRow {
        std::string id, name, initial, photo, meta, text, image, likes, comments, c1, c2, topicIcon;
        bool liked = false, mine = false;
    };
    // Bourse : une entreprise de la cote, avec un petit graphique de 8 barres.
    struct StockRow {
        std::string id, ticker, name, sector, price, change, color, h1, h2, h3, h4, h5, h6, h7, h8;
        bool up = true;
    };
    struct QuizAnswerRow {
        std::string text, state;   // state : vide, right, wrong
    };
    // Fenêtre de choix d'une action (plat à cuisiner, en-cas, boisson).
    struct MenuChoice {
        std::string id;
        std::string label;
        std::string detail;  // origine, durée
        std::string color;   // pastille (« #E39A4F ») si l'image manque
        std::string image;   // image du plat (assets/ui/food/<id>.png, tools/blender/build_food.py)
        std::string minutes; // « 45 min »
    };
    // Jauge d'un besoin du personnage choisi.
    struct NeedBar {
        std::string label;
        std::string width;  // « 73% »
        std::string level;  // good, ok, low, critical (couleur)
        int trend = 0;      // 1 : remonte, -1 : baisse vite, 0 : baisse lente
    };
    // File d'actions du personnage choisi (position 0 : en cours).
    struct QueueChip {
        int position = 0;
        std::string label;
        std::string icon;  // caractère de la police d'icônes Phosphor
        bool current = false;
        std::string progress;  // largeur de la barre d'avancement (« 40% ») ; vide : pas de barre
    };

private:
    void setMode(const std::string& mode);
    void tickLive(float realSeconds);
    void refreshLive();
    void refreshClock();
    void setSpeed(sim::GameSpeed speed);
    void openActions(int furniture, float pixelX, float pixelY);
    void closeActions();
    struct Snapshot {
        build::Blueprint blueprint;
        long long money = 0;   // solde du compte qui a payé, avant le changement
        std::string account;   // ce compte (identifiant du personnage ; vide : argent commun)
    };
    void setTool(const std::string& tool);
    void updateHover(float pixelX, float pixelY);
    void press();
    void release();
    // Applique une modification payante : contrôle des fonds, historique, sauvegarde, rendu.
    bool commit(const std::function<bool(build::Blueprint&)>& change, long long cost, const std::string& done);
    void persist();
    void undoStep();
    void redoStep();
    void rebuild();
    void redrawWalls();  // vue seulement (mode des murs, caméra) : le plan ne change pas
    void refreshLabels();
    void refreshHint();
    void say(const std::string& message);
    long long funds() const;          // argent de celui qui agit (le personnage choisi)
    std::string actorUid() const;
    void followSelected();  // caméra verrouillée sur le personnage choisi (double-clic)
    std::string actorName() const;
    // Appli Banque : compte affiché, montant de virement choisi (rang dans economy.xml).
    std::string bankView_;
    size_t bankAmount_ = 2;
    std::string bankViewed() const;
    void refreshBank();
    bool bankDo(const std::string& id);
    bool structureAllowed() const;
    void retranslate() override;

    nlohmann::json save_;
    std::string lotId_;
    std::vector<world::Neighborhood> neighborhoods_;
    world::Lot lot_;
    std::unique_ptr<build::BuildCatalog> catalog_;
    build::Blueprint blueprint_;
    std::vector<build::CollisionBox> decorBoxes_;  // décor des lieux : rectangles exacts (collisions)
    std::shared_ptr<world::NeighborhoodView> city_;   // gardée d'un terrain à l'autre (Game::cityView)
    std::unique_ptr<build::LotView> view_;
    // Trajets du travail : il sort jusqu'à la rue, un taxi Tukki arrive par la route, l'emmène et repart ; le soir, il le
    // dépose au même endroit. Visible dans la vue où l'on joue (le terrain et les rues autour).
    struct Commute {
        enum class Stage { Approach, Waiting, Boarding, Leaving };
        std::string uid;
        std::string name;
        bool homeward = false;  // retour du travail
        bool taxi = true;       // sans assez d'argent : à pied, pas de taxi (école : le car scolaire)
        bool school = false;    // trajet de l'école (car scolaire, pas de course à payer)
        bool toHome = false;    // il rentre chez lui (besoin vital sans solution sur ce lieu) : arrivé, il est à la maison
        Stage stage = Stage::Approach;
        world::RoadNetwork::Route path;  // route parcourue à l'étape en cours
        float travelled = 0.0f;
        float timer = 0.0f;
        long long price = 0;
        glm::vec2 curbLot{0.0f};  // où il attend son taxi (ou en descend), au bord du terrain
        int ownCar = -1;          // il conduit la voiture du foyer (save["cars"]) ; -1 : taxi ou car scolaire
        SkinnedModel* vehicle = nullptr;  // voiture dessinée (taxi, car scolaire ou voiture du foyer)
    };
    std::vector<Commute> commutes_;
    // Livraison (appli Livraison) : le livreur arrive en scooter par la route, s'arrête devant la maison (la commande
    // est rangée au frigo à ce moment-là), puis repart.
    struct DeliveryRun {
        nlohmann::json order;
        world::RoadNetwork::Route path;
        float travelled = 0.0f;
        float timer = 0.0f;
        // 0 : arrive en scooter ; 1 : descend ; 2 : marche jusqu'à la porte (sac en main) ; 3 : se baisse et pose le sac ;
        // 4 : revient au scooter ; 5 : remonte et repart.
        int stage = 0;
        std::string courier;          // identifiant du livreur (personne de passage)
        glm::vec2 parked{0.0f};       // où le scooter est garé (repère de la ville)
        float parkedHeading = 0.0f;
        glm::vec2 target{0.0f};       // où il pose le sac (repère du terrain) : devant le grand portail, sinon la porte
        bool viaGate = false;
        std::vector<glm::vec2> walk;  // chemin à pied du scooter au portail (repère du terrain)
        // Drone (Dlivr livre par drone) : vol bas au-dessus de la rue, puis jusqu'au portail ; étapes 10 : vole vers la
        // maison ; 11 : descend ; 12 : pose le colis ; 13 : remonte ; 14 : repart par le même chemin.
        bool drone = false;
        glm::vec3 pos{0.0f};          // repère de la ville (y : hauteur)
        float heading = 0.0f;
    };
    std::vector<DeliveryRun> deliveryRuns_;
    std::unique_ptr<SkinnedModel> scooterModel_;
    std::unique_ptr<SkinnedModel> droneModel_, droneRotorModel_;   // drone de livraison et son hélice (build_drone.py)
    float rotorAngle_ = 0.0f;
    void advanceDrone(DeliveryRun& run, float seconds);
    std::unique_ptr<SkinnedModel> bagModel_;           // sac de livraison (Kenney, CC0)
    std::vector<std::pair<glm::vec3, float>> bags_;    // sacs déposés devant la porte (position, temps restant)
    void startDelivery(const nlohmann::json& order);
    std::array<bool, 4> blockedSides() const;   // côtés du terrain collés à un voisin (le livreur ne les longe pas)
    // Chemin à pied dans la ville (hors des terrains : trottoirs, allées entre les maisons) depuis la chaussée la plus
    // proche jusqu'au point goal (repère de la ville). Renvoie les points du chemin, le premier étant sur la chaussée.
    std::vector<glm::vec2> footPathToRoad(glm::vec2 goal) const;
    void handOver(const nlohmann::json& order);
    void dropParcel(const DeliveryRun& run);   // le colis posé derrière le portail : un objet à récupérer
    void clearStoredParcels();                 // colis rangés au frigo : le sac disparaît
    void advanceDeliveries(float seconds);
    std::unique_ptr<world::RoadNetwork> lotRoads_;
    // Promenade dans la ville (mode vie) : hors du terrain, le personnage marche sur les trottoirs et dans les rues ;
    // un clic sur un lieu de la ville (ou sur sa maison, en visite) l'y emmène à pied, et on y entre en arrivant.
    std::unique_ptr<world::CityWalk> cityWalk_;
    struct FootTrip {
        std::string uid;         // celui qui y va (le personnage choisi au moment du clic)
        int lot = -1;            // parcelle visée (city_->neighborhood().lots)
        glm::vec2 step{0.0f};    // seuil devant son entrée (ville)
    };
    std::optional<FootTrip> footTrip_;
    void walkInTown(glm::vec2 point);      // clic dans la rue (repère de la ville)
    void advanceFootTrip();                 // arrivé au seuil : on entre
    void enterOnFoot(const FootTrip& trip);
    sim::Transport transport_;
    std::unique_ptr<SkinnedModel> taxiModel_;
    std::unique_ptr<SkinnedModel> busModel_;  // car scolaire (assets/city/vehicules/car_scolaire.glb)
    glm::vec2 curbRoad_{0.0f};   // arrêt du taxi sur la route (ville)
    glm::vec2 curbLot_{0.0f};    // où il l'attend, au bord du terrain (repère du terrain)
    // school : trajet de l'école (car scolaire s'il est abonné, sinon à pied ; gratuit, besoins de la classe).
    void startCommute(const std::string& uid, const std::string& name, bool homeward, bool school = false, bool toHome = false);
    void advanceCommutes(float seconds);
    std::vector<Stage3D::Prop> commuteProps() const;
    // Prix du trajet du travail : le carburant s'il prend la voiture du foyer (garée ici à l'aller ; à son travail au
    // retour), sinon la course Cab Éco ; car : la voiture qu'il prend (-1 : aucune).
    long long commuteFare(const std::string& uid, bool homeward = false, int* car = nullptr) const;
    // Travail vu d'un autre terrain que la maison : sur son lieu de travail, il prend son poste sur place (pas de taxi) ;
    // journée finie hors de la maison, il rentre chez lui seul (taxi payé ou à pied), et le jeu le suit s'il n'y a plus
    // personne de la famille ici.
    bool atWorkplace(const std::string& uid) const;
    void startWorkOnSite(const std::string& uid, const std::string& name);
    bool returnHomeAfterWork(const std::string& uid, const std::string& name);
    // Rentrer seul : un besoin vital sans solution sur ce lieu, il rentre à la maison (Cab, voiture ou à pied).
    bool goHomeAlone(const std::string& uid, const std::string& need);
    long long homeFare(int* car) const;   // course Cab (ou carburant) de ce lieu à la maison
    // Il est arrivé chez lui : il quitte ce terrain ; plus personne de la famille ici (follow) : le jeu le suit.
    void arriveHome(const std::string& uid, bool follow);
    std::vector<Snapshot> undo_;
    std::vector<Snapshot> redo_;
    std::vector<FurnitureChoice> furnitureChoices_;
    std::vector<FurnitureTab> furnitureTabs_;
    std::string furnitureCategory_;  // rayon affiché dans la palette
    std::vector<FinishChoice> finishChoices_;
    std::string doorStyle_;
    std::string windowStyle_;
    std::string paintId_;
    std::string floorId_;
    void refreshFinishes();
    // Faces de murs à peindre / cases à couvrir pour la position visée (Maj : toute la pièce).
    std::vector<std::pair<build::Edge, int>> paintTargets() const;
    std::vector<glm::ivec2> floorTargets() const;
    long long openingPrice(const build::WallSegment& wall) const;
    std::string tool_;  // vide : aucun outil (visite)
    std::string furnitureId_ = "bed_single";
    std::string furnitureVariant_;               // coloris choisi pour le prochain achat
    std::vector<VariantChoice> variantChoices_;
    std::vector<std::string> catalogPhotos_;     // vignettes du catalogue à rendre (une par image) : « id » ou « id__coloris »
    std::set<std::string> catalogPhotoTried_;
    std::filesystem::path catalogPhoto(const std::string& id, const std::string& variant) const;
    void refreshVariants();
    void takeCatalogPhoto();
    std::string tenure_;  // owner, tenant ou vide (visite)
    std::string wallMode_ = defaultWallMode();  // up, cutaway, down
    int cameraSide_ = -1;               // quart de tour de la caméra (murs découpés recalculés quand il change)
    bool canUndo_ = false;
    bool canRedo_ = false;
    std::string lotName_;
    std::string fundsLabel_;
    std::string hint_;
    std::string costLabel_;
    std::string toast_;
    uint64_t toastAt_ = 0;
    // état de la souris sur le terrain (coordonnées locales, en mètres)
    glm::vec2 local_{0.0f};
    bool hoverValid_ = false;
    bool dragging_ = false;
    glm::ivec2 dragStart_{0};
    int rotation_ = 0;
    bool orbiting_ = false;   // clic droit maintenu : tourner et incliner
    bool panning_ = false;    // clic molette maintenu : glisser la vue
    float lastMouseX_ = 0.0f;
    float lastMouseY_ = 0.0f;
    float lastHoverX_ = 0.0f;  // dernière position de la souris sur le terrain (aperçu recalculé après un clic)
    float lastHoverY_ = 0.0f;
    uint64_t lastTick_ = 0;   // caméra au clavier et au bord de l'écran (déplacement continu)
    // --- mode vie (sa propre maison) : la famille vit, le temps passe ; en construction, le temps est en pause.
    std::string mode_ = "build";  // « live » ou « build »
    bool canLive_ = false;
    bool canBuild_ = false;   // sa propre maison (un lieu public se visite seulement)
    bool visiting_ = false;   // la famille est sur place, dans un lieu de la ville
    // Maison partagée (cour commune) : notre studio (cases [x0, x1) × [z0, z1)) ; on ne meuble que lui.
    bool shared_ = false;
    std::optional<world::RentalUnit> ownUnit_;
    bool mine(const build::Furniture& f) const;  // meuble (ou emplacement) dans notre logement
    std::string lockMessage(const build::Furniture& f) const;  // pourquoi on ne peut pas le toucher (clé de texte)
    std::unique_ptr<live::Interactions> interactions_;
    std::unique_ptr<live::LiveMode> live_;
    sim::TimeTuning timeTuning_;
    sim::Careers careers_;
    sim::AgingTuning aging_;
    sim::UtilitiesTuning utilitiesTuning_;  // avant time_ : les factures de l'horloge s'y réfèrent
    sim::BankTuning bankTuning_;            // avant time_ : intérêts et mensualités de l'horloge
    sim::SchoolTuning schoolTuning_;        // avant time_ : école, collège, université
    std::unique_ptr<sim::TimeSession> time_;
    std::vector<LiveMember> liveMembers_;
    std::vector<ActionChoice> actionChoices_;
    std::vector<QueueChip> queueChips_;
    std::vector<NeedBar> needBars_;
    std::string moodTitle_;   // humeur du personnage choisi (panneau des besoins)
    std::string moodColor_;
    std::vector<MoodletChip> moodletChips_;
    sim::WeatherTuning weatherTuning_;
    std::unique_ptr<sim::Weather> weather_;
    world::SkyTuning skyTuning_;  // ciel de la ville (data/tuning/sky.xml) : couleurs, astres, nuages, lumière
    std::string weatherLabel_;  // « Harmattan · 24 °C » (carte de l'horloge)
    std::unique_ptr<ColorMesh> rainDrop_;  // trait de pluie (dessiné dehors seulement)
    std::unique_ptr<ColorMesh> rainSplash_;  // éclaboussure d'une goutte au sol
    std::unique_ptr<SkinnedModel> bird_;     // oiseau de la vie du décor (vol animé)
    std::unique_ptr<ColorMesh> insect_;      // insecte autour des lampes
    std::vector<glm::vec3> lampSpots_;       // lampes allumées (insectes la nuit)
    float wildlifeClock_ = 0.0f;
    float wetness_ = -1.0f;            // humidité du terrain (0 sec, 1 détrempé) ; -1 : pas encore évaluée
    long long wetnessMinute_ = 0;      // minute de jeu de la dernière évaluation
    std::vector<int> roomCells_;          // numéro de pièce de chaque case (-1 : dehors) : pas de pluie dedans
    void applyWeather();                  // ciel, lumière, éclairs, effets sur les besoins, libellé (chaque image)
    std::vector<Stage3D::Prop> rainProps(float rain);  // traits de pluie dehors (pas dans les pièces)
    // Vie du décor : vols d'oiseaux qui traversent le ciel le jour (mouettes au bord de mer, moineaux ailleurs),
    // insectes qui tournent autour des lampes la nuit.
    std::vector<Stage3D::Prop> wildlifeProps(float realSeconds, bool raining);
    long long lastFlashMinute_ = -1;
    float flash_ = 0.0f;                  // éclair en cours (secondes réelles restantes)
    std::vector<MenuChoice> menuChoices_;
    // Téléphone : point d'entrée vers les factures, la météo, les messages, la famille.
    bool phoneOpen_ = false;
    std::string phoneApp_;            // vide : écran d'accueil ; services, weather, messages, family
    std::vector<PhoneLine> phoneLines_;
    std::string phoneStatus_;         // crédit du compteur, facture d'eau...
    std::deque<std::string> messages_;  // derniers avis (les plus récents d'abord)
    // Écran d'accueil du téléphone : messages non lus (cloche), météo et argent (pastilles), prochaine étape (carte).
    int phoneUnread_ = 0;                // cloche : avis non lus + messages non lus du personnage choisi
    int noticeUnread_ = 0;
    // Messages entre personnages (sim/Messaging) : fils enregistrés dans save["messages"].
    sim::MessagingTuning messagingTuning_;
    sim::Messenger messenger_;
    std::mt19937 msgRng_{std::random_device{}()};
    long long messagesMinute_ = -1;
    long long lastStormDay_ = -1;
    std::map<std::string, std::vector<std::string>> messageEvents_;   // propriétaire -> événements (salary...)
    std::string chatTab_ = "chats";      // chats, notices
    std::string chatFilter_ = "all";     // all, unread, online
    std::string chatContact_;            // discussion ouverte
    std::vector<ChatRow> chatRows_;
    std::vector<ChatBubble> chatBubbles_;
    std::vector<ChatChoice> chatChoices_;
    std::string chatName_, chatStatus_, chatPhoto_, chatInitial_, chatTyping_;
    std::vector<sim::Contact> contactsOf(const std::string& owner, int hour) const;
    std::string contactPhoto(const std::string& uid) const;
    // Photos des habitants qu'on n'a jamais croisés (appli Capital) : demandées par la vue, prises une par image
    // (personnage monté hors du terrain, même cadrage que Relations), gardées avec la sauvegarde.
    void wantPhoto(const std::string& uid);
    void takeQueuedPhoto();
    std::vector<std::string> photoQueue_;
    bool arrivalFramed_ = false;          // caméra d'arrivée déjà centrée sur le personnage choisi
    // Mode photo (P) : interface cachée, flou de profondeur marqué ; Espace photographie, Échap ou P pour sortir.
    bool photoMode_ = false;
    int photosTaken_ = 0;
    int photoTestFrames_ = 0;  // option --photo : images attendues avant la photo de contrôle
    void togglePhotoMode();
    void takePhoto();
    std::set<std::string> photoTried_;   // demandées une fois : un échec n'est pas retenté à chaque rafraîchissement
    void tickMessages();
    void refreshChats();
    void refreshChat();
    void updateBell();
    // Applis du téléphone (PhoneApps.cpp) : liaisons de l'interface et vues.
    void bindPhoneApps(Rml::DataModelConstructor& model);
    bool phoneCustom_ = false;
    int homePage_ = 0;               // page de l'écran d'accueil du téléphone       // l'appli ouverte a sa propre vue (pas la liste de lignes)
    // Applis (suite, PhoneApps2.cpp) : Bourse, Contacts, Livraison, Guide, Personnel, Entreprise, Formations,
    // Fortunes, Voitures. Vues génériques : un onglet, un élément choisi, des listes de lignes et de pastilles.
    void bindMoreApps(Rml::DataModelConstructor& model);
    void refreshMoreApp();
    void moreAction(const std::string& action, const std::string& arg);
    // Store (applis à installer) et Blink, la néobanque (BlinkApp.cpp, sim/Blink).
    void refreshBlinkApp();
    void refreshStaffRows();                                              // Jobly, onglet Personnel
    // Crushy : la fiche d'une personne de la ville (personnel des lieux ou habitant) ; rendez-vous donné à un habitant
    // (il s'y rend vraiment : sim/WorldLife) ; activité de la ville qui se fait à ce lieu.
    const nlohmann::json* datingPerson(const std::string& uid) const;
    // Crushy : depuis le match, chacun a-t-il écrit au moins un message (Messages) ?
    bool chattedSinceMatch(const std::string& me, const std::string& other) const;
    void meetAt(const std::string& resident, const std::string& lot, long long startMinute, int minutes);
    void staffAction(const std::string& action, const std::string& arg);
    void blinkAction(const std::string& action, const std::string& arg);
    sim::BlinkTuning blinkTuning_;
    // eGov : démarches, suivi des demandes, documents (EGovApp.cpp, sim/EGov). retireOldFeatures : entreprises (ex-
    // Comptoir) rachetées à leur valeur, personnel de maison congédié (fonctions retirées du jeu).
    sim::EGovTuning egovTuning_;
    // Agora, le journal de la ville (NewsApp.cpp, sim/News) : articles notés là où le jeu vit les événements.
    sim::NewsTuning newsTuning_;
    void reportNews(const std::string& kind, const nlohmann::json& params);
    void tickNews();      // édition du matin
    void refreshNews();
    std::string familyName(const std::string& uid) const;
    void refreshEGov();
    void egovAction(const std::string& action, const std::string& arg);
    void tickEGov();
    void retireOldFeatures();
    bool debugShapes_ = false;        // F4 : debug collisions
    float debugShapesTimer_ = 0.0f;
    void updateDebugShapes(float seconds);
    nlohmann::json* residentRecord(const std::string& uid);   // habitant ou personnel : sa fiche (son argent)
    bool hasIdCard(const std::string& uid) const;
    bool blinkInstalled_ = false;
    void tickLife();
    long long personWorth(const std::string& uid) const;
    bool hasHomeLot() const;
    long long lifeHour_ = -1;
    sim::StockTuning stockTuning_;
    sim::HouseholdTuning householdTuning_;
    sim::BusinessTuning businessTuning_;
    sim::CourseTuning courseTuning_;
    std::string appTab_, appSel_, appSearch_, appTitle_, appSub_, appValue_, appValue2_, appNote_, appColor_ = "#A77BC4", appWidth_ = "0%";
    bool appFlag_ = false, appFlag2_ = false;
    std::vector<BankRow> appRows_, appRows2_, appRows3_, appChart_;
    std::vector<BankChip> appChips_, appChips2_, appChips3_;
    std::vector<StockRow> stockRows_;
    size_t stockAmount_ = 1, moneyAmount_ = 2;
    std::string carFilter_ = "all", carColor_, companySector_ = "boutique", stockPeriod_ = "30", guideTopic_;
    std::vector<std::string> courseQuiz_;
    size_t courseIndex_ = 0;
    int courseScore_ = 0, courseAnswered_ = -1;
    std::vector<int> courseOrder_{1, 2, 3, 4};
    std::string courseOpen_, coursePhase_;
    long long lastDividendMonth_ = -1;
    // Santé, Rencontres, Immobilier (PhoneApps3.cpp).
    sim::HealthTuning healthTuning_;
    sim::DatingTuning datingTuning_;
    sim::CoupleLifeTuning coupleTuning_;
    // Visite chez une famille d'habitants (maison habitée, la famille du joueur y est arrivée) : mode vie dans leur maison,
    // ni mobilier ni factures.
    bool houseVisit_ = false;   // vie de couple des habitants (sim/CityCouples, dating.xml <CoupleLife>)
    sim::RealtyTuning realtyTuning_;
    std::string lifeA_, lifeB_, lifeC_, lifeWidth_ = "0%";
    size_t offerIndex_ = 2, yearsIndex_ = 1;
    std::string rideClassSel_ = "eco";   // appli Tukki : gamme choisie
    bool payCash_ = false;
    long long lifeDay_ = -1;
    void lifeAction(const std::string& action, const std::string& arg);
    void refreshLifeApp();
    void tickLifeApps();
    void moveInPartner(const std::string& uid);
    // Jeux (suite) : Ludo, billard, course de taxi, mots mêlés, défis du jour, classements.
    sim::Ludo ludo_{4};
    float ludoWait_ = 0.0f;
    std::vector<std::string> ludoNames_;
    std::vector<BankRow> ludoCells_, ludoPlayers_;
    std::string ludoStatus_, ludoDice_;
    bool ludoCanRoll_ = false, ludoOver_ = false, ludoCounted_ = false;
    sim::Billiards pool_;
    float poolAngle_ = 3.14159f, poolPower_ = 0.7f, poolWait_ = 0.0f;
    std::vector<BankRow> poolBalls_, poolDots_;
    std::vector<BankChip> poolPowers_;
    std::string poolStatus_, poolGroups_;
    bool poolMyTurn_ = false, poolOver_ = false, poolCounted_ = false;
    sim::TaxiRun taxiRun_;
    std::vector<BankRow> runThings_;
    std::string runScore_, runTaxiLeft_ = "50%", runBest_;
    bool runOver_ = false, runRunning_ = false, runCounted_ = false;
    sim::WordTuning wordTuning_;
    sim::WordSearch words_;
    std::vector<BankRow> wordCells_, wordList_;
    std::string wordsTheme_, wordsStatus_;
    int wordPick_ = -1;
    float wordsTime_ = 0.0f;
    bool wordsDone_ = false, wordsCounted_ = false;
    sim::ChallengeTuning challengeTuning_;
    std::vector<BankRow> challengeRows_, leaderRows_;
    std::vector<BankChip> leaderChips_;
    std::string leaderGame_ = "four", gamesRecords_;
    // Boutique de jeux : catégorie choisie, vignettes, jeu à la une.
    std::string gamesCat_ = "all", gsFeature_, gsFeatureName_, gsFeatureText_, gsFeatureIcon_, gsFeatureArt_;
    std::vector<BankRow> gsTiles_;
    std::vector<BankChip> gsCats_;
    void finishGame(const std::string& game, bool win, int score);
    void refreshLudo();
    void refreshPool();
    void refreshRun();
    void refreshWords();
    void refreshChallenges();
    void refreshGameStore();
    void refreshLeaders();
    void gameAction(const std::string& action, const std::string& arg);
    void tickMoreGames(float realSeconds);
    // Palabre (réseau social)
    sim::FeedTuning feedTuning_;
    sim::SocialFeed feed_;
    long long feedHour_ = -1;
    bool visitPosted_ = false;
    std::string palTab_ = "feed", palSub_ = "all", palGroup_, palTopic_ = "daily", palPhoto_ = "none", palAudience_ = "all";
    bool palCompose_ = false;
    std::vector<PostRow> palPosts_;
    std::vector<BankRow> palGroups_, palEvents_, palSuggest_, palBadges_;
    std::vector<BankChip> palTopics_, palPhotos_;
    std::string palMeName_, palMePhoto_, palMeInitial_, palMeStats_, palFriends_, palFriendsWidth_ = "0%", palGroupTitle_, palNotice_;
    int palUnread_ = 0;
    std::vector<sim::FeedPerson> feedPeople() const;
    std::string furniturePhoto(const std::string& id) const;   // vignette du meuble, vide tant qu'elle n'est pas faite
    std::string carPhoto(int index) const;                       // vignette de la voiture du foyer (même règle)
    static std::string roleText(const std::string& role);        // poste du personnel ou métier d'un habitant (« resident:… »)
    // Relations vivantes (sim/Relations) : invitations des amis, rendez-vous tenus ou manqués, conjoint inquiet le soir ;
    // réponse à une invitation (accepter / refuser dans les Messages).
    void tickRelations();
    void answerInvitation(const std::string& owner, const std::string& contact, bool accept);
    void palabreEvent(const std::string& uid, const std::string& trigger, const nlohmann::json& params, float chance = 0.6f);
    void refreshPalabre();
    void palabreAction(const std::string& action, const std::string& arg);
    void tickPalabre();
    int deliveredCount(const std::string& furniture) const;
    void refreshFurnitureLabels();
    // Banque
    std::string bankTab_ = "home", bankFilter_ = "all";
    bool bankHidden_ = false;
    std::string bkName_, bkKind_, bkBalance_, bkToday_, bkWorth_, bkSavings_, bkRate_, bkTrust_, bkTrustWidth_ = "0%", bkLimit_,
        bkLoanPreview_, bkAmount_, bkPayer_, bkMonthIn_, bkMonthOut_, bkNumber_, bkHolder_;
    bool bkHasAccount_ = false, bkCanLoan_ = false;
    std::vector<BankChip> bankHolders_, bankAmounts_, bankFilters_, loanAmountChips_, loanMonthChips_;
    std::vector<BankRow> bankBills_, bankBudget_, bankPeople_, bankGoals_, bankPresets_, bankHistory_, bankDocs_, bankLoans_, bankChart_;
    size_t loanAmount_ = 0, loanMonths_ = 1;
    long long householdWorth() const;
    void refreshBankApp();
    // Option --audit-deplacements : audite ce terrain, écrit le rapport, puis ouvre le suivant (ou quitte).
    void runWalkAudit();
    // Option --controle-sauvegarde : le jeu vit quelques heures (accéléré), est mis en pause et sauvegardé (version A),
    // rechargé par le même chemin qu'une partie (nouvel écran), qui se met en place temps arrêté puis est sauvegardé
    // (version B) ; les différences vont dans controle-sauvegarde.txt. true : l'écran est remplacé ou le jeu quitte.
    bool runSaveCheck();
    // Option --controle-vie [heures] : la famille vit (copie de la partie, vitesse maximale) ; à chaque image, relevé
    // des problèmes : personnage coincé (il marche sans avancer 20 min), action interminable, besoin à zéro, inactif
    // malgré un besoin pressant. Rapport controle-vie.txt à la fin.
    void watchLife();
    void writeLifeReport();
    struct LifeTrack {
        glm::vec2 pos{0.0f};
        long long movedAt = 0;
        bool stuckNoted = false;
        std::string action;
        long long actionSince = 0;
        bool longNoted = false;
        long long idleSince = -1;
        bool idleNoted = false;
        std::map<std::string, long long> zeroAt;   // besoin -> dernière minute notée à zéro
        int actions = 0;                           // actions commencées
    };
    std::map<std::string, LifeTrack> lifeTracks_;
    std::vector<std::string> lifeIssues_;
    int checkFrames_ = 0;   // images vécues par cet écran pendant le contrôle (avant la version A)
    // État vivant de l'écran (ce qui n'est pas forcément dans la sauvegarde) : famille, trajets du travail et de
    // l'école, course Cab, promenade, livraisons en cours.
    nlohmann::json runtimeState() const;
    // Enregistre l'état vivant du terrain dans la sauvegarde : les personnages (LiveMode::store) et les trajets en cours
    // de l'écran (save["trips"][terrain] : travail et école, course Cab, promenade vers un lieu, livraisons), que
    // restoreTrips reprend au chargement (Trips.cpp). Seul chemin pour écrire l'état vivant avant une sauvegarde.
    void storeLive();
    void storeTrips();
    void restoreTrips();
    SkinnedModel* rideVehicle(const std::string& rideClass);   // voiture de la gamme Cab (chargée une fois)
    // Voitures du foyer (sim/Household carLocation) : leur modèle (assets/city/vehicules/voiture_<modèle>.glb, chargé
    // une fois), la place où elles se garent devant ce terrain (le long du trottoir, avant l'arrêt des taxis ; une
    // place par voiture garée ici), et leur dessin quand elles y sont garées.
    SkinnedModel* familyCarModel(int index);
    std::pair<glm::vec2, glm::vec2> parkingSpot(int slot) const;   // point de la route (ville) et sens de la voiture
    glm::mat4 parkedCarPose(int slot) const;
    // Même règle pour n'importe quelle parcelle (voitures des habitants garées chez eux ou là où ils sont allés) :
    // curb = point de la route où s'arrête le taxi de cette parcelle.
    int parkingCapacity(const world::Lot& lot) const;   // places le long de sa clôture (+ garage)
    // Une place libre pour une voiture d'habitant qui se gare à cette parcelle : son garage, le long de sa clôture, puis
    // (lieu très fréquenté) plus loin dans la rue, jamais devant une maison d'autrui ni dans un carrefour, jamais sur une
    // autre voiture (taken : centres des voitures déjà garées). Toujours une place : aucune voiture ne disparaît.
    glm::mat4 freeParking(const world::Lot& lot, std::vector<glm::vec2>& taken, bool& garageTaken) const;
    // Places dans la parcelle (NeighborhoodView::parking : x, z, cap), et le point de la route devant une place (on y
    // entre en marche avant, on en ressort en marche arrière).
    const std::vector<glm::vec3>& lotSpots(const world::Lot& lot) const;
    glm::vec2 spotMouth(const glm::mat4& spot) const;
    std::pair<glm::vec2, glm::vec2> parkingSpotAt(const world::Lot& lot, glm::vec2 curb, int slot) const;
    glm::mat4 parkedCarPoseAt(const world::Lot& lot, glm::vec2 curb, int slot) const;
    glm::vec2 curbOf(const world::Lot& lot) const;
    std::vector<Stage3D::Prop> parkedCarProps();
    int parkedSlot(int index) const;   // rang de la voiture parmi celles garées ici ; -1 : pas ici
    int parkedCarUnder(glm::vec3 from, glm::vec3 dir);   // voiture du foyer garée ici sous la souris ; -1
    std::map<std::string, std::unique_ptr<SkinnedModel>> familyCarModels_;
    static constexpr const char* kOwnCar = "own";   // « gamme » de l'appli Cab : la voiture du foyer garée ici
    void bankAction(const std::string& action, const std::string& arg);
    void checkBudgets();
    long long lastBudgetCheck_ = -1;
    // Emploi
    std::string jobTab_ = "offers";
    std::vector<JobOffer> jobOffers_;
    std::vector<JobApp> jobApps_;
    void tickRecruiting();            // réponses des recruteurs (sim/Recruiting), chaque minute de jeu
    std::string skillGaps(const nlohmann::json& gaps) const;   // « Bureautique 1/3, Technique 0/4 »
    std::string learnHint(const std::string& career) const;    // où apprendre ce qu'exige ce métier
    std::vector<LadderRow> jobLadder_;
    std::string jobIntro_, jmIcon_, jmName_, jmTitle_, jmLevel_, jmPay_, jmPerf_, jmPerfWidth_ = "0%", jmWarnings_, jmSchedule_,
        jmToday_, jmEffort_ = "normal", jmLeave_;
    bool jmHas_ = false;
    bool jmOnSite_ = false;   // métier qui se joue sur place (careers.xml OnSite)
    bool jmFollow_ = false;   // « Le suivre au travail » : à l'heure du départ, le jeu part avec lui sur son lieu de travail
    void refreshJobsApp();
    // Travail sur place (WorkShift.cpp, sim/Shift) : sur son lieu de travail pendant ses heures, le personnage reprend le
    // poste d'un membre du personnel ; des demandes arrivent (panneau « Au travail ») : servir un client, une tâche au
    // poste ; il fait le service de lui-même (live/Service.cpp), le joueur peut faire passer une table en premier.
    struct ShiftRow {
        std::string id;
        std::string icon;
        std::string text;
        std::string left;       // « 12 min »
        bool urgent = false;    // moins d'un quart de la patience
        bool ordered = false;   // il y va déjà
    };
    std::vector<ShiftRow> shiftRows_;
    std::string shiftTitle_, shiftStats_, shiftWorker_;
    bool shiftOpen_ = false;
    long long shiftMinute_ = -1;
    void bindShift(Rml::DataModelConstructor& model);
    void tickShifts();
    void shiftGo(const std::string& demand);
    void refreshShift();
    void shiftDayEnd(const std::string& uid, const std::string& name);   // bilan de la journée jouée (au work_end)
    bool followToWork(const std::string& uid);                          // départ « Le suivre au travail » (work_leave)
    void applyForJob(const std::string& id);
    void storeWorkMood(const std::string& uid);
    // École (SchoolApp.cpp) : besoins en classe, humeur au départ, annonces de l'horloge, appli École.
    sim::NeedRates schoolNeeds(const nlohmann::json& member) const;
    void storeSchoolMood(const std::string& uid);
    void schoolNotice(const sim::TimeSession::Notice& n);
    void schoolCompleted(const std::string& uid, const std::string& action);  // devoirs faits (action finie)
    void schoolSocial(const std::string& who, const std::string& other, const std::string& interaction, bool success);
    void refreshSchoolApp();
    void schoolVisit();   // un parent à l'école de l'élève convoqué : rencontre avec l'enseignant
    // Applis École, Collège et Université : une même vue (SchoolApp.cpp), filtrée par niveau.
    std::string ownerName(const std::string& company) const;   // propriétaire d'une entreprise cotée (prénom nom)
    static bool isSchoolApp(const std::string& app) { return app == "school" || app == "college" || app == "university"; }
    void schoolAction(const std::string& action, const std::string& arg);
    sim::NeedRates workNeeds(const nlohmann::json& member) const;
    // Appli Jeux : awalé contre l'ordinateur, quiz du continent ; scores dans save["games"].
    sim::FourInRow four_;
    float fourWait_ = 0.0f;
    sim::QuizTuning quizTuning_;
    sim::QuizRound quiz_;
    std::vector<FourCell> fourCells_;
    bool fourOver_ = false;
    std::string fourStatus_;
    std::string quizQuestion_, quizProgress_, quizScore_, quizFeedback_;
    std::vector<QuizAnswerRow> quizAnswers_;
    bool quizAnswered_ = false, quizDone_ = false, quizCounted_ = false;
    std::string gamesFourRecord_, gamesQuizRecord_;
    void refreshGames();
    void refreshFour();
    void refreshQuiz();
    void tickGames(float realSeconds);
    void startPhoneGame();
    std::string phoneWeather_;
    std::string phoneMoney_;
    std::string phoneTipTitle_;
    std::string phoneTipText_;
    std::string phoneTipButton_;
    std::string phoneTipApp_;
    void refreshPhoneHome();
    void refreshPhone();
    std::string menuTitle_;
    std::string menuAction_;
    int menuFurniture_ = -1;
    void openMenu(int furniture, const std::string& action, const std::string& menuOverride = {});
    void closeMenu();
    std::string cameraMode_ = "free";  // free, iso, follow
    std::string cameraLabel_;          // infobulle du bouton caméra (mode en cours)
    bool needsOpen_ = false;           // panneau des besoins déplié (humeur en détail)
    std::string topCamera_ = "free";   // vue du dessus à retrouver en quittant l'épaule (Tab)
    void setCamera(const std::string& mode);
    float followClearance(const glm::vec3& focus) const;
    int furnitureUnder(float pixelX, float pixelY);  // meuble visé par la souris, en volume (-1 : aucun)
    int hovered_ = -1;                               // meuble survolé en mode vie (contour blanc)
    int hoveredPerson_ = -1;                         // personne survolée (famille ou habitant) : contour blanc
    int actionFurniture_ = -1;
    int actionPerson_ = -1;  // menu d'actions ouvert sur une personne (saluer, discuter)
    void openPersonActions(size_t person, float pixelX, float pixelY);
    // Discussion avec la personne cliquée : onglets par catégorie, interactions (ton, verrou).
    std::vector<SocialTab> socialTabs_;
    std::vector<SocialItem> socialItems_;
    std::string socialCategory_ = "chitchat";
    std::string socialTitle_;
    std::string socialSub_;
    void refreshSocial();
    std::vector<BubbleView> bubbles_;
    // Fenêtres Relations et Travail (raccourcis de la carte du personnage).
    bool relationsOpen_ = false;
    std::vector<RelationCard> relationCards_;
    std::string relationsTitle_;
    RelationCard relation_;        // fiche ouverte (clic sur une vignette)
    bool relationShown_ = false;
    std::string relationUid_;
    void refreshRelations();
    bool jobsOpen_ = false;
    std::vector<JobCard> jobCards_;
    std::string jobsStatus_;
    void refreshJobs();
    std::unique_ptr<sim::Personality> personality_;  // noms des traits, rêves et goûts appris en discutant
    std::string factText(const std::string& fact) const;
    void takeJob(const std::string& id);
    // F3 : panneau de débogage de l'autonomie (besoins, scores, blocages) du personnage choisi.
    bool debugOpen_ = false;
    std::vector<std::string> debugLines_;
    uint64_t debugAt_ = 0;
    void refreshDebug();
    std::string actionTitle_;
    std::string actionLeft_ = "0px";
    std::string actionTop_ = "0px";
    std::string clockTime_;
    std::string clockDate_;
    int clockSpeed_ = 1;
    bool clockBoost_ = false;  // tout le foyer dort : le temps file (vitesse « nuit »)
    std::string clockBoostLabel_;  // « tout le monde dort » ou « tout le monde est au travail »
    // Étages : niveau affiché (0 : rez-de-chaussée), libellé, et dernier niveau connu du personnage choisi (la vue le
    // suit quand il monte ou descend l'escalier).
    int viewLevel_ = 0;
    // Sortie en taxi : qui vient avec le personnage choisi (les autres restent sur ce terrain).
    struct Companion {
        int index = 0;
        std::string name;
        std::string photo;
        bool going = false;
    };
    std::vector<Companion> companions_;
    std::string companionsTitle_;
    std::string rideDestination_;
    void openCompanions(const std::string& destination);
    void departRide();
    // Course Tukki commandée sur le téléphone : ceux qui partent sortent jusqu'au trottoir, la voiture de la gamme
    // choisie arrive par la route devant le terrain, ils montent, elle repart ; à la fin de la course (payée par celui
    // qui commande, une seule fois : identifiant fixé à la commande), on arrive au lieu choisi. La grande carte de la
    // ville ne s'ouvre pas.
    struct TaxiRide {
        enum class Stage { Coming, Boarding, Leaving };
        Stage stage = Stage::Coming;
        int to = -1;                       // parcelle visée (city_->neighborhood().lots)
        std::vector<std::string> riders;   // le personnage choisi d'abord, puis ceux qu'il emmène
        std::vector<glm::vec2> spots;      // où chacun attend au bord du trottoir (repère du terrain)
        int ownCar = -1;                   // voiture du foyer (save["cars"]) conduite par le premier passager ; -1 : un Cab
        std::string payer;
        std::string rideClass;
        std::string transactionId;
        sim::RideQuote quote;
        SkinnedModel* vehicle = nullptr;
        world::RoadNetwork::Route path;    // arrivée, puis départ
        float travelled = 0.0f;
        float timer = 0.0f;
        float waited = 0.0f;               // secondes depuis l'arrivée de la voiture (on n'attend pas indéfiniment)
        bool arrived = false;
    };
    std::optional<TaxiRide> taxiRide_;
    // Dépose à l'arrivée d'une course Cab : la voiture arrêtée au bord du trottoir, les passagers descendent, puis
    // elle repart par la route (purement visuel : la course est déjà payée).
    struct DropOff {
        SkinnedModel* vehicle = nullptr;
        world::RoadNetwork::Route path;
        float timer = 0.0f;
        float travelled = 0.0f;
    };
    std::optional<DropOff> dropOff_;
    void advanceDropOff(float seconds);
    std::map<std::string, std::unique_ptr<SkinnedModel>> rideVehicles_;  // voitures des gammes (chargées à la demande)
    void advanceTaxiRide(float seconds);
    void finishTaxiRide();
    // Le personnage choisi est monté en voiture (course commandée, taxi du travail) : point du sol (monde) de la
    // voiture, que la caméra suit jusqu'au changement de lieu ; vide sinon.
    std::optional<glm::vec2> rideCameraPoint() const;
    // Arrivée sur un autre terrain (à pied ou en taxi) : ces personnages y sont maintenant, devant son entrée (step :
    // point de la ville), les autres restent où ils étaient ; puis on charge ce terrain.
    void arriveAt(int lot, const std::vector<std::string>& who, glm::vec2 step, const std::string& active);
    // Vie de la ville (sim/WorldLife) : la famille restée ailleurs et les habitants vivent leur journée ; ceux qui sont
    // sur ce terrain y apparaissent (habitants de passage), arrivent ou repartent ; passants et voitures dans les rues.
    sim::WorldLifeTuning worldLife_;
    sim::CityEconomyTuning cityEconomy_;   // argent et patrimoine des habitants et du personnel (sim/CityEconomy)
    sim::NeedsTuning worldNeeds_;
    bool worldReady_ = false;
    void tickWorldLife();
    void cityEconomyEvent(const sim::CityEconomyEvent& event);   // publication Palabre de l'habitant concerné
    void syncResidents(bool atLoad);
    std::vector<std::string> passersby_;
    SkinnedModel* vehicleFile(const std::string& file);   // assets/city/vehicules/<file>.glb, chargé une fois
    void advanceAmbient(float seconds);
    // Véhicules de la ville : de vrais trajets, pas un décor. Chaque voiture d'habitant (person["car"]) et chaque Cab de
    // la flotte (save["cabs"], 6 permanents, plus si besoin) a une position à tout instant : garée à une place gardée
    // (« spot »), ou en route d'un point à un autre par les routes (« trip » / « legs » : points, heures de départ et
    // d'arrivée, de sim/WorldLife). Elle ne quitte la ville que par une route au bord de la carte (travail, école).
    void updateCityVehicles();
    std::vector<Stage3D::Prop> cityVehicleProps();
    glm::vec2 cityExit(glm::vec2 near) const;   // bout de route hors de la ville le plus proche (trajets hors carte)
    // Habitants qui marchent : leur vrai chemin (trottoirs, de la porte de départ à la porte d'arrivée), et l'endroit où
    // ils en sont à cette minute ; dessinés là où ils sont (personnages du mode vie), jamais au hasard.
    void updateWalkers();
    float pathMeters(const std::string& fromLot, const std::string& toLot, bool walking);   // vrai chemin (mis en cache)
    // Habitants dans un lieu en plein air voisin (parc, plage, piscine : world_life.xml <Outdoor>) : visibles d'ici, à une
    // place libre du lieu (person["world"]["spot"], gardée), où ils se promènent ; ils y entrent à pied en arrivant et en
    // repartent à pied d'où ils sont.
    void updatePresence(float seconds);
    // Caméra qui suit quelqu'un d'autre que la famille (double-clic sur un habitant, un passant) : son identifiant ; vide :
    // elle suit le personnage choisi.
    std::string followUid_;
    std::vector<std::string> present_;
    std::vector<std::string> leaving_;   // repartis à pied d'un lieu en plein air : finissent leur chemin, sans être recalés
    std::map<std::string, std::vector<glm::vec4>> lotObstacles_;   // parcelle -> rectangles des obstacles (repère monde)
    std::map<std::string, float> presenceTimer_;
    std::map<std::string, float> pathCache_;
    // Occupants des voitures visibles : un chauffeur dans chaque voiture (taxi, trajets, circulation), les passagers
    // du taxi assis à l'arrière ; places lues dans les modèles (repères « seat_<n> », tools/blender/city/voitures.py).
    void seatVehicleOccupants();
    const std::vector<glm::vec3>& seatsOf(const SkinnedModel* model);
    std::map<const SkinnedModel*, std::vector<glm::vec3>> seatCache_;
    std::set<std::string> drivers_;
    std::set<std::string> seatedRiders_;
    std::string houseModel_;  // dossier des morceaux Blender de la maison (assets/houses/<id>), vide : murs du plan
    std::optional<build::Furniture> moving_;  // meuble pris en main (outil Déplacer), reposé au prochain clic
    int followedLevel_ = 0;
    bool multiLevel_ = false;
    std::string levelLabel_;
    void setViewLevel(int level);
    int displayLevels() const;  // niveaux que le bouton d'étage parcourt (plan, ou rez-de-chaussée / étage d'un lieu)
    i18n::Params about(const std::string& name) const;  // {name}, {il}, {e} : accords selon le personnage
    long long shownMinute_ = -1;
    float liveRefresh_ = 0.0f;
};

// Choix de la maison : quartier vu de haut, parcelles cliquables, achat avec les fonds de la famille.
// Remplacera l'entrée dans le terrain quand le mode vie existera (étape suivante de la feuille de route).
class NeighborhoodScreen final : public Screen {
public:
    NeighborhoodScreen(Game& game, nlohmann::json save);
    ~NeighborhoodScreen() override;
    void onEscape() override;
    bool onEvent(SDL_Event& event) override;
    void tick() override;

    struct LotTag {
        int index = 0;
        std::string name;
        std::string price;
        std::string left = "0px";  // position de l'étiquette à l'écran (px)
        std::string top = "0px";
        bool visible = false;
        bool selected = false;
        bool owned = false;
        bool affordable = false;
        bool house = false;
        bool place = false;  // lieu de la ville (pas un logement) : icône seule, nom au survol
        bool here = false;   // la famille s'y trouve (après une sortie en taxi)
        std::string icon;    // caractère de l'icône (UTF-8)
    };
    struct FamilyMember {
        std::string name;
        std::string initial;
        std::string color;
        std::string photo;
        std::string uid;
        bool payer = false;    // c'est lui qui paie (achat, location, taxi)
        bool canPay = false;   // il a de l'argent (compte ou poche)
        bool atWork = false;   // au travail : il ne voyage pas avec la famille
    };
    // Gamme proposée par l'application de VTC (Éco, Confort, Van) pour le trajet en préparation.
    // Logement d'une maison partagée (cour commune), dans la fiche : libre (on peut le louer), pris, ou le nôtre.
    struct UnitRow {
        int index = 0;
        std::string name;
        std::string price;
        bool free = false;
        bool mine = false;
        bool affordable = false;
        bool vacant = false;  // personne n'y habite (libre, même si on habite déjà ici)
    };
    struct RideOption {
        std::string id;
        std::string name;
        std::string price;
        std::string detail;  // places, nombre de voitures
        bool selected = false;
        bool affordable = false;
    };

private:
    // --- Sorties en ville : commande d'un taxi (application Tukki), trajet animé, paiement à l'arrivée.
    enum class RideStage { None, Quote, Waiting, Riding };
    struct Trip {
        RideStage stage = RideStage::None;
        int from = -1;  // parcelles de départ et d'arrivée
        int to = -1;
        world::RoadNetwork::Route route;     // trajet de la famille
        world::RoadNetwork::Route approach;  // arrivée du chauffeur jusqu'au point de départ
        std::string rideClass = "eco";
        sim::RideQuote quote;
        std::string transactionId;  // créé à la commande : le paiement à l'arrivée ne peut pas être doublé
        int pickupMinutes = 0;
        long long orderedAt = 0;  // minute de jeu de la commande : l'arrivée = commande + attente + trajet
        float travelled = 0.0f;  // mètres parcourus sur le chemin en cours
        uint64_t lastTicks = 0;
    };
    void openRide();
    void chooseRide(const std::string& id);
    void confirmRide();
    void cancelRide();
    void finishRide();
    void advanceRide();
    void refreshRide();
    void placeVehicle(const world::RoadNetwork::Route& path, float travelled);
    int locationLot() const;  // où se trouve la famille (sa maison par défaut)
    // --- Temps du jeu : horloge unique (pause, ×1, ×3, ×8), affichée en haut à gauche.
    void setSpeed(sim::GameSpeed speed);
    void refreshClock();
    void showNotices();

    void select(int lot);
    void buy();
    bool ownsProperty(const std::string& lot) const;   // maison achetée dans Nomad, gardée comme bien
    void rent();
    void move(int lot, const std::string& tenure, int unit = -1);  // emménager (achat ou location ; unit : studio)
    void photographMissingMembers();
    void refreshTags();
    void refreshSelection();
    long long funds() const;           // argent de celui qui paie
    // Celui qui agit dans le quartier (paie le logement et le taxi) : choisi sur les portraits ; c'est aussi le
    // personnage choisi en arrivant dans la maison (save["active_sim"]).
    std::string payerUid_;
    std::string payerLabel_;
    void choosePayer(const std::string& uid);
    int ownedLot() const;
    void retranslate() override;

    nlohmann::json save_;
    std::vector<world::Neighborhood> neighborhoods_;
    std::shared_ptr<world::NeighborhoodView> view_;   // gardée d'un écran à l'autre (Game::cityView)
    std::vector<LotTag> tags_;
    std::vector<UnitRow> units_;  // logements de la maison partagée sélectionnée
    std::vector<FamilyMember> family_;
    std::string familyName_;
    std::string fundsLabel_;
    std::string hoodName_;
    std::string hoodDescription_;
    std::string bannerTitle_;  // « Où allez-vous vivre ? » sans logement, puis selon l'endroit où est la famille
    std::string toast_;
    uint64_t toastAt_ = 0;
    int selected_ = -1;
    int hovered_ = -1;
    bool hasSelection_ = false;
    bool selHouse_ = false;
    bool selOwned_ = false;
    bool canBuy_ = false;
    bool forSale_ = true;  // la maison sélectionnée s'achète (sinon : location seulement)
    // Terrain de placement (investment) : acheté sans y habiter (save["properties"]), revendu à sa valeur du moment.
    bool selInvestment_ = false;
    bool landOwned_ = false;
    bool canSell_ = false;
    Rml::String sellLabel_;
    void buyLand();
    void sellLand();
    bool selPlace_ = false;
    std::string selKind_;
    std::string selActivities_;
    std::string selName_;
    std::string selFacts_;
    std::string selDescription_;
    std::string selPrice_;
    std::string buyLabel_;
    std::string buyHint_;
    bool canRent_ = false;
    std::string rentLabel_;
    std::string tenure_;  // owner / tenant (logement actuel)
    sim::Transport transport_;
    sim::TimeTuning timeTuning_;
    sim::Careers careers_;
    sim::AgingTuning aging_;
    sim::BankTuning bankTuning_;            // avant time_ : intérêts et mensualités de l'horloge
    sim::SchoolTuning schoolTuning_;        // avant time_ : école (inscriptions, classe, frais)
    sim::UtilitiesTuning utilitiesTuning_;  // avant time_ : les factures de l'horloge s'y réfèrent
    std::unique_ptr<sim::TimeSession> time_;
    uint64_t lastTicks_ = 0;
    long long shownMinute_ = -1;
    std::string clockTime_;
    std::string clockDate_;
    int clockSpeed_ = 1;
    std::unique_ptr<world::RoadNetwork> roads_;
    std::unique_ptr<SkinnedModel> vehicle_;
    std::string vehicleId_;
    Trip trip_;
    std::vector<RideOption> rideOptions_;
    std::string rideStage_;  // « », « quote », « waiting », « riding » (panneau de l'application)
    std::string rideApp_;
    std::string rideFrom_;
    std::string rideTo_;
    std::string rideSummary_;
    std::string rideStatus_;
    std::string rideConfirm_;
    bool canConfirmRide_ = false;
    bool canTravel_ = false;
    bool canEnterPlace_ = false;  // la famille est dans ce lieu : on peut y entrer
    std::string travelLabel_;
    // Photos manquantes (familles créées avant les portraits) : prises une par une hors écran.
    std::vector<size_t> missingPhotos_;
    std::unique_ptr<cas::Catalog> catalog_;
    std::unique_ptr<cas::CharacterAssembly> sitter_;
    bool photoInProgress_ = false;
};

} // namespace afl::game

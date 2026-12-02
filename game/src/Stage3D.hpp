#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <volk.h>

#include "afl/renderer/SceneRenderer.hpp"
#include "afl/renderer/PostPass.hpp"
#include "afl/renderer/SkyPass.hpp"

namespace afl {
class ColorMesh;
class OffscreenTarget;
class SkinnedModel;
class Theme;
}

namespace afl::game {
namespace cas {
class CharacterAssembly;
}
namespace world {
class NeighborhoodView;
}
namespace build {
class LotView;
}

// Studio du menu : estrade lumineuse aux couleurs de la charte, halos, personnage animé, caméra.
class Stage3D {
public:
    Stage3D(SceneRenderer& scene, const Theme& theme, const std::filesystem::path& heroModel);
    ~Stage3D();

    // À appeler après Renderer::beginFrame() (écrit les données GPU de la frame courante).
    void update(float timeSeconds, VkExtent2D extent);
    void draw(VkCommandBuffer cmd);
    // Cartes d'ombre de la frame (avant la passe de la scène, hors de toute passe) : la scène vue de la lumière.
    void drawShadows(VkCommandBuffer cmd);

    static constexpr float kStageTop = 0.14f;  // dessus de l'estrade (m) : pieds du personnage
    enum class Framing { Menu, Creator, Neighborhood, Lot };
    void setFraming(Framing framing) { framing_ = framing; }
    Framing framing() const { return framing_; }
    // Personnage affiché à la place du héros du menu (créateur), nullptr pour revenir au héros.
    void showCharacter(cas::CharacterAssembly* character) { character_ = character; }
    // Menu : la famille de la dernière partie, côte à côte sur l'estrade (vide : le héros par défaut).
    void showGroup(std::vector<cas::CharacterAssembly*> group) { group_ = std::move(group); }
    void setHeading(float radians) { heading_ = radians; }
    // Créateur : hauteur visée et distance de la caméra (un bébé se filme de plus près qu'un adulte).
    void setCreatorFocus(float lookHeight, float distance) {
        targetFocusHeight_ = lookHeight;
        targetFocusDistance_ = distance;
    }
    float heading() const { return heading_; }
    // Options « Écran » : champ de vision et luminosité (en %).
    void setFieldOfView(int percent) { fovScale_ = static_cast<float>(percent) / 100.0f; }
    void setBrightness(int percent) { brightness_ = static_cast<float>(percent) / 100.0f; }
    // Options d'affichage qui touchent la scène : anticrénelage temporel (sinon FXAA, sans décalage de la caméra),
    // occlusion ambiante, profondeur de champ (menu, créateur), flou de mouvement (terrain, ville).
    struct Graphics {
        bool taa = true;
        bool shadows = true;   // options : ombres activées (sinon ni cartes d'ombre ni ombres des lampes)
        bool ambientOcclusion = true;
        bool depthOfField = true;
        bool motionBlur = false;
    };
    void setGraphics(const Graphics& graphics) { graphics_ = graphics; }
    // Taille de la scène 3D calculée (écran × échelle de rendu) : le décalage de l'anticrénelage temporel est d'une
    // fraction de SES pixels.
    void setRenderExtent(VkExtent2D extent) { renderExtent_ = extent; }
    // Ambiance météo du terrain : couleur et force de la lumière du soleil, de l'ambiance (ciel gris, voile ocre de
    // l'harmattan, flash d'éclair). Neutre : lumière du studio.
    struct Atmosphere {
        glm::vec3 sun{1.0f};      // multiplie la lumière principale
        glm::vec3 ambient{1.0f};  // multiplie l'ambiance
        glm::vec3 decor{1.0f};    // lumière du jour sur le décor (murs, sols, terrain) : sombre et bleutée la nuit
        glm::vec3 lightDirection{0.0f};  // d'où vient la lumière principale (soleil, lune) ; nulle : studio
        float wetness = 0.0f;  // terrain mouillé par la pluie (0 sec, 1 détrempé) : sols foncés, brillants, flaques
        glm::vec3 groundColor{0.0f};  // couleur dominante du sol (pelouse, sable...) : rebond sur le bas des objets
        float mist = 0.0f;  // brume du matin (0 à 1) : air blanchâtre au loin
        glm::vec4 grade{1.0f};  // étalonnage de l'ambiance : teinte (rgb) et saturation (a)
        float dust = 0.0f;  // poussière de l'harmattan (0 à 1) : air ocre
        float rain = 0.0f;     // pluie en ce moment (0 à 1) : ronds des gouttes dans les flaques
    };
    void setAtmosphere(const Atmosphere& atmosphere) { atmosphere_ = atmosphere; }
    // Ciel de la ville (terrain, quartier) : couleurs, astres, nuages ; le repère de la caméra est ajouté ici.
    // Sans ciel (std::nullopt), le fond pastel du thème reste derrière la scène.
    void setSky(std::optional<SkyPass::State> sky) { sky_ = sky; }
    // Personnage suivi (sa tête dans le monde, rayon) : le décor qui le cache est estompé ; w = 0 : rien.
    void setFocus(const glm::vec4& focus) { uniforms_.focus = focus; }
    std::optional<SkyPass::State> sky() const;
    // Post-traitement de l'image (occlusion ambiante, halo, exposition) selon le cadrage et la caméra de la frame.
    PostPass::Settings postSettings() const;
    // Lumières ponctuelles du terrain (lampes allumées, plafonniers des pièces) : position (monde), portée (m), couleur
    // × intensité. Au plus SceneUniforms::kMaxLights (les plus proches de la caméra sont gardées).
    struct PointLight {
        glm::vec3 position{0.0f};
        float radius = 4.0f;
        glm::vec3 color{1.0f};
    };
    void setPointLights(std::vector<PointLight> lights) { pointLights_ = std::move(lights); }

    // Quartier vu de haut (choix de la maison) : maquette affichée à la place de l'estrade.
    void showNeighborhood(world::NeighborhoodView* view) { neighborhood_ = view; }
    // Terrain en construction : plan rendu au milieu de la ville, caméra qui tourne autour.
    void showLot(build::LotView* view) { lot_ = view; }
    // Mode vie : personnages posés sur le terrain, et repère au sol sous le personnage choisi.
    struct Actor {
        cas::CharacterAssembly* body;
        glm::mat4 transform;
        bool highlight = false;  // survolé : contour blanc
    };
    void showActors(std::vector<Actor> actors) { actors_ = std::move(actors); }
    void showMarker(std::optional<glm::vec3> feet) { marker_ = feet; }
    struct Prop {
        const ColorMesh* mesh;
        glm::mat4 transform;
        glm::vec4 tint;
        const SkinnedModel* model = nullptr;  // modèle 3D (plat, verre) au lieu d'un volume simple
    };
    void showProps(std::vector<Prop> props) { props_ = std::move(props); }
    // Mosaïque de pudeur : une zone par personnage concerné (points du corps, monde) ; censorRects() les donne en
    // rectangles de l'écran (pixels) pour MosaicPass. Vue du terrain seulement.
    void showCensors(std::vector<std::vector<glm::vec3>> zones) { censors_ = std::move(zones); }
    std::vector<glm::vec4> censorRects() const;
    void setLotCamera(glm::vec2 center, float size) {
        lotCenter_ = center;
        lotSize_ = size;
        lotZoom_ = startLotZoom();
        lotPan_ = glm::vec2(0.0f);
        lotPitch_ = kDefaultLotPitch;
        glide_.reset();
    }
    // Changement de terrain sans coupure : la vue reste exactement où elle est (même point visé, même recul, même angle),
    // seuls le terrain de référence et ses limites changent.
    void moveLotCamera(glm::vec2 center, float size) {
        const glm::vec2 target = lotCenter_ + lotPan_;
        const float distance = lotSize_ * 2.1f * lotZoom_;
        lotCenter_ = center;
        lotSize_ = size;
        lotPan_ = target - center;
        lotZoom_ = std::clamp(distance / std::max(size * 2.1f, 1.0f), minLotZoom(), 1.8f);
        glide_.reset();
    }
    // Caméras du terrain :
    //  - Free   : libre (comme dans les jeux de simulation de vie) : tourner, incliner, glisser, zoomer ;
    //  - Iso    : isométrique, inclinaison fixe, rotation par quarts de tour (glisser ou Q / E), zoom et glissement ;
    //  - Follow : derrière l'épaule du personnage choisi (3e personne), tourner et incliner autour de lui, molette
    //             pour s'approcher ; elle se rapproche devant un mur plutôt que de passer derrière.
    enum class LotCamera { Free, Iso, Follow };
    void setLotCameraMode(LotCamera mode);
    LotCamera lotCameraMode() const { return lotCamera_; }
    void orbitLot(float radians);
    void turnIso(int quarters);  // vue isométrique : quart de tour (sens trigonométrique si > 0)
    // Direction (x, z) du terrain vers la caméra.
    glm::vec2 lotCameraDirection() const { return {std::sin(lotYaw_), std::cos(lotYaw_)}; }
    void tiltLot(float radians);
    // Déplacement de la vue : right / forward en fractions de la distance de la caméra (indépendant du zoom).
    void panLot(float right, float forward);
    // Promenade : jusqu'où la vue peut s'éloigner du terrain (m, depuis son centre) ; 0 : autour du terrain seulement.
    void setLotRoam(float reach) { lotRoam_ = reach; }
    // Vue libre ou isométrique : la caméra glisse en douceur jusqu'à viser ce point du sol (x, z, monde), sans changer
    // le zoom ni l'angle (double-clic sur le portrait d'un personnage). Interrompu dès que le joueur bouge la caméra
    // (glisser, tourner, incliner, zoomer), par resetLotCamera ou un changement de terrain.
    void glideLotTo(glm::vec2 point);
    // Caméra verrouillée sur un personnage (double-clic) : elle le suit (point du sol, monde, donné à chaque image par
    // setLotFollowPoint) en gardant le zoom et l'angle du joueur ; libérée dès qu'il la déplace (panLot) ou par
    // followOnLot(false).
    void followOnLot(bool on) { lotFollow_ = on; glide_.reset(); }
    void setLotFollowPoint(glm::vec2 point) { lotFollowPoint_ = point; }
    // Voiture où le personnage choisi est monté (point du sol, monde) : la vue du dessus et l'isométrique la suivent,
    // sans limite autour du terrain ; vide : la vue reprend comme avant.
    void setRideFocus(std::optional<glm::vec2> point) {
        if (rideFocus_ && !point && !lotFollow_) glide_ = Glide{glm::vec2(0.0f)};  // voiture partie : retour au terrain
        rideFocus_ = point;
    }
    bool followingOnLot() const { return lotFollow_; }
    void resetLotCamera() {
        glide_.reset();
        lotFollow_ = false;
        lotZoom_ = startLotZoom();
        lotPan_ = glm::vec2(0.0f);
        lotPitch_ = kDefaultLotPitch;
        followDistance_ = kFollowDistance;
        followPitch_ = kFollowPitch;
    }
    void zoomLot(float steps);
    // Mode photo : flou de profondeur plus marqué autour du point regardé (le reste comme en jeu).
    void setPhotoMode(bool on) { photoMode_ = on; }
    // Caméra qui suit : point visé (tête du personnage, monde) et recul maximal sans traverser de mur (m).
    void setFollowTarget(const glm::vec3& point, float maxDistance) {
        followPoint_ = point;
        followMax_ = maxDistance;
    }
    float followDistance() const { return followDistance_; }
    // Point du sol (x, z) sous un pixel de la fenêtre ; vide si le rayon ne touche pas le sol.
    // height : hauteur du plan visé (sol de l'étage affiché).
    std::optional<glm::vec2> pickGround(float pixelX, float pixelY, float height = 0.0f) const;
    // Hauteur du point visé par la caméra du terrain (sol de l'étage affiché) : elle y glisse doucement.
    void setLotHeight(float height) { lotHeightGoal_ = height; }
    // Rayon (origine, direction unitaire, monde) qui part de la caméra à travers ce pixel : viser des objets en volume.
    std::pair<glm::vec3, glm::vec3> pickRay(float pixelX, float pixelY) const;
    // Position à l'écran (pixels) d'un point 3D ; vide s'il est derrière la caméra.
    std::optional<glm::vec2> project(const glm::vec3& world) const;

    // Portrait du personnage du créateur (visage de trois quarts, même rendu illustré) écrit en PNG.
    // eyeHeight : hauteur des yeux au-dessus du sol (m) ; frameHeight : hauteur cadrée (m).
    // La photo est prise à la frame suivante (renderPendingPortrait) ; takeFinishedPortrait la récupère.
    void requestPortrait(std::filesystem::path file, float eyeHeight, float frameHeight);
    void renderPendingPortrait();  // après update(), avant la passe principale
    // Photo en pied d'un personnage posé (affiches publicitaires : --affiches), même rendu illustré, fond transparent.
    void renderPoster(cas::CharacterAssembly& character, const std::filesystem::path& file, uint32_t width, uint32_t height,
                      float heightM, float elevationDeg = 0.0f);  // élévation : caméra au-dessus (vue plongeante)
    std::optional<std::filesystem::path> takeFinishedPortrait();
    // Portrait immédiat d'un personnage déjà posé (habitant de la ville, dans sa pose du moment) : cadré sur sa tête
    // (position de l'articulation « head » dans le repère du modèle, échelle comprise), même rendu que les membres.
    bool renderHeadshot(cas::CharacterAssembly& character, const std::filesystem::path& file, glm::vec3 head);
    // Vignette d'un objet (meuble du marché d'occasion) : vu de trois quarts, en légère plongée, cadré sur sa boîte
    // englobante, fond transparent, même éclairage que les portraits.
    // Vignette d'un objet (trois quarts) ; extras : pièces dessinées dans le même repère (portes fermées d'un frigo).
    bool renderObject(SkinnedModel& model, const std::filesystem::path& file, const std::vector<SkinnedModel*>& extras = {});
    // Gros plan de contrôle (--prises) : le personnage posé sur l'estrade (pieds en (0, haut de l'estrade, 0)) et des
    // objets (transformations dans le repère du personnage en mètres), cadré sur focus (même repère) : frame mètres de
    // haut, caméra tournée de yaw autour de lui (0 : de face), un peu au-dessus (pitch).
    void renderCloseup(cas::CharacterAssembly& character, const std::vector<std::pair<const SkinnedModel*, glm::mat4>>& objects,
                       const std::filesystem::path& file, glm::vec3 focus, float frame, float yawDeg, float pitchDeg, uint32_t size);

private:
    SceneRenderer& scene_;
    std::unique_ptr<ColorMesh> opaque_;
    std::unique_ptr<ColorMesh> transparent_;
    std::unique_ptr<ColorMesh> cozyOpaque_;
    std::unique_ptr<ColorMesh> cozyTransparent_;
    std::unique_ptr<SkinnedModel> hero_;
    std::unique_ptr<SkinnedModel> room_;  // décor du créateur (dressing), facultatif
    SceneUniforms uniforms_;
    float time_ = 0.0f;
    Framing framing_ = Framing::Menu;
    cas::CharacterAssembly* character_ = nullptr;
    std::vector<cas::CharacterAssembly*> group_;
    float heading_ = 0.0f;
    float fovScale_ = 1.0f;
    Graphics graphics_;
    VkExtent2D renderExtent_{};
    float brightness_ = 1.0f;
    Atmosphere atmosphere_;
    std::optional<SkyPass::State> sky_;
    void drawContent(VkCommandBuffer cmd);  // contenu de la scène (passe normale ou carte d'ombre)
    void computeShadows(const glm::vec3& eye, float fovDegrees, float aspect);  // cascades de la frame
    std::array<glm::mat4, SceneUniforms::kCascades> lightViewProj_{};
    std::array<glm::mat4, SceneUniforms::kPointFaces> pointViewProj_{};  // faces d'ombre des lampes
    int pointShadowCount_ = 0;
    bool lotOnly_ = false;  // ombres des lampes : seulement le terrain (pas toute la ville)
    bool inShadow_ = false;   // drawContent appelé par les cartes d'ombre (noms des mesures GPU)
    void computeLightAndLamps();  // lumière du ciel, rebond du sol, lampes qui projettent des ombres
    glm::mat4 previousViewProj_{1.0f};  // anti-crénelage temporel : caméra de l'image précédente
    glm::mat4 reproject_{1.0f};
    uint32_t jitterFrame_ = 0;
    Framing lastFraming_ = Framing::Menu;
    bool historyReset_ = true;
    float focusDistance3D_ = 0.0f;  // profondeur de champ : distance caméra -> personnage (créateur, menu)
    float nearPlane_ = 0.1f;   // projection de la frame (post-traitement : profondeur linéaire)
    float farPlane_ = 1200.0f;
    float projX_ = 1.0f;
    float projY_ = -1.0f;
    glm::vec3 cameraForward_{0.0f, 0.0f, -1.0f};
    glm::vec3 cameraRight_{1.0f, 0.0f, 0.0f};  // × tan(demi-champ horizontal)
    glm::vec3 cameraUp_{0.0f, 1.0f, 0.0f};     // × tan(demi-champ vertical)
    std::vector<PointLight> pointLights_;
    float focusHeight_ = 0.95f;
    float focusDistance_ = 6.2f;
    float targetFocusHeight_ = 0.95f;
    float targetFocusDistance_ = 6.2f;

    struct PortraitRequest {
        std::filesystem::path file;
        float eyeHeight = 1.5f;
        float frameHeight = 0.4f;
    };
    world::NeighborhoodView* neighborhood_ = nullptr;
    build::LotView* lot_ = nullptr;
    std::vector<Actor> actors_;
    std::vector<Prop> props_;
    std::optional<glm::vec3> marker_;
    std::unique_ptr<ColorMesh> markerMesh_;
    glm::vec2 lotCenter_{0.0f};
    float lotHeight_ = 0.0f;
    float lotHeightGoal_ = 0.0f;
    float lotSize_ = 20.0f;
    float lotRoam_ = 0.0f;
    float lotPanLimit() const { return std::max(lotSize_ * 0.9f + 8.0f, lotRoam_); }
    float lotYaw_ = -0.5f;
    float lotZoom_ = 1.0f;
    bool photoMode_ = false;
    // Caméra du terrain au départ (phase 2 du plan : docs/plan-beau-jeu.md) : à hauteur de personnage plutôt que vue
    // d'avion : inclinée à 38°, à environ 18 m du point visé quelle que soit la taille du terrain (le joueur peut
    // toujours reculer jusqu'à la vue d'ensemble).
    static constexpr float kDefaultLotPitch = 0.6632f;  // 38°
    static constexpr float kStartLotDistance = 18.0f;
    float minLotZoom() const { return std::min(0.22f, 6.0f / std::max(lotSize_ * 2.1f, 1.0f)); }  // au plus près : ~6 m
    float startLotZoom() const { return std::clamp(kStartLotDistance / std::max(lotSize_ * 2.1f, 1.0f), minLotZoom(), 1.0f); }
    float lotPitch_ = kDefaultLotPitch;
    glm::vec2 lotPan_{0.0f};
    struct Glide {
        glm::vec2 pan{0.0f};
    };
    std::optional<Glide> glide_;  // glissement en cours vers un point visé (glideLotTo)  // décalage du point visé par rapport au centre du terrain (m)
    LotCamera lotCamera_ = LotCamera::Free;
    bool lotFollow_ = false;            // caméra verrouillée sur le personnage choisi (followOnLot)
    glm::vec2 lotFollowPoint_{0.0f};
    std::optional<glm::vec2> rideFocus_;  // voiture suivie (setRideFocus)
    std::vector<std::vector<glm::vec3>> censors_;
    static constexpr float kIsoPitch = 0.6155f;  // 35,26° : vraie vue isométrique
    float isoYaw_ = 0.7854f;                     // orientation visée (quarts de tour à partir de 45°)
    float isoDrag_ = 0.0f;                       // glissé accumulé avant de tourner d'un quart
    static constexpr float kFollowDistance = 3.2f;
    static constexpr float kFollowPitch = 0.32f;  // ~18° : au-dessus de l'épaule
    float followDistance_ = kFollowDistance;
    float followPitch_ = kFollowPitch;
    float followMax_ = kFollowDistance;
    glm::vec3 followPoint_{0.0f};
    glm::vec3 followEye_{0.0f};
    glm::vec3 followLook_{0.0f};
    bool followReady_ = false;  // positions lissées initialisées
    glm::mat4 viewProj_{1.0f};
    VkExtent2D extent_{1, 1};
    std::optional<PortraitRequest> portraitRequest_;
    std::optional<std::filesystem::path> portraitDone_;
    std::unique_ptr<OffscreenTarget> portraitTarget_;
};

} // namespace afl::game

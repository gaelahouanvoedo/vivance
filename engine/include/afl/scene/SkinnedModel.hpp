#pragma once

#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <utility>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <volk.h>

#include "afl/renderer/SceneRenderer.hpp"
#include "afl/scene/HandGrip.hpp"

struct cgltf_data;
struct cgltf_node;
struct cgltf_animation_sampler;

namespace afl {

// Modèle glTF animé par squelette (personnages MPFB/MakeHuman) : maillages, matériaux,
// textures (mipmaps), squelette et animations. Plusieurs modèles partageant le même squelette
// (tenue, coiffure, chaussures...) peuvent être animés en synchronisation via le même temps.
// Un fichier n'est chargé qu'une fois : sommets, formes, indices complets, textures et matériaux de base sont partagés
// par tous les modèles ouverts sur ce fichier (vingt personnages coiffés pareil = une seule coiffure en mémoire) ; chaque
// modèle n'a en propre que sa pose, ses poids de formes, ses triangles masqués et ses textures remplacées.
class SkinnedModel {
public:
    SkinnedModel(SceneRenderer& scene, const std::filesystem::path& file);
    ~SkinnedModel();
    SkinnedModel(const SkinnedModel&) = delete;
    SkinnedModel& operator=(const SkinnedModel&) = delete;

    // Échantillonne l'animation choisie au temps donné et envoie les matrices d'os au GPU.
    void update(float timeSeconds);
    // Pièce d'un personnage (vêtement, cheveux, yeux…) sur le même squelette que lead (le corps) : reprend la pose déjà
    // calculée par lead à cette image (os associés par leur nom), au lieu de tout recalculer (animation, couche de vie,
    // pieds, bras, doigts) ; puis envoie ses matrices d'os et ses poids de formes au GPU.
    void followPose(const SkinnedModel& lead);
    // highlight : en phase de contour seulement, contour blanc épais de tout l'objet (objet visé par la souris).
    // emission : éclat des abat-jours (matériaux « LAMPE_… ») de ce meuble, s'il est allumé (0 : éteint).
    void draw(VkCommandBuffer cmd, const glm::mat4& model, SceneRenderer::Phase phase, bool highlight = false,
              float emission = 0.0f) const;

    // fadeSeconds > 0 : passage progressif de la pose actuelle à la nouvelle animation (mouvements naturels).
    // loop = false : geste joué une seule fois depuis son début (s'asseoir, se coucher...), puis figé sur sa fin.
    bool playAnimation(const std::string& name, float fadeSeconds = 0.0f, bool loop = true);
    float animationDuration(const std::string& name) const;  // 0 si absente
    // Position d'un nœud (repère du modèle) à cet instant d'une animation (non bouclée), sans toucher à la pose
    // affichée : sert à caler un personnage sur un meuble d'après SON squelette (bassin, tête).
    std::optional<glm::vec3> nodePositionAt(const std::string& animation, float timeSeconds, const std::string& node) const;
    // Position d'un nœud dans la pose affichée (dernier update), repère du modèle.
    std::optional<glm::vec3> nodePosition(const std::string& node) const;
    bool hasAnimation(const std::string& name) const;
    // Bibliothèque d'animations partagée (fichier glTF ne contenant qu'un squelette et ses animations) :
    // les rotations sont transposées os par os (même nom) sur ce squelette, quelles que soient ses
    // proportions (bébé, enfant, adulte...). Une animation du même nom est remplacée.
    void addAnimationLibrary(const std::filesystem::path& file);
    // Préhension (objet tenu) : les doigts d'une main ('l' ou 'r') se referment vers la paume, le pouce vers le creux de
    // la main, par-dessus l'animation (0 : main de l'animation ; 1 : fermée sur un manche). Squelettes à doigts nommés
    // index / middle / ring / pinky / thumb _01.._03_<côté> (MPFB « game engine ») ; sans effet sinon.
    void setGrip(char side, float fingers, float thumb);
    // Formes de l'objet tenu par cette main : chaque phalange se referme jusqu'à leur surface (fingers / thumb donnent
    // alors la fermeture voulue, que le contact arrête plus tôt). Liste vide : fermeture fixe, sans contact.
    void setGripContacts(char side, std::vector<HandContact> contacts);
    // Repère de la paume ('l' ou 'r') dans la pose affichée, repère du modèle : axes orthonormés, Y le long des doigts
    // (poignet -> articulation du majeur), Z hors de la paume côté intérieur (là où se tient l'objet), X = Y × Z (vers le
    // pouce pour la main droite) ; origine dans le creux de la main fermée, 1 cm avant l'articulation du majeur, sur la
    // ligne des os (la peau de la paume est à 2,5 cm devant, en Z). Indépendant des doigts : la prise ne le change pas.
    std::optional<glm::mat4> palmFrame(char side) const;
    // Transformation d'un nœud dans la pose de référence (repère du modèle) : points d'attache et formes de contact
    // des objets tenus (nœuds vides « grip », « contact… » exportés de Blender).
    std::optional<glm::mat4> nodeMatrix(const std::string& name) const;
    // Tous les nœuds dont le nom commence par prefix, avec leur transformation de référence (repère du modèle).
    std::vector<std::pair<std::string, glm::mat4>> nodeMatrices(const std::string& prefix) const;
    // Main amenée sur un point (repère du modèle), par-dessus l'animation : IK à deux os épaule-coude-poignet, le coude
    // gardant la direction de l'animation (ou pointant vers pole, s'il n'est pas nul : dehors et vers le bas pour une
    // manette, sinon les coudes se croisent). weight 0 : bras de l'animation ; 1 : la main est sur le point.
    // palm : orientation voulue de la paume (repère du modèle : colonne 1 = le long des doigts, colonne 2 = hors de la
    // paume côté intérieur, comme palmFrame) ; la main tourne sur son poignet pour la prendre (poignées d'une manette).
    void setReach(char side, const glm::vec3& target, float weight, const glm::vec3& pole = glm::vec3(0.0f),
                  const std::optional<glm::mat3>& palm = std::nullopt);
    // Vie du personnage, par-dessus l'animation : respiration (torse, épaules), appui qui passe d'une jambe à l'autre
    // au repos debout, regard (cou et tête tournés vers un point, repère du modèle ; poids 0 : regard droit devant).
    // Les mouvements s'installent et s'arrêtent en douceur.
    void setLife(bool breathing, bool idleStanding, const glm::vec3& lookTarget, float lookWeight);
    // Pieds au sol (foot IK) : groundY donne la hauteur du sol (monde) sous un point du monde ; toWorld place le modèle.
    // Les animations supposent un sol plat à hauteur de l'origine du modèle : chaque pied est monté ou descendu jusqu'au
    // sol réel (marches), le bassin suit le pied le plus bas, les jambes plient (IK à deux os, genou vers l'avant), la
    // cheville garde l'orientation de l'animation. Fonction vide : pieds de l'animation (retour en douceur).
    void setFootGround(std::function<float(const glm::vec3&)> groundY, const glm::mat4& toWorld);
    // Poids d'une forme (morph target) par son nom ; sans effet si le modèle ne l'a pas.
    void setMorphWeight(const std::string& name, float weight);
    // Capsules du corps (vêtements) : un segment entre deux os (thigh_l -> calf_l…) et le rayon de la jambe à cet
    // endroit ; chaque image, le shader repousse hors de la capsule les sommets du vêtement qui y entrent, sauf ceux qui
    // suivent l'os du segment (la jambe du pantalon reste où elle est, le bas de la veste ne traverse plus la cuisse
    // assise). Rayon multiplié par la corpulence (formes weight_up / weight_down / muscle_up du modèle). Vide : rien.
    struct BodyCapsule {
        std::string from, to;   // os du segment
        float radius = 0.0f;    // rayon de la peau (m, repère du modèle)
        float margin = 0.02f;   // le tissu est repoussé à radius + margin
        // Os dont les sommets ne sont jamais repoussés (au plus 8) : la jambe elle-même, et les bras (une manche posée
        // sur la cuisse reste où elle est) ; seul le bas du torse (veste, manteau) est concerné.
        std::vector<std::string> spare;
    };
    static constexpr int kCapsuleSlots = 4;
    void setBodyCapsules(std::vector<BodyCapsule> capsules);
    // Rayon moyen de la peau autour d'un segment d'os dans la pose de référence (médiane des sommets entre 20 % et
    // 80 % du segment, du côté du segment) : à mesurer sur le corps.
    std::optional<float> boneRadius(const std::string& from, const std::string& to) const;
    // Remplace la texture des matériaux dont le nom se termine par suffix (peau, yeux...).
    void overrideTexture(const std::string& materialSuffix, VkImageView view);
    // Genre de surface imposé à tous les matériaux du modèle (personnages : 40 peau, 41 cheveux, 42 yeux,
    // 43 vêtements, 44 chaussures ; voir mesh.frag) ; 0 = genre lu dans le nom de chaque matériau.
    void setSurfaceKind(int kind) { surfaceKind_ = kind; }
    // Teinte de tout le modèle (multipliée à la couleur de chaque matériau) : couleur choisie d'un vêtement ; 1 = aucune.
    void setTint(const glm::vec3& tint) { tint_ = tint; }
    // Genre de surface matériau par matériau (modèle d'un seul tenant, comme le personnage du menu) : kindOf reçoit
    // le nom du matériau et renvoie son genre (0 = inchangé).
    template <typename KindOf>
    void setMaterialSurfaceKinds(KindOf&& kindOf) {
        for (Material& m : materials_) {
            if (const int kind = kindOf(m.name); kind > 0) m.surfaceKind = kind;
        }
    }
    // Couche d'un vêtement (m) : le modèle est avancé vers la caméra en profondeur seulement (même place à l'écran),
    // pour que la couche du dessus gagne là où deux pièces ajustées séparément se traversent (jean sous le haut,
    // culotte sous la jupe). 0 = aucune.
    void setDepthLayer(float meters) { depthLayer_ = meters; }

    // Sommets étiquetés par l'attribut glTF « _BODYVERT » (corps du créateur : numéro du sommet du corps
    // de base, identique pour toutes les morphologies). Les triangles touchant une étiquette cachée ne sont
    // plus dessinés : la peau couverte par un vêtement ne le traverse pas. Liste vide = tout visible.
    bool hasVertexTags() const { return !shared_->vertexTags.empty(); }
    void hideTaggedVertices(const std::vector<uint32_t>& hiddenTags);

    // Boîte englobante des sommets en pose de référence (repère du modèle).
    glm::vec3 boundsMin() const { return shared_->boundsMin; }
    glm::vec3 boundsMax() const { return shared_->boundsMax; }
    // Boîte englobante dans le repère du modèle, transformations des nœuds comprises (pose de repos) : pour
    // l'élimination hors champ. Calculée au premier appel.
    const std::pair<glm::vec3, glm::vec3>& placedBounds() const;
    // Positions de référence de tous les sommets (repère du modèle).
    const std::vector<glm::vec3>& positions() const { return shared_->positions; }
    // Modèles chargés en mémoire (fichiers distincts) : suivi de la mémoire.
    static size_t sharedFileCount();
    // Fichiers utilisés récemment gardés en mémoire même sans modèle qui s'en sert, dans un budget en octets (passants,
    // chauffeurs, photos : leurs vêtements ne sont pas relus du disque à chaque apparition). 0 : rien de gardé.
    static void setRecentBudget(size_t bytes);
    // Lâche les fichiers gardés : à appeler avant de détruire le rendu (fin du jeu), GPU au repos.
    static void clearRecent();
    // Prépare un fichier en arrière-plan (lecture, images décodées, sommets, formes et animations mis en forme sur un fil
    // de travail) : le chargement qui suivra n'aura plus que l'envoi au GPU. true quand il est prêt (préparé, ou déjà en mémoire) ; à rappeler jusque-là.
    static bool prefetch(const std::filesystem::path& file);
    // Animations d'une bibliothèque transposées d'avance sur le squelette d'un modèle (fil de travail, sans GPU) :
    // le premier personnage de ce squelette ne gèle plus le jeu (calcul de plusieurs secondes).
    static void warmAnimationLibrary(const std::filesystem::path& model, const std::filesystem::path& library);
    // Chaque triangle du modèle en pose de référence, dans le repère du modèle (objets fixes : transformation de leur
    // nœud appliquée). Sert aux emprises de collision calculées d'après la géométrie.
    // materialPrefix non vide : seulement les triangles des matériaux dont le nom commence ainsi (globes des lampes…).
    void forEachTriangle(const std::function<void(const glm::vec3&, const glm::vec3&, const glm::vec3&)>& fn,
                         std::string_view materialPrefix = {}, std::string_view excludePrefix = {}) const;
    // Cache les triangles dont un sommet vérifie hidden(position) ; nullptr : tout redevient visible.
    void hideWhere(const std::function<bool(const glm::vec3&)>& hidden);
    // Cache les triangles des matériaux qui commencent par materialPrefix dont un sommet (placé : transformation de son
    // nœud appliquée) vérifie hidden : le gazon sous une place de stationnement pavée.
    void hideMaterialWhere(std::string_view materialPrefix, const std::function<bool(const glm::vec3&)>& hidden);

    const std::filesystem::path& file() const { return file_; }

private:
    void applyLife(float dt);  // respiration, appui, regard (après l'animation, avant les mains)
    void applyFeet(float dt);  // pieds au sol (setFootGround), après la vie, avant les mains
    struct Feet {
        std::function<float(const glm::vec3&)> ground;
        glm::mat4 toWorld{1.0f};
        std::array<float, 2> offset{0.0f, 0.0f};   // décalage courant de chaque pied (repère du modèle, lissé)
        bool resolved = false;
        int pelvis = -1;
        std::array<int, 2> thigh{-1, -1}, calf{-1, -1}, foot{-1, -1};
    } feet_;
    struct Life {
        bool breathing = false;
        bool idleStanding = false;
        glm::vec3 lookTarget{0.0f};
        float lookWanted = 0.0f;
        float lookWeight = 0.0f;   // poids courant (lissé)
        float yaw = 0.0f;          // regard courant (lissé), radians
        float pitch = 0.0f;
        float breath = 0.0f;       // amplitude courante de la respiration
        float sway = 0.0f;         // amplitude courante de l'appui
        float clock = 0.0f;
        int pelvis = -1, spine1 = -1, spine3 = -1, neck = -1, head = -1, clavicleL = -1, clavicleR = -1, foot = -1, ball = -1;
        bool resolved = false;
    } life_;
    int surfaceKind_ = 0;  // genre de surface imposé (setSurfaceKind)
    glm::vec3 tint_{1.0f};    // teinte (setTint)
    float depthLayer_ = 0.0f;  // avance en profondeur (setDepthLayer)
    enum class AlphaMode { Opaque, Mask, Blend };
    enum class Path { Translation, Rotation, Scale };

    struct Node {
        std::string name;
        int parent = -1;
        glm::quat restRotation{1.0f, 0.0f, 0.0f, 0.0f};  // pose de référence (remise à zéro entre deux animations)
        glm::vec3 restTranslation{0.0f};
        glm::vec3 restScale{1.0f};
        glm::vec3 translation{0.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 scale{1.0f};
        glm::mat4 global{1.0f};
    };
    struct Material {
        std::string name;
        glm::vec4 baseColor{1.0f};
        AlphaMode alpha = AlphaMode::Opaque;
        float cutoff = 0.5f;
        bool foliage = false;  // feuillage de la végétation (matériau « PLANTE_… » découpé) : vent, normales du volume
        bool cloth = false;    // linge étendu (« MAISON_cloth… », « LINGE_… ») : il ondule au vent
        bool lampShade = false;  // abat-jour, ampoule (« LAMPE_… ») : brille allumé, ne fait pas d'ombre
        // Surface détaillée par le shader : eau (« EAU_… ») 1 piscine, 2 mer, 3 eau naturelle ; sol et roche
        // (« SOL_… », « ROCHE_… ») 11 sable, 12 sable mouillé, 13 roche, 14 roche moussue, 15 gazon, 16 enrobé,
        // 17 trottoir, 18 bordure, 19 marquage, 20 enduit, 21 brique, 22 pierre, 23 tôle, 24 tuiles, 25 parquet,
        // 26 carrelage, 27 moquette, 28 béton ciré, 29 bois, 30 tissu, 31 laque, 32 métal, 33 céramique, 50 carrosserie,
        // 51 vitre, 52 pneu, 53 chrome, 54 coque de bateau ; 0 = ordinaire.
        int surfaceKind = 0;
        float waterDepth = 0.0f;  // profondeur apparente (fond de piscine vu au travers de l'eau), m
        VkDescriptorSet descriptor = VK_NULL_HANDLE;
        VkDescriptorSet overrideDescriptor = VK_NULL_HANDLE;
        VkImageView colorView = VK_NULL_HANDLE;     // couleur de base (pour refaire les ensembles de descripteurs)
        VkImageView overrideView = VK_NULL_HANDLE;
        VkImageView normalView = VK_NULL_HANDLE;    // carte de relief (glTF normalTexture)
        float normalStrength = 0.0f;                // 0 : pas de relief
        float normalTiling = 1.0f;
    };
    struct Primitive {
        uint32_t firstIndex = 0;
        uint32_t indexCount = 0;
        uint32_t sourceFirst = 0;  // position dans sourceIndices_ (maillage complet)
        uint32_t sourceCount = 0;
        int32_t vertexOffset = 0;
        int material = -1;
        int node = -1;  // objets fixes (décor) : transformation du nœud glTF
        bool skinned = false;
        bool outline = true;  // faux pour les objets dont le nom finit par « _Sol » (sols, marquages : pas de contour)
        // Ses sommets dans le tampon des formes : décalage à ajouter à gl_VertexIndex. Une couche de volume des cheveux
        // (mêmes indices, normales, formes que la mèche d'origine, positions décollées) réutilise les formes de l'origine.
        int32_t morphShift = 0;
        bool morphed = false;  // a des formes (sinon aucune ne s'applique à ses sommets)
    };
    // Clés d'une piste : figées une fois construites, partagées par toutes les copies (chaque pièce d'un personnage
    // reçoit les mêmes animations : seules les pistes sont recopiées, pas leurs milliers de clés).
    struct Keys {
        std::vector<float> times;
        std::vector<glm::vec4> values;
    };
    struct Channel {
        int node = -1;
        Path path = Path::Translation;
        bool step = false;
        std::shared_ptr<Keys> keys = std::make_shared<Keys>();
    };
    struct Animation {
        std::string name;
        float duration = 0.0f;
        std::vector<Channel> channels;
    };
    // Données d'un fichier, partagées par tous ses modèles ouverts (lecture seule après le chargement). Détruites avec le
    // dernier modèle, en différé (quand le GPU a fini de les lire).
    struct Shared {
        SceneRenderer* scene = nullptr;
        Buffer vertices;
        Buffer indices;       // indices complets (rien de masqué)
        Buffer morphDeltas;   // demi-précision : deltas[forme * morphVertexCount + sommet] (x y | z 0)
        std::vector<std::unique_ptr<Texture>> textures;
        std::vector<VkDescriptorSet> sets;  // ensembles des matériaux de base
        // Modèle de départ recopié par chaque modèle (petit) ...
        std::vector<Node> nodes;
        std::vector<int> nodeOrder;
        std::vector<int> joints;
        std::vector<glm::mat4> inverseBind;
        std::vector<Material> materials;
        std::vector<Primitive> primitives;
        std::vector<Animation> animations;
        std::vector<std::string> morphNames;
        // ... et lu en place (gros).
        std::vector<uint32_t> sourceIndices;
        std::vector<int32_t> vertexTags;  // _BODYVERT par sommet, -1 sans étiquette ; vide si aucune
        std::vector<glm::vec3> positions;
        glm::vec3 boundsMin{0.0f};
        glm::vec3 boundsMax{0.0f};
        uint32_t vertexCount = 0;
        uint32_t morphVertexCount = 0;
        ~Shared();
    };
    // Ressources propres à ce modèle : détruites ensemble, en différé.
    struct Gpu {
        std::shared_ptr<const Shared> shared;  // gardé jusqu'à la fin des frames qui le lisent
        Buffer indices;                        // triangles masqués (vêtements) ; vide : indices complets du fichier
        std::array<Buffer, 2> joints;
        std::array<Buffer, 2> morphWeights;
        std::array<VkDescriptorSet, 2> jointSets{};
        std::vector<VkDescriptorSet> sets;
    };

    void load();
    std::shared_ptr<Shared> loadShared() const;
    // Fichier mis en forme sans GPU (lecture, images décodées, sommets, formes, animations) : fait par un fil de travail
    // quand le fichier est préparé d'avance (prefetch), sinon sur place ; loadShared n'a plus que l'envoi au GPU.
    struct Cooked;
    static std::shared_ptr<Cooked> cookFile(const std::filesystem::path& file);
    void computeGlobals();
    // Animations d'une bibliothèque transposées sur un squelette (calcul coûteux : gardé en cache par clipsFor).
    static std::vector<Animation> transposeLibrary(const std::vector<Node>& nodes, const std::filesystem::path& file);
    struct Clips;
    static std::string animationKey(const std::vector<Node>& nodes, const std::vector<int>& joints, const std::filesystem::path& file);
    static std::shared_ptr<const Clips> clipsFor(const std::vector<Node>& nodes, const std::vector<int>& joints,
                                                 const std::filesystem::path& file);

    SceneRenderer& scene_;
    std::filesystem::path file_;
    std::vector<Node> nodes_;
    std::vector<int> nodeOrder_;  // parents avant enfants
    std::vector<int> joints_;
    std::vector<glm::mat4> inverseBind_;
    std::vector<Material> materials_;
    std::vector<Primitive> primitives_;
    std::vector<Animation> animations_;
    std::vector<glm::mat4> jointMatrices_;
    const SkinnedModel* poseLead_ = nullptr;  // followPose : modèle dont les os ont été associés
    std::vector<int> leadNode_;               // pour chaque nœud : son nœud dans poseLead_ (-1 : aucun)
    std::vector<std::string> morphNames_;
    std::vector<float> morphWeights_;
    struct ResolvedCapsule {
        BodyCapsule capsule;
        int from = -1, to = -1;   // nœuds
        std::array<int, 8> spared{-1, -1, -1, -1, -1, -1, -1, -1};   // rangs (skinning) des os épargnés
    };
    std::vector<ResolvedCapsule> capsules_;
    void writeCapsules();          // après les matrices d'os : capsules et en-tête en fin de tampon
    std::shared_ptr<const Shared> shared_;
    mutable std::optional<std::pair<glm::vec3, glm::vec3>> placedBounds_;
    mutable bool lastLoadPrepared_ = false;   // journal : fichier préparé en arrière-plan ou lu sur place

    // Reconstruit les indices sans les triangles dont un sommet est caché.
    template <typename Hidden>
    void rebuildIndices(Hidden&& hidden);
    int animation_ = -1;
    int previous_ = -1;        // animation qu'on quitte pendant un fondu
    float fade_ = 0.0f;        // durée du fondu (s)
    float faded_ = 0.0f;       // temps écoulé dans le fondu
    float lastTime_ = -1.0f;
    bool loop_ = true;
    float start_ = -1.0f;          // temps du début du geste (animations non bouclées)
    bool previousLoop_ = true;
    float previousStart_ = 0.0f;
    void sample(int animation, float timeSeconds, bool loop = true);
    struct Grip {
        float fingers = 0.0f;
        float thumb = 0.0f;
        bool resolved = false;
        int hand = -1, index1 = -1, pinky1 = -1, middle1 = -1, middle2 = -1;
        std::array<std::array<int, 3>, 4> fingerBones{};  // index, middle, ring, pinky : _01 _02 _03
        std::array<int, 3> thumbBones{};
        std::vector<HandContact> contacts;  // formes de l'objet tenu (vide : fermeture fixe)
    };
    void resolveGrip(Grip& grip, bool left) const;
    std::optional<glm::mat4> palmOf(int hand, int middle1, int index1, int pinky1, bool left) const;
    mutable std::array<Grip, 2> grips_;  // 0 : gauche, 1 : droite (os trouvés à la première demande, même en lecture)
    struct Reach {
        glm::vec3 target{0.0f};
        glm::vec3 pole{0.0f};
        float weight = 0.0f;
        std::optional<glm::mat3> palm;   // orientation voulue de la paume (vide : celle de l'animation)
        bool resolved = false;
        int upper = -1, lower = -1, hand = -1;
    };
    std::array<Reach, 2> reaches_;
    void applyReach(Reach& reach, bool left);
    void applyPalm(const Reach& reach, bool left);   // après applyReach + computeGlobals : la main prend reach.palm
    void applyGrip(Grip& grip, bool left);
    void sampleInto(std::vector<Node>& nodes, int animation, float timeSeconds, bool loop) const;
    void resetPose();
    // Bibliothèque d'animations : rotations transposées par écart à la pose de repos dans le MONDE (os par os),
    // pour que les squelettes dont les os de repos sont orientés autrement (homme, femme, enfant...) fassent
    // exactement le même geste. tracks : rotation animée de chaque nœud source.
    // nodes : squelette cible ; nodeOrder : ses nœuds, parents avant enfants.
    static void retargetRotations(const std::vector<Node>& nodes, const std::vector<int>& nodeOrder, const cgltf_data& data,
                                  const std::unordered_map<const cgltf_node*, const cgltf_animation_sampler*>& tracks,
                                  Animation& animation);
    std::shared_ptr<Gpu> gpu_;
};

} // namespace afl

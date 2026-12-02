#pragma once

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <volk.h>

#include "Appearance.hpp"
#include "afl/renderer/SceneRenderer.hpp"
#include "afl/scene/HandGrip.hpp"

namespace afl {
class SkinnedModel;
class Texture;
}

namespace afl::game::cas {

class Catalog;
struct Swatch;

// Personnage assemblé à partir des pièces du catalogue, toutes sur le même squelette.
// apply() ne recharge que les pièces qui changent ; les curseurs pilotent les formes de
// toutes les pièces (le corps et les vêtements se déforment ensemble).
class CharacterAssembly {
public:
    CharacterAssembly(SceneRenderer& scene, const Catalog& catalog);
    ~CharacterAssembly();

    void apply(const Appearance& look);
    // Prépare en arrière-plan tout ce qu'apply(look) lira (pièces, peau, yeux) : true quand tout est prêt, apply ne fait
    // alors plus que l'envoi au GPU (pas de gel). À rappeler d'une image à l'autre jusqu'à true.
    static bool prepare(const Catalog& catalog, const Appearance& look);
    // Peaux et yeux partagés entre les personnages : à vider avant la destruction du rendu (fin du jeu, GPU au repos).
    static void clearSharedTextures();
    // Aperçu de la peau (créateur, onglet Tatouages) : au prochain apply(), seulement les sous-vêtements.
    void setUndressed(bool undressed) { undressed_ = undressed; }
    void update(float timeSeconds);
    // Expression du visage (formes expr_* : tools/blender/build_cas_assets.py EXPRESSIONS) : dosages visés (émotion
    // dominante, emotions.xml face), parole (la bouche bouge), sommeil (yeux fermés). Les clignements, naturels et
    // irréguliers, et les transitions douces sont animés en temps réel par update().
    struct Expression {
        float smile = 0.12f;
        float sad = 0.0f;
        float angry = 0.0f;
        float surprise = 0.0f;
        float droop = 0.0f;
        bool talking = false;
        bool asleep = false;
    };
    void setExpression(const Expression& expression) { expression_ = expression; }
    // Vie du corps par-dessus l'animation (SkinnedModel::setLife) : respiration, appui changeant au repos debout,
    // regard vers un point (repère du modèle ; poids 0 : droit devant).
    void setLife(bool breathing, bool idleStanding, const glm::vec3& lookTarget, float lookWeight);
    // Pieds au sol (SkinnedModel::setFootGround) sur toutes les pièces.
    void setFootGround(const std::function<float(const glm::vec3&)>& groundY, const glm::mat4& toWorld);
    // Objet tenu : doigts refermés (0 à 1) et pouce, main 'l' ou 'r', sur toutes les pièces (gants, manches...).
    void setGrip(char side, float fingers, float thumb) {
        grips_[side == 'l' ? 0 : 1] = {fingers, thumb};
    }
    // Formes de l'objet tenu par cette main : les doigts s'arrêtent à sa surface (SkinnedModel::setGripContacts).
    void setGripContacts(char side, std::vector<HandContact> contacts) { contacts_[side == 'l' ? 0 : 1] = std::move(contacts); }
    // Repère de la paume dans la pose affichée (repère du modèle, avant l'échelle du personnage) : SkinnedModel::palmFrame.
    std::optional<glm::mat4> palmFrame(char side) const;
    // Mains amenées sur un point (repère du modèle) : objet tenu à deux mains (manette, assiette) ; palm : orientation
    // voulue de la paume (SkinnedModel::setReach), vide : celle de l'animation.
    void setReach(char side, const glm::vec3& target, float weight, const glm::vec3& pole = glm::vec3(0.0f),
                  const std::optional<glm::mat3>& palm = std::nullopt) {
        reaches_[side == 'l' ? 0 : 1] = {target, weight, pole, palm};
    }
    // Animations partagées, transposées sur chaque pièce : chaque bibliothèque ajoutée complète les précédentes et
    // remplace leurs animations du même nom (base life.glb, puis capture de mouvement mocap.glb).
    void addAnimationLibrary(std::filesystem::path file);
    // Joue une animation sur toutes les pièces ; false si elle n'existe pas (la pose actuelle reste).
    // Variantes : « Dance », « Dance_2 », « Dance_3 »... ; « Walk_M » / « Walk_F » : réservées à un sexe, prioritaires
    // pour lui. Une variante est tirée chaque fois que le geste recommence (suite propre à chaque personnage, d'après sa
    // clé setVariantKey : identifiant stable d'une partie à l'autre) : ni tout le monde, ni le même personnage, ne
    // refait sans cesse le geste de la même manière.
    bool play(const std::string& name, float fadeSeconds = 0.0f, bool loop = true);
    bool has(const std::string& name) const;
    float duration(const std::string& name) const;
    void setVariantKey(const std::string& key) { variantKey_ = key; }
    std::string variantOf(const std::string& name) const { return variant(name); }  // nom réellement joué
    // Position d'un os (repère du modèle, avant l'échelle du personnage) à cet instant de l'animation (variante
    // comprise) : caler ce corps-là sur un meuble.
    std::optional<glm::vec3> jointAt(const std::string& animation, float timeSeconds, const std::string& joint) const;
    std::optional<glm::vec3> joint(const std::string& name) const;  // dans la pose affichée (repère du modèle)
    const std::string& animation() const { return animation_; }  // nom demandé (sans suffixe de variante)
    // highlight : contour blanc (personnage survolé).
    void draw(VkCommandBuffer cmd, const glm::mat4& transform, SceneRenderer::Phase phase, bool highlight = false) const;
    float scale() const { return scale_; }

private:
    std::array<std::pair<float, float>, 2> grips_{};  // main gauche, main droite : doigts, pouce
    std::array<std::vector<HandContact>, 2> contacts_;  // formes de l'objet tenu, main gauche, main droite
    struct HandReach {
        glm::vec3 target{0.0f};
        float weight = 0.0f;
        glm::vec3 pole{0.0f};
        std::optional<glm::mat3> palm;
    };
    std::array<HandReach, 2> reaches_{};  // main gauche, main droite : cible, poids, direction du coude
public:

private:
    void updateFace();             // clignements, transitions, parole (temps réel)
    Expression expression_;
    struct Face {
        float lastSeconds = -1.0f;
        float nextBlink = 1.5f;    // secondes avant le prochain clignement
        float blinkAge = -1.0f;    // âge du clignement en cours (s), négatif : yeux ouverts
        bool doubleBlink = false;
        uint32_t seed = 0;
        float smile = 0.0f, sad = 0.0f, angry = 0.0f, surprise = 0.0f, droop = 0.0f, mouth = 0.0f;
    } face_;
    VkImageView texture(const std::filesystem::path& file);
    // Peau + tatouages de ce personnage (recomposée quand la clé change).
    VkImageView tattooedSkin(const Swatch& skin, const Appearance& look, const std::string& key);
    std::string variant(const std::string& name) const;  // variante jouée par ce personnage
    bool partsHave(const std::string& name) const;
    std::map<std::string, std::filesystem::path> partsOf(const Appearance& look) const;  // pièce -> fichier
    std::unique_ptr<SkinnedModel> loadPart(const std::filesystem::path& file);

    SceneRenderer& scene_;
    const Catalog& catalog_;
    std::map<std::string, std::unique_ptr<SkinnedModel>> parts_;
    std::map<std::string, std::filesystem::path> loaded_;
    // Pièces chargées mais pas portées (tenue de jour pendant la nuit, et inversement), par fichier : réutilisées.
    std::map<std::filesystem::path, std::unique_ptr<SkinnedModel>> spare_;
    static constexpr size_t kMaxSpare = 12;
    std::map<std::string, std::shared_ptr<Texture>> textures_;   // peau, yeux : partagées entre les personnages
    std::string appliedSkin_;  // peau + tatouages appliqués (clé)
    std::unique_ptr<Texture> tattooed_;
    std::string tattooedKey_;
    std::string appliedEyes_;
    std::string appliedHidden_;
    std::string appliedTopCut_;  // couple haut + bas dont la coupe (taille du bas sous le haut) est appliquée
    float scale_ = 1.0f;
    std::vector<std::filesystem::path> animationLibraries_;
    std::string animation_ = "Idle";
    std::string variantKey_;
    std::map<std::string, std::string> chosen_;   // geste -> variante tirée au dernier play()
    uint32_t plays_ = 0;                          // tirages faits (suite des variantes de ce personnage)
    std::vector<std::string> variantsOf(const std::string& name) const;
    bool undressed_ = false;
    std::string sex_ = "F";  // « F » / « M » : variantes réservées (Walk_M...)
};

} // namespace afl::game::cas

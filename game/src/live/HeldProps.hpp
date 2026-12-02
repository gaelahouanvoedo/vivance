#pragma once

// Objets tenus en main (logique pure, sans GPU) : réglage de la prise (data/tuning/props.xml) et « gréement » de chaque
// objet d'après son modèle : point d'attache de la paume et formes de contact sur lesquelles les doigts se referment.
//
// Convention des modèles (tools/blender/build_props.py) : l'objet et le personnage sont modélisés à part ; l'objet porte
// des nœuds vides exportés avec lui :
// - « grip » : où se place la paume (repère de la paume : X vers le pouce, Y le long des doigts, Z hors de la paume,
//   axes Blender de l'empty), origine dans le creux de la main fermée, 1 cm avant l'articulation du majeur, sur la ligne
//   des os (la peau de la paume est 2,5 cm plus loin en Z). « grip_l » / « grip_r » : objet tenu à deux mains.
// - « contact… » : formes de contact, empties cubes (demi-dimensions = échelle) ; « contact_cyl… » : cylindre d'axe Z
//   de l'empty (rayon = échelle X, demi-hauteur = échelle Z). Prises par ordre alphabétique : la première est la partie
//   tenue (poignée de l'arrosoir).
// Sans nœuds (plats, verres de assets/food) : paume à l'origine, formes déduites de la boîte englobante.

#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include "afl/scene/HandGrip.hpp"

namespace afl::game::live {

// Façon de tenir l'objet.
enum class Hold {
    Palm,  // dans la paume, il suit la main (outils, fourchette, éponge, téléphone)
    Hang,  // pendu à la main par sa poignée, il reste droit (arrosoir)
    Wrap,  // doigts autour, il reste droit tant que la main est basse (verre)
    Rim,   // pincé par le bord, à plat (assiette d'en-cas)
    Both,  // à deux mains (manette, bébé, barre, assiette emportée)
};

struct GripTuning {
    float fingers = 0.6f;  // fermeture voulue des doigts (0 : main de l'animation ; 1 : poing) ; le contact l'arrête
    float thumb = 0.5f;
    Hold hold = Hold::Palm;
    // Main(s) amenée(s) devant lui (IK des bras) : « devant hauteur écart » en mètres depuis le haut du dos.
    bool reach = false;
    float ahead = 0.3f;
    float height = -0.18f;
    float apart = 0.08f;
    float tilt = 0.0f;   // à deux mains : incliné vers lui (degrés)
    float lift = 0.0f;   // à deux mains : origine de l'objet au-dessus du milieu des mains (m)
    bool under = false;  // à deux mains, sans points d'attache : porté par en dessous, paumes vers le haut (palms="under")
};

std::map<std::string, GripTuning> loadGripTuning(const std::filesystem::path& file);

struct PropRig {
    // Paume -> objet : repère de la paume exprimé dans le repère du modèle de l'objet (mètres, rigide).
    glm::mat4 grip{1.0f};
    std::optional<glm::mat4> gripLeft, gripRight;  // objet tenu à deux mains
    std::vector<HandContact> shapes;               // repère de l'objet
    glm::vec3 min{0.0f}, max{0.0f};                // boîte englobante de l'objet
    bool authored = false;                         // nœuds « grip » / « contact » présents
};

// nodes : nœuds de l'objet (nom, transformation de référence, repère glTF) ; min / max : boîte englobante.
PropRig makeRig(const std::vector<std::pair<std::string, glm::mat4>>& nodes, const glm::vec3& min, const glm::vec3& max);

// Tenu dans la paume : transformation de l'objet dans le repère de la paume (mètres). Main gauche sans « grip_l » :
// l'objet tourne d'un demi-tour dans le plan de la paume (l'outil sort encore côté pouce).
glm::mat4 inPalm(const PropRig& rig, char side);
// Point par où l'objet est tenu (repère de l'objet) : centre de la première forme, sinon le point d'attache.
glm::vec3 holdPoint(const PropRig& rig);
// Formes de l'objet placé par place (repère de l'objet -> repère cible, mètres, rigide), exprimées dans les unités du
// squelette (units = 1 / échelle du personnage) ; palmSpace : le repère cible est celui de la paume.
std::vector<HandContact> contactsOf(const PropRig& rig, const glm::mat4& place, float units, bool palmSpace);
// Repère orthonormé (colonnes normalisées, translation gardée).
glm::mat4 orthonormal(const glm::mat4& m);

// Pose du personnage utile à la prise, dans son repère en mètres (repère du squelette × son échelle : +Z devant lui,
// +X à sa gauche, pieds à l'origine debout).
struct BodyPose {
    float scale = 1.0f;    // échelle du personnage (enfant < 1)
    float height = 1.7f;   // taille (m)
    std::optional<glm::mat4> palmLeft, palmRight;  // SkinnedModel::palmFrame, origine en mètres
    std::optional<glm::vec3> chest, handLeft, handRight, middleRight;  // spine_03, hand_l, hand_r, middle_01_r
};

// Où est l'objet tenu et comment les mains le prennent.
struct Placement {
    bool placed = false;
    bool inPalm = false;   // local : dans le repère de la paume (il suit la main) ; sinon : repère du personnage (m)
    char hand = 'r';       // 'l', 'r' ou 'b' (les deux)
    glm::mat4 local{1.0f};
    std::array<std::vector<HandContact>, 2> contacts;   // formes données à chaque main (gauche, droite)
    std::array<std::optional<glm::vec3>, 2> wrists;     // poignets amenés sur l'objet (repère du personnage, m)
    // Orientation voulue des paumes (doigts en colonne 1, hors de la paume en colonne 2) : celle des points d'attache
    // grip_l / grip_r de l'objet ; vide : la main garde l'orientation de l'animation.
    std::array<std::optional<glm::mat3>, 2> palms;
};

// Place l'objet tenu (hand : 'l', 'r' ou 'b' d'après l'interaction ; pour : inclinaison de l'arrosoir, 0..1).
Placement placeHeld(const GripTuning& tuning, const PropRig& rig, char hand, const BodyPose& pose, float pour = 0.0f);

}  // namespace afl::game::live

#include "live/HeldProps.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <pugixml.hpp>

namespace afl::game::live {

namespace {

// Axes d'un nœud exporté de Blender (glTF, Y vers le haut) : X local = X de l'empty, Y local = son Z, Z local = -son Y.
// Repère de la paume (X pouce, Y doigts, Z hors de la paume) -> repère local du nœud.
const glm::mat4 kSocketAxes{glm::vec4(1, 0, 0, 0), glm::vec4(0, 0, -1, 0), glm::vec4(0, 1, 0, 0), glm::vec4(0, 0, 0, 1)};

Hold holdOf(const std::string& s) {
    if (s == "hang") return Hold::Hang;
    if (s == "wrap") return Hold::Wrap;
    if (s == "rim") return Hold::Rim;
    if (s == "both") return Hold::Both;
    return Hold::Palm;
}

glm::mat4 socket(const glm::mat4& node) { return orthonormal(node) * kSocketAxes; }

}  // namespace

glm::mat4 orthonormal(const glm::mat4& m) {
    glm::mat4 out = m;
    for (int c = 0; c < 3; ++c) {
        const glm::vec3 axis(m[c]);
        const float length = glm::length(axis);
        out[c] = glm::vec4(length > 1e-8f ? axis / length : glm::vec3(c == 0, c == 1, c == 2), 0.0f);
    }
    return out;
}

std::map<std::string, GripTuning> loadGripTuning(const std::filesystem::path& file) {
    std::map<std::string, GripTuning> out;
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) return out;
    for (auto n : doc.child("Props").children("Prop")) {
        GripTuning g;
        g.fingers = std::clamp(n.attribute("fingers").as_float(0.6f), 0.0f, 1.0f);
        g.thumb = std::clamp(n.attribute("thumb").as_float(0.5f), 0.0f, 1.0f);
        g.hold = holdOf(n.attribute("hold").as_string("palm"));
        if (const char* r = n.attribute("reach").as_string(nullptr)) {  // « devant hauteur écart »
            std::istringstream in(r);
            if (in >> g.ahead >> g.height >> g.apart) g.reach = true;
        }
        g.tilt = n.attribute("tilt").as_float(0.0f);
        g.lift = n.attribute("lift").as_float(0.0f);
        g.under = std::string_view(n.attribute("palms").as_string()) == "under";
        out[n.attribute("id").as_string()] = g;
    }
    return out;
}

PropRig makeRig(const std::vector<std::pair<std::string, glm::mat4>>& nodes, const glm::vec3& min, const glm::vec3& max) {
    PropRig rig;
    rig.min = min;
    rig.max = max;
    // Noms sans le suffixe de Blender (« grip.001 » : un autre objet de la scène portait déjà ce nom).
    std::vector<std::pair<std::string, glm::mat4>> sorted = nodes;
    for (auto& [name, m] : sorted) {
        if (const auto dot = name.rfind('.'); dot != std::string::npos && dot + 1 < name.size() &&
            std::ranges::all_of(name.substr(dot + 1), [](char c) { return c >= '0' && c <= '9'; })) {
            name.resize(dot);
        }
    }
    std::ranges::sort(sorted, {}, &std::pair<std::string, glm::mat4>::first);
    for (const auto& [name, m] : sorted) {
        if (name == "grip") {
            rig.grip = socket(m);
            rig.authored = true;
        } else if (name == "grip_l") {
            rig.gripLeft = socket(m);
            rig.authored = true;
        } else if (name == "grip_r") {
            rig.gripRight = socket(m);
            rig.authored = true;
        } else if (name.starts_with("contact")) {
            HandContact c;
            c.palmSpace = false;
            c.frame = orthonormal(m);
            const glm::vec3 scale{glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2]))};
            if (name.starts_with("contact_cyl")) {
                c.shape = HandContact::Shape::Cylinder;
                c.half = glm::vec3(scale.x, scale.y, scale.x);
            } else {
                c.half = scale;
            }
            rig.shapes.push_back(c);
            rig.authored = true;
        }
    }
    if (rig.shapes.empty() && glm::length(max - min) > 1e-5f) {
        // Sans formes : la boîte englobante ; un objet rond vu de dessus (verre, assiette) devient un cylindre.
        HandContact c;
        c.palmSpace = false;
        const glm::vec3 size = max - min;
        c.frame = glm::translate(glm::mat4(1.0f), 0.5f * (min + max));
        if (std::abs(size.x - size.z) < 0.15f * std::max(size.x, size.z)) {
            c.shape = HandContact::Shape::Cylinder;
            c.half = glm::vec3(0.5f * std::max(size.x, size.z), 0.5f * size.y, 0.5f * std::max(size.x, size.z));
        } else {
            c.half = 0.5f * size;
        }
        rig.shapes.push_back(c);
    }
    if (!rig.authored) rig.grip = kSocketAxes;  // ancienne convention : la paume à l'origine de l'objet
    return rig;
}

glm::mat4 inPalm(const PropRig& rig, char side) {
    if (side == 'l') {
        if (rig.gripLeft) return glm::inverse(*rig.gripLeft);
        return glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f)) * glm::inverse(rig.grip);
    }
    if (rig.gripRight) return glm::inverse(*rig.gripRight);
    return glm::inverse(rig.grip);
}

glm::vec3 holdPoint(const PropRig& rig) {
    if (!rig.shapes.empty() && rig.authored) return glm::vec3(rig.shapes.front().frame[3]);
    return glm::vec3(rig.grip[3]);
}

std::vector<HandContact> contactsOf(const PropRig& rig, const glm::mat4& place, float units, bool palmSpace) {
    std::vector<HandContact> out;
    out.reserve(rig.shapes.size());
    const glm::mat4 rigid = orthonormal(place);
    for (HandContact c : rig.shapes) {
        c.frame = rigid * c.frame;
        c.frame[3] = glm::vec4(glm::vec3(c.frame[3]) * units, 1.0f);
        c.half *= units;
        c.palmSpace = palmSpace;
        out.push_back(c);
    }
    return out;
}

Placement placeHeld(const GripTuning& g, const PropRig& rig, char hand, const BodyPose& pose, float pour) {
    Placement out;
    const float scale = std::max(pose.scale, 0.05f);
    const float units = 1.0f / scale;  // mètres -> unités du squelette
    const Hold hold = hand == 'b' ? Hold::Both : g.hold == Hold::Both ? Hold::Palm : g.hold;
    const char side = hand == 'l' ? 'l' : 'r';
    const size_t index = side == 'l' ? 0 : 1;
    out.hand = hold == Hold::Both ? 'b' : side;
    if (hold == Hold::Palm) {
        // Dans la paume : il suit la main, posé par son point d'attache.
        out.local = inPalm(rig, side);
        out.inPalm = true;
        out.contacts[index] = contactsOf(rig, out.local, units, true);
        out.placed = true;
        return out;
    }
    if (hold == Hold::Both) {
        // À deux mains : posé devant lui (reach) ou entre ses mains, tourné comme lui ; les mains vont à ses poignées.
        glm::vec3 center{0.0f};
        if (g.reach && pose.chest) {
            center = *pose.chest + glm::vec3(0.0f, g.height, g.ahead) * scale;
        } else if (pose.handLeft && pose.handRight) {
            center = 0.5f * (*pose.handLeft + *pose.handRight);
        } else {
            return out;
        }
        glm::mat4 local = glm::translate(glm::mat4(1.0f), center + glm::vec3(0.0f, g.lift, 0.0f));
        local = glm::rotate(local, glm::pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f));  // modèle : devant = -Z
        local = glm::rotate(local, glm::radians(-g.tilt), glm::vec3(1.0f, 0.0f, 0.0f));
        out.local = local;
        out.contacts[0] = out.contacts[1] = contactsOf(rig, local, units, false);
        if (g.reach) {
            if (rig.gripLeft && rig.gripRight) {
                // Poignet : en retrait de la paume, le long des doigts voulus par le point d'attache.
                const float palmLength = pose.handRight && pose.middleRight ? glm::length(*pose.middleRight - *pose.handRight) - 0.01f * scale
                                                                            : 0.1f * scale;
                for (size_t k = 0; k < 2; ++k) {
                    const glm::mat4 socket = local * (k == 0 ? *rig.gripLeft : *rig.gripRight);
                    out.wrists[k] = glm::vec3(socket[3]) - glm::normalize(glm::vec3(socket[1])) * palmLength;
                    out.palms[k] = glm::mat3(glm::normalize(glm::vec3(socket[0])), glm::normalize(glm::vec3(socket[1])),
                                             glm::normalize(glm::vec3(socket[2])));
                }
            } else {
                out.wrists[0] = center + glm::vec3(g.apart, 0.0f, 0.0f) * scale;  // +X : sa gauche
                out.wrists[1] = center - glm::vec3(g.apart, 0.0f, 0.0f) * scale;
                // palms="under" (assiette) : porté léger, par en dessous ; doigts vers l'avant, paumes tournées vers le
                // haut et vers l'objet (les pouces viennent sur le bord), au lieu des poings de l'animation.
                for (size_t k = 0; g.under && k < 2; ++k) {
                    const float inward = k == 0 ? -1.0f : 1.0f;   // main gauche (+X) : vers -X
                    const glm::vec3 fingers = glm::normalize(glm::vec3(0.15f * inward, 0.0f, 1.0f));
                    const glm::vec3 palm = glm::normalize(glm::vec3(0.3f * inward, 0.95f, 0.0f));
                    out.palms[k] = glm::mat3(glm::normalize(glm::cross(fingers, palm)), fingers, palm);
                }
            }
        }
        out.placed = true;
        return out;
    }
    const auto& palm = side == 'l' ? pose.palmLeft : pose.palmRight;
    if (!palm) return out;
    const glm::vec3 origin{(*palm)[3]};
    const glm::vec3 across{(*palm)[0]};   // main droite : vers le pouce
    const glm::vec3 fingers{(*palm)[1]};
    const glm::vec3 away{(*palm)[2]};     // hors de la paume
    const glm::vec3 size = rig.max - rig.min;
    const float radius = 0.5f * std::max(size.x, size.z);
    glm::mat4 local(1.0f);
    if (hold == Hold::Hang) {
        // Pendu par sa poignée (arrosoir) : la poignée là où la paume la tiendrait, l'objet droit, tourné comme lui ;
        // il s'incline vers l'avant pour verser.
        const glm::vec3 handle = holdPoint(rig);
        const glm::vec3 at = glm::vec3(*palm * inPalm(rig, side) * glm::vec4(handle, 1.0f));
        local = glm::translate(glm::mat4(1.0f), at);
        local = glm::rotate(local, glm::pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f));
        local = glm::rotate(local, glm::radians(-42.0f) * pour, glm::vec3(1.0f, 0.0f, 0.0f));  // le bec plonge
        local = glm::translate(local, -handle);
    } else if (hold == Hold::Wrap) {
        // Verre : son axe contre la paume, doigts autour. Main levée (il boit), il suit le pouce et penche ; main basse,
        // bras le long du corps, il reste droit (on ne renverse rien).
        const float raised = glm::clamp((origin.y / std::max(pose.height, 0.5f) - 0.6f) / 0.15f, 0.0f, 1.0f);
        const glm::vec3 thumb = side == 'r' ? across : -across;
        const glm::vec3 up = glm::normalize(glm::mix(glm::vec3(0.0f, 1.0f, 0.0f), thumb, raised));
        glm::vec3 toward = fingers - up * glm::dot(fingers, up);
        toward = glm::length(toward) > 1e-3f ? glm::normalize(toward) : glm::normalize(glm::cross(up, glm::vec3(0.0f, 0.0f, 1.0f)));
        const float grab = std::min(0.05f, 0.5f * size.y);  // pris à 5 cm de son pied (moins pour un petit verre)
        local[0] = glm::vec4(toward, 0.0f);
        local[1] = glm::vec4(up, 0.0f);
        local[2] = glm::vec4(glm::normalize(glm::cross(toward, up)), 0.0f);
        local[3] = glm::vec4(origin + away * (0.025f * scale + radius) - up * (grab - rig.min.y), 1.0f);
    } else {
        // Assiette pincée par le bord : le pouce dessus, les doigts dessous ; elle s'étend au-delà des doigts, à plat.
        glm::vec3 ahead(fingers.x, 0.0f, fingers.z);
        ahead = glm::length(ahead) > 1e-3f ? glm::normalize(ahead) : glm::vec3(0.0f, 0.0f, 1.0f);
        const glm::vec3 center = origin + ahead * std::max(radius - 0.02f, 0.0f) - glm::vec3(0.0f, 0.008f + rig.min.y, 0.0f);
        local = glm::rotate(glm::translate(glm::mat4(1.0f), center), std::atan2(ahead.x, ahead.z), glm::vec3(0.0f, 1.0f, 0.0f));
    }
    out.local = local;
    out.contacts[index] = contactsOf(rig, local, units, false);
    if (g.reach && pose.chest) out.wrists[index] = *pose.chest + glm::vec3(side == 'l' ? g.apart : -g.apart, g.height, g.ahead) * scale;
    out.placed = true;
    return out;
}

}  // namespace afl::game::live

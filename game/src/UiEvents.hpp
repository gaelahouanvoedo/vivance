#pragma once

// Champs de l'interface (RmlUi) : l'événement « change » d'un champ lié par data-value arrive AVANT que la variable
// liée soit mise à jour. Un gestionnaire qui relit la variable a donc toujours un cran de retard (le prénom tapé
// « Mike » donnait « Mik »). On lit la valeur que l'événement transporte.

#include <optional>
#include <string>

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Event.h>

namespace afl::game::ui {

// Valeur saisie du champ qui a déclenché l'événement (texte, curseur, liste) ; rien si l'événement n'en porte pas.
inline std::optional<std::string> changedValue(const Rml::Event& event) {
    const Rml::Variant* value = event.GetParameters().count("value") ? &event.GetParameters().at("value") : nullptr;
    if (!value) return std::nullopt;
    return value->Get<Rml::String>();
}

// Même chose pour un curseur : la valeur en nombre (fallback si elle est illisible).
inline float changedNumber(const Rml::Event& event, float fallback) {
    const auto text = changedValue(event);
    if (!text || text->empty()) return fallback;
    try {
        return std::stof(*text);
    } catch (...) {
        return fallback;
    }
}

// Nom de la variable liée au champ (son attribut data-value), vide si aucun.
inline std::string boundName(const Rml::Event& event) {
    const Rml::Element* target = event.GetTargetElement();
    return target ? target->GetAttribute<Rml::String>("data-value", "") : std::string();
}

} // namespace afl::game::ui
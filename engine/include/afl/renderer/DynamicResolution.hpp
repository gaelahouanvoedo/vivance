#pragma once

namespace afl {

// Résolution dynamique : baisse l'échelle de rendu de la scène 3D quand le GPU met trop de temps par image, la remonte
// quand il a de la marge, sans jamais dépasser l'échelle choisie par le joueur. Logique pure (testée) : la durée
// mesurée vient de Renderer::gpuFrameMs (ou de la durée des frames côté CPU).
//
// Par pas de 5 %, entre 50 % et le plafond ; une baisse attend 1 s depuis le dernier changement, une hausse 2 s (on
// remonte prudemment : pas de va-et-vient). La durée est lissée (moyenne glissante) pour ignorer les pics isolés
// (chargement d'un modèle, sauvegarde).
class DynamicResolution {
public:
    static constexpr float kMinScale = 0.5f;
    static constexpr float kStep = 0.05f;

    // enabled faux : l'échelle reste au plafond. targetMs : temps visé par image (1000 / images par seconde voulues).
    void configure(bool enabled, float maxScale, double targetMs);
    // Après chaque image : frameMs = durée mesurée (ms), dt = secondes écoulées. Renvoie l'échelle à utiliser.
    float update(double frameMs, double dt);
    float scale() const { return scale_; }
    double averageMs() const { return average_; }

private:
    bool enabled_ = false;
    float max_ = 1.0f;
    float scale_ = 1.0f;
    double target_ = 1000.0 / 60.0;
    double average_ = -1.0;
    double cooldown_ = 0.0;
};

}  // namespace afl

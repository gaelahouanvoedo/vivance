// Options d'affichage : résolution dynamique (afl::DynamicResolution), taille de la scène à l'échelle de rendu,
// préréglages qui changent vraiment le rendu, réglages d'une version précédente.
#include "Settings.hpp"

#include <cmath>
#include <cstdio>

#include "afl/renderer/DynamicResolution.hpp"
#include "afl/renderer/Renderer.hpp"

namespace {
int failures = 0;
void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::printf("ECHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)
bool near(float a, float b) { return std::abs(a - b) < 1e-4f; }
}  // namespace

using afl::DynamicResolution;
using afl::game::GameSettings;

int main() {
    // --- Résolution dynamique
    {
        DynamicResolution d;
        d.configure(false, 0.75f, 1000.0 / 60.0);
        CHECK(near(d.update(40.0, 5.0), 0.75f));  // coupée : l'échelle choisie, quoi qu'il arrive
        d.configure(true, 1.0f, 1000.0 / 60.0);
        CHECK(near(d.scale(), 1.0f));
        // GPU trop lent (25 ms pour 16,7 visées) : l'échelle descend par paliers, sans passer sous 50 %.
        float s = 1.0f;
        for (int i = 0; i < 600; ++i) s = d.update(25.0, 1.0 / 40.0);
        CHECK(s < 1.0f);
        CHECK(s >= DynamicResolution::kMinScale - 1e-4f);
        CHECK(near(std::round(s / DynamicResolution::kStep) * DynamicResolution::kStep, s));  // par pas de 5 %
        // Pas de changement deux fois dans la même seconde.
        DynamicResolution e;
        e.configure(true, 1.0f, 1000.0 / 60.0);
        int changes = 0;
        float last = e.scale();
        for (int i = 0; i < 30; ++i) {  // une demi-seconde à 60 images/s, très lent
            if (const float now = e.update(40.0, 1.0 / 60.0); now != last) ++changes, last = now;
        }
        CHECK(changes == 0);  // attente d'une seconde au départ
        for (int i = 0; i < 60; ++i) {
            if (const float now = e.update(40.0, 1.0 / 60.0); now != last) ++changes, last = now;
        }
        CHECK(changes == 1);
        // Large marge (8 ms) : remonte jusqu'au plafond choisi, jamais au-delà.
        for (int i = 0; i < 3000; ++i) s = d.update(8.0, 1.0 / 60.0);
        CHECK(near(s, 1.0f));
        d.configure(true, 0.8f, 1000.0 / 60.0);
        for (int i = 0; i < 3000; ++i) s = d.update(5.0, 1.0 / 60.0);
        CHECK(near(s, 0.8f));
        // Zone de confort (13 ms pour 16,7) : ne bouge pas.
        DynamicResolution f;
        f.configure(true, 0.9f, 1000.0 / 60.0);
        for (int i = 0; i < 2000; ++i) f.update(13.5, 1.0 / 60.0);
        CHECK(near(f.scale(), 0.9f));
    }
    // --- Taille de la scène calculée
    {
        const VkExtent2D full{1920, 1080};
        const VkExtent2D three = afl::Renderer::scaledExtent(full, 0.75f);
        CHECK(three.width == 1440 && three.height == 810);
        CHECK(afl::Renderer::scaledExtent(full, 1.0f).width == 1920);
        CHECK(afl::Renderer::scaledExtent(full, 0.1f).width == 480);  // jamais sous 25 %
        CHECK(afl::Renderer::scaledExtent({1, 1}, 0.5f).width == 1);
    }
    // --- Préréglages : chacun change ce que le GPU calcule
    {
        GameSettings s;
        s.applyQuality("low");
        CHECK(s.renderScale == 75 && s.dynamicResolution && s.shadows == "low" && s.ambientOcclusion && s.antialiasing == "fxaa");
        CHECK(s.shadowMapSizes().first == 1024 && s.shadowMapSizes().second == 0);  // pas d'ombres de lampes
        CHECK(s.matchingQuality() == "low");
        s.applyQuality("very_high");
        CHECK(s.shadowMapSizes().first == 4096 && s.motionBlur && s.depthOfField);
        CHECK(s.matchingQuality() == "very_high");
        s.ambientOcclusion = false;  // un réglage fin quitte le préréglage
        CHECK(s.matchingQuality() == "custom");
        // Enregistré puis relu : identique.
        const GameSettings back = GameSettings::fromJson(s.toJson());
        CHECK(back.shadows == s.shadows && back.ambientOcclusion == s.ambientOcclusion && back.antialiasing == s.antialiasing);
        // Réglages d'une version précédente (sans ces options) : ceux du préréglage choisi alors.
        nlohmann::json old = {{"version", 1}, {"display", {{"quality", "low"}, {"render_scale", 75}, {"dynamic_resolution", true}}}};
        const GameSettings legacy = GameSettings::fromJson(old);
        CHECK(legacy.shadows == "low" && legacy.ambientOcclusion && legacy.antialiasing == "fxaa");
        // Version 2 qui avait coupé l'occlusion : elle revient une fois (version 3), puis le choix du joueur est gardé.
        nlohmann::json v2 = s.toJson();
        v2["version"] = 2;
        v2["display"]["ambient_occlusion"] = false;
        CHECK(GameSettings::fromJson(v2).ambientOcclusion);
        CHECK(!GameSettings::fromJson(s.toJson()).ambientOcclusion);
        // Valeur inconnue (fichier modifié à la main) : corrigée.
        nlohmann::json odd = s.toJson();
        odd["display"]["shadows"] = "extreme";
        GameSettings fixed = GameSettings::fromJson(odd);
        fixed.clamp();
        CHECK(fixed.shadows == "high");
    }
    if (failures == 0) std::printf("Options d'affichage : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}

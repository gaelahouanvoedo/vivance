#pragma once

#include <filesystem>

#include <glm/vec4.hpp>
#include <volk.h>

namespace afl {

class Device;

// Ciel de la ville (terrain, quartier) : dégradé selon l'heure, soleil et halo, lune et sa phase, étoiles, nuages
// peints qui dérivent avec le vent, voile de poussière (harmattan), ciel de pluie. Un triangle plein écran dessiné
// avant la scène ; chaque pixel retrouve la direction regardée à partir du repère de la caméra.
class SkyPass {
public:
    // Constantes du shader (shaders/sky.frag) : 128 octets, la taille garantie des constantes de poussée.
    struct alignas(16) State {
        glm::vec4 right;    // xyz : droite de la caméra × tan(demi-champ horizontal) ; w : temps (s)
        glm::vec4 up;       // xyz : haut de la caméra × tan(demi-champ vertical) ; w : couverture nuageuse (0 à 1)
        glm::vec4 forward;  // xyz : direction de visée ; w : étoiles (0 à 1)
        glm::vec4 top;      // rgb : ciel au zénith (linéaire) ; w : voile de poussière de l'harmattan (0 à 1)
        glm::vec4 horizon;  // rgb : ciel à l'horizon ; w : ciel de pluie (0 à 1)
        glm::vec4 sun;      // xyz : direction du soleil ; w : rayon apparent du disque (radians)
        glm::vec4 moon;     // xyz : direction de la lune ; w : phase (0 nouvelle lune, 0,5 pleine lune)
        glm::vec4 cloud;    // rgb : couleur des nuages éclairés ; w : vitesse du vent (m/s)
    };
    static_assert(sizeof(State) == 128);

    SkyPass(const Device& device, VkFormat colorFormat, const std::filesystem::path& shaderDir);
    ~SkyPass();
    SkyPass(const SkyPass&) = delete;
    SkyPass& operator=(const SkyPass&) = delete;

    void record(VkCommandBuffer cmd, const State& state) const;

private:
    const Device& device_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
};

} // namespace afl

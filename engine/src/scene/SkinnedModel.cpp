#include "afl/scene/SkinnedModel.hpp"
#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"
#include "afl/renderer/Renderer.hpp"
#include "afl/scene/Vertex.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <future>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string_view>

#include <cgltf.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/packing.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <stb_image.h>

namespace afl {
namespace {

struct CgltfDeleter {
    void operator()(cgltf_data* data) const { cgltf_free(data); }
};

const cgltf_accessor* findAttribute(const cgltf_primitive& prim, cgltf_attribute_type type, int index = 0) {
    for (cgltf_size i = 0; i < prim.attributes_count; ++i) {
        if (prim.attributes[i].type == type && prim.attributes[i].index == index) {
            return prim.attributes[i].data;
        }
    }
    return nullptr;
}

template <size_t N>
void readFloats(const cgltf_accessor* accessor, cgltf_size i, float (&out)[N]) {
    cgltf_accessor_read_float(accessor, i, out, N);
}

// Image déjà décodée par un fil de travail (préparation en arrière-plan d'un fichier).
struct DecodedImage {
    int w = 0;
    int h = 0;
    int channels = 0;
    std::vector<stbi_uc> pixels;   // RGBA 8 bits ; vide : à décoder sur place
};

DecodedImage decodeImage(const cgltf_image& image, const std::filesystem::path& folder) {
    DecodedImage out;
    stbi_uc* pixels = nullptr;
    if (image.buffer_view) {
        const auto* view = image.buffer_view;
        const auto* data = static_cast<const stbi_uc*>(view->buffer->data) + view->offset;
        pixels = stbi_load_from_memory(data, static_cast<int>(view->size), &out.w, &out.h, &out.channels, 4);
    } else if (image.uri) {
        pixels = stbi_load((folder / image.uri).string().c_str(), &out.w, &out.h, &out.channels, 4);
    }
    if (pixels) {
        out.pixels.assign(pixels, pixels + static_cast<size_t>(out.w) * static_cast<size_t>(out.h) * 4);
        stbi_image_free(pixels);
    }
    // Plus de kMaxTexture pixels de côté (vêtements en 4K) : réduite de moitié jusque-là (moyenne de 2 x 2). Quatre fois
    // moins à envoyer au GPU et à garder en mémoire, sans différence visible à la distance de jeu.
    constexpr int kMaxTexture = 2048;
    while ((out.w > kMaxTexture || out.h > kMaxTexture) && out.w >= 2 && out.h >= 2) {
        const int w = out.w / 2, h = out.h / 2;
        std::vector<stbi_uc> half(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
        for (int y = 0; y < h; ++y) {
            const stbi_uc* r0 = out.pixels.data() + static_cast<size_t>(y * 2) * static_cast<size_t>(out.w) * 4;
            const stbi_uc* r1 = r0 + static_cast<size_t>(out.w) * 4;
            stbi_uc* dst = half.data() + static_cast<size_t>(y) * static_cast<size_t>(w) * 4;
            for (int x = 0; x < w; ++x) {
                for (int c = 0; c < 4; ++c) {
                    const size_t i = static_cast<size_t>(x * 2) * 4 + static_cast<size_t>(c);
                    dst[static_cast<size_t>(x) * 4 + static_cast<size_t>(c)] =
                        static_cast<stbi_uc>((r0[i] + r0[i + 4] + r1[i] + r1[i + 4] + 2) / 4);
                }
            }
        }
        out.pixels = std::move(half);
        out.w = w;
        out.h = h;
    }
    return out;
}

} // namespace

namespace {
// Fichiers déjà chargés (chemin + date) : un seul exemplaire en mémoire, tant qu'un modèle s'en sert.
std::mutex gSharedMutex;
std::map<std::string, std::weak_ptr<void>> gShared;
// Derniers fichiers utilisés, du plus récent au plus ancien, gardés tant qu'ils tiennent dans le budget.
struct Recent {
    std::string key;
    std::shared_ptr<void> data;
    size_t bytes = 0;
};
std::list<Recent> gRecent;
size_t gRecentBytes = 0;
size_t gRecentBudget = 0;

// Clé d'un fichier : chemin absolu + date (un fichier réexporté est relu).
std::string fileKey(const std::filesystem::path& file) {
    std::error_code ec;
    const auto stamp = std::filesystem::last_write_time(file, ec).time_since_epoch().count();
    return std::filesystem::absolute(file, ec).lexically_normal().string() + '|' + std::to_string(static_cast<long long>(stamp));
}

// Fichiers préparés en arrière-plan (prefetch) : mis en forme par un fil de travail (SkinnedModel::cookFile), consommés
// par le chargement sur le fil principal, qui n'a plus que l'envoi au GPU. Pointeurs vers SkinnedModel::Cooked.
std::mutex gPreparedMutex;
std::map<std::string, std::shared_future<std::shared_ptr<void>>> gPrepared;
constexpr size_t kMaxPrepared = 64;

std::shared_ptr<void> takePrepared(const std::string& key) {
    std::lock_guard lock(gPreparedMutex);
    const auto it = gPrepared.find(key);
    if (it == gPrepared.end() || it->second.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return nullptr;
    auto prepared = it->second.get();
    gPrepared.erase(it);
    return prepared;
}

void trimRecent() {
    while (gRecentBytes > gRecentBudget && !gRecent.empty()) {
        gRecentBytes -= gRecent.back().bytes;
        gRecent.pop_back();
    }
}
} // namespace

void SkinnedModel::setRecentBudget(size_t bytes) {
    std::lock_guard lock(gSharedMutex);
    gRecentBudget = bytes;
    trimRecent();
}

bool SkinnedModel::prefetch(const std::filesystem::path& file) {
    const std::string key = fileKey(file);
    {
        std::lock_guard lock(gSharedMutex);
        if (const auto it = gShared.find(key); it != gShared.end() && !it->second.expired()) return true;
    }
    std::lock_guard lock(gPreparedMutex);
    if (const auto it = gPrepared.find(key); it != gPrepared.end()) {
        return it->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }
    if (gPrepared.size() >= kMaxPrepared) {   // préparés jamais consommés : les plus vieux prêts partent
        for (auto it = gPrepared.begin(); it != gPrepared.end() && gPrepared.size() >= kMaxPrepared;) {
            it = it->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready ? gPrepared.erase(it) : std::next(it);
        }
    }
    gPrepared.emplace(key, std::async(std::launch::async, [file]() -> std::shared_ptr<void> {
                               try {
                                   return cookFile(file);
                               } catch (const std::exception&) {
                                   return nullptr;   // illisible : le chargement sur place le dira
                               }
                           }).share());
    return false;
}

void SkinnedModel::clearRecent() {
    std::list<Recent> released;
    {
        std::lock_guard lock(gSharedMutex);
        released.swap(gRecent);
        gRecentBytes = 0;
    }
}

SkinnedModel::Shared::~Shared() {
    // Détruit avec le dernier modèle qui s'en servait, dans sa destruction différée : le GPU ne lit plus ces ensembles.
    if (scene) {
        for (VkDescriptorSet set : sets) scene->freeSet(set);
    }
}

size_t SkinnedModel::sharedFileCount() {
    std::lock_guard lock(gSharedMutex);
    return static_cast<size_t>(std::ranges::count_if(gShared, [](const auto& entry) { return !entry.second.expired(); }));
}

SkinnedModel::SkinnedModel(SceneRenderer& scene, const std::filesystem::path& file)
    : scene_(scene), file_(file), gpu_(std::make_shared<Gpu>()) {
    load();
    playAnimation("Idle");
    update(0.0f);
}

SkinnedModel::~SkinnedModel() {
    // Les ressources sont rendues au pool et à la mémoire GPU seulement quand les frames qui les
    // utilisent sont terminées (changement de vêtement en direct dans le créateur de personnage). Les données
    // partagées du fichier partent avec le dernier modèle qui s'en sert.
    auto gpu = std::move(gpu_);
    SceneRenderer* scene = &scene_;
    scene_.renderer().deferDestroy([gpu, scene] {
        for (VkDescriptorSet set : gpu->sets) {
            scene->freeSet(set);
        }
    });
}

void SkinnedModel::load() {
    const std::string key = fileKey(file_);
    std::shared_ptr<Shared> shared;
    {
        std::lock_guard lock(gSharedMutex);
        if (const auto it = gShared.find(key); it != gShared.end()) shared = std::static_pointer_cast<Shared>(it->second.lock());
    }
    if (!shared) {
        const auto started = std::chrono::steady_clock::now();
        UploadBatch batch(scene_.renderer().device());   // sommets, indices, formes, textures : une seule attente
        shared = loadShared();
        if (const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count(); ms > 100.0) {
            AFL_INFO("Fichier {} chargé en {:.0f} ms ({})", file_.filename().string(), ms, lastLoadPrepared_ ? "préparé" : "lu sur place");
        }
        std::lock_guard lock(gSharedMutex);
        std::erase_if(gShared, [](const auto& entry) { return entry.second.expired(); });
        gShared[key] = shared;
    }
    {
        // En tête des fichiers récents (taille : mémoire GPU des tampons et textures + copies gardées côté processeur).
        std::list<Recent> released;
        std::lock_guard lock(gSharedMutex);
        if (gRecentBudget > 0) {
            const auto it = std::ranges::find(gRecent, key, &Recent::key);
            if (it != gRecent.end()) {
                gRecent.splice(gRecent.begin(), gRecent, it);
            } else {
                size_t bytes = shared->vertices.size() + shared->indices.size() + shared->morphDeltas.size() +
                               shared->sourceIndices.size() * sizeof(uint32_t) + shared->positions.size() * sizeof(glm::vec3) +
                               shared->vertexTags.size() * sizeof(int32_t);
                for (const auto& t : shared->textures) {
                    if (t) bytes += static_cast<size_t>(t->width()) * t->height() * 4 * 4 / 3;
                }
                gRecent.push_front({key, shared, bytes});
                gRecentBytes += bytes;
                while (gRecentBytes > gRecentBudget && gRecent.size() > 1) {   // le plus ancien part (hors du verrou)
                    gRecentBytes -= gRecent.back().bytes;
                    released.splice(released.begin(), gRecent, std::prev(gRecent.end()));
                }
            }
        }
    }
    shared_ = shared;
    gpu_->shared = shared;
    // Ce qui change d'un modèle à l'autre : pose, matériaux (textures remplacées), triangles masqués, animations ajoutées.
    nodes_ = shared->nodes;
    nodeOrder_ = shared->nodeOrder;
    joints_ = shared->joints;
    inverseBind_ = shared->inverseBind;
    materials_ = shared->materials;
    primitives_ = shared->primitives;
    animations_ = shared->animations;
    morphNames_ = shared->morphNames;
    // Matrices d'os, puis kCapsuleSlots capsules du corps et un en-tête (nombre de capsules) : le shader lit la fin
    // du tampon (joints.length()).
    jointMatrices_.assign(std::max<size_t>(joints_.size(), 1) + kCapsuleSlots + 1, glm::mat4(1.0f));
    jointMatrices_.back() = glm::mat4(0.0f);
    morphWeights_.assign(morphNames_.size(), 0.0f);

    // --- Matrices d'os et poids des formes : un tampon par frame en vol
    const Device& device = scene_.renderer().device();
    const VkDeviceSize jointBytes = jointMatrices_.size() * sizeof(glm::mat4);
    const VkDeviceSize weightBytes = std::max<size_t>(morphNames_.size(), 1) * sizeof(float);
    for (size_t f = 0; f < gpu_->joints.size(); ++f) {
        gpu_->joints[f] = Buffer(device, jointBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        gpu_->morphWeights[f] = Buffer(device, weightBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        const float zero = 0.0f;
        gpu_->morphWeights[f].write(&zero, sizeof(zero));
        gpu_->jointSets[f] = scene_.allocateSkinning(gpu_->joints[f].handle(), shared->morphDeltas.handle(),
                                                     gpu_->morphWeights[f].handle());
        gpu_->sets.push_back(gpu_->jointSets[f]);
    }
}
struct SkinnedModel::Cooked {
    std::vector<Node> nodes;
    std::vector<int> nodeOrder;
    std::vector<int> joints;
    std::vector<glm::mat4> inverseBind;
    std::vector<Material> materials;     // sans textures ni descripteurs (posés à l'envoi)
    std::vector<int> colorImage;         // par matériau : image de la couleur (-1 : aucune, texture blanche)
    std::vector<int> normalImage;        // par matériau : image du relief (-1 : aucune)
    std::vector<DecodedImage> images;    // par image du fichier
    std::vector<int> imageSrgb;          // par image : 1 couleur (sRGB), 0 relief (linéaire), -1 inutilisée
    std::vector<Primitive> primitives;
    std::vector<Animation> animations;
    std::vector<std::string> morphNames;
    std::vector<SkinnedVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<glm::uvec2> morphFlat;   // demi-précision : deltas[forme * morphVertexCount + sommet]
    std::vector<int32_t> vertexTags;
    std::vector<glm::vec3> positions;
    glm::vec3 boundsMin{0.0f};
    glm::vec3 boundsMax{0.0f};
    uint32_t morphVertexCount = 0;
};

std::shared_ptr<SkinnedModel::Cooked> SkinnedModel::cookFile(const std::filesystem::path& file) {
    cgltf_options options{};
    cgltf_data* raw = nullptr;
    const std::string path = file.string();
    if (cgltf_parse_file(&options, path.c_str(), &raw) != cgltf_result_success) {
        fail("Modèle 3D illisible : " + path);
    }
    std::unique_ptr<cgltf_data, CgltfDeleter> data(raw);
    if (cgltf_load_buffers(&options, raw, path.c_str()) != cgltf_result_success) {
        fail("Données du modèle 3D introuvables : " + path);
    }
    auto c = std::make_shared<Cooked>();
    auto nodeIndex = [&](const cgltf_node* n) { return static_cast<int>(n - raw->nodes); };

    // --- Images : décodées ici (fil de travail quand le fichier est préparé d'avance)
    c->images.resize(raw->images_count);
    c->imageSrgb.assign(raw->images_count, -1);
    std::vector<bool> imageAlpha(raw->images_count, false);
    for (cgltf_size i = 0; i < raw->images_count; ++i) {
        c->images[i] = decodeImage(raw->images[i], file.parent_path());
        const DecodedImage& d = c->images[i];
        if (d.pixels.empty()) {
            AFL_WARN("Texture illisible dans le modèle {} ({})", file.filename().string(), raw->images[i].name ? raw->images[i].name : "sans nom");
            continue;
        }
        if (d.channels == 2 || d.channels == 4) {
            for (size_t p = 3; p < d.pixels.size(); p += 4) {
                if (d.pixels[p] < 250) {
                    imageAlpha[i] = true;
                    break;
                }
            }
        }
    }
    const auto usable = [&](size_t image) { return image < c->images.size() && !c->images[image].pixels.empty(); };

    // --- Nœuds (transformations locales) et ordre de calcul parents -> enfants
    c->nodes.resize(raw->nodes_count);
    for (cgltf_size i = 0; i < raw->nodes_count; ++i) {
        const cgltf_node& src = raw->nodes[i];
        Node& node = c->nodes[i];
        node.parent = src.parent ? nodeIndex(src.parent) : -1;
        if (src.has_translation) node.translation = glm::make_vec3(src.translation);
        if (src.has_rotation) node.rotation = glm::quat(src.rotation[3], src.rotation[0], src.rotation[1], src.rotation[2]);
        if (src.has_scale) node.scale = glm::make_vec3(src.scale);
        node.name = src.name ? src.name : "";
        node.restRotation = node.rotation;
        node.restTranslation = node.translation;
        node.restScale = node.scale;
    }
    std::function<void(int)> visit = [&](int i) {
        c->nodeOrder.push_back(i);
        for (cgltf_size k = 0; k < raw->nodes[i].children_count; ++k) {
            visit(nodeIndex(raw->nodes[i].children[k]));
        }
    };
    for (cgltf_size i = 0; i < raw->nodes_count; ++i) {
        if (!raw->nodes[i].parent) visit(static_cast<int>(i));
    }

    // --- Squelette
    if (raw->skins_count > 0) {
        if (raw->skins_count > 1) {
            AFL_WARN("{} squelettes dans {} : seul le premier est utilisé", raw->skins_count, file.filename().string());
        }
        const cgltf_skin& skin = raw->skins[0];
        for (cgltf_size j = 0; j < skin.joints_count; ++j) {
            c->joints.push_back(nodeIndex(skin.joints[j]));
            glm::mat4 inverse(1.0f);
            if (skin.inverse_bind_matrices) {
                cgltf_accessor_read_float(skin.inverse_bind_matrices, j, glm::value_ptr(inverse), 16);
            }
            c->inverseBind.push_back(inverse);
        }
    }

    // --- Matériaux (les textures sont envoyées au GPU par loadShared)
    for (cgltf_size i = 0; i < raw->materials_count; ++i) {
        const cgltf_material& src = raw->materials[i];
        Material material;
        material.name = src.name ? src.name : "";
        material.baseColor = glm::make_vec4(src.pbr_metallic_roughness.base_color_factor);
        material.alpha = src.alpha_mode == cgltf_alpha_mode_blend  ? AlphaMode::Blend
                         : src.alpha_mode == cgltf_alpha_mode_mask ? AlphaMode::Mask
                                                                   : AlphaMode::Opaque;
        material.cutoff = src.alpha_cutoff;
        int color = -1;
        const cgltf_texture* texture = src.pbr_metallic_roughness.base_color_texture.texture;
        if (texture && texture->image) {
            const auto image = static_cast<size_t>(texture->image - raw->images);
            if (usable(image)) {
                color = static_cast<int>(image);
                if (c->imageSrgb[image] < 0) c->imageSrgb[image] = 1;
                // Exports MPFB : le mode alpha déclaré n'est pas fiable (tout est « BLEND », même la peau).
                // La texture fait foi : sans transparence -> opaque ; avec -> découpe nette (cheveux, cils)
                // dessinée avec test de profondeur, donc toujours dans le bon ordre.
                if (material.alpha != AlphaMode::Opaque || imageAlpha[image]) {
                    material.alpha = imageAlpha[image] ? AlphaMode::Mask : AlphaMode::Opaque;
                    material.cutoff = 0.5f;
                }
            }
        }
        // Végétation (tools/blender/plantes.py) : feuillages découpés nommés « PLANTE_… ».
        material.foliage = material.alpha == AlphaMode::Mask && material.name.starts_with("PLANTE_");
        material.cloth = material.name.starts_with("MAISON_cloth") || material.name.starts_with("LINGE_");
        material.lampShade = material.name.starts_with("LAMPE_");
        // Eau, sable, roches (tools/blender/city/common.py WATER, MINERAL) : genre (et profondeur de l'eau) lus dans
        // le nom du matériau ; le premier préfixe qui correspond l'emporte (« SOL_sablemouille » avant « SOL_sable »).
        constexpr struct { std::string_view prefix; int kind; float depth; } kSurfaces[] = {
            {"EAU_piscine", 1, 1.4f}, {"EAU_pataugeoire", 1, 0.35f}, {"EAU_mer", 2, 6.0f}, {"EAU_nature", 3, 0.8f},
            {"SOL_sablemouille", 12, 0.0f}, {"SOL_sable", 11, 0.0f}, {"ROCHE_mousse", 14, 0.0f}, {"ROCHE_", 13, 0.0f},
            {"SOL_gazon", 15, 0.0f}, {"SOL_asphalte", 16, 0.0f}, {"SOL_trottoir", 17, 0.0f}, {"SOL_bordure", 18, 0.0f},
            {"SOL_marquage", 19, 0.0f}, {"MUR_enduit", 20, 0.0f}, {"MUR_brique", 21, 0.0f}, {"MUR_pierre", 22, 0.0f},
            {"TOIT_tole", 23, 0.0f}, {"TOIT_tuiles", 24, 0.0f}, {"SOL_parquet", 25, 0.0f}, {"SOL_carrelage", 26, 0.0f},
            {"SOL_moquette", 27, 0.0f}, {"SOL_beton", 28, 0.0f}, {"MEUBLE_bois", 29, 0.0f}, {"MEUBLE_tissu", 30, 0.0f},
            {"MEUBLE_peint", 31, 0.0f}, {"MEUBLE_metal", 32, 0.0f}, {"MEUBLE_ceramique", 33, 0.0f},
            {"VEHICULE_carrosserie", 50, 0.0f}, {"VEHICULE_vitre", 51, 0.0f}, {"VEHICULE_pneu", 52, 0.0f},
            {"VEHICULE_chrome", 53, 0.0f}, {"VEHICULE_coque", 54, 0.0f}};
        for (const auto& surface : kSurfaces) {
            if (material.name.starts_with(surface.prefix)) {
                material.surfaceKind = surface.kind;
                material.waterDepth = surface.depth;
                break;
            }
        }
        // Carte de relief (vêtements, coiffures de la communauté…) : données linéaires, lues telles quelles.
        int normal = -1;
        if (const cgltf_texture* relief = src.normal_texture.texture; relief && relief->image) {
            const auto image = static_cast<size_t>(relief->image - raw->images);
            if (usable(image)) {
                normal = static_cast<int>(image);
                if (c->imageSrgb[image] < 0) c->imageSrgb[image] = 0;
                material.normalStrength = src.normal_texture.scale > 0.0f ? src.normal_texture.scale : 1.0f;
            }
        }
        c->materials.push_back(std::move(material));
        c->colorImage.push_back(color);
        c->normalImage.push_back(normal);
    }

    // --- Formes (morph targets) : liste unifiée des noms sur tout le modèle
    auto morphIndex = [&](const std::string& name) {
        const auto it = std::ranges::find(c->morphNames, name);
        if (it != c->morphNames.end()) return static_cast<size_t>(it - c->morphNames.begin());
        c->morphNames.push_back(name);
        return c->morphNames.size() - 1;
    };
    // Deltas de chaque forme dans l'« espace des formes » : les sommets des primitives qui ont leurs propres formes. Une
    // primitive qui reprend exactement les attributs, indices et formes d'une autre (couche de volume des cheveux :
    // seules les positions changent) réutilise ses deltas (Primitive::morphShift) au lieu de les recopier.
    std::vector<std::vector<glm::vec4>> morphDeltas;
    struct MorphSource {
        std::vector<const void*> key;
        uint32_t first = 0;
    };
    std::vector<MorphSource> morphSources;

    // --- Maillages : un seul tampon de sommets et d'indices pour tout le modèle
    auto& vertices = c->vertices;
    auto& indices = c->indices;
    for (cgltf_size n = 0; n < raw->nodes_count; ++n) {
        const cgltf_node& node = raw->nodes[n];
        if (!node.mesh) continue;
        for (cgltf_size p = 0; p < node.mesh->primitives_count; ++p) {
            const cgltf_primitive& prim = node.mesh->primitives[p];
            const cgltf_accessor* positions = findAttribute(prim, cgltf_attribute_type_position);
            if (prim.type != cgltf_primitive_type_triangles || !positions) continue;
            const cgltf_accessor* normals = findAttribute(prim, cgltf_attribute_type_normal);
            const cgltf_accessor* uvs = findAttribute(prim, cgltf_attribute_type_texcoord);
            const cgltf_accessor* jointsAcc = findAttribute(prim, cgltf_attribute_type_joints);
            const cgltf_accessor* weights = findAttribute(prim, cgltf_attribute_type_weights);
            const cgltf_accessor* tags = nullptr;
            for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
                if (prim.attributes[a].name && std::string_view(prim.attributes[a].name) == "_BODYVERT") {
                    tags = prim.attributes[a].data;
                }
            }
            if (tags && c->vertexTags.size() < vertices.size()) c->vertexTags.resize(vertices.size(), -1);

            Primitive primitive;
            primitive.vertexOffset = static_cast<int32_t>(vertices.size());
            primitive.firstIndex = static_cast<uint32_t>(indices.size());
            primitive.material = prim.material ? static_cast<int>(prim.material - raw->materials) : -1;
            primitive.skinned = node.skin && jointsAcc && weights;
            primitive.node = static_cast<int>(n);
            // Convention des décors : un objet « …_Sol » (sol plat, tracés au sol) n'a pas de trait de contour.
            if (node.name) {
                const std::string_view nodeName(node.name);
                primitive.outline = !(nodeName.size() >= 4 && nodeName.substr(nodeName.size() - 4) == "_Sol");
            }

            vertices.reserve(vertices.size() + positions->count);
            c->positions.reserve(c->positions.size() + positions->count);
            for (cgltf_size v = 0; v < positions->count; ++v) {
                SkinnedVertex vertex;
                float p3[3];
                readFloats(positions, v, p3);
                vertex.position = glm::make_vec3(p3);
                c->positions.push_back(vertex.position);
                if (normals) {
                    readFloats(normals, v, p3);
                    vertex.normal = glm::make_vec3(p3);
                }
                if (uvs) {
                    float uv[2];
                    readFloats(uvs, v, uv);
                    vertex.uv = {uv[0], uv[1]};
                }
                if (primitive.skinned) {
                    cgltf_uint j[4] = {0, 0, 0, 0};
                    cgltf_accessor_read_uint(jointsAcc, v, j, 4);
                    vertex.joints = {j[0], j[1], j[2], j[3]};
                    float w[4];
                    readFloats(weights, v, w);
                    const float sum = w[0] + w[1] + w[2] + w[3];
                    vertex.weights = sum > 0.0f ? glm::vec4(w[0], w[1], w[2], w[3]) / sum : glm::vec4(1, 0, 0, 0);
                }
                vertices.push_back(vertex);
                if (tags) {
                    float tag = -1.0f;
                    cgltf_accessor_read_float(tags, v, &tag, 1);
                    c->vertexTags.push_back(static_cast<int32_t>(std::lround(tag)));
                } else if (!c->vertexTags.empty()) {
                    c->vertexTags.push_back(-1);
                }
            }
            if (prim.targets_count > 0) {
                // Signature : tout sauf les positions (mêmes accesseurs = même géométrie décollée).
                std::vector<const void*> key{prim.indices, normals, uvs, jointsAcc, weights, node.mesh,
                                             reinterpret_cast<const void*>(static_cast<uintptr_t>(positions->count))};
                for (cgltf_size t = 0; t < prim.targets_count; ++t) {
                    for (cgltf_size a = 0; a < prim.targets[t].attributes_count; ++a) key.push_back(prim.targets[t].attributes[a].data);
                }
                const auto same = std::ranges::find(morphSources, key, &MorphSource::key);
                uint32_t first = c->morphVertexCount;
                if (same != morphSources.end()) {
                    first = same->first;
                } else {
                    morphSources.push_back({key, first});
                    c->morphVertexCount += static_cast<uint32_t>(positions->count);
                    for (cgltf_size t = 0; t < prim.targets_count; ++t) {
                        const std::string name = t < node.mesh->target_names_count ? node.mesh->target_names[t]
                                                                                    : "morph" + std::to_string(t);
                        const size_t m = morphIndex(name);
                        if (morphDeltas.size() <= m) morphDeltas.resize(m + 1);
                        const cgltf_morph_target& target = prim.targets[t];
                        for (cgltf_size a = 0; a < target.attributes_count; ++a) {
                            if (target.attributes[a].type != cgltf_attribute_type_position) continue;
                            auto& deltas = morphDeltas[m];
                            deltas.resize(c->morphVertexCount, glm::vec4(0.0f));
                            // Les formes sont souvent des accesseurs « creux » (sparse) : seuls les sommets
                            // déplacés sont stockés. unpack_floats reconstruit le tableau complet.
                            std::vector<float> packed(positions->count * 3, 0.0f);
                            cgltf_accessor_unpack_floats(target.attributes[a].data, packed.data(), packed.size());
                            for (cgltf_size v = 0; v < positions->count; ++v) {
                                deltas[first + v] = glm::vec4(packed[v * 3], packed[v * 3 + 1], packed[v * 3 + 2], 0.0f);
                            }
                        }
                    }
                }
                primitive.morphShift = static_cast<int32_t>(first) - primitive.vertexOffset;
                primitive.morphed = true;
            }
            if (prim.indices) {
                for (cgltf_size i = 0; i < prim.indices->count; ++i) {
                    indices.push_back(static_cast<uint32_t>(cgltf_accessor_read_index(prim.indices, i)));
                }
            } else {
                for (cgltf_size i = 0; i < positions->count; ++i) {
                    indices.push_back(static_cast<uint32_t>(i));
                }
            }
            primitive.indexCount = static_cast<uint32_t>(indices.size()) - primitive.firstIndex;
            primitive.sourceFirst = primitive.firstIndex;
            primitive.sourceCount = primitive.indexCount;
            c->primitives.push_back(primitive);
        }
    }
    if (vertices.empty()) {
        fail("Aucun maillage dans le modèle 3D : " + path);
    }
    {
        // Formes sans aucun déplacement sur ce modèle (une forme du visage sur une chaussure) : retirées. Les autres en
        // demi-précision (au millimètre près sur quelques centimètres) : deltas[forme * morphVertexCount + sommet].
        std::vector<std::string> kept;
        auto& flat = c->morphFlat;
        const size_t count = c->morphVertexCount;
        for (size_t m = 0; m < morphDeltas.size() && m < c->morphNames.size(); ++m) {
            const auto& deltas = morphDeltas[m];
            if (std::ranges::none_of(deltas, [](const glm::vec4& d) { return d.x != 0.0f || d.y != 0.0f || d.z != 0.0f; })) continue;
            kept.push_back(c->morphNames[m]);
            const size_t base = flat.size();
            flat.resize(base + count, glm::uvec2(0u));
            for (size_t v = 0; v < deltas.size(); ++v) {
                flat[base + v] = {glm::packHalf2x16(glm::vec2(deltas[v].x, deltas[v].y)), glm::packHalf2x16(glm::vec2(deltas[v].z, 0.0f))};
            }
        }
        c->morphNames = std::move(kept);
        if (flat.empty()) flat.assign(1, glm::uvec2(0u));
    }
    if (!c->vertexTags.empty()) c->vertexTags.resize(vertices.size(), -1);
    c->boundsMin = c->boundsMax = c->positions.front();
    for (const glm::vec3& p : c->positions) {
        c->boundsMin = glm::min(c->boundsMin, p);
        c->boundsMax = glm::max(c->boundsMax, p);
    }
    // Matériaux transparents dessinés après les opaques : tri stable par mode.
    std::ranges::stable_sort(c->primitives, {}, [&](const Primitive& p) {
        return p.material >= 0 && c->materials[static_cast<size_t>(p.material)].alpha == AlphaMode::Blend;
    });

    // --- Animations
    for (cgltf_size a = 0; a < raw->animations_count; ++a) {
        const cgltf_animation& src = raw->animations[a];
        Animation animation;
        animation.name = src.name ? src.name : "";
        for (cgltf_size k = 0; k < src.channels_count; ++k) {
            const cgltf_animation_channel& ch = src.channels[k];
            if (!ch.target_node || !ch.sampler) continue;
            Channel channel;
            channel.node = nodeIndex(ch.target_node);
            switch (ch.target_path) {
            case cgltf_animation_path_type_translation: channel.path = Path::Translation; break;
            case cgltf_animation_path_type_rotation: channel.path = Path::Rotation; break;
            case cgltf_animation_path_type_scale: channel.path = Path::Scale; break;
            default: continue;  // les poids de formes sont pilotés par le jeu, pas par l'animation
            }
            channel.step = ch.sampler->interpolation == cgltf_interpolation_type_step;
            const bool cubic = ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline;
            const cgltf_accessor* input = ch.sampler->input;
            const cgltf_accessor* output = ch.sampler->output;
            const int components = channel.path == Path::Rotation ? 4 : 3;
            for (cgltf_size t = 0; t < input->count; ++t) {
                float time = 0.0f;
                cgltf_accessor_read_float(input, t, &time, 1);
                channel.keys->times.push_back(time);
                float value[4] = {0, 0, 0, 1};
                cgltf_accessor_read_float(output, cubic ? t * 3 + 1 : t, value, static_cast<cgltf_size>(components));
                channel.keys->values.emplace_back(value[0], value[1], value[2], value[3]);
                animation.duration = std::max(animation.duration, time);
            }
            animation.channels.push_back(std::move(channel));
        }
        c->animations.push_back(std::move(animation));
    }
    return c;
}

std::shared_ptr<SkinnedModel::Shared> SkinnedModel::loadShared() const {
    // Mis en forme d'avance par un fil de travail (prefetch), sinon ici.
    std::shared_ptr<Cooked> c = std::static_pointer_cast<Cooked>(takePrepared(fileKey(file_)));
    lastLoadPrepared_ = c != nullptr;
    if (!c) c = cookFile(file_);
    auto s = std::make_shared<Shared>();
    s->scene = &scene_;
    const Device& device = scene_.renderer().device();

    // --- Textures (dans l'ordre de leur premier usage) et matériaux
    const auto started = std::chrono::steady_clock::now();
    std::vector<int> imageTexture(c->images.size(), -1);
    const auto textureOf = [&](int image) -> VkImageView {
        if (image < 0) return VK_NULL_HANDLE;
        auto& slot = imageTexture[static_cast<size_t>(image)];
        if (slot < 0) {
            const DecodedImage& d = c->images[static_cast<size_t>(image)];
            slot = static_cast<int>(s->textures.size());
            s->textures.push_back(std::make_unique<Texture>(
                device, static_cast<uint32_t>(d.w), static_cast<uint32_t>(d.h),
                c->imageSrgb[static_cast<size_t>(image)] != 0 ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM,
                std::as_bytes(std::span(d.pixels)), true));
        }
        return s->textures[static_cast<size_t>(slot)]->view();
    };
    s->materials = std::move(c->materials);
    for (size_t m = 0; m < s->materials.size(); ++m) {
        Material& material = s->materials[m];
        const VkImageView color = textureOf(c->colorImage[m]);
        material.colorView = color != VK_NULL_HANDLE ? color : scene_.whiteTexture();
        material.normalView = textureOf(c->normalImage[m]);
        material.descriptor = scene_.allocateMaterial(material.colorView, material.normalView);
        s->sets.push_back(material.descriptor);
    }
    if (const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count(); ms > 100.0) {
        AFL_INFO("Textures de {} : {:.0f} ms", file_.filename().string(), ms);
    }

    // --- Tampons
    s->vertices = uploadBuffer(device, std::as_bytes(std::span(c->vertices)), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    s->vertexCount = static_cast<uint32_t>(c->vertices.size());
    s->morphDeltas = uploadBuffer(device, std::as_bytes(std::span(c->morphFlat)), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    s->indices = uploadBuffer(device, std::as_bytes(std::span(c->indices)), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    s->sourceIndices = std::move(c->indices);  // gardés pour reconstruire les indices (vêtements, chapeau)
    s->morphVertexCount = c->morphVertexCount;
    s->vertexTags = std::move(c->vertexTags);
    s->positions = std::move(c->positions);
    s->boundsMin = c->boundsMin;
    s->boundsMax = c->boundsMax;
    s->nodes = std::move(c->nodes);
    s->nodeOrder = std::move(c->nodeOrder);
    s->joints = std::move(c->joints);
    s->inverseBind = std::move(c->inverseBind);
    s->primitives = std::move(c->primitives);
    s->animations = std::move(c->animations);
    s->morphNames = std::move(c->morphNames);
    AFL_INFO("Modèle {} : {} sommets, {} os, {} forme(s), {} animation(s)", file_.filename().string(),
             s->vertexCount, s->joints.size(), s->morphNames.size(), s->animations.size());
    return s;
}

bool SkinnedModel::hasAnimation(const std::string& name) const {
    return std::ranges::any_of(animations_, [&](const Animation& a) { return a.name == name; });
}

namespace {

glm::quat readQuat(const cgltf_accessor* accessor, cgltf_size index) {
    float v[4] = {0, 0, 0, 1};
    cgltf_accessor_read_float(accessor, index, v, 4);
    return glm::normalize(glm::quat(v[3], v[0], v[1], v[2]));
}

// Rotation d'une piste au temps t (interpolation sphérique ; spline cubique : valeurs des clés seulement).
glm::quat sampleRotation(const cgltf_animation_sampler& s, float t) {
    const cgltf_size n = s.input->count;
    const bool cubic = s.interpolation == cgltf_interpolation_type_cubic_spline;
    const auto value = [&](cgltf_size k) { return readQuat(s.output, cubic ? k * 3 + 1 : k); };
    const auto time = [&](cgltf_size k) {
        float x = 0.0f;
        cgltf_accessor_read_float(s.input, k, &x, 1);
        return x;
    };
    if (n == 0) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    if (t <= time(0) || n == 1) return value(0);
    if (t >= time(n - 1)) return value(n - 1);
    cgltf_size hi = 1;
    while (hi < n - 1 && time(hi) < t) ++hi;
    const float t0 = time(hi - 1), t1 = time(hi);
    if (s.interpolation == cgltf_interpolation_type_step) return value(hi - 1);
    const float f = t1 > t0 ? (t - t0) / (t1 - t0) : 0.0f;
    return glm::slerp(value(hi - 1), value(hi), f);
}

glm::quat restRotationOf(const cgltf_node& n) {
    return n.has_rotation ? glm::normalize(glm::quat(n.rotation[3], n.rotation[0], n.rotation[1], n.rotation[2]))
                          : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
}

} // namespace

void SkinnedModel::retargetRotations(const std::vector<Node>& nodes_, const std::vector<int>& nodeOrder_, const cgltf_data& data,
                                     const std::unordered_map<const cgltf_node*, const cgltf_animation_sampler*>& tracks,
                                     Animation& animation) {
    if (tracks.empty()) return;
    // Instants des clés : ceux de la piste la plus détaillée (les exports de Life Afri sont échantillonnés image
    // par image, toutes les pistes partagent les mêmes instants).
    const cgltf_animation_sampler* timeline = nullptr;
    for (const auto& [node, sampler] : tracks) {
        if (!timeline || sampler->input->count > timeline->input->count) timeline = sampler;
    }
    std::vector<float> times(timeline->input->count);
    for (cgltf_size k = 0; k < times.size(); ++k) cgltf_accessor_read_float(timeline->input, k, &times[k], 1);

    // Source : nœuds parents d'abord, rotations de repos dans le monde.
    const size_t count = data.nodes_count;
    const auto index = [&](const cgltf_node* n) { return static_cast<size_t>(n - data.nodes); };
    std::vector<size_t> sourceOrder;
    std::vector<char> visited(count, 0);
    const std::function<void(size_t)> visit = [&](size_t i) {
        if (visited[i]) return;
        if (data.nodes[i].parent) visit(index(data.nodes[i].parent));
        visited[i] = 1;
        sourceOrder.push_back(i);
    };
    for (size_t i = 0; i < count; ++i) visit(i);
    std::vector<glm::quat> sourceRestWorld(count), sourceWorld(count);
    for (const size_t i : sourceOrder) {
        const cgltf_node& n = data.nodes[i];
        const glm::quat local = restRotationOf(n);
        sourceRestWorld[i] = n.parent ? sourceRestWorld[index(n.parent)] * local : local;
    }
    // Cible : correspondance par nom, rotations de repos dans le monde.
    std::vector<int> sourceOf(nodes_.size(), -1);
    for (size_t i = 0; i < count; ++i) {
        if (!data.nodes[i].name || !tracks.contains(&data.nodes[i])) continue;
        for (size_t t = 0; t < nodes_.size(); ++t) {
            if (nodes_[t].name == data.nodes[i].name) sourceOf[t] = static_cast<int>(i);
        }
    }
    std::vector<glm::quat> targetRestWorld(nodes_.size()), targetWorld(nodes_.size());
    for (const int t : nodeOrder_) {
        const Node& n = nodes_[static_cast<size_t>(t)];
        targetRestWorld[static_cast<size_t>(t)] = n.parent >= 0 ? targetRestWorld[static_cast<size_t>(n.parent)] * n.restRotation
                                                                 : n.restRotation;
    }
    std::vector<int> channelOf(nodes_.size(), -1);
    const size_t first = animation.channels.size();
    for (size_t t = 0; t < nodes_.size(); ++t) {
        if (sourceOf[t] < 0) continue;
        Channel channel;
        channel.node = static_cast<int>(t);
        channel.path = Path::Rotation;
        channelOf[t] = static_cast<int>(animation.channels.size());
        animation.channels.push_back(std::move(channel));
    }
    for (const float time : times) {
        for (const size_t i : sourceOrder) {
            const cgltf_node& n = data.nodes[i];
            const auto track = tracks.find(&n);
            const glm::quat local = track != tracks.end() ? sampleRotation(*track->second, time) : restRotationOf(n);
            sourceWorld[i] = n.parent ? sourceWorld[index(n.parent)] * local : local;
        }
        for (const int t : nodeOrder_) {
            const size_t ti = static_cast<size_t>(t);
            const Node& n = nodes_[ti];
            const glm::quat parentWorld = n.parent >= 0 ? targetWorld[static_cast<size_t>(n.parent)] : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            if (sourceOf[ti] < 0) {
                targetWorld[ti] = parentWorld * n.restRotation;  // os non animé : reste à son repos local
                continue;
            }
            const size_t s = static_cast<size_t>(sourceOf[ti]);
            // Même écart à la pose de repos, dans le monde, que l'os source.
            const glm::quat delta = sourceWorld[s] * glm::inverse(sourceRestWorld[s]);
            targetWorld[ti] = glm::normalize(delta * targetRestWorld[ti]);
            glm::quat local = glm::normalize(glm::inverse(parentWorld) * targetWorld[ti]);
            Channel& channel = animation.channels[static_cast<size_t>(channelOf[ti])];
            if (!channel.keys->values.empty()) {  // même hémisphère que la clé précédente : interpolation sans saut
                const glm::vec4& prev = channel.keys->values.back();
                if (glm::dot(glm::quat(prev.w, prev.x, prev.y, prev.z), local) < 0.0f) local = -local;
            }
            channel.keys->times.push_back(time);
            channel.keys->values.emplace_back(local.x, local.y, local.z, local.w);
        }
        animation.duration = std::max(animation.duration, time);
    }
    (void)first;
}

// Les animations transposées ne dépendent que du squelette (noms, hiérarchie, pose de référence) : toutes les
// pièces d'un personnage (corps, vêtements, cheveux...) et tous les personnages au même squelette partagent le
// même résultat. Il est calculé une fois, gardé en cache, puis recopié (les nœuds retrouvés par leur nom).
struct SkinnedModel::Clips {
    std::vector<std::string> nodeNames;  // channel.node : index dans cette liste
    std::vector<Animation> animations;
};

namespace {
std::mutex gClipsMutex;
std::map<std::string, std::shared_ptr<const void>> gClips;   // clé du squelette + bibliothèque -> Clips
std::mutex gWarmMutex;
std::vector<std::future<void>> gWarm;   // transpositions d'avance en cours (attendues à la fin du programme)
} // namespace

std::string SkinnedModel::animationKey(const std::vector<Node>& nodes, const std::vector<int>& joints, const std::filesystem::path& file) {
    std::set<int> bones;  // os et leurs parents (racine de l'armature comprise)
    for (int j : joints) {
        for (int n = j; n >= 0 && bones.insert(n).second; n = nodes[static_cast<size_t>(n)].parent) {}
    }
    std::ostringstream sig;
    sig.precision(4);
    std::error_code ec;
    sig << file.string() << '|' << static_cast<long long>(std::filesystem::last_write_time(file, ec).time_since_epoch().count());
    for (int n : bones) {
        const Node& node = nodes[static_cast<size_t>(n)];
        const auto& r = node.restRotation;
        const auto& t = node.restTranslation;
        const auto& sc = node.restScale;
        sig << '|' << node.name << '<' << (node.parent >= 0 ? nodes[static_cast<size_t>(node.parent)].name : "") << ' '
            << std::fixed << t.x << ',' << t.y << ',' << t.z << ' ' << r.w << ',' << r.x << ',' << r.y << ',' << r.z << ' '
            << sc.x << ',' << sc.y << ',' << sc.z;
    }
    return sig.str();
}

std::shared_ptr<const SkinnedModel::Clips> SkinnedModel::clipsFor(const std::vector<Node>& nodes, const std::vector<int>& joints,
                                                                  const std::filesystem::path& file) {
    const std::string key = animationKey(nodes, joints, file);
    {
        std::lock_guard lock(gClipsMutex);
        if (const auto it = gClips.find(key); it != gClips.end()) return std::static_pointer_cast<const Clips>(it->second);
    }
    const auto started = std::chrono::steady_clock::now();
    auto made = std::make_shared<Clips>();
    made->animations = transposeLibrary(nodes, file);
    AFL_INFO("Animations {} transposées sur un nouveau squelette en {:.0f} ms ({} os)", file.filename().string(),
             std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count(), joints.size());
    for (const Node& node : nodes) made->nodeNames.push_back(node.name);
    std::lock_guard lock(gClipsMutex);
    return std::static_pointer_cast<const Clips>(gClips.emplace(key, std::move(made)).first->second);
}

void SkinnedModel::warmAnimationLibrary(const std::filesystem::path& model, const std::filesystem::path& library) {
    std::lock_guard lock(gWarmMutex);
    std::erase_if(gWarm, [](std::future<void>& f) { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
    gWarm.push_back(std::async(std::launch::async, [model, library] {
        // Squelette du modèle lu comme au chargement (nœuds au repos, os de la peau), sans rien envoyer au GPU.
        cgltf_options options{};
        cgltf_data* raw = nullptr;
        if (cgltf_parse_file(&options, model.string().c_str(), &raw) != cgltf_result_success) return;
        std::unique_ptr<cgltf_data, CgltfDeleter> data(raw);
        std::vector<Node> nodes(raw->nodes_count);
        for (cgltf_size i = 0; i < raw->nodes_count; ++i) {
            const cgltf_node& src = raw->nodes[i];
            Node& node = nodes[i];
            node.parent = src.parent ? static_cast<int>(src.parent - raw->nodes) : -1;
            if (src.has_translation) node.translation = glm::make_vec3(src.translation);
            if (src.has_rotation) node.rotation = glm::quat(src.rotation[3], src.rotation[0], src.rotation[1], src.rotation[2]);
            if (src.has_scale) node.scale = glm::make_vec3(src.scale);
            node.name = src.name ? src.name : "";
            node.restRotation = node.rotation;
            node.restTranslation = node.translation;
            node.restScale = node.scale;
        }
        std::vector<int> joints;
        if (raw->skins_count > 0) {
            for (cgltf_size j = 0; j < raw->skins[0].joints_count; ++j) joints.push_back(static_cast<int>(raw->skins[0].joints[j] - raw->nodes));
        }
        try {
            clipsFor(nodes, joints, library);
        } catch (const std::exception& e) {
            AFL_WARN("Animations {} non préparées pour {} : {}", library.filename().string(), model.filename().string(), e.what());
        }
    }));
}

void SkinnedModel::addAnimationLibrary(const std::filesystem::path& file) {
    const std::shared_ptr<const Clips> clips = clipsFor(nodes_, joints_, file);
    // Copie pour ce modèle : nœuds retrouvés par leur nom ; une animation du même nom remplace la précédente.
    std::unordered_map<std::string, int> index;
    for (size_t i = 0; i < nodes_.size(); ++i) index.emplace(nodes_[i].name, static_cast<int>(i));
    int added = 0;
    for (const Animation& source : clips->animations) {
        Animation animation{source.name, source.duration, {}};
        for (const Channel& ch : source.channels) {
            const auto it = index.find(clips->nodeNames[static_cast<size_t>(ch.node)]);
            if (it == index.end()) continue;
            animation.channels.push_back(ch);
            animation.channels.back().node = it->second;
        }
        if (animation.channels.empty()) continue;
        const auto existing = std::ranges::find(animations_, animation.name, &Animation::name);
        if (existing != animations_.end()) *existing = std::move(animation);
        else animations_.push_back(std::move(animation));
        ++added;
    }
    AFL_INFO("Animations {} : {} ajoutée(s) à {}", file.filename().string(), added, file_.filename().string());
}

std::vector<SkinnedModel::Animation> SkinnedModel::transposeLibrary(const std::vector<Node>& nodes_, const std::filesystem::path& file) {
    std::vector<Animation> out;
    // Nœuds du squelette cible, parents avant enfants (rotations du monde calculées dans cet ordre).
    std::vector<int> order;
    {
        std::vector<bool> placed(nodes_.size(), false);
        for (bool progress = true; progress && order.size() < nodes_.size();) {
            progress = false;
            for (size_t i = 0; i < nodes_.size(); ++i) {
                const int parent = nodes_[i].parent;
                if (placed[i] || (parent >= 0 && !placed[static_cast<size_t>(parent)])) continue;
                placed[i] = true;
                order.push_back(static_cast<int>(i));
                progress = true;
            }
        }
    }
    cgltf_options options{};
    cgltf_data* raw = nullptr;
    const std::string path = file.string();
    if (cgltf_parse_file(&options, path.c_str(), &raw) != cgltf_result_success) {
        fail("Bibliothèque d'animations illisible : " + path);
    }
    std::unique_ptr<cgltf_data, CgltfDeleter> data(raw);
    if (cgltf_load_buffers(&options, raw, path.c_str()) != cgltf_result_success) {
        fail("Données de la bibliothèque d'animations introuvables : " + path);
    }
    auto findNode = [&](const char* name) -> int {
        if (!name) return -1;
        for (size_t i = 0; i < nodes_.size(); ++i) {
            if (nodes_[i].name == name) return static_cast<int>(i);
        }
        return -1;
    };
    std::unordered_map<const cgltf_node*, const cgltf_animation_sampler*> rotations;
    for (cgltf_size a = 0; a < raw->animations_count; ++a) {
        const cgltf_animation& src = raw->animations[a];
        Animation animation;
        animation.name = src.name ? src.name : "";
        for (cgltf_size c = 0; c < src.channels_count; ++c) {
            const cgltf_animation_channel& ch = src.channels[c];
            // Les rotations sont transposées os par os (les longueurs d'os restent celles de ce personnage) ; le
            // déplacement du bassin aussi (s'asseoir, se coucher), mis à l'échelle de ce personnage.
            if (!ch.target_node || !ch.sampler) continue;
            const int target = findNode(ch.target_node->name);
            if (target < 0) continue;
            if (ch.target_path == cgltf_animation_path_type_translation && nodes_[static_cast<size_t>(target)].name == "pelvis") {
                const cgltf_node& srcNode = *ch.target_node;
                const glm::vec3 srcRest = srcNode.has_translation ? glm::make_vec3(srcNode.translation) : glm::vec3(0.0f);
                const glm::vec3 targetRest = nodes_[static_cast<size_t>(target)].restTranslation;
                const float ratio = glm::length(srcRest) > 1e-4f ? glm::length(targetRest) / glm::length(srcRest) : 1.0f;
                Channel channel;
                channel.node = target;
                channel.path = Path::Translation;
                channel.step = ch.sampler->interpolation == cgltf_interpolation_type_step;
                const bool cubic = ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline;
                for (cgltf_size k = 0; k < ch.sampler->input->count; ++k) {
                    float t = 0.0f;
                    cgltf_accessor_read_float(ch.sampler->input, k, &t, 1);
                    float v[3] = {0, 0, 0};
                    cgltf_accessor_read_float(ch.sampler->output, cubic ? k * 3 + 1 : k, v, 3);
                    const glm::vec3 offset = (glm::make_vec3(v) - srcRest) * ratio;
                    channel.keys->times.push_back(t);
                    channel.keys->values.emplace_back(targetRest + offset, 0.0f);
                    animation.duration = std::max(animation.duration, t);
                }
                animation.channels.push_back(std::move(channel));
                continue;
            }
            if (ch.target_path == cgltf_animation_path_type_rotation) rotations[ch.target_node] = ch.sampler;
        }
        retargetRotations(nodes_, order, *raw, rotations, animation);
        rotations.clear();
        if (animation.channels.empty()) continue;
        out.push_back(std::move(animation));
    }
    return out;
}

float SkinnedModel::animationDuration(const std::string& name) const {
    const auto it = std::ranges::find(animations_, name, &Animation::name);
    return it != animations_.end() ? it->duration : 0.0f;
}

bool SkinnedModel::playAnimation(const std::string& name, float fadeSeconds, bool loop) {
    for (size_t i = 0; i < animations_.size(); ++i) {
        if (animations_[i].name == name) {
            if (animation_ != static_cast<int>(i)) {
                previous_ = fadeSeconds > 0.0f ? animation_ : -1;
                previousLoop_ = loop_;
                previousStart_ = start_;
                fade_ = fadeSeconds;
                faded_ = 0.0f;
                loop_ = loop;
                start_ = -1.0f;  // le geste commence à la prochaine mise à jour
            }
            animation_ = static_cast<int>(i);
            return true;
        }
    }
    if (animation_ < 0 && !animations_.empty()) {
        animation_ = 0;
    }
    return false;
}

void SkinnedModel::resetPose() {
    // Les os qu'une animation ne pilote pas gardent la pose de référence.
    for (Node& node : nodes_) {
        node.rotation = node.restRotation;
        node.translation = node.restTranslation;
        node.scale = node.restScale;
    }
}

void SkinnedModel::sample(int animation, float timeSeconds, bool loop) {
    sampleInto(nodes_, animation, timeSeconds, loop);
}

std::optional<glm::vec3> SkinnedModel::nodePositionAt(const std::string& animationName, float timeSeconds,
                                                      const std::string& nodeName) const {
    const auto anim = std::ranges::find(animations_, animationName, &Animation::name);
    const auto node = std::ranges::find(nodes_, nodeName, &Node::name);
    if (anim == animations_.end() || node == nodes_.end()) return std::nullopt;
    // Pose calculée à part : la pose affichée n'est pas touchée.
    std::vector<Node> pose = nodes_;
    for (Node& n : pose) {
        n.rotation = n.restRotation;
        n.translation = n.restTranslation;
        n.scale = n.restScale;
    }
    sampleInto(pose, static_cast<int>(anim - animations_.begin()), timeSeconds, false);
    std::vector<glm::mat4> global(pose.size(), glm::mat4(1.0f));
    for (int i : nodeOrder_) {
        const Node& n = pose[static_cast<size_t>(i)];
        const glm::mat4 local = glm::translate(glm::mat4(1.0f), n.translation) * glm::mat4_cast(n.rotation) *
                                glm::scale(glm::mat4(1.0f), n.scale);
        global[static_cast<size_t>(i)] = n.parent >= 0 ? global[static_cast<size_t>(n.parent)] * local : local;
    }
    return glm::vec3(global[static_cast<size_t>(node - nodes_.begin())][3]);
}

std::optional<glm::vec3> SkinnedModel::nodePosition(const std::string& nodeName) const {
    const auto node = std::ranges::find(nodes_, nodeName, &Node::name);
    if (node == nodes_.end()) return std::nullopt;
    return glm::vec3(node->global[3]);
}

void SkinnedModel::sampleInto(std::vector<Node>& nodes, int animation, float timeSeconds, bool loop) const {
    const Animation& anim = animations_[static_cast<size_t>(animation)];
    const float t = anim.duration <= 0.0f ? 0.0f : loop ? std::fmod(timeSeconds, anim.duration) : std::clamp(timeSeconds, 0.0f, anim.duration);
    for (const Channel& ch : anim.channels) {
        const auto next = std::ranges::upper_bound(ch.keys->times, t);
        const size_t k1 = std::min(static_cast<size_t>(next - ch.keys->times.begin()), ch.keys->times.size() - 1);
        const size_t k0 = k1 > 0 ? k1 - 1 : 0;
        const float span = ch.keys->times[k1] - ch.keys->times[k0];
        const float u = (ch.step || span <= 0.0f) ? 0.0f : std::clamp((t - ch.keys->times[k0]) / span, 0.0f, 1.0f);
        const glm::vec4& a = ch.keys->values[k0];
        const glm::vec4& b = ch.keys->values[k1];
        Node& node = nodes[static_cast<size_t>(ch.node)];
        if (ch.path == Path::Rotation) {
            node.rotation = glm::slerp(glm::quat(a.w, a.x, a.y, a.z), glm::quat(b.w, b.x, b.y, b.z), u);
        } else if (ch.path == Path::Translation) {
            node.translation = glm::mix(glm::vec3(a), glm::vec3(b), u);
        } else {
            node.scale = glm::mix(glm::vec3(a), glm::vec3(b), u);
        }
    }
}

void SkinnedModel::update(float timeSeconds) {
    const float dt = lastTime_ < 0.0f ? 0.0f : std::clamp(timeSeconds - lastTime_, 0.0f, 0.25f);
    lastTime_ = timeSeconds;
    if (animation_ >= 0) {
        if (start_ < 0.0f) start_ = timeSeconds;
        // Animation en boucle : temps global (toutes les pièces d'un personnage synchronisées) ; geste : depuis son début.
        const float now = loop_ ? timeSeconds : timeSeconds - start_;
        const float before = previousLoop_ ? timeSeconds : timeSeconds - previousStart_;
        if (previous_ >= 0 && faded_ < fade_) {
            // Fondu : pose de l'animation quittée, puis de la nouvelle, mélangées os par os.
            faded_ += dt;
            resetPose();
            sample(previous_, before, previousLoop_);
            std::vector<Node> from = nodes_;
            resetPose();
            sample(animation_, now, loop_);
            const float w = std::clamp(faded_ / fade_, 0.0f, 1.0f);
            const float k = w * w * (3.0f - 2.0f * w);
            for (size_t i = 0; i < nodes_.size(); ++i) {
                nodes_[i].rotation = glm::slerp(from[i].rotation, nodes_[i].rotation, k);
                nodes_[i].translation = glm::mix(from[i].translation, nodes_[i].translation, k);
                nodes_[i].scale = glm::mix(from[i].scale, nodes_[i].scale, k);
            }
        } else {
            previous_ = -1;
            resetPose();
            sample(animation_, now, loop_);
        }
    }
    computeGlobals();
    applyLife(dt);
    applyFeet(dt);
    // Objet tenu à deux mains (manette, assiette) : les bras amènent les mains dessus.
    if (reaches_[0].weight > 0.0f || reaches_[1].weight > 0.0f) {
        for (int side = 0; side < 2; ++side) {
            if (reaches_[static_cast<size_t>(side)].weight > 0.0f) {
                applyReach(reaches_[static_cast<size_t>(side)], side == 0);
                computeGlobals();
                if (reaches_[static_cast<size_t>(side)].palm) {
                    applyPalm(reaches_[static_cast<size_t>(side)], side == 0);
                    computeGlobals();
                }
            }
        }
    }
    // Objet tenu : les doigts se referment dessus (après l'animation, d'après la pose de la main à cet instant).
    if (grips_[0].fingers > 0.0f || grips_[0].thumb > 0.0f || grips_[1].fingers > 0.0f || grips_[1].thumb > 0.0f) {
        for (int side = 0; side < 2; ++side) {
            if (grips_[static_cast<size_t>(side)].fingers > 0.0f || grips_[static_cast<size_t>(side)].thumb > 0.0f) {
                applyGrip(grips_[static_cast<size_t>(side)], side == 0);
            }
        }
        computeGlobals();
    }
    for (size_t j = 0; j < joints_.size(); ++j) {
        jointMatrices_[j] = nodes_[static_cast<size_t>(joints_[j])].global * inverseBind_[j];
    }
    writeCapsules();
    const uint32_t frame = scene_.renderer().frameIndex();
    gpu_->joints[frame].write(jointMatrices_.data(), jointMatrices_.size() * sizeof(glm::mat4));
    if (!morphWeights_.empty()) {
        gpu_->morphWeights[frame].write(morphWeights_.data(), morphWeights_.size() * sizeof(float));
    }
}

void SkinnedModel::setBodyCapsules(std::vector<BodyCapsule> capsules) {
    capsules_.clear();
    const auto node = [&](const std::string& name) {
        for (size_t i = 0; i < nodes_.size(); ++i) {
            if (nodes_[i].name == name) return static_cast<int>(i);
        }
        return -1;
    };
    for (BodyCapsule& c : capsules) {
        if (capsules_.size() >= kCapsuleSlots) break;
        ResolvedCapsule r;
        r.from = node(c.from);
        r.to = node(c.to);
        if (r.from < 0 || r.to < 0 || c.radius <= 0.0f) continue;
        size_t k = 0;
        for (const std::string& bone : c.spare) {
            for (size_t j = 0; j < joints_.size() && k < r.spared.size(); ++j) {
                if (nodes_[static_cast<size_t>(joints_[j])].name == bone) r.spared[k++] = static_cast<int>(j);
            }
        }
        r.capsule = std::move(c);
        capsules_.push_back(std::move(r));
    }
}

void SkinnedModel::writeCapsules() {
    const size_t header = jointMatrices_.size() - 1;
    const size_t first = header - kCapsuleSlots;
    // Corpulence du modèle (mêmes formes que le corps) : la cuisse grossit avec le curseur.
    const auto weightOf = [&](const char* name) {
        const auto it = std::ranges::find(morphNames_, name);
        return it != morphNames_.end() ? morphWeights_[static_cast<size_t>(it - morphNames_.begin())] : 0.0f;
    };
    const float bulk = std::max(0.6f, 1.0f + 0.3f * weightOf("weight_up") - 0.15f * weightOf("weight_down") +
                                          0.12f * weightOf("muscle_up"));
    jointMatrices_[header] = glm::mat4(0.0f);
    jointMatrices_[header][0][0] = static_cast<float>(capsules_.size());
    for (size_t k = 0; k < capsules_.size(); ++k) {
        const ResolvedCapsule& r = capsules_[k];
        glm::mat4 c(0.0f);
        c[0] = glm::vec4(glm::vec3(nodes_[static_cast<size_t>(r.from)].global[3]), r.capsule.radius * bulk + r.capsule.margin);
        c[1] = glm::vec4(glm::vec3(nodes_[static_cast<size_t>(r.to)].global[3]), 0.0f);
        c[2] = glm::vec4(r.spared[0], r.spared[1], r.spared[2], r.spared[3]);
        c[3] = glm::vec4(r.spared[4], r.spared[5], r.spared[6], r.spared[7]);
        jointMatrices_[first + k] = c;
    }
}

std::optional<float> SkinnedModel::boneRadius(const std::string& from, const std::string& to) const {
    const auto restOf = [&](const std::string& name) -> std::optional<glm::vec3> {
        for (size_t j = 0; j < joints_.size(); ++j) {
            if (nodes_[static_cast<size_t>(joints_[j])].name == name) return glm::vec3(glm::inverse(inverseBind_[j])[3]);
        }
        return std::nullopt;
    };
    const auto a = restOf(from), b = restOf(to);
    if (!a || !b || !gpu_ || !gpu_->shared) return std::nullopt;
    const glm::vec3 ab = *b - *a;
    const float len2 = glm::dot(ab, ab);
    if (len2 < 1e-6f) return std::nullopt;
    const float side = ((*a + *b) * 0.5f).x;
    std::vector<float> distances;
    for (const glm::vec3& p : gpu_->shared->positions) {
        const float t = glm::dot(p - *a, ab) / len2;
        if (t < 0.2f || t > 0.8f || p.x * side < 0.0f) continue;
        const float d = glm::length(p - (*a + ab * t));
        if (d < 0.25f) distances.push_back(d);
    }
    if (distances.size() < 8) return std::nullopt;
    std::ranges::nth_element(distances, distances.begin() + static_cast<long>(distances.size() / 2));
    return distances[distances.size() / 2];
}

void SkinnedModel::followPose(const SkinnedModel& lead) {
    if (poseLead_ != &lead) {  // association des os par leur nom, une fois par modèle de tête
        poseLead_ = &lead;
        leadNode_.assign(nodes_.size(), -1);
        for (size_t i = 0; i < nodes_.size(); ++i) {
            for (size_t k = 0; k < lead.nodes_.size(); ++k) {
                if (lead.nodes_[k].name == nodes_[i].name) {
                    leadNode_[i] = static_cast<int>(k);
                    break;
                }
            }
        }
    }
    for (size_t i = 0; i < nodes_.size(); ++i) {
        if (leadNode_[i] >= 0) nodes_[i].global = lead.nodes_[static_cast<size_t>(leadNode_[i])].global;
    }
    for (size_t j = 0; j < joints_.size(); ++j) {
        jointMatrices_[j] = nodes_[static_cast<size_t>(joints_[j])].global * inverseBind_[j];
    }
    writeCapsules();
    const uint32_t frame = scene_.renderer().frameIndex();
    gpu_->joints[frame].write(jointMatrices_.data(), jointMatrices_.size() * sizeof(glm::mat4));
    if (!morphWeights_.empty()) {
        gpu_->morphWeights[frame].write(morphWeights_.data(), morphWeights_.size() * sizeof(float));
    }
}

void SkinnedModel::setLife(bool breathing, bool idleStanding, const glm::vec3& lookTarget, float lookWeight) {
    life_.breathing = breathing;
    life_.idleStanding = idleStanding;
    life_.lookTarget = lookTarget;
    life_.lookWanted = std::clamp(lookWeight, 0.0f, 1.0f);
}

void SkinnedModel::applyLife(float dt) {
    if (!life_.resolved) {  // os du squelette commun des personnages (absents : modèle sans squelette humain)
        life_.resolved = true;
        auto find = [&](const char* name) {
            for (size_t i = 0; i < nodes_.size(); ++i) {
                if (nodes_[i].name == name) return static_cast<int>(i);
            }
            return -1;
        };
        life_.pelvis = find("pelvis");
        life_.spine1 = find("spine_01");
        life_.spine3 = find("spine_03");
        life_.neck = find("neck_01");
        life_.head = find("head");
        life_.clavicleL = find("clavicle_l");
        life_.clavicleR = find("clavicle_r");
        life_.foot = find("foot_l");
        life_.ball = find("ball_l");
    }
    if (life_.head < 0 || life_.neck < 0 || life_.spine3 < 0 || life_.pelvis < 0 || life_.foot < 0 || life_.ball < 0) return;
    life_.clock += dt;
    const float ease = 1.0f - std::exp(-dt * 2.5f);
    life_.breath += ((life_.breathing ? 1.0f : 0.0f) - life_.breath) * ease;
    life_.sway += ((life_.idleStanding ? 1.0f : 0.0f) - life_.sway) * ease;
    life_.lookWeight += (life_.lookWanted - life_.lookWeight) * (1.0f - std::exp(-dt * 3.0f));

    // Repère du corps (repère du modèle) : devant = de la cheville vers les orteils, à plat ; haut = +Y.
    auto position = [&](int n) { return glm::vec3(nodes_[static_cast<size_t>(n)].global[3]); };
    glm::vec3 forward = position(life_.ball) - position(life_.foot);
    forward.y = 0.0f;
    if (glm::length(forward) < 1e-5f) return;
    forward = glm::normalize(forward);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 side = glm::normalize(glm::cross(forward, up));  // axe de flexion (avant / arrière)

    // Rotation d'un os exprimée dans le repère du modèle (indépendante des axes propres de l'os).
    auto rotateGlobal = [&](int n, const glm::quat& delta) {
        Node& node = nodes_[static_cast<size_t>(n)];
        const glm::mat3 globalBasis = glm::mat3(node.global);
        const glm::quat globalRot = glm::quat_cast(glm::mat3(glm::normalize(globalBasis[0]), glm::normalize(globalBasis[1]),
                                                             glm::normalize(globalBasis[2])));
        glm::quat parentRot(1.0f, 0.0f, 0.0f, 0.0f);
        if (node.parent >= 0) {
            const glm::mat3 p = glm::mat3(nodes_[static_cast<size_t>(node.parent)].global);
            parentRot = glm::quat_cast(glm::mat3(glm::normalize(p[0]), glm::normalize(p[1]), glm::normalize(p[2])));
        }
        node.rotation = glm::normalize(glm::inverse(parentRot) * delta * globalRot);
    };
    bool changed = false;
    // Respiration : le haut du torse se soulève à peine (un cycle toutes les 4 s environ), les épaules suivent.
    if (life_.breath > 0.01f) {
        const float b = std::sin(life_.clock * 1.55f) * life_.breath;
        rotateGlobal(life_.spine3, glm::angleAxis(glm::radians(-1.1f) * b, side));
        if (life_.clavicleL >= 0) rotateGlobal(life_.clavicleL, glm::angleAxis(glm::radians(0.9f) * b, forward));
        if (life_.clavicleR >= 0) rotateGlobal(life_.clavicleR, glm::angleAxis(glm::radians(-0.9f) * b, forward));
        changed = true;
    }
    // Appui : debout au repos, le poids passe lentement d'une jambe à l'autre ; le haut du corps compense.
    if (life_.sway > 0.01f) {
        const float w = std::sin(life_.clock * 0.42f) * life_.sway;
        rotateGlobal(life_.pelvis, glm::angleAxis(glm::radians(1.6f) * w, forward));
        if (life_.spine1 >= 0) rotateGlobal(life_.spine1, glm::angleAxis(glm::radians(-1.3f) * w, forward));
        changed = true;
    }
    if (changed) computeGlobals();
    // Regard : cou (40 %) et tête (60 %) se tournent vers la cible, dans des limites naturelles.
    if (life_.lookWeight > 0.01f) {
        const glm::vec3 dir = life_.lookTarget - position(life_.head);
        const glm::vec2 flat(glm::dot(dir, forward), glm::dot(dir, -side));
        float yawWanted = std::atan2(flat.y, flat.x);
        float pitchWanted = std::atan2(dir.y, glm::length(flat));
        // Cible derrière le personnage : il ne se dévisse pas la tête, il regarde de côté au plus.
        yawWanted = std::clamp(yawWanted, glm::radians(-70.0f), glm::radians(70.0f));
        pitchWanted = std::clamp(pitchWanted, glm::radians(-30.0f), glm::radians(25.0f));
        const float k = 1.0f - std::exp(-dt * 6.0f);
        life_.yaw += (yawWanted - life_.yaw) * k;
        life_.pitch += (pitchWanted - life_.pitch) * k;
    } else {
        const float k = 1.0f - std::exp(-dt * 4.0f);
        life_.yaw -= life_.yaw * k;
        life_.pitch -= life_.pitch * k;
    }
    if (std::abs(life_.yaw) > 1e-3f || std::abs(life_.pitch) > 1e-3f) {
        const float w = std::min(life_.lookWeight, 1.0f);
        const glm::vec3 aim = glm::angleAxis(life_.yaw, up) * forward;
        const glm::vec3 tilt = glm::normalize(glm::cross(aim, up));  // élever le regard : rotation autour de aim × haut
        for (const auto& [bone, part] : {std::pair{life_.neck, 0.4f}, std::pair{life_.head, 0.6f}}) {
            const glm::quat delta = glm::angleAxis(life_.pitch * part * w, tilt) * glm::angleAxis(life_.yaw * part * w, up);
            rotateGlobal(bone, delta);
            computeGlobals();
        }
    }
}

void SkinnedModel::setGrip(char side, float fingers, float thumb) {
    Grip& grip = grips_[side == 'l' ? 0 : 1];
    grip.fingers = std::clamp(fingers, 0.0f, 1.0f);
    grip.thumb = std::clamp(thumb, 0.0f, 1.0f);
}

void SkinnedModel::setReach(char side, const glm::vec3& target, float weight, const glm::vec3& pole,
                            const std::optional<glm::mat3>& palm) {
    Reach& reach = reaches_[side == 'l' ? 0 : 1];
    reach.target = target;
    reach.pole = pole;
    reach.weight = std::clamp(weight, 0.0f, 1.0f);
    reach.palm = palm;
}

void SkinnedModel::applyPalm(const Reach& reach, bool left) {
    if (!reach.palm || reach.hand < 0) return;
    Grip& grip = grips_[left ? 0 : 1];
    resolveGrip(grip, left);
    const auto current = palmOf(grip.hand, grip.middle1, grip.index1, grip.pinky1, left);
    if (!current) return;
    // Repères orthonormés de même sens (X = Y × Z) : paume actuelle et paume voulue (doigts, normale de la paume).
    const auto frame = [](glm::vec3 y, glm::vec3 z) -> std::optional<glm::mat3> {
        if (glm::length(y) < 1e-6f) return std::nullopt;
        y = glm::normalize(y);
        z -= y * glm::dot(z, y);
        if (glm::length(z) < 1e-6f) return std::nullopt;
        z = glm::normalize(z);
        return glm::mat3(glm::cross(y, z), y, z);
    };
    const auto from = frame(glm::vec3((*current)[1]), glm::vec3((*current)[2]));
    const auto to = frame((*reach.palm)[1], (*reach.palm)[2]);
    if (!from || !to) return;
    const glm::quat delta = glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                                       glm::normalize(glm::quat_cast(*to * glm::transpose(*from))), reach.weight);
    Node& hand = nodes_[static_cast<size_t>(reach.hand)];
    glm::quat parent(1.0f, 0.0f, 0.0f, 0.0f);
    if (hand.parent >= 0) {
        glm::mat3 m(nodes_[static_cast<size_t>(hand.parent)].global);
        for (int c = 0; c < 3; ++c) m[c] = glm::normalize(m[c]);
        parent = glm::normalize(glm::quat_cast(m));
    }
    // Rotation du monde (repère du modèle) appliquée à la main, exprimée dans le repère de son parent.
    hand.rotation = glm::normalize(glm::inverse(parent) * delta * parent * hand.rotation);
}

void SkinnedModel::setFootGround(std::function<float(const glm::vec3&)> groundY, const glm::mat4& toWorld) {
    feet_.ground = std::move(groundY);
    feet_.toWorld = toWorld;
}

void SkinnedModel::applyFeet(float dt) {
    if (!feet_.resolved) {
        feet_.resolved = true;
        const auto find = [&](const std::string& name) {
            for (size_t i = 0; i < nodes_.size(); ++i) {
                if (nodes_[i].name == name) return static_cast<int>(i);
            }
            return -1;
        };
        feet_.pelvis = find("pelvis");
        for (int s = 0; s < 2; ++s) {
            const std::string side = s == 0 ? "_l" : "_r";
            feet_.thigh[static_cast<size_t>(s)] = find("thigh" + side);
            feet_.calf[static_cast<size_t>(s)] = find("calf" + side);
            feet_.foot[static_cast<size_t>(s)] = find("foot" + side);
        }
    }
    if (feet_.pelvis < 0) return;
    for (int s = 0; s < 2; ++s) {
        if (feet_.thigh[static_cast<size_t>(s)] < 0 || feet_.calf[static_cast<size_t>(s)] < 0 || feet_.foot[static_cast<size_t>(s)] < 0) return;
    }
    // Hauteur voulue de chaque pied : sol réel sous la cheville moins le sol supposé par l'animation (origine du modèle).
    const float scale = std::max(1e-4f, glm::length(glm::vec3(feet_.toWorld[1])));
    const float originY = feet_.toWorld[3].y;
    const float ease = 1.0f - std::exp(-dt * 16.0f);
    std::array<glm::vec3, 2> ankle{};
    for (size_t s = 0; s < 2; ++s) {
        ankle[s] = glm::vec3(nodes_[static_cast<size_t>(feet_.foot[s])].global[3]);
        float wanted = 0.0f;
        if (feet_.ground) {
            const glm::vec3 world(feet_.toWorld * glm::vec4(ankle[s], 1.0f));
            wanted = std::clamp((feet_.ground(world) - originY) / scale, -0.4f, 0.4f);
        }
        feet_.offset[s] += (wanted - feet_.offset[s]) * (dt > 0.0f ? ease : 1.0f);
    }
    if (std::abs(feet_.offset[0]) < 1e-3f && std::abs(feet_.offset[1]) < 1e-3f) return;
    // Le bassin suit le pied le plus bas (l'autre jambe plie pour monter sur sa marche).
    const float shift = std::min(feet_.offset[0], feet_.offset[1]);
    Node& pelvis = nodes_[static_cast<size_t>(feet_.pelvis)];
    const glm::mat3 parent = pelvis.parent >= 0 ? glm::mat3(nodes_[static_cast<size_t>(pelvis.parent)].global) : glm::mat3(1.0f);
    pelvis.translation += glm::inverse(parent) * glm::vec3(0.0f, shift, 0.0f);
    computeGlobals();
    for (size_t s = 0; s < 2; ++s) {
        const int foot = feet_.foot[s], calf = feet_.calf[s], thigh = feet_.thigh[s];
        // Orientation de la cheville dans l'animation : gardée (semelle à plat sur la marche).
        glm::mat3 footFrame(nodes_[static_cast<size_t>(foot)].global);
        for (int c = 0; c < 3; ++c) footFrame[c] = glm::normalize(footFrame[c]);
        const glm::quat footGlobal = glm::normalize(glm::quat_cast(footFrame));
        Reach leg;
        leg.resolved = true;
        leg.upper = thigh;
        leg.lower = calf;
        leg.hand = foot;
        leg.weight = 1.0f;
        leg.target = ankle[s] + glm::vec3(0.0f, feet_.offset[s], 0.0f);
        const glm::vec3 hip(nodes_[static_cast<size_t>(thigh)].global[3]);
        const glm::vec3 knee(nodes_[static_cast<size_t>(calf)].global[3]);
        leg.pole = (knee - hip) + glm::vec3(0.0f, 0.0f, 0.15f);   // genou vers l'avant (le personnage regarde +Z)
        applyReach(leg, s == 0);
        computeGlobals();
        glm::mat3 calfFrame(nodes_[static_cast<size_t>(calf)].global);
        for (int c = 0; c < 3; ++c) calfFrame[c] = glm::normalize(calfFrame[c]);
        nodes_[static_cast<size_t>(foot)].rotation = glm::normalize(glm::inverse(glm::normalize(glm::quat_cast(calfFrame))) * footGlobal);
        computeGlobals();
    }
}

void SkinnedModel::applyReach(Reach& reach, bool left) {
    if (!reach.resolved) {
        reach.resolved = true;
        const std::string s = left ? "_l" : "_r";
        for (size_t i = 0; i < nodes_.size(); ++i) {
            if (nodes_[i].name == "upperarm" + s) reach.upper = static_cast<int>(i);
            if (nodes_[i].name == "lowerarm" + s) reach.lower = static_cast<int>(i);
            if (nodes_[i].name == "hand" + s) reach.hand = static_cast<int>(i);
        }
    }
    if (reach.upper < 0 || reach.lower < 0 || reach.hand < 0) return;
    const auto position = [&](int i) { return glm::vec3(nodes_[static_cast<size_t>(i)].global[3]); };
    const auto rotation = [&](int i) {
        glm::mat3 m(nodes_[static_cast<size_t>(i)].global);
        for (int c = 0; c < 3; ++c) m[c] = glm::normalize(m[c]);
        return glm::normalize(glm::quat_cast(m));
    };
    const auto turn = [](const glm::vec3& from, const glm::vec3& to) {  // rotation la plus courte de from vers to
        const glm::vec3 a = glm::normalize(from);
        const glm::vec3 b = glm::normalize(to);
        const float d = glm::clamp(glm::dot(a, b), -1.0f, 1.0f);
        if (d > 0.99999f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        glm::vec3 axis = glm::cross(a, b);
        if (glm::length(axis) < 1e-6f) axis = glm::abs(a.x) < 0.9f ? glm::cross(a, glm::vec3(1, 0, 0)) : glm::cross(a, glm::vec3(0, 1, 0));
        return glm::angleAxis(std::acos(d), glm::normalize(axis));
    };
    const glm::vec3 a = position(reach.upper);
    const glm::vec3 b = position(reach.lower);
    const glm::vec3 c = position(reach.hand);
    const float upperLength = glm::length(b - a);
    const float lowerLength = glm::length(c - b);
    if (upperLength < 1e-5f || lowerLength < 1e-5f) return;
    // Cible ramenée à portée de bras ; le coude reste du côté où l'animation le mettait (plan épaule-cible-coude).
    glm::vec3 toTarget = reach.target - a;
    float distance = glm::length(toTarget);
    if (distance < 1e-5f) return;
    distance = glm::clamp(distance, std::abs(upperLength - lowerLength) + 1e-3f, (upperLength + lowerLength) * 0.999f);
    const glm::vec3 dir = toTarget / glm::length(toTarget);
    const glm::vec3 t = a + dir * distance;
    const glm::vec3 hint = glm::length(reach.pole) > 1e-5f ? reach.pole : b - a;
    glm::vec3 pole = hint - dir * glm::dot(hint, dir);
    if (glm::length(pole) < 1e-5f) pole = glm::vec3(0.0f, -1.0f, 0.0f) - dir * dir.y;
    pole = glm::normalize(pole);
    // Loi des cosinus : position du coude.
    const float along = (upperLength * upperLength - lowerLength * lowerLength + distance * distance) / (2.0f * distance);
    const float height = std::sqrt(std::max(0.0f, upperLength * upperLength - along * along));
    const glm::vec3 elbow = a + dir * along + pole * height;
    // Bras : de son orientation animée vers le coude voulu ; avant-bras : vers la cible. Mélangé selon le poids.
    const glm::quat r1 = glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), turn(b - a, elbow - a), reach.weight);
    const glm::vec3 movedElbow = a + r1 * (b - a);
    const glm::vec3 movedHand = movedElbow + r1 * (c - b);
    const glm::quat r2 = glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), turn(movedHand - movedElbow, t - movedElbow), reach.weight);
    Node& upper = nodes_[static_cast<size_t>(reach.upper)];
    Node& lower = nodes_[static_cast<size_t>(reach.lower)];
    const glm::quat parentUpper = upper.parent >= 0 ? rotation(upper.parent) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::quat globalUpper = rotation(reach.upper);
    upper.rotation = glm::normalize(glm::inverse(parentUpper) * r1 * parentUpper * upper.rotation);
    // Le parent de l'avant-bras (le bras) a tourné de r1 : r2 s'applique par-dessus, dans son nouveau repère.
    const glm::quat newUpper = r1 * globalUpper;
    lower.rotation = glm::normalize(glm::inverse(newUpper) * r2 * newUpper * lower.rotation);
}

void SkinnedModel::setGripContacts(char side, std::vector<HandContact> contacts) {
    grips_[side == 'l' ? 0 : 1].contacts = std::move(contacts);
}

void SkinnedModel::resolveGrip(Grip& grip, bool left) const {
    if (grip.resolved) return;
    grip.resolved = true;
    const std::string s = left ? "_l" : "_r";
    const auto find = [&](const std::string& name) {
        for (size_t i = 0; i < nodes_.size(); ++i) {
            if (nodes_[i].name == name) return static_cast<int>(i);
        }
        return -1;
    };
    grip.hand = find("hand" + s);
    static constexpr std::array<const char*, 4> kFingers{"index", "middle", "ring", "pinky"};
    for (size_t f = 0; f < kFingers.size(); ++f) {
        for (int k = 0; k < 3; ++k) grip.fingerBones[f][static_cast<size_t>(k)] = find(std::string(kFingers[f]) + "_0" + std::to_string(k + 1) + s);
    }
    for (int k = 0; k < 3; ++k) grip.thumbBones[static_cast<size_t>(k)] = find("thumb_0" + std::to_string(k + 1) + s);
    grip.index1 = grip.fingerBones[0][0];
    grip.middle1 = grip.fingerBones[1][0];
    grip.middle2 = grip.fingerBones[1][1];
    grip.pinky1 = grip.fingerBones[3][0];
}

std::optional<glm::mat4> SkinnedModel::palmOf(int hand, int middle1, int index1, int pinky1, bool left) const {
    if (hand < 0 || middle1 < 0 || index1 < 0 || pinky1 < 0) return std::nullopt;
    const auto position = [&](int i) { return glm::vec3(nodes_[static_cast<size_t>(i)].global[3]); };
    const glm::vec3 h = position(hand);
    const glm::vec3 m = position(middle1);
    if (glm::length(m - h) < 1e-6f) return std::nullopt;
    const glm::vec3 y = glm::normalize(m - h);
    glm::vec3 z = glm::cross(position(index1) - h, position(pinky1) - h) * (left ? -1.0f : 1.0f);  // côté intérieur
    z -= y * glm::dot(z, y);
    if (glm::length(z) < 1e-8f) return std::nullopt;
    z = glm::normalize(z);
    glm::mat4 frame(1.0f);
    frame[0] = glm::vec4(glm::cross(y, z), 0.0f);
    frame[1] = glm::vec4(y, 0.0f);
    frame[2] = glm::vec4(z, 0.0f);
    frame[3] = glm::vec4(m - y * 0.01f, 1.0f);
    return frame;
}

std::optional<glm::mat4> SkinnedModel::palmFrame(char side) const {
    const bool left = side == 'l';
    Grip& grip = grips_[left ? 0 : 1];
    resolveGrip(grip, left);
    return palmOf(grip.hand, grip.middle1, grip.index1, grip.pinky1, left);
}

std::optional<glm::mat4> SkinnedModel::nodeMatrix(const std::string& name) const {
    const auto it = std::ranges::find(nodes_, name, &Node::name);
    if (it == nodes_.end()) return std::nullopt;
    glm::mat4 m(1.0f);
    for (int i = static_cast<int>(it - nodes_.begin()); i >= 0; i = nodes_[static_cast<size_t>(i)].parent) {
        const Node& n = nodes_[static_cast<size_t>(i)];
        m = glm::translate(glm::mat4(1.0f), n.restTranslation) * glm::mat4_cast(n.restRotation) * glm::scale(glm::mat4(1.0f), n.restScale) * m;
    }
    return m;
}

std::vector<std::pair<std::string, glm::mat4>> SkinnedModel::nodeMatrices(const std::string& prefix) const {
    std::vector<std::pair<std::string, glm::mat4>> out;
    for (const Node& n : nodes_) {
        if (n.name.starts_with(prefix)) {
            if (auto m = nodeMatrix(n.name)) out.emplace_back(n.name, *m);
        }
    }
    return out;
}

void SkinnedModel::applyGrip(Grip& grip, bool left) {
    resolveGrip(grip, left);
    if (grip.hand < 0 || grip.index1 < 0 || grip.pinky1 < 0 || grip.middle1 < 0 || grip.middle2 < 0) return;
    const auto position = [&](int i) { return glm::vec3(nodes_[static_cast<size_t>(i)].global[3]); };
    const auto rotation = [&](int i) {
        glm::mat3 m(nodes_[static_cast<size_t>(i)].global);
        for (int c = 0; c < 3; ++c) m[c] = glm::normalize(m[c]);
        return glm::normalize(glm::quat_cast(m));
    };
    // Repère de la main dans la pose de cet instant : direction des doigts, normale de la paume (côté intérieur).
    const glm::vec3 h = position(grip.hand);
    const glm::vec3 m1 = position(grip.middle1);
    const glm::vec3 d = glm::normalize(position(grip.middle2) - m1);
    glm::vec3 palm = glm::cross(position(grip.index1) - h, position(grip.pinky1) - h);
    if (glm::length(palm) < 1e-6f) return;
    palm = glm::normalize(palm) * (left ? -1.0f : 1.0f);  // main gauche : en miroir
    // Rotation d'un os autour d'un axe du monde : l'axe ne change pas en tournant autour de lui-même, donc chaque
    // phalange peut être tournée d'après la pose d'origine de son parent (calcul en une passe).
    const auto bend = [&](int bone, const glm::vec3& axis, float degrees) {
        if (bone < 0 || degrees == 0.0f) return;
        Node& node = nodes_[static_cast<size_t>(bone)];
        const glm::quat parent = node.parent >= 0 ? rotation(node.parent) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        const glm::quat turn = glm::angleAxis(glm::radians(degrees), axis);
        node.rotation = glm::normalize(glm::inverse(parent) * turn * parent * node.rotation);
    };
    // Formes de l'objet tenu, ramenées dans le repère du modèle (celles qui suivent la paume : d'après sa pose actuelle).
    std::vector<HandContact> shapes;
    if (!grip.contacts.empty()) {
        const auto frame = palmOf(grip.hand, grip.middle1, grip.index1, grip.pinky1, left);
        shapes.reserve(grip.contacts.size());
        for (HandContact c : grip.contacts) {
            if (c.palmSpace) {
                if (!frame) continue;
                c.frame = *frame * c.frame;
                c.palmSpace = false;
            }
            shapes.push_back(c);
        }
    }
    // Chaîne d'un doigt : articulations _01 _02 _03 puis le bout (prolongé d'après la phalange du milieu), et le rayon
    // de chaque phalange (mesuré sur les corps du créateur, en proportion de la phalange du milieu : la main d'un enfant
    // a des doigts plus fins). Sans formes : fermeture fixe, comme sans objet.
    const auto chainOf = [&](const std::array<int, 3>& bones, float tipFactor, const std::array<float, 3>& radiusFactor,
                             std::array<glm::vec3, 4>& points, std::array<float, 3>& radii) {
        for (size_t k = 0; k < 3; ++k) points[k] = position(bones[k]);
        const glm::vec3 last = points[2] - points[1];
        const float length = glm::length(last);
        if (length < 1e-6f) return false;
        points[3] = points[2] + last * tipFactor;
        for (size_t k = 0; k < 3; ++k) radii[k] = radiusFactor[k] * length;
        return true;
    };
    // Doigts : flexion vers la paume, plus forte aux phalanges du milieu (prise d'un manche, d'une éponge). Avec un objet :
    // les phalanges se ferment ensemble jusqu'à toucher sa surface, puis s'enroulent autour (afl::grip::close).
    static constexpr std::array<float, 3> kFinger{55.0f, 70.0f, 45.0f};
    static constexpr std::array<float, 3> kFingerRadius{0.44f, 0.42f, 0.26f};
    const glm::vec3 flex = glm::normalize(glm::cross(d, palm));
    for (const auto& chain : grip.fingerBones) {
        std::array<glm::vec3, 4> points{};
        std::array<float, 3> radii{};
        const bool solid = !shapes.empty() && chain[0] >= 0 && chain[1] >= 0 && chain[2] >= 0 &&
                           chainOf(chain, 0.8f, kFingerRadius, points, radii);
        const std::array<float, 3> wanted{kFinger[0] * grip.fingers, kFinger[1] * grip.fingers, kFinger[2] * grip.fingers};
        const std::array<float, 3> angles = solid ? afl::grip::close(points, radii, flex, wanted, shapes) : wanted;
        for (size_t k = 0; k < 3; ++k) bend(chain[k], flex, angles[k]);
    }
    // Pouce : vers le creux de la main, juste devant la paume ; arrêté lui aussi par l'objet.
    if (grip.thumbBones[0] >= 0 && grip.thumbBones[1] >= 0) {
        static constexpr std::array<float, 3> kThumb{15.0f, 30.0f, 30.0f};
        static constexpr std::array<float, 3> kThumbRadius{0.45f, 0.31f, 0.22f};
        const glm::vec3 t1 = position(grip.thumbBones[0]);
        const glm::vec3 dt = glm::normalize(position(grip.thumbBones[1]) - t1);
        const glm::vec3 target = h + (m1 - h) * 0.7f + palm * 0.03f;
        glm::vec3 axis = glm::cross(dt, target - t1);
        if (glm::length(axis) > 1e-6f) {
            axis = glm::normalize(axis);
            std::array<glm::vec3, 4> points{};
            std::array<float, 3> radii{};
            const bool solid = !shapes.empty() && grip.thumbBones[2] >= 0 && chainOf(grip.thumbBones, 0.75f, kThumbRadius, points, radii);
            const std::array<float, 3> wanted{kThumb[0] * grip.thumb, kThumb[1] * grip.thumb, kThumb[2] * grip.thumb};
            const std::array<float, 3> angles = solid ? afl::grip::close(points, radii, axis, wanted, shapes) : wanted;
            for (size_t k = 0; k < 3; ++k) bend(grip.thumbBones[k], axis, angles[k]);
        }
    }
}

void SkinnedModel::setMorphWeight(const std::string& name, float weight) {
    const auto it = std::ranges::find(morphNames_, name);
    if (it != morphNames_.end()) {
        morphWeights_[static_cast<size_t>(it - morphNames_.begin())] = weight;
    }
}

void SkinnedModel::computeGlobals() {
    for (int i : nodeOrder_) {
        Node& node = nodes_[static_cast<size_t>(i)];
        const glm::mat4 local = glm::translate(glm::mat4(1.0f), node.translation) * glm::mat4_cast(node.rotation) *
                                glm::scale(glm::mat4(1.0f), node.scale);
        node.global = node.parent >= 0 ? nodes_[static_cast<size_t>(node.parent)].global * local : local;
    }
}

void SkinnedModel::overrideTexture(const std::string& materialSuffix, VkImageView view) {
    for (Material& material : materials_) {
        if (material.name.size() >= materialSuffix.size() &&
            material.name.compare(material.name.size() - materialSuffix.size(), materialSuffix.size(), materialSuffix) == 0) {
            material.overrideView = view;
            material.overrideDescriptor = scene_.allocateMaterial(view, material.normalView);
            gpu_->sets.push_back(material.overrideDescriptor);
        }
    }
}

template <typename Hidden>
void SkinnedModel::rebuildIndices(Hidden&& hidden) {
    std::vector<uint32_t> indices;
    const auto& sourceIndices = shared_->sourceIndices;
    indices.reserve(sourceIndices.size());
    for (Primitive& prim : primitives_) {
        prim.firstIndex = static_cast<uint32_t>(indices.size());
        const auto base = static_cast<size_t>(prim.vertexOffset);
        for (uint32_t i = 0; i + 2 < prim.sourceCount; i += 3) {
            const uint32_t* tri = &sourceIndices[prim.sourceFirst + i];
            if (hidden(base + tri[0]) || hidden(base + tri[1]) || hidden(base + tri[2])) continue;
            indices.insert(indices.end(), tri, tri + 3);
        }
        prim.indexCount = static_cast<uint32_t>(indices.size()) - prim.firstIndex;
    }
    if (indices.empty()) indices.assign(3, 0);  // tampon jamais vide (aucun triangle dessiné : indexCount = 0)
    // L'ancien tampon peut encore être lu par les frames en vol : destruction différée.
    auto old = std::make_shared<Buffer>(std::move(gpu_->indices));
    scene_.renderer().deferDestroy([old] {});
    gpu_->indices = uploadBuffer(scene_.renderer().device(), std::as_bytes(std::span(indices)), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
}

void SkinnedModel::hideTaggedVertices(const std::vector<uint32_t>& hiddenTags) {
    const auto& vertexTags = shared_->vertexTags;
    if (vertexTags.empty()) return;
    std::vector<bool> hidden;
    for (uint32_t tag : hiddenTags) {
        if (tag >= hidden.size()) hidden.resize(tag + 1, false);
        hidden[tag] = true;
    }
    rebuildIndices([&](size_t vertex) {
        const int32_t tag = vertexTags[vertex];
        return tag >= 0 && static_cast<size_t>(tag) < hidden.size() && hidden[static_cast<size_t>(tag)];
    });
}

void SkinnedModel::hideWhere(const std::function<bool(const glm::vec3&)>& hidden) {
    const auto& positions = shared_->positions;
    rebuildIndices([&](size_t vertex) { return hidden && hidden(positions[vertex]); });
}

void SkinnedModel::hideMaterialWhere(std::string_view materialPrefix, const std::function<bool(const glm::vec3&)>& hidden) {
    const auto& positions = shared_->positions;
    std::vector<bool> hide(positions.size(), false);
    bool any = false;
    for (const Primitive& prim : primitives_) {
        if (prim.material < 0 || !materials_[static_cast<size_t>(prim.material)].name.starts_with(materialPrefix)) continue;
        const bool placed = !prim.skinned && prim.node >= 0;
        const glm::mat4 m = placed ? nodes_[static_cast<size_t>(prim.node)].global : glm::mat4(1.0f);
        const auto base = static_cast<size_t>(prim.vertexOffset);
        for (uint32_t i = 0; i < prim.sourceCount; ++i) {
            const size_t v = base + shared_->sourceIndices[prim.sourceFirst + i];
            if (v >= positions.size() || hide[v]) continue;
            const glm::vec3 p = placed ? glm::vec3(m * glm::vec4(positions[v], 1.0f)) : positions[v];
            if (hidden(p)) hide[v] = any = true;
        }
    }
    if (any) rebuildIndices([&](size_t vertex) { return hide[vertex]; });
}

const std::pair<glm::vec3, glm::vec3>& SkinnedModel::placedBounds() const {
    if (placedBounds_) return *placedBounds_;
    glm::vec3 lo(1e30f), hi(-1e30f);
    const auto& positions = shared_->positions;
    const auto& sourceIndices = shared_->sourceIndices;
    for (const Primitive& prim : primitives_) {
        const bool placed = !prim.skinned && prim.node >= 0;
        const glm::mat4 m = placed ? nodes_[static_cast<size_t>(prim.node)].global : glm::mat4(1.0f);
        glm::vec3 a(1e30f), b(-1e30f);   // boîte de la primitive, puis ses coins placés
        for (uint32_t i = 0; i < prim.sourceCount; ++i) {
            const size_t v = static_cast<size_t>(prim.vertexOffset) + sourceIndices[prim.sourceFirst + i];
            if (v >= positions.size()) continue;
            a = glm::min(a, positions[v]);
            b = glm::max(b, positions[v]);
        }
        if (a.x > b.x) continue;
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 c((k & 1) ? b.x : a.x, (k & 2) ? b.y : a.y, (k & 4) ? b.z : a.z);
            const glm::vec3 w = placed ? glm::vec3(m * glm::vec4(c, 1.0f)) : c;
            lo = glm::min(lo, w);
            hi = glm::max(hi, w);
        }
    }
    if (lo.x > hi.x) lo = hi = glm::vec3(0.0f);
    placedBounds_ = std::make_pair(lo, hi);
    return *placedBounds_;
}

void SkinnedModel::forEachTriangle(const std::function<void(const glm::vec3&, const glm::vec3&, const glm::vec3&)>& fn,
                                   std::string_view materialPrefix, std::string_view excludePrefix) const {
    const auto& positions = shared_->positions;
    const auto& sourceIndices = shared_->sourceIndices;
    for (const Primitive& prim : primitives_) {
        if (!excludePrefix.empty() && prim.material >= 0 && materials_[static_cast<size_t>(prim.material)].name.starts_with(excludePrefix)) {
            continue;
        }
        if (!materialPrefix.empty() &&
            (prim.material < 0 || !materials_[static_cast<size_t>(prim.material)].name.starts_with(materialPrefix))) {
            continue;
        }
        const bool placed = !prim.skinned && prim.node >= 0;
        const glm::mat4 m = placed ? nodes_[static_cast<size_t>(prim.node)].global : glm::mat4(1.0f);
        const auto base = static_cast<size_t>(prim.vertexOffset);
        const auto at = [&](uint32_t i) {
            const size_t v = base + i;
            if (v >= positions.size()) return glm::vec3(0.0f);
            return placed ? glm::vec3(m * glm::vec4(positions[v], 1.0f)) : positions[v];
        };
        for (uint32_t i = 0; i + 2 < prim.sourceCount; i += 3) {
            const uint32_t* tri = &sourceIndices[prim.sourceFirst + i];
            fn(at(tri[0]), at(tri[1]), at(tri[2]));
        }
    }
}

void SkinnedModel::draw(VkCommandBuffer cmd, const glm::mat4& model, SceneRenderer::Phase phase, bool highlight,
                        float emission) const {
    const bool transparentPhase = phase == SceneRenderer::Phase::Transparent;
    const bool outlinePhase = phase == SceneRenderer::Phase::Outline;
    if (highlight && !outlinePhase) return;  // le surlignage n'est qu'un contour
    if (scene_.skipping()) return;           // carte d'ombre : phase opaque seulement
    const VkBuffer vertexBuffer = shared_->vertices.handle();
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vertexBuffer, &offset);
    // Triangles masqués par les vêtements : ses propres indices ; sinon ceux du fichier, partagés.
    const VkBuffer indexBuffer = gpu_->indices.handle() ? gpu_->indices.handle() : shared_->indices.handle();
    vkCmdBindIndexBuffer(cmd, indexBuffer, 0, VK_INDEX_TYPE_UINT32);
    const VkDescriptorSet joints = gpu_->jointSets[scene_.renderer().frameIndex()];
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scene_.meshLayout(), 1, 1, &joints, 0, nullptr);

    for (const Primitive& prim : primitives_) {
        const Material* material = prim.material >= 0 ? &materials_[static_cast<size_t>(prim.material)] : nullptr;
        const bool blend = material && material->alpha == AlphaMode::Blend;
        if (!material) continue;
        const int kind = surfaceKind_ > 0 ? surfaceKind_ : material->surfaceKind;
        // Cheveux réalistes (cartes de mèches découpées, genre 41) : dessinés en deux passes, le cœur opaque des mèches
        // (écrit la profondeur) puis leurs bords en fondu par-dessus : des mèches fines et douces, sans tri.
        const bool strands = material->alpha == AlphaMode::Mask && kind == 41 && !scene_.shadowPass();
        // Carte d'ombre : l'eau ne projette pas d'ombre (surface posée sur le sol).
        if (scene_.shadowPass() && material->surfaceKind >= 1 && material->surfaceKind <= 3) continue;
        // Ni les vitres (le soleil entre par les fenêtres) ni les abat-jours (la lampe éclaire au travers) n'arrêtent la
        // lumière.
        if (scene_.shadowPass() && (material->surfaceKind == 51 || material->lampShade)) continue;
        if (outlinePhase) {
            if (material->alpha != AlphaMode::Opaque) continue;  // pas de contour : cheveux, cils
            if (!prim.outline && !highlight) continue;            // ni sur les sols (sauf surlignage : tout l'objet)
            // Rendu façon Sims 4 (choix du joueur) : plus aucun trait de contour dessiné, ni sur les personnages ni sur le
            // décor ; seul le contour blanc du survol (objet ou personne visé) reste.
            if (!highlight) continue;
        } else if (blend != transparentPhase && !strands) {
            continue;
        }
        float cutoff = material->alpha == AlphaMode::Mask ? material->cutoff : 0.0f;
        if (strands) cutoff = transparentPhase ? 0.03f : 0.9f;
        const VkDescriptorSet set = material->overrideDescriptor ? material->overrideDescriptor : material->descriptor;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scene_.meshLayout(), 2, 1, &set, 0, nullptr);
        // Un maillage animé suit son squelette ; un objet fixe (décor) suit la transformation de son nœud.
        const glm::mat4 world = prim.skinned || prim.node < 0 ? model : model * nodes_[static_cast<size_t>(prim.node)].global;
        // params.x : seuil alpha ; -1 en phase de contour = surlignage (contour blanc épais de l'objet visé).
        // Couleur choisie (setTint) : codée en négatif (-1 - teinte), le shader recolore la texture (motif et ombres gardés).
        const bool recolor = tint_ != glm::vec3(1.0f);
        SceneRenderer::MeshPush push{world, recolor ? glm::vec4(-1.0f - tint_, material->baseColor.a) : material->baseColor,
                                     {highlight ? -1.0f : cutoff,
                                      prim.skinned ? 1.0f : 0.0f, prim.morphed ? static_cast<float>(morphNames_.size()) : 0.0f,
                                      static_cast<float>(shared_->morphVertexCount)},
                                     {material->foliage ? 1.0f : material->cloth ? 2.0f : 0.0f,
                                      material->foliage ? 0.06f : material->cloth ? 0.09f : depthLayer_,
                                      static_cast<float>(kind),
                                      material->waterDepth},
                                     {material->lampShade ? emission : 0.0f, material->normalStrength,
                                      material->normalTiling, static_cast<float>(prim.morphShift)}};
        vkCmdPushConstants(cmd, scene_.meshLayout(), VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(push), &push);
        vkCmdDrawIndexed(cmd, prim.indexCount, 1, prim.firstIndex, prim.vertexOffset, 0);
    }
}

} // namespace afl

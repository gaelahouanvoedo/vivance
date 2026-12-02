#include "afl/core/Paths.hpp"
#include "afl/core/Error.hpp"

#include <SDL3/SDL_filesystem.h>

namespace afl::paths {

std::filesystem::path executableDir() {
    const char* base = SDL_GetBasePath();
    if (!base) {
        fail("Impossible de déterminer le dossier de l'exécutable");
    }
    return std::filesystem::path(reinterpret_cast<const char8_t*>(base));
}

std::filesystem::path gameRoot() {
    auto dir = executableDir();
    for (int depth = 0; depth < 6 && !dir.empty(); ++depth) {
        if (std::filesystem::exists(dir / "data" / "tuning")) {
            return dir;
        }
        auto parent = dir.parent_path();
        if (parent == dir) {
            break;
        }
        dir = parent;
    }
    fail("Contenu du jeu introuvable (dossier data/tuning)");
}

} // namespace afl::paths

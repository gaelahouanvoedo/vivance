#pragma once

#include <filesystem>

namespace afl::paths {

// Dossier de l'exécutable (contient shaders/ et, une fois installé, data/ et assets/).
std::filesystem::path executableDir();

// Racine du contenu du jeu : dossier qui contient data/tuning/. En développement, on remonte
// depuis build/<config>/bin jusqu'au dépôt ; une fois installé, c'est le dossier de l'exécutable.
std::filesystem::path gameRoot();

} // namespace afl::paths

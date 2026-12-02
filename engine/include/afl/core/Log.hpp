#pragma once

#include <spdlog/spdlog.h>

namespace afl::log {

// Console + fichier (afrilife.log à côté de l'exécutable). À appeler une fois au démarrage.
void init();

} // namespace afl::log

#define AFL_TRACE(...) ::spdlog::trace(__VA_ARGS__)
#define AFL_INFO(...) ::spdlog::info(__VA_ARGS__)
#define AFL_WARN(...) ::spdlog::warn(__VA_ARGS__)
#define AFL_ERROR(...) ::spdlog::error(__VA_ARGS__)
#define AFL_CRITICAL(...) ::spdlog::critical(__VA_ARGS__)

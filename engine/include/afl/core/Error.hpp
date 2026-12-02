#pragma once

#include <source_location>
#include <stdexcept>
#include <string>

#include <volk.h>

namespace afl {

// Erreur fatale du moteur : levée, journalisée, puis affichée à l'utilisateur par main().
class EngineError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

[[noreturn]] void fail(const std::string& message, std::source_location where = std::source_location::current());

const char* toString(VkResult result);

inline void check(VkResult result, const char* what, std::source_location where = std::source_location::current()) {
    if (result != VK_SUCCESS) {
        fail(std::string(what) + " a échoué : " + toString(result), where);
    }
}

} // namespace afl

#define AFL_VK(expr) ::afl::check((expr), #expr)

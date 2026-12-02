#pragma once

#include <string>

namespace afl::game {

// Code d'icône Phosphor (« e2c2 », tel qu'écrit dans le tuning XML) -> caractère UTF-8 pour l'interface.
inline std::string iconChar(const std::string& hex) {
    if (hex.empty()) return {};
    const auto cp = static_cast<unsigned>(std::stoul(hex, nullptr, 16));
    std::string out;
    if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
    } else {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    }
    out += static_cast<char>(0x80 | (cp & 0x3F));
    return out;
}

} // namespace afl::game

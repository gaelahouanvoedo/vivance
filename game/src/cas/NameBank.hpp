#pragma once

#include <filesystem>
#include <random>
#include <string>
#include <vector>

namespace afl::game::cas {

// Banque de noms du créateur (data/tuning/names.xml) : noms de famille et prénoms par sexe.
class NameBank {
public:
    explicit NameBank(const std::filesystem::path& root);

    std::string firstName(const std::string& sex, std::mt19937& rng) const;
    std::string lastName(std::mt19937& rng) const;

private:
    std::vector<std::string> last_;
    std::vector<std::string> female_;
    std::vector<std::string> male_;
};

} // namespace afl::game::cas

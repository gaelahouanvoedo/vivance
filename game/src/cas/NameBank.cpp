#include "NameBank.hpp"

#include <pugixml.hpp>

#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"

namespace afl::game::cas {
namespace {

const std::string& pick(const std::vector<std::string>& list, std::mt19937& rng) {
    return list[std::uniform_int_distribution<size_t>(0, list.size() - 1)(rng)];
}

} // namespace

NameBank::NameBank(const std::filesystem::path& root) {
    const auto file = root / "data" / "tuning" / "names.xml";
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Banque de noms illisible : " + file.string());
    }
    const auto names = doc.child("Names");
    for (auto n : names.child("LastNames").children("Name")) last_.emplace_back(n.text().as_string());
    for (auto group : names.children("FirstNames")) {
        auto& list = std::string(group.attribute("sex").as_string()) == "M" ? male_ : female_;
        for (auto n : group.children("Name")) list.emplace_back(n.text().as_string());
    }
    if (last_.empty() || female_.empty() || male_.empty()) {
        fail("Banque de noms incomplète : " + file.string());
    }
    AFL_INFO("Banque de noms : {} noms, {} prénoms F, {} prénoms M", last_.size(), female_.size(), male_.size());
}

std::string NameBank::firstName(const std::string& sex, std::mt19937& rng) const {
    return pick(sex == "M" ? male_ : female_, rng);
}

std::string NameBank::lastName(std::mt19937& rng) const {
    return pick(last_, rng);
}

} // namespace afl::game::cas

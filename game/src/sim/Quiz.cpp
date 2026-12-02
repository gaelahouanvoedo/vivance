#include "sim/Quiz.hpp"

#include <algorithm>
#include <stdexcept>

#include <pugixml.hpp>

namespace afl::game::sim {

QuizTuning QuizTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) throw std::runtime_error("Quiz : tuning illisible " + file.string());
    QuizTuning t;
    const pugi::xml_node root = doc.child("Quiz");
    t.roundSize = root.attribute("round").as_int(t.roundSize);
    for (pugi::xml_node q : root.children("Question")) t.questions.push_back({q.attribute("id").as_string(), q.attribute("category").as_string()});
    return t;
}

void QuizRound::shuffle(std::mt19937& rng) {
    order_ = {1, 2, 3, 4};
    std::ranges::shuffle(order_, rng);
    answered_ = -1;
}

void QuizRound::start(const QuizTuning& tuning, std::mt19937& rng) {
    picked_ = tuning.questions;
    std::ranges::shuffle(picked_, rng);
    if (static_cast<int>(picked_.size()) > tuning.roundSize) picked_.resize(static_cast<size_t>(tuning.roundSize));
    index_ = 0;
    score_ = 0;
    shuffle(rng);
}

bool QuizRound::answer(int position) {
    if (done() || answered() || position < 0 || position > 3) return false;
    answered_ = position;
    const bool right = order_[static_cast<size_t>(position)] == 1;
    if (right) ++score_;
    return right;
}

void QuizRound::next(std::mt19937& rng) {
    if (done()) return;
    ++index_;
    shuffle(rng);
}

} // namespace afl::game::sim

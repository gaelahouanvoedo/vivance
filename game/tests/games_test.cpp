// Tests des mini-jeux du téléphone : awalé (semis, prises, grand chelem, nourrir l'adversaire, fin de partie,
// ordinateur) et quiz (tirage, réponses mélangées, score).
#include "sim/FourInRow.hpp"
#include "sim/Quiz.hpp"
#include "sim/Ludo.hpp"
#include "sim/Billiards.hpp"
#include "sim/MiniGames.hpp"

#include <cstdio>
#include <filesystem>
#include <numeric>
#include <set>

using namespace afl::game::sim;

namespace {
int failures = 0;
void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "ÉCHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

} // namespace

int main() {
    // Départ : 4 graines par case, le joueur 0 commence, seulement ses cases.
    // Quatre en ligne : le jeton tombe au plus bas ; quatre alignés gagnent ; colonne pleine interdite.
    FourInRow a;
    CHECK(a.turn() == 0 && a.moves().size() == 7);
    CHECK(a.play(3) == 5);                                   // rangée du bas
    CHECK(a.at(5, 3) == 0 && a.turn() == 1);
    CHECK(a.play(3) == 4);                                   // empilé dessus
    // Colonne pleine : 6 jetons, puis interdite.
    FourInRow full;
    for (int k = 0; k < 6; ++k) CHECK(full.play(0) >= 0 || full.over());
    CHECK(!full.legal(0));
    // Ligne horizontale du joueur 0 en bas : 0,1,2,3 (le joueur 1 empile sur la colonne 6).
    FourInRow h;
    for (int c = 0; c < 3; ++c) {
        h.play(c);
        h.play(6);
    }
    CHECK(!h.over());
    h.play(3);
    CHECK(h.over() && h.winner() == 0 && h.winningCells().size() >= 4);
    // L'ordinateur gagne quand il peut et bloque une victoire adverse.
    std::mt19937 rng(3);
    FourInRow w;
    for (int c = 0; c < 3; ++c) {
        w.play(c);      // joueur 0
        w.play(6);      // joueur 1 : colonne 6
    }
    CHECK(w.turn() == 0 && w.bestMove(2, 0.0f, rng) == 3);   // à lui de gagner
    FourInRow b;
    b.play(0);
    b.play(6);
    b.play(1);
    b.play(6);
    b.play(2);                                               // le joueur 0 menace en 3
    CHECK(b.turn() == 1 && b.bestMove(2, 0.0f, rng) == 3);   // le joueur 1 bloque
    // Partie complète ordinateur contre ordinateur : elle finit toujours.
    FourInRow g;
    int guard = 0;
    while (!g.over() && guard++ < 60) {
        const int m = g.bestMove(4, 0.1f, rng);
        CHECK(m >= 0);
        CHECK(g.play(m) >= 0);
    }
    CHECK(g.over());    // Quiz : 6 questions différentes, réponses mélangées (une seule bonne), score.
    const QuizTuning qt = QuizTuning::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "quiz.xml");
    CHECK(qt.questions.size() >= 12);
    QuizRound q;
    std::mt19937 r3(5);
    q.start(qt, r3);
    CHECK(q.total() == qt.roundSize);
    std::set<std::string> seen;
    int right = 0;
    while (!q.done()) {
        CHECK(seen.insert(q.current()->id).second);
        int good = -1;
        for (int p = 0; p < 4; ++p) {
            if (q.order()[static_cast<size_t>(p)] == 1) good = p;
        }
        CHECK(good >= 0);
        const bool ok = q.answer(q.index() % 2 == 0 ? good : (good + 1) % 4);
        right += ok ? 1 : 0;
        CHECK(!q.answer(good));                                // une seule réponse par question
        q.next(r3);
    }
    CHECK(q.score() == right);
    CHECK(q.score() == (qt.roundSize + 1) / 2);

    // Ludo : un 6 pour sortir ; prise sur une case non protégée ; partie complète entre ordinateurs.
    {
        Ludo l(2);
        CHECK(l.rollValue(3) == 3 && l.turn() == 1);          // rien à jouer sans 6 : le tour passe
        CHECK(l.rollValue(6) == 6 && l.canMove(0));
        CHECK(l.move(0) == false && l.pos(1, 0) == 0);        // sorti, et on rejoue après un 6
        CHECK(l.turn() == 1 && !l.rolled());
        CHECK(Ludo::absolute(1, 0) == 13 && Ludo::safe(13) && Ludo::safe(8) && !Ludo::safe(5));
        CHECK(Ludo::cell(0, 0, 0) == std::make_pair(6, 1));
        CHECK(Ludo::cell(0, 0, 56) == std::make_pair(7, 6));
        std::mt19937 lr(11);
        Ludo game(4);
        int guard = 0;
        while (!game.over() && guard++ < 5000) {
            game.roll(lr);
            if (!game.rolled()) continue;
            const int t = game.bestToken();
            CHECK(t >= 0);
            game.move(t);
        }
        CHECK(game.over());
        for (int t = 0; t < 4; ++t) CHECK(game.pos(game.winner(), t) == Ludo::kHome);
    }
    // Billard : 16 billes, tir, la physique s'arrête, l'ordinateur vise ; jamais une bille hors de la table.
    {
        Billiards b;
        CHECK(b.balls().size() == 16 && !b.moving());
        CHECK(b.shoot(0.0f, 1.0f));                          // casse plein centre
        CHECK(!b.shoot(0.0f, 1.0f));                         // pas deux coups à la fois
        for (int i = 0; i < 2000 && b.moving(); ++i) b.update(1.0f / 60.0f);
        CHECK(!b.moving());
        for (const auto& ball : b.balls()) {
            if (!ball.in) CHECK(ball.x >= 0.0f && ball.x <= Billiards::kWidth && ball.y >= 0.0f && ball.y <= Billiards::kHeight);
        }
        std::mt19937 br(2);
        int shots = 0;
        while (!b.over() && shots++ < 300) {
            const auto [angle, power] = b.aiShot(br, 0.02f);
            if (!b.shoot(angle, power)) break;
            for (int i = 0; i < 4000 && b.moving(); ++i) b.update(1.0f / 60.0f);
            b.update(0.0f);
        }
        CHECK(b.over());
        CHECK(!b.aimLine(0.3f, 5).empty());
    }
    // Course de taxi : un choc arrête la course ; changer de voie est borné.
    {
        TaxiRun run;
        std::mt19937 tr(1);
        run.start();
        run.steer(-1);
        run.steer(-1);
        CHECK(run.lane() == 0);
        int frames = 0;
        while (!run.over() && frames++ < 100000) run.update(1.0f / 30.0f, tr);   // sans jamais tourner : finit par heurter
        CHECK(run.over() && run.score() > 0);
    }
    // Mots mêlés : mots placés, trouvés à l'endroit comme à l'envers, accents retirés.
    {
        CHECK(WordSearch::normalize("fenêtre") == "FENETRE" && WordSearch::normalize("Zèbre") == "ZEBRE");
        const WordTuning wt = WordTuning::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "words.xml");
        CHECK(wt.themes.size() >= 5 && wt.themes[0].fr.size() >= 8 && wt.themes[0].fr.size() == wt.themes[0].en.size());
        WordSearch w;
        std::mt19937 wr(9);
        CHECK(w.generate(wt.themes[0].fr, wt.size, wt.words, wr));
        CHECK(static_cast<int>(w.placed().size()) == wt.words);
        for (size_t i = 0; i < w.placed().size(); ++i) {
            const auto p = w.placed()[i];
            const int len = static_cast<int>(p.word.size());
            for (int k = 0; k < len; ++k) CHECK(w.at(p.r + p.dr * k, p.c + p.dc * k) == p.word[static_cast<size_t>(k)]);
            const int er = p.r + p.dr * (len - 1), ec = p.c + p.dc * (len - 1);
            CHECK(w.select(i % 2 ? er : p.r, i % 2 ? ec : p.c, i % 2 ? p.r : er, i % 2 ? p.c : ec) >= 0);
            CHECK(w.inFound(p.r, p.c));
        }
        CHECK(w.done() && w.select(0, 0, 0, 1) == -1);
    }
    // Défis du jour : 3 défis de jeux différents, stables ; une victoire les fait avancer.
    {
        const ChallengeTuning ct = ChallengeTuning::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "challenges.xml");
        const auto d5 = dailyChallenges(ct, 5);
        CHECK(d5.size() == 3);
        CHECK(dailyChallenges(ct, 5)[0].id == d5[0].id);
        CHECK(d5[0].game != d5[1].game && d5[1].game != d5[2].game);
        nlohmann::json save = nlohmann::json::object();
        for (int i = 0; i < 4; ++i) {
            for (const auto& c : d5) recordGame(save, ct, 5, c.game == "any" ? "quiz" : c.game, true, 5000);
        }
        for (const auto& c : d5) CHECK(challengeDone(save, 5, c));
        CHECK(challengeProgress(save, 6, d5[0]) == 0);       // un nouveau jour repart de zéro
        save["games"]["taxi"]["best_by"]["Awa"] = 99999;
        const auto board = leaderboard(save, "taxi", {{"t-1", "Kofi"}, {"t-2", "Zola"}}, 10);
        CHECK(board.size() == 3 && board[0].name == "Awa" && board[0].family);
    }
    if (failures == 0) std::printf("games : OK\n");
    return failures == 0 ? 0 : 1;
}

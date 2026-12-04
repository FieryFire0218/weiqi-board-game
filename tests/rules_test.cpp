#include "board.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
using namespace std;
using namespace sf;

static void check(bool passed, const char* message) {
    if (!passed) {
        cerr << "FAIL: " << message << '\n';
        exit(EXIT_FAILURE);
    }
}

struct TestGame {
    vector<Stone> stones;
    bool blackTurn = true;
    int passes = 0;
    bool ended = false;
    RuleHistory history;

    bool play(int x, int y) {
        return tryPlaceStone(stones, blackTurn, passes, ended, history, x, y);
    }

    bool pass() {
        return tryPass(stones, blackTurn, passes, ended, history);
    }
};

static void testCornerCapture() {
    TestGame g;
    check(g.play(1, 0), "Black can play B19");
    check(g.play(0, 0), "White can play A19");
    check(g.play(0, 1), "Black can capture at A18");

    const string afterCapture = serializeBoard(g.stones);
    check(g.stones.size() == 2 && afterCapture[0] == '0',
          "Capture removes the White stone at A19");

    check(!g.play(0, 1), "White cannot play on occupied A18");
    check(!g.play(0, 0), "White cannot play suicide at A19");
    check(!g.blackTurn, "White keeps the turn after rejected moves");
    check(g.history.moves.size() == 3, "Only accepted moves enter history");
    check(serializeBoard(g.stones) == afterCapture,
          "Rejected moves leave the board intact");
}

static void testSimpleKo() {
    TestGame g;
    g.stones = {
        {1, 2, true},  {3, 2, true},  {2, 3, true},
        {2, 2, false}, {1, 1, false}, {3, 1, false}, {2, 0, false}
    };

    check(g.play(2, 1), "Black can make the ko capture");
    const std::string afterCapture = serializeBoard(g.stones);

    check(!g.play(2, 2), "White cannot immediately recapture ko");
    check(serializeBoard(g.stones) == afterCapture && !g.blackTurn,
          "Rejected ko recapture preserves the position and turn");

    check(g.play(12, 12), "White can play elsewhere");
    check(g.play(13, 13), "Black can answer elsewhere");
    check(g.play(2, 2), "White can recapture after intervening moves");
}

static void testScoring() {
    TestGame g;
    check(g.play(1, 0), "Black can play beside the corner");
    check(g.play(10, 10), "White can play in the center region");
    check(g.play(0, 1), "Black can enclose the empty corner");

    check(g.pass() && !g.ended, "One pass keeps the game in play");
    check(g.pass() && g.ended, "Two passes end ordinary play");
    check(g.history.moves.size() == 5, "Both passes enter move history");

    ScoreReview review;
    beginScoreReview(review, g.blackTurn);

    const FinalScore score = calculateFinalScore(g.stones, review);
    check(score.black == 3.0, "Black scores two stones and one corner point");
    check(score.white == 1.0 + komi, "White scores one stone plus komi");

    auto accept = [&] {
        return applyReviewAction(g.stones, g.blackTurn, g.passes,
                                 g.ended, review, 'A', -1, -1);
    };

    check(accept() && !review.finalized, "One approval keeps review open");
    check(accept() && review.finalized, "Two approvals finalize the score");
}

int main() {
    testCornerCapture();
    testSimpleKo();
    testScoring();
    cout << "PASS: corner capture, simple ko, and scoring\n";
}
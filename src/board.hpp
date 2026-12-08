#pragma once

#include <SFML/Graphics.hpp>
#include <vector>
#include <string>
#include <optional>
#include "stone.hpp"
using namespace std;
using namespace sf;

extern const int cellSize;
extern const int halfCell;
extern const int boardSize;

bool isStarPoint(int x, int y);
void drawBoard(RenderWindow &window);
vector<Text> makeBoardLabels(const Font& font);
void checkAndCaptureStones(vector<Stone> &stonePositions, int x, int y);
View createBoardView();
void updateViewForWindow(RenderWindow &window, View &view);

enum class MoveKind { Place, Pass };

struct RecordedMove {
    MoveKind kind;
    bool isBlack;
    int x = -1;
    int y = -1;
};

struct RuleHistory {
    string previousBoard;
    vector<RecordedMove> moves;
};

void drawLastMoveMarker(RenderWindow& window, const RuleHistory& history);
void drawHoverStone(RenderWindow& window, const vector<Stone>& stones, Vector2i point, bool isBlack);
void printMoveHistory(const RuleHistory& history);

struct ScoreReview {
    bool active = false;
    bool finalized = false;

    // Player whose turn follows the two passes.
    bool resumeBlackTurn = true;

    int approvals = 0;

    // '1' means the stone at this intersection is marked dead.
    string dead =
        string(boardSize * boardSize, '0');
};

struct ResignationState {
    bool confirmationOpen = false;
    bool pending = false;
    bool requestSent = false;

    bool finished = false;
    bool blackResigned = false;
};

void finishResignation(
    ResignationState& resignation,
    bool blackResigned
);

FloatRect getResignButtonBounds(
    const RenderWindow& window
);

struct FinalScore {
    double black = 0.0;
    double white = 0.0;
};

inline constexpr double komi = 7.5;

void beginScoreReview(
    ScoreReview& review,
    bool isBlackTurn
);

bool applyReviewAction(
    const vector<Stone>& stones,
    bool& isBlackTurn,
    int& consecutivePasses,
    bool& gameEnded,
    ScoreReview& review,
    char action,
    int x = -1,
    int y = -1
);

FinalScore calculateFinalScore(
    const vector<Stone>& stones,
    const ScoreReview& review
);

void drawDeadMarkers(
    RenderWindow& window,
    const vector<Stone>& stones,
    const ScoreReview& review
);

bool tryPlaceStone(
    vector<Stone>& stones,
    bool& isBlackTurn,
    int& consecutivePasses,
    bool& gameEnded,
    RuleHistory& history,
    int x,
    int y,
    string* reason = nullptr
);

bool tryPass(
    const vector<Stone>& stones,
    bool& isBlackTurn,
    int& consecutivePasses,
    bool& gameEnded,
    RuleHistory& history
);

struct MoveFeedback {
    string message;
    Clock timer;
};

void handleMouseClick(
    RenderWindow& window,
    View& view,
    optional<Vector2i>& hovered,
    MoveFeedback& feedback,
    vector<Stone>& stones,
    bool& isBlackTurn,
    int& consecutivePasses,
    bool& gameEnded,
    RuleHistory& history,
    ScoreReview& review,
    ResignationState& resignation,
    bool canResign,
    bool myColorIsBlack,
    bool allowMove = true,
    bool singleMove = false
);
string serializeBoard(const vector<Stone> &stones);
void deserializeBoard(const string &key, vector<Stone> &stones);

struct ScoreResult {
    int black; // B stones + territory
    int white; // W stones + territory
};

ScoreResult calculateScores(const vector<Stone> &stonePositions);

char determineWinner(const ScoreResult &score);

inline constexpr float statusPanelHeight = 64.f;

FloatRect getPassButtonBounds(
    const RenderWindow& window
);

void drawStatusPanel(
    RenderWindow& window,
    const Font& font,
    const string& playerLine,
    const string& statusLine,
    const string& detailLine,
    bool canPass,
    const string& buttonLabel = "Pass",
    bool canResign = false
);
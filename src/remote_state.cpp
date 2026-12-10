#include "remote_state.hpp"
#include <sstream>
using namespace std;
using namespace sf;

bool applyRemoteState(
    const string& line,
    vector<Stone>& stones,
    bool& isBlackTurn,
    int& consecutivePasses,
    bool& gameEnded,
    RuleHistory& history,
    unsigned long long& revision,
    bool myColorIsBlack
) {
    string tag;
    string boardKey;
    string extra;
    unsigned long long incomingRevision = 0;
    int turnBit = -1;
    int incomingPasses = -1;
    int endedBit = -1;

    istringstream input(line);

    if (!(input >> tag
                >> incomingRevision
                >> boardKey
                >> turnBit
                >> incomingPasses
                >> endedBit)) {
        return false;
    }

    if (input >> extra) {
        return false;
    }

    if (tag != "STATE" ||
        incomingRevision != revision + 1 ||
        boardKey.size() !=
            static_cast<size_t>(boardSize * boardSize) ||
        (turnBit != 0 && turnBit != 1) ||
        incomingPasses < 0 ||
        incomingPasses > 2 ||
        (endedBit != 0 && endedBit != 1)) {
        return false;
    }

    for (char cell : boardKey) {
        if (cell != '0' && cell != 'B' && cell != 'W') {
            return false;
        }
    }

    // The remote player may only act on their own turn.
    if (isBlackTurn == myColorIsBlack || gameEnded) {
        return false;
    }

    const string before = serializeBoard(stones);

    vector<Stone> candidateStones = stones;
    bool candidateTurn = isBlackTurn;
    int candidatePasses = consecutivePasses;
    bool candidateEnded = gameEnded;
    RuleHistory candidateHistory = history;

    bool accepted = false;

    if (boardKey == before) {
        // A legal pass leaves the board unchanged.
        accepted = tryPass(
            candidateStones,
            candidateTurn,
            candidatePasses,
            candidateEnded,
            candidateHistory
        );
    } else {
        // Identify the single newly placed stone.
        const char movingColor = isBlackTurn ? 'B' : 'W';
        int placedIndex = -1;

        for (size_t i = 0; i < boardKey.size(); ++i) {
            if (before[i] == '0' && boardKey[i] == movingColor) {
                if (placedIndex != -1) {
                    return false;
                }

                placedIndex = static_cast<int>(i);
            }
        }

        if (placedIndex == -1) {
            return false;
        }

        accepted = tryPlaceStone(
            candidateStones,
            candidateTurn,
            candidatePasses,
            candidateEnded,
            candidateHistory,
            placedIndex % boardSize,
            placedIndex / boardSize
        );
    }

    // The received snapshot must exactly match the result of a legal action.
    if (!accepted ||
        serializeBoard(candidateStones) != boardKey ||
        candidateTurn != (turnBit == 1) ||
        candidatePasses != incomingPasses ||
        candidateEnded != (endedBit == 1)) {
        return false;
    }

    stones.swap(candidateStones);
    isBlackTurn = candidateTurn;
    consecutivePasses = candidatePasses;
    gameEnded = candidateEnded;
    history = candidateHistory;
    revision = incomingRevision;

    return true;
}
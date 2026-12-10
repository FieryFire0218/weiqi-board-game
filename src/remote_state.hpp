#pragma once

#include "board.hpp"
#include <string>
#include <vector>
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
);
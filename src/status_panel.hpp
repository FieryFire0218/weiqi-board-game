#pragma once

#include <SFML/Graphics.hpp>
#include <string>
using namespace std;
using namespace sf;

inline constexpr float statusPanelHeight = 64.f;

FloatRect getPassButtonBounds(const RenderWindow& window);
FloatRect getResignButtonBounds(const RenderWindow& window);

void drawStatusPanel(RenderWindow& window,
                     const Font& font,
                     const string& playerLine,
                     const string& statusLine,
                     const string& detailLine,
                     bool canPass,
                     const string& buttonLabel = "Pass",
                     bool canResign = false);
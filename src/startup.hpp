#pragma once

#include <SFML/Graphics.hpp>
#include <SFML/Network.hpp>
#include <string>
using namespace std;
using namespace sf;

enum class StartMode { Local, Host, Join, Quit };

bool parseHostAddress(const string& text, IpAddress& result);

StartMode showStartMenu(RenderWindow& window,
                        const Font& font,
                        IpAddress& hostIp);
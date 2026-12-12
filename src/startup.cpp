#include "startup.hpp"

#include <algorithm>
#include <sstream>
using namespace sf;
using namespace std;

bool parseHostAddress(
    const string& text,
    IpAddress& result
) {
    if (text == "localhost") {
        result = IpAddress::LocalHost;
        return true;
    }

    istringstream input(text);
    int octets[4];

    for (int i = 0; i < 4; ++i) {
        if (!(input >> octets[i]) ||
            octets[i] < 0 ||
            octets[i] > 255) {
            return false;
        }

        if (i < 3) {
            char separator;

            if (!(input >> separator) || separator != '.') {
                return false;
            }
        }
    }

    input >> ws;

    if (!input.eof()) {
        return false;
    }

    result = IpAddress(
        static_cast<Uint8>(octets[0]),
        static_cast<Uint8>(octets[1]),
        static_cast<Uint8>(octets[2]),
        static_cast<Uint8>(octets[3])
    );

    return true;
}

StartMode showStartMenu(RenderWindow& window, const Font& font,
                               IpAddress& hostIp) {
    const FloatRect local(40, 76, 320, 42);
    const FloatRect host(40, 128, 320, 42);
    const FloatRect field(40, 218, 320, 40);
    const FloatRect join(40, 268, 320, 42);

    string address;
    bool invalid = false;
    View menu(FloatRect(0, 0, 400, 400));

    auto fitView = [&] {
        const auto size = window.getSize();
        if (size.x == 0 || size.y == 0) return;

        const float scale = 400.f / min(size.x, size.y);
        menu.setSize(size.x * scale, size.y * scale);
        window.setView(menu);
    };

    auto label = [&](float x, float y, unsigned int size, const string& value) {
        Text text(value, font, size);
        text.setPosition(x, y);
        window.draw(text);
    };

    auto box = [&](const FloatRect& r, const string& value, Color color) {
        RectangleShape shape(Vector2f(r.width, r.height));
        shape.setPosition(r.left, r.top);
        shape.setFillColor(color);
        window.draw(shape);
        label(r.left + 12, r.top + 8, 17, value);
    };

    fitView();
    while (window.isOpen()) {
        window.clear(Color(28, 32, 38));
        label(40, 20, 28, "Go / Weiqi");

        const Color button(65, 78, 93);
        box(local, "Local game", button);
        box(host, "Host game as Black", button);
        label(40, 192, 15, "Join address (type to change)");
        box(field, address.empty() ? "127.0.0.1 (default)" : address + "|",
            Color(48, 55, 65));
        box(join, "Join game as White", button);
        label(40, 326, 14, invalid ? "Use an IPv4 address or localhost."
                                   : "Enter to join. Esc to quit.");
        window.display();

        Event e;
        if (!window.waitEvent(e)) return StartMode::Quit;

        do {
            if (e.type == Event::Closed ||
                (e.type == Event::KeyPressed && e.key.code == Keyboard::Escape)) {
                return StartMode::Quit;
            }

            if (e.type == Event::Resized) fitView();

            if (e.type == Event::TextEntered) {
                const auto c = e.text.unicode;
                if (c == 8 && !address.empty()) {
                    address.pop_back();
                    invalid = false;
                } else if (c >= 32 && c <= 126 && address.size() < 32) {
                    address += static_cast<char>(c);
                    invalid = false;
                }
            }

            bool joinRequested = e.type == Event::KeyPressed &&
                                 e.key.code == Keyboard::Enter;

            if (e.type == Event::MouseButtonReleased &&
                e.mouseButton.button == Mouse::Left) {
                const auto p = window.mapPixelToCoords(
                    {e.mouseButton.x, e.mouseButton.y}, menu);

                if (local.contains(p)) return StartMode::Local;
                if (host.contains(p)) return StartMode::Host;
                joinRequested = join.contains(p);
            }

            if (joinRequested) {
                if (parseHostAddress(address.empty() ? "127.0.0.1" : address,
                                     hostIp)) {
                    return StartMode::Join;
                }
                invalid = true;
            }
        } while (window.pollEvent(e));
    }

    return StartMode::Quit;
}
#include "status_panel.hpp"

#include <algorithm>
using namespace sf;
using namespace std;

FloatRect getPassButtonBounds(const RenderWindow& window) {
    const float width =
        static_cast<float>(window.getSize().x);

    return FloatRect(
        max(8.f, width - 152.f),
        8.f,
        68.f,
        28.f
    );
}

FloatRect getResignButtonBounds(const RenderWindow& window) {
    const float width =
        static_cast<float>(window.getSize().x);

    return FloatRect(
        max(8.f, width - 76.f),
        8.f,
        68.f,
        28.f
    );
}

void drawStatusPanel(
    RenderWindow& window,
    const Font& font,
    const string& playerLine,
    const string& statusLine,
    const string& detailLine,
    bool canPass,
    const string& buttonLabel,
    bool canResign
) {
    const Vector2u size = window.getSize();

    if (size.x == 0 || size.y == 0) {
        return;
    }

    // Save the board view, then draw the UI in window-pixel coordinates.
    const View savedView = window.getView();

    window.setView(View(FloatRect(
        0.f,
        0.f,
        static_cast<float>(size.x),
        static_cast<float>(size.y)
    )));

    RectangleShape background(Vector2f(
        static_cast<float>(size.x),
        statusPanelHeight
    ));

    background.setFillColor(Color(28, 32, 38));
    window.draw(background);

    const FloatRect buttonBounds = getPassButtonBounds(window);

    // Fit long messages into their available horizontal space.
    auto drawLine = [&](
        const string& value,
        float y,
        unsigned int characterSize,
        Color color,
        float availableWidth
    ) {
        Text text(value, font, characterSize);
        text.setFillColor(color);

        FloatRect bounds = text.getLocalBounds();

        if (bounds.width > availableWidth &&
            bounds.width > 0.f) {
            const float scale =
                max(1.f, availableWidth) / bounds.width;

            text.setScale(scale, scale);
        }

        text.setPosition(8.f, y);
        window.draw(text);
    };

    const float textWidth =
        max(1.f, buttonBounds.left - 16.f);

    drawLine(
        playerLine,
        4.f,
        12,
        Color::White,
        textWidth
    );

    drawLine(
        statusLine,
        23.f,
        11,
        Color(160, 214, 246),
        textWidth
    );

    drawLine(
        detailLine,
        44.f,
        10,
        Color(205, 210, 218),
        max(1.f, static_cast<float>(size.x) - 16.f)
    );

    RectangleShape button(Vector2f(
        buttonBounds.width,
        buttonBounds.height
    ));

    button.setPosition(buttonBounds.left, buttonBounds.top);

    button.setFillColor(
        canPass
            ? Color(55, 112, 155)
            : Color(55, 60, 68)
    );

    window.draw(button);

    Text label(buttonLabel, font, 13);

    label.setFillColor(
        canPass
            ? Color::White
            : Color(145, 150, 158)
    );

    const FloatRect labelBounds = label.getLocalBounds();

    label.setPosition(
        buttonBounds.left +
            (buttonBounds.width - labelBounds.width) / 2.f -
            labelBounds.left,
        buttonBounds.top +
            (buttonBounds.height - labelBounds.height) / 2.f -
            labelBounds.top
    );

    window.draw(label);

    const FloatRect resignBounds = getResignButtonBounds(window);

    RectangleShape resignButton(Vector2f(
        resignBounds.width,
        resignBounds.height
    ));

    resignButton.setPosition(
        resignBounds.left,
        resignBounds.top
    );

    resignButton.setFillColor(
        canResign
            ? Color(150, 65, 65)
            : Color(55, 60, 68)
    );

    window.draw(resignButton);

    Text resignLabel("Resign", font, 12);

    resignLabel.setFillColor(
        canResign
            ? Color::White
            : Color(145, 150, 158)
    );

    const FloatRect resignTextBounds =
        resignLabel.getLocalBounds();

    resignLabel.setPosition(
        resignBounds.left +
            (resignBounds.width - resignTextBounds.width) / 2.f -
            resignTextBounds.left,
        resignBounds.top +
            (resignBounds.height - resignTextBounds.height) / 2.f -
            resignTextBounds.top
    );

    window.draw(resignLabel);

    window.setView(savedView);
}
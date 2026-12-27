#ifndef USER_SELECT_POPUP_H
#define USER_SELECT_POPUP_H

#include "UITheme.h"
#include "RoundedRectRenderer.h"
#include "RoundRectButton.h"
#include <string>
#include <functional>
#include <cmath>

namespace UI {

class UserSelectPopup {
private:
    bool isOpen;
    sf::Vector2f windowSize;
    sf::Vector2f cardSize;
    sf::Vector2f cardPos;

    std::string title;
    std::string message;
    ButtonStyle currentConfirmStyle;

    RoundRectButton btnConfirm;
    RoundRectButton btnCancel;

    std::function<void()> onConfirmCallback;
    std::function<void()> onCancelCallback;

public:
    UserSelectPopup(sf::Vector2f winSize = sf::Vector2f(1728.f, 972.f))
        : isOpen(false), windowSize(winSize), cardSize(sf::Vector2f(460.f, 210.f)),
          title("Xác nhận thao tác"), message("Bạn có chắc chắn muốn thực hiện hành động này?"),
          currentConfirmStyle(ButtonStyle::Primary),
          btnConfirm("Xác nhận", sf::Vector2f(0.f, 0.f), sf::Vector2f(136.f, 42.f), ButtonStyle::Primary, 10.f),
          btnCancel("Hủy bỏ", sf::Vector2f(0.f, 0.f), sf::Vector2f(136.f, 42.f), ButtonStyle::Ghost, 10.f)
    {
        applyButtonTheme(currentConfirmStyle);
        updateLayout();

        btnConfirm.setOnClick([this]() {
            isOpen = false;
            auto cb = std::move(onConfirmCallback);
            onConfirmCallback = nullptr;
            onCancelCallback = nullptr;
            if (cb) cb();
        });

        btnCancel.setOnClick([this]() {
            isOpen = false;
            auto cb = std::move(onCancelCallback);
            onConfirmCallback = nullptr;
            onCancelCallback = nullptr;
            if (cb) cb();
        });
    }

    void applyButtonTheme(ButtonStyle confirmStyle) {
        currentConfirmStyle = confirmStyle;
        btnCancel.setFontSize(Theme::scaleFont(14));
        btnCancel.setCustomColors(
            sf::Color(241, 245, 249),
            sf::Color(226, 232, 240),
            sf::Color(203, 213, 225),
            sf::Color(241, 245, 249)
        );
        btnCancel.setOutline(1.f, sf::Color(203, 213, 225));
        btnCancel.setTextColor(sf::Color(51, 65, 85));

        btnConfirm.setFontSize(Theme::scaleFont(14));
        if (confirmStyle == ButtonStyle::Danger) {
            btnConfirm.setCustomColors(
                sf::Color(220, 38, 38),
                sf::Color(185, 28, 28),
                sf::Color(153, 27, 27),
                sf::Color(226, 232, 240)
            );
            btnConfirm.setOutline(0.f, sf::Color::Transparent);
            btnConfirm.setTextColor(sf::Color::White);
        } else {
            // Primary sky-blue tone matching app's main theme
            btnConfirm.setCustomColors(
                sf::Color(2, 132, 199),
                sf::Color(3, 105, 161),
                sf::Color(7, 89, 133),
                sf::Color(226, 232, 240)
            );
            btnConfirm.setOutline(0.f, sf::Color::Transparent);
            btnConfirm.setTextColor(sf::Color::White);
        }
    }

    void updateLayout() {
        float targetW = 460.f;
        unsigned int titleFontSz = Theme::scaleFont(20);
        unsigned int msgFontSz = Theme::scaleFont(15);

        sf::Text probeTitle(toSfString(title), Theme::FontPrimary, titleFontSz);
        probeTitle.setStyle(sf::Text::Bold);
        if (probeTitle.getLocalBounds().width + 64.f > targetW) {
            targetW = std::min(580.f, std::max(targetW, std::ceil(probeTitle.getLocalBounds().width + 64.f)));
        }

        std::vector<sf::String> titleLines = wrapSfTextLines(
            Theme::FontPrimary,
            toSfString(title),
            titleFontSz,
            targetW - 56.f,
            sf::Text::Bold
        );
        if (titleLines.size() > 2) titleLines.resize(2);

        std::vector<sf::String> msgLines = wrapSfTextLines(
            Theme::FontPrimary,
            toSfString(message),
            msgFontSz,
            targetW - 56.f
        );
        if (msgLines.size() > 10) msgLines.resize(10);

        float titleLineStep = static_cast<float>(titleFontSz) + 6.f;
        float msgLineStep = static_cast<float>(msgFontSz) + 7.f;
        float titleBlockH = static_cast<float>(std::max<std::size_t>(1, titleLines.size())) * titleLineStep;
        float msgBlockH = static_cast<float>(msgLines.size()) * msgLineStep;
        float targetH = std::max(220.f, 34.f + titleBlockH + 14.f + msgBlockH + 80.f);
        targetH = std::min(targetH, windowSize.y - 60.f);

        cardSize = sf::Vector2f(std::round(targetW), std::round(targetH));
        cardPos = sf::Vector2f(
            std::round((windowSize.x - cardSize.x) / 2.0f),
            std::round((windowSize.y - cardSize.y) / 2.0f)
        );

        float btnW = 140.f;
        float btnGap = 16.f;
        float btnY = std::round(cardPos.y + cardSize.y - 62.f);

        auto measureBtnW = [&](const std::string& lbl) -> float {
            sf::Text t(toSfString(lbl), Theme::FontPrimary, Theme::scaleFont(14));
            t.setStyle(sf::Text::Bold);
            float need = t.getLocalBounds().width + 38.f;
            return std::min(230.f, std::max(btnW, std::round(need)));
        };

        if (btnCancel.getText().empty() || btnCancel.getText() == "") {
            float cW = measureBtnW(btnConfirm.getText());
            float startX = std::round(cardPos.x + (cardSize.x - cW) / 2.0f);
            btnConfirm.setPosition(sf::Vector2f(startX, btnY));
            btnConfirm.setSize(sf::Vector2f(cW, 42.f));
        } else {
            float cancelW = measureBtnW(btnCancel.getText());
            float confirmW = measureBtnW(btnConfirm.getText());
            float totalBtnW = cancelW + confirmW + btnGap;
            float startX = std::round(cardPos.x + (cardSize.x - totalBtnW) / 2.0f);
            btnCancel.setPosition(sf::Vector2f(startX, btnY));
            btnCancel.setSize(sf::Vector2f(cancelW, 42.f));
            btnConfirm.setPosition(sf::Vector2f(startX + cancelW + btnGap, btnY));
            btnConfirm.setSize(sf::Vector2f(confirmW, 42.f));
        }
    }

    void show(
        const std::string& t,
        const std::string& msg,
        ButtonStyle confirmStyle = ButtonStyle::Primary,
        const std::string& confirmLabel = "Xác nhận",
        const std::string& cancelLabel = "Hủy bỏ"
    ) {
        onConfirmCallback = nullptr;
        onCancelCallback = nullptr;
        title = t;
        message = msg;
        applyButtonTheme(confirmStyle);
        btnConfirm.setText(confirmLabel);
        btnCancel.setText(cancelLabel);
        isOpen = true;
        updateLayout();
    }

    void close() {
        isOpen = false;
        onConfirmCallback = nullptr;
        onCancelCallback = nullptr;
    }
    bool getIsOpen() const { return isOpen; }

    void setOnConfirm(std::function<void()> cb) { onConfirmCallback = cb; }
    void setOnCancel(std::function<void()> cb) { onCancelCallback = cb; }

    bool handleMouseMove(sf::Vector2f mousePos) {
        if (!isOpen) return false;
        btnConfirm.handleMouseMove(mousePos);
        if (!btnCancel.getText().empty() && btnCancel.getText() != "") {
            btnCancel.handleMouseMove(mousePos);
        }
        return true; // Modal captures all mouse movement
    }

    bool handleMouseButtonPressed(sf::Mouse::Button button, sf::Vector2f mousePos) {
        if (!isOpen) return false;
        btnConfirm.handleMouseButtonPressed(button, mousePos);
        if (!btnCancel.getText().empty() && btnCancel.getText() != "") {
            btnCancel.handleMouseButtonPressed(button, mousePos);
        }
        return true; // Modal captures all clicks
    }

    bool handleMouseButtonReleased(sf::Mouse::Button button, sf::Vector2f mousePos) {
        if (!isOpen) return false;
        btnConfirm.handleMouseButtonReleased(button, mousePos);
        if (!btnCancel.getText().empty() && btnCancel.getText() != "") {
            btnCancel.handleMouseButtonReleased(button, mousePos);
        }
        return true;
    }

    void draw(sf::RenderTarget& target) {
        if (!isOpen) return;

        // Soft semi-transparent backdrop matching light theme
        sf::RectangleShape backdrop(windowSize);
        backdrop.setFillColor(sf::Color(15, 23, 42, 115));
        target.draw(backdrop);

        // Subtle drop shadow
        RoundedRectRenderer::render(
            target,
            sf::Vector2f(cardPos.x, cardPos.y + 6.f),
            cardSize,
            18.f,
            sf::Color(15, 23, 42, 35)
        );

        // Dialog Card (Clean White + Soft Sky-Blue Border)
        RoundedRectRenderer::render(
            target,
            cardPos,
            cardSize,
            18.f,
            sf::Color::White,
            1.5f,
            sf::Color(186, 230, 253)
        );

        // Top Accent Pill Bar
        sf::Color accentCol = (currentConfirmStyle == ButtonStyle::Danger)
            ? sf::Color(220, 38, 38)
            : sf::Color(2, 132, 199);
        RoundedRectRenderer::render(
            target,
            sf::Vector2f(cardPos.x + (cardSize.x - 64.f) / 2.f, cardPos.y + 14.f),
            sf::Vector2f(64.f, 4.f),
            2.f,
            accentCol
        );

        // Centered Title (wrapped cleanly inside card width)
        unsigned int titleFontSz = Theme::scaleFont(20);
        unsigned int msgFontSz = Theme::scaleFont(15);
        std::vector<sf::String> titleLines = wrapSfTextLines(
            Theme::FontPrimary,
            toSfString(title),
            titleFontSz,
            cardSize.x - 56.f,
            sf::Text::Bold
        );
        if (titleLines.size() > 2) titleLines.resize(2);

        float titleLineStep = static_cast<float>(titleFontSz) + 6.f;
        float titleStartY = cardPos.y + 30.f;
        for (std::size_t ti = 0; ti < titleLines.size(); ++ti) {
            sf::Text titleText;
            titleText.setFont(Theme::FontPrimary);
            titleText.setCharacterSize(titleFontSz);
            titleText.setStyle(sf::Text::Bold);
            titleText.setFillColor(sf::Color(15, 23, 42));
            titleText.setString(titleLines[ti]);
            sf::FloatRect tb = titleText.getLocalBounds();
            titleText.setPosition(
                std::round(cardPos.x + (cardSize.x - tb.width) / 2.0f - tb.left),
                std::round(titleStartY + static_cast<float>(ti) * titleLineStep - tb.top)
            );
            target.draw(titleText);
        }

        // Centered Message (with automatic line wrapping at scaled font size, no 3-line truncation)
        std::vector<sf::String> msgLines = wrapSfTextLines(
            Theme::FontPrimary,
            toSfString(message),
            msgFontSz,
            cardSize.x - 56.f
        );
        if (msgLines.size() > 10) msgLines.resize(10);
        float msgLineStep = static_cast<float>(msgFontSz) + 7.f;
        float startMsgY = titleStartY + static_cast<float>(std::max<std::size_t>(1, titleLines.size())) * titleLineStep + 14.f;
        for (std::size_t idx = 0; idx < msgLines.size(); ++idx) {
            sf::Text msgText;
            msgText.setFont(Theme::FontPrimary);
            msgText.setCharacterSize(msgFontSz);
            msgText.setFillColor(sf::Color(71, 85, 105));
            msgText.setString(msgLines[idx]);
            sf::FloatRect mb = msgText.getLocalBounds();
            msgText.setPosition(
                std::round(cardPos.x + (cardSize.x - mb.width) / 2.0f - mb.left),
                std::round(startMsgY + static_cast<float>(idx) * msgLineStep - mb.top)
            );
            target.draw(msgText);
        }

        // Centered Buttons
        if (!btnCancel.getText().empty() && btnCancel.getText() != "") {
            btnCancel.draw(target);
        }
        btnConfirm.draw(target);
    }
};

} // namespace UI

#endif // USER_SELECT_POPUP_H


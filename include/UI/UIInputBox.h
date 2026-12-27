#ifndef UI_INPUT_BOX_H
#define UI_INPUT_BOX_H

#include "UITheme.h"
#include "RoundedRectRenderer.h"
#include <SFML/Window/Clipboard.hpp>
#include <functional>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>

namespace UI {

class UIInputBox {
protected:
    sf::Vector2f position;
    sf::Vector2f size;
    sf::String unicodeText;
    std::string placeholder;
    unsigned int fontSize;
    const sf::Font* font;

    bool isFocused;
    bool isVisible;
    bool isEnabled;
    bool isMultiLine;
    mutable float multiLineScrollY;

    std::size_t cursorPos;
    std::size_t selAnchor;
    bool isDraggingSelection;
    sf::Clock lastClickClock;

    sf::Clock blinkClock;
    bool showCursor;

    float cornerRadius;
    float textInset;
    float rightInset;
    sf::Color backgroundColor;
    sf::Color borderColor;
    sf::Color focusColor;
    sf::Color textColor;
    sf::Color placeholderColor;
    std::function<void(const std::string&)> onTextChanged;
    std::function<void(const std::string&)> onEnter;

    // Helper: convert sf::String to UTF-8 std::string
    static std::string sfStringToUtf8(const sf::String& s) {
        std::basic_string<sf::Uint8> utf8 = s.toUtf8();
        return std::string(utf8.begin(), utf8.end());
    }

    void normalizePlaceholderAndInset() {
        std::size_t firstNonSpace = placeholder.find_first_not_of(' ');
        if (firstNonSpace != std::string::npos && firstNonSpace >= 2) {
            placeholder = placeholder.substr(firstNonSpace);
            if (textInset < 38.f) {
                textInset = 38.f;
            }
        }
    }

public:
    UIInputBox(
        sf::Vector2f pos = sf::Vector2f(0.f, 0.f),
        sf::Vector2f sz = sf::Vector2f(280.f, 42.f),
        const std::string& holder = "",
        unsigned int fSize = Theme::SizeBody
    ) : position(pos), size(sz), placeholder(holder), fontSize(fSize),
        font(&Theme::FontPrimary), isFocused(false), isVisible(true),
        isEnabled(true), isMultiLine(false), multiLineScrollY(0.f), cursorPos(0), selAnchor(0),
        isDraggingSelection(false), showCursor(true), cornerRadius(Theme::RadiusMedium),
        textInset(14.f), rightInset(14.f), backgroundColor(Theme::InputBg),
        borderColor(Theme::InputBorder), focusColor(Theme::InputFocus),
        textColor(Theme::TextPrimary), placeholderColor(Theme::TextPlaceholder),
        onTextChanged(nullptr), onEnter(nullptr) {
        normalizePlaceholderAndInset();
    }

    virtual ~UIInputBox() = default;

    void setPosition(sf::Vector2f pos) { position = pos; }
    void setSize(sf::Vector2f sz) { size = sz; }
    void setPlaceholder(const std::string& holder) {
        placeholder = holder;
        normalizePlaceholderAndInset();
    }
    void setFont(const sf::Font& f) { font = &f; }
    void setFontSize(unsigned int sz) { fontSize = sz; }
    void setFocused(bool focused) {
        isFocused = focused;
        if (!focused) {
            isDraggingSelection = false;
            selAnchor = cursorPos;
        }
        blinkClock.restart();
        showCursor = true;
    }
    void setVisible(bool vis) { isVisible = vis; }
    void setEnabled(bool en) { isEnabled = en; }
    void setCornerRadius(float r) { cornerRadius = r; }
    void setTextInset(float inset) { textInset = inset; }
    void setRightInset(float inset) { rightInset = inset; }
    void setMultiLine(bool ml) { isMultiLine = ml; }
    bool getMultiLine() const { return isMultiLine; }
    bool isActuallyMultiLine() const { return isMultiLine; }
    void setColors(
        sf::Color background,
        sf::Color border,
        sf::Color focus,
        sf::Color text,
        sf::Color placeholderText
    ) {
        backgroundColor = background;
        borderColor = border;
        focusColor = focus;
        textColor = text;
        placeholderColor = placeholderText;
    }

    void setText(const std::string& utf8Str) {
        unicodeText = sf::String::fromUtf8(utf8Str.begin(), utf8Str.end());
        cursorPos = unicodeText.getSize();
        selAnchor = cursorPos;
        isDraggingSelection = false;
        multiLineScrollY = 0.f;
    }

    bool handleMouseWheelScrolled(float delta, sf::Vector2f mousePos) {
        if (!isVisible || !isEnabled || !isActuallyMultiLine()) return false;
        if (!contains(mousePos)) return false;
        if (!font) return false;

        float maxTextWidth = size.x - textInset - rightInset;
        if (maxTextWidth < 10.f) maxTextWidth = 10.f;
        float topPadding = 10.f;
        float lineSpacing = font->getLineSpacing(fontSize);
        if (lineSpacing < static_cast<float>(fontSize) + 4.f) {
            lineSpacing = static_cast<float>(fontSize) + 6.f;
        }
        auto spans = wrapTextWithSpans(getDisplayText(), maxTextWidth, *font, fontSize);
        float visibleH = size.y - 2.0f * topPadding;
        float totalH = spans.size() * lineSpacing;
        float maxScroll = std::max(0.f, totalH - visibleH);
        multiLineScrollY = std::clamp(multiLineScrollY - delta * 28.f, 0.f, maxScroll);
        return true;
    }

    std::string getText() const {
        return sfStringToUtf8(unicodeText);
    }

    bool getFocused() const { return isFocused; }
    sf::Vector2f getPosition() const { return position; }
    sf::Vector2f getSize() const { return size; }

    void setOnTextChanged(std::function<void(const std::string&)> cb) { onTextChanged = cb; }
    void setOnEnter(std::function<void(const std::string&)> cb) { onEnter = cb; }

    bool contains(sf::Vector2f pt) const {
        return pt.x >= position.x && pt.x <= position.x + size.x &&
               pt.y >= position.y && pt.y <= position.y + size.y;
    }

    bool hasSelection() const {
        return selAnchor != cursorPos;
    }
    std::size_t getSelMin() const { return std::min(selAnchor, cursorPos); }
    std::size_t getSelMax() const { return std::max(selAnchor, cursorPos); }

    void clampCursor() {
        std::size_t len = unicodeText.getSize();
        if (cursorPos > len) cursorPos = len;
        if (selAnchor > len) selAnchor = len;
    }

    void deleteSelection() {
        clampCursor();
        if (!hasSelection()) return;
        std::size_t s0 = getSelMin();
        std::size_t s1 = getSelMax();
        unicodeText.erase(s0, s1 - s0);
        cursorPos = s0;
        selAnchor = s0;
    }

    void insertAtCursor(const sf::String& ins) {
        clampCursor();
        if (hasSelection()) deleteSelection();
        unicodeText.insert(cursorPos, ins);
        cursorPos += ins.getSize();
        selAnchor = cursorPos;
    }

    struct WrappedLineSpan {
        sf::String text;
        std::size_t startIdx = 0;
        std::size_t endIdx = 0; // exclusive index in source sf::String
    };

    static std::vector<WrappedLineSpan> wrapTextWithSpans(
        const sf::String& str,
        float maxWidth,
        const sf::Font& f,
        unsigned int charSize
    ) {
        std::vector<WrappedLineSpan> result;
        if (str.isEmpty()) {
            result.push_back({sf::String(), 0, 0});
            return result;
        }

        sf::Text measureText;
        measureText.setFont(f);
        measureText.setCharacterSize(charSize);

        auto measureW = [&](const sf::String& s) -> float {
            if (s.isEmpty()) return 0.f;
            measureText.setString(s);
            sf::FloatRect b = measureText.getLocalBounds();
            return b.left + b.width;
        };

        std::size_t n = str.getSize();
        std::size_t lineStart = 0;
        sf::String currentLine;
        int lastSpaceRel = -1;

        for (std::size_t i = 0; i < n; ++i) {
            sf::Uint32 ch = str[i];
            if (ch == '\r') continue;
            if (ch == '\n') {
                result.push_back({currentLine, lineStart, i});
                currentLine.clear();
                lastSpaceRel = -1;
                lineStart = i + 1;
                continue;
            }

            sf::String testLine = currentLine + ch;
            if (!currentLine.isEmpty() && measureW(testLine) > maxWidth) {
                if (lastSpaceRel > 0) {
                    sf::String head = currentLine.substring(0, static_cast<std::size_t>(lastSpaceRel));
                    std::size_t breakPos = lineStart + static_cast<std::size_t>(lastSpaceRel);
                    result.push_back({head, lineStart, breakPos});
                    lineStart = breakPos + 1;
                    currentLine = currentLine.substring(static_cast<std::size_t>(lastSpaceRel) + 1) + ch;
                    lastSpaceRel = -1;
                    for (std::size_t k = 0; k < currentLine.getSize(); ++k) {
                        if (currentLine[k] == ' ' || currentLine[k] == '\t') lastSpaceRel = static_cast<int>(k);
                    }
                } else {
                    result.push_back({currentLine, lineStart, i});
                    lineStart = i;
                    currentLine = sf::String(ch);
                    lastSpaceRel = (ch == ' ' || ch == '\t') ? 0 : -1;
                }
            } else {
                currentLine = testLine;
                if (ch == ' ' || ch == '\t') {
                    lastSpaceRel = static_cast<int>(currentLine.getSize()) - 1;
                }
            }
        }
        result.push_back({currentLine, lineStart, n});
        if (result.empty()) result.push_back({sf::String(), 0, 0});
        return result;
    }

    std::size_t hitTestCharIndex(sf::Vector2f mousePos) const {
        if (!font) return unicodeText.getSize();
        sf::String disp = getDisplayText();
        float textX = position.x + textInset;
        float maxTextWidth = std::max(10.f, size.x - textInset - rightInset);

        sf::Text mt;
        mt.setFont(*font);
        mt.setCharacterSize(fontSize);

        auto findColInLine = [&](const sf::String& line, float relX) -> std::size_t {
            if (relX <= 0.f || line.isEmpty()) return 0;
            float prevW = 0.f;
            for (std::size_t k = 1; k <= line.getSize(); ++k) {
                mt.setString(line.substring(0, k));
                sf::FloatRect b = mt.getLocalBounds();
                float w = b.left + b.width;
                if (relX < (prevW + w) * 0.5f) return k - 1;
                prevW = w;
            }
            return line.getSize();
        };

        if (isActuallyMultiLine()) {
            float topPadding = 10.f;
            float lineSpacing = font->getLineSpacing(fontSize);
            if (lineSpacing < static_cast<float>(fontSize) + 4.f) lineSpacing = static_cast<float>(fontSize) + 6.f;
            auto spans = wrapTextWithSpans(disp, maxTextWidth, *font, fontSize);
            float visibleH = size.y - 2.0f * topPadding;
            float totalH = spans.size() * lineSpacing;
            float maxScroll = std::max(0.f, totalH - visibleH);
            multiLineScrollY = std::clamp(multiLineScrollY, 0.f, maxScroll);
            float scrollOffsetY = multiLineScrollY;

            float relY = mousePos.y - (position.y + topPadding) + scrollOffsetY;
            int lineIdx = static_cast<int>(std::floor(relY / lineSpacing));
            if (lineIdx < 0) lineIdx = 0;
            if (lineIdx >= static_cast<int>(spans.size())) lineIdx = static_cast<int>(spans.size()) - 1;
            const auto& sp = spans[static_cast<std::size_t>(lineIdx)];
            std::size_t col = findColInLine(sp.text, mousePos.x - textX);
            return std::min(unicodeText.getSize(), sp.startIdx + col);
        } else {
            mt.setString(disp);
            sf::FloatRect b = mt.getLocalBounds();
            float totalW = b.left + b.width;
            float drawX = (totalW > maxTextWidth) ? (textX - (totalW - maxTextWidth)) : textX;
            return std::min(unicodeText.getSize(), findColInLine(disp, mousePos.x - drawX));
        }
    }

    virtual bool handleMouseButtonPressed(sf::Mouse::Button button, sf::Vector2f mousePos) {
        if (!isVisible || !isEnabled) return false;
        if (button == sf::Mouse::Left) {
            bool wasFocused = isFocused;
            isFocused = contains(mousePos);
            if (isFocused) {
                if (wasFocused && lastClickClock.getElapsedTime().asMilliseconds() < 350) {
                    // Double-click selects all text
                    selAnchor = 0;
                    cursorPos = unicodeText.getSize();
                    isDraggingSelection = false;
                } else {
                    std::size_t idx = hitTestCharIndex(mousePos);
                    cursorPos = idx;
                    selAnchor = idx;
                    isDraggingSelection = true;
                }
                lastClickClock.restart();
                blinkClock.restart();
                showCursor = true;
            } else {
                isDraggingSelection = false;
                selAnchor = cursorPos;
            }
            return isFocused || wasFocused;
        }
        return false;
    }

    virtual bool handleMouseMove(sf::Vector2f mousePos) {
        if (!isVisible || !isEnabled || !isFocused || !isDraggingSelection) return false;
        cursorPos = hitTestCharIndex(mousePos);
        blinkClock.restart();
        showCursor = true;
        return true;
    }

    virtual bool handleMouseButtonReleased(sf::Mouse::Button button, sf::Vector2f) {
        if (button == sf::Mouse::Left && isDraggingSelection) {
            isDraggingSelection = false;
            return true;
        }
        return false;
    }

    virtual bool handleKeyPressed(const sf::Event::KeyEvent& key) {
        if (!isVisible || !isEnabled || !isFocused) return false;
        clampCursor();

        if (key.control) {
            if (key.code == sf::Keyboard::A) {
                selAnchor = 0;
                cursorPos = unicodeText.getSize();
                blinkClock.restart();
                showCursor = true;
                return true;
            }
            if (key.code == sf::Keyboard::C) {
                if (hasSelection()) {
                    std::size_t s0 = getSelMin();
                    std::size_t s1 = getSelMax();
                    sf::Clipboard::setString(unicodeText.substring(s0, s1 - s0));
                }
                return true;
            }
            if (key.code == sf::Keyboard::X) {
                if (hasSelection()) {
                    std::size_t s0 = getSelMin();
                    std::size_t s1 = getSelMax();
                    sf::Clipboard::setString(unicodeText.substring(s0, s1 - s0));
                    deleteSelection();
                    if (onTextChanged) onTextChanged(getText());
                }
                blinkClock.restart();
                showCursor = true;
                return true;
            }
            if (key.code == sf::Keyboard::V) {
                sf::String clip = sf::Clipboard::getString();
                if (!clip.isEmpty()) {
                    sf::String cleaned;
                    for (std::size_t i = 0; i < clip.getSize(); ++i) {
                        sf::Uint32 ch = clip[i];
                        if (ch == '\r') continue;
                        if (ch == '\n' && !isActuallyMultiLine()) {
                            cleaned += ' ';
                        } else {
                            cleaned += ch;
                        }
                    }
                    if (!cleaned.isEmpty()) {
                        insertAtCursor(cleaned);
                        if (onTextChanged) onTextChanged(getText());
                    }
                }
                blinkClock.restart();
                showCursor = true;
                return true;
            }
        }

        if (key.code == sf::Keyboard::Left) {
            if (!key.shift && hasSelection()) {
                cursorPos = getSelMin();
                selAnchor = cursorPos;
            } else if (cursorPos > 0) {
                cursorPos--;
                if (!key.shift) selAnchor = cursorPos;
            }
            blinkClock.restart();
            showCursor = true;
            return true;
        }
        if (key.code == sf::Keyboard::Right) {
            if (!key.shift && hasSelection()) {
                cursorPos = getSelMax();
                selAnchor = cursorPos;
            } else if (cursorPos < unicodeText.getSize()) {
                cursorPos++;
                if (!key.shift) selAnchor = cursorPos;
            }
            blinkClock.restart();
            showCursor = true;
            return true;
        }
        if (key.code == sf::Keyboard::Home) {
            cursorPos = 0;
            if (!key.shift) selAnchor = cursorPos;
            blinkClock.restart();
            showCursor = true;
            return true;
        }
        if (key.code == sf::Keyboard::End) {
            cursorPos = unicodeText.getSize();
            if (!key.shift) selAnchor = cursorPos;
            blinkClock.restart();
            showCursor = true;
            return true;
        }
        if (key.code == sf::Keyboard::Delete) {
            if (hasSelection()) {
                deleteSelection();
                if (onTextChanged) onTextChanged(getText());
            } else if (cursorPos < unicodeText.getSize()) {
                unicodeText.erase(cursorPos, 1);
                if (onTextChanged) onTextChanged(getText());
            }
            blinkClock.restart();
            showCursor = true;
            return true;
        }

        return false;
    }

    virtual bool handleTextEntered(sf::Uint32 unicode) {
        if (!isVisible || !isEnabled || !isFocused) return false;
        clampCursor();

        // Backspace
        if (unicode == 8) {
            if (hasSelection()) {
                deleteSelection();
                if (onTextChanged) onTextChanged(getText());
            } else if (cursorPos > 0) {
                unicodeText.erase(cursorPos - 1, 1);
                cursorPos--;
                selAnchor = cursorPos;
                if (onTextChanged) onTextChanged(getText());
            }
            blinkClock.restart();
            showCursor = true;
            return true;
        }

        // Enter
        if (unicode == 13 || unicode == 10) {
            if (isActuallyMultiLine()) {
                insertAtCursor(sf::String('\n'));
                if (onTextChanged) onTextChanged(getText());
                blinkClock.restart();
                showCursor = true;
                return true;
            }
            if (onEnter) onEnter(getText());
            return true;
        }

        // Ignore Control characters (Ctrl+A/C/V/X, Escape, etc.)
        if (unicode < 32 && unicode != 9) return false;

        insertAtCursor(sf::String(unicode));
        if (onTextChanged) onTextChanged(getText());
        blinkClock.restart();
        showCursor = true;
        return true;
    }

    virtual void update(float dt) {
        if (!isVisible || !isEnabled || !isFocused) return;
        if (blinkClock.getElapsedTime().asSeconds() >= 0.5f) {
            showCursor = !showCursor;
            blinkClock.restart();
        }
    }

    // Thuật toán bẻ dòng (word-wrap) tự động cho văn bản nhiều dòng
    static std::vector<sf::String> wrapText(
        const sf::String& str,
        float maxWidth,
        const sf::Font& f,
        unsigned int charSize
    ) {
        std::vector<sf::String> result;
        if (str.isEmpty()) {
            result.push_back(sf::String());
            return result;
        }

        sf::Text measureText;
        measureText.setFont(f);
        measureText.setCharacterSize(charSize);

        // Tách các đoạn theo ký tự xuống dòng '\n'
        std::vector<sf::String> paragraphs;
        sf::String currentPara;
        for (std::size_t i = 0; i < str.getSize(); ++i) {
            if (str[i] == '\n') {
                paragraphs.push_back(currentPara);
                currentPara.clear();
            } else if (str[i] != '\r') {
                currentPara += str[i];
            }
        }
        paragraphs.push_back(currentPara);

        for (std::size_t p = 0; p < paragraphs.size(); ++p) {
            const sf::String& para = paragraphs[p];
            if (para.isEmpty()) {
                result.push_back(sf::String());
                continue;
            }

            sf::String currentLine;
            int lastSpaceInLine = -1;

            for (std::size_t i = 0; i < para.getSize(); ++i) {
                sf::Uint32 ch = para[i];
                sf::String testLine = currentLine + ch;
                measureText.setString(testLine);
                float w = measureText.getLocalBounds().width;

                if (w <= maxWidth) {
                    currentLine += ch;
                    if (ch == ' ' || ch == '\t') {
                        lastSpaceInLine = static_cast<int>(currentLine.getSize()) - 1;
                    }
                } else {
                    // Đã vượt quá độ rộng tối đa của ô
                    if (lastSpaceInLine != -1 && lastSpaceInLine > 0) {
                        // Cắt dòng ngay tại khoảng trắng gần nhất
                        sf::String lineToPush = currentLine.substring(0, lastSpaceInLine);
                        result.push_back(lineToPush);

                        // Phần còn lại bắt đầu từ sau khoảng trắng
                        currentLine = currentLine.substring(lastSpaceInLine + 1) + ch;

                        // Tìm lại khoảng trắng trong currentLine mới
                        lastSpaceInLine = -1;
                        for (std::size_t k = 0; k < currentLine.getSize(); ++k) {
                            if (currentLine[k] == ' ' || currentLine[k] == '\t') {
                                lastSpaceInLine = static_cast<int>(k);
                            }
                        }
                    } else {
                        // Từ quá dài không có khoảng trắng, bắt buộc bẻ theo ký tự
                        if (!currentLine.isEmpty()) {
                            result.push_back(currentLine);
                        }
                        currentLine = sf::String(ch);
                        lastSpaceInLine = (ch == ' ' || ch == '\t') ? 0 : -1;
                    }
                }
            }

            if (!currentLine.isEmpty()) {
                result.push_back(currentLine);
            }
        }

        if (result.empty()) {
            result.push_back(sf::String());
        }
        return result;
    }

    virtual void draw(sf::RenderTarget& target) {
        if (!isVisible) return;

        // 1. Vẽ nền (Background) & Đường viền (Border) bo góc
        sf::Color bgColor = backgroundColor;
        sf::Color currentBorderColor = isFocused ? focusColor : borderColor;
        float borderThick = isFocused ? 2.0f : 1.0f;

        RoundedRectRenderer::render(
            target,
            position,
            size,
            cornerRadius,
            bgColor,
            borderThick,
            currentBorderColor
        );

        if (!font) return;

        // Lưu lại View ban đầu của target
        sf::View origView = target.getView();
        sf::Vector2u targetSize = target.getSize();

        // Thiết lập vùng Scissor View clipping để chữ tuyệt đối không bao giờ tràn ra ngoài khung viền
        float insetBorder = 3.f;
        sf::Vector2i tlPx = target.mapCoordsToPixel(sf::Vector2f(position.x + insetBorder, position.y + insetBorder), origView);
        sf::Vector2i brPx = target.mapCoordsToPixel(sf::Vector2f(position.x + size.x - insetBorder, position.y + size.y - insetBorder), origView);

        if (targetSize.x > 0 && targetSize.y > 0 && brPx.x > tlPx.x && brPx.y > tlPx.y) {
            float vpX = static_cast<float>(tlPx.x) / targetSize.x;
            float vpY = static_cast<float>(tlPx.y) / targetSize.y;
            float vpW = static_cast<float>(brPx.x - tlPx.x) / targetSize.x;
            float vpH = static_cast<float>(brPx.y - tlPx.y) / targetSize.y;

            sf::View clipView;
            clipView.reset(sf::FloatRect(position.x + insetBorder, position.y + insetBorder, size.x - 2.f * insetBorder, size.y - 2.f * insetBorder));
            clipView.setViewport(sf::FloatRect(vpX, vpY, vpW, vpH));
            target.setView(clipView);
        }

        bool multiLineMode = isActuallyMultiLine();
        float textX = position.x + textInset;
        float maxTextWidth = size.x - textInset - rightInset;
        if (maxTextWidth < 10.f) maxTextWidth = 10.f;

        if (multiLineMode) {
            // Chế độ văn bản nhiều dòng (Multi-line / Textarea): Tự động xuống dòng nằm gọn trong ô
            float topPadding = 10.f;
            float lineSpacing = font->getLineSpacing(fontSize);
            if (lineSpacing < static_cast<float>(fontSize) + 4.f) {
                lineSpacing = static_cast<float>(fontSize) + 6.f;
            }

            if (unicodeText.isEmpty() && !placeholder.empty() && !isFocused) {
                // Hiển thị placeholder có bẻ dòng nếu quá dài
                std::vector<sf::String> pLines = wrapText(toSfString(placeholder), maxTextWidth, *font, fontSize);
                for (std::size_t i = 0; i < pLines.size(); ++i) {
                    float lineY = position.y + topPadding + i * lineSpacing;
                    sf::Text sfLine;
                    sfLine.setFont(*font);
                    sfLine.setCharacterSize(fontSize);
                    sfLine.setFillColor(placeholderColor);
                    sfLine.setString(pLines[i]);
                    sfLine.setPosition(textX, lineY);
                    target.draw(sfLine);
                }
            } else {
                // Hiển thị nội dung text đã được bẻ dòng tự động kèm vùng bôi đen và con trỏ chính xác
                sf::String disp = getDisplayText();
                auto spans = wrapTextWithSpans(disp, maxTextWidth, *font, fontSize);

                float visibleH = size.y - 2.0f * topPadding;
                float totalH = spans.size() * lineSpacing;
                float maxScroll = std::max(0.f, totalH - visibleH);
                multiLineScrollY = std::clamp(multiLineScrollY, 0.f, maxScroll);
                float scrollOffsetY = multiLineScrollY;

                sf::Text mt;
                mt.setFont(*font);
                mt.setCharacterSize(fontSize);
                auto measureSubW = [&](const sf::String& s) -> float {
                    if (s.isEmpty()) return 0.f;
                    mt.setString(s);
                    sf::FloatRect b = mt.getLocalBounds();
                    return b.left + b.width;
                };

                std::size_t sel0 = getSelMin();
                std::size_t sel1 = getSelMax();
                bool drawSel = (isFocused && sel0 < sel1);

                for (std::size_t i = 0; i < spans.size(); ++i) {
                    const auto& sp = spans[i];
                    float lineY = position.y + topPadding + i * lineSpacing - scrollOffsetY;

                    if (drawSel && sel1 > sp.startIdx && sel0 < sp.endIdx) {
                        std::size_t localA = (sel0 > sp.startIdx) ? (sel0 - sp.startIdx) : 0;
                        std::size_t localB = std::min(sp.text.getSize(), (sel1 > sp.startIdx) ? (sel1 - sp.startIdx) : 0);
                        float xA = textX + measureSubW(sp.text.substring(0, localA));
                        float xB = textX + measureSubW(sp.text.substring(0, localB));
                        if (xB < xA + 4.f) xB = xA + 4.f;
                        sf::RectangleShape selRect(sf::Vector2f(xB - xA, static_cast<float>(fontSize) + 4.f));
                        selRect.setPosition(xA, lineY - 1.f);
                        selRect.setFillColor(sf::Color(59, 130, 246, 85));
                        target.draw(selRect);
                    }

                    if (!sp.text.isEmpty()) {
                        sf::Text sfLine;
                        sfLine.setFont(*font);
                        sfLine.setCharacterSize(fontSize);
                        sfLine.setFillColor(textColor);
                        sfLine.setString(sp.text);
                        sfLine.setPosition(textX, lineY);
                        target.draw(sfLine);
                    }
                }

                // Vẽ con trỏ nhấp nháy tại vị trí cursorPos
                if (isFocused && showCursor) {
                    std::size_t cPos = std::min(cursorPos, disp.getSize());
                    std::size_t cLine = spans.size() - 1;
                    for (std::size_t i = 0; i < spans.size(); ++i) {
                        if (cPos >= spans[i].startIdx && cPos <= spans[i].endIdx) {
                            cLine = i;
                            break;
                        }
                    }
                    const auto& csp = spans[cLine];
                    std::size_t relCol = (cPos > csp.startIdx) ? std::min(csp.text.getSize(), cPos - csp.startIdx) : 0;
                    float cursorX = textX + measureSubW(csp.text.substring(0, relCol)) + 1.f;
                    float cursorY = position.y + topPadding + cLine * lineSpacing - scrollOffsetY;

                    sf::RectangleShape cursor(sf::Vector2f(2.f, static_cast<float>(fontSize) + 4.f));
                    cursor.setFillColor(focusColor);
                    cursor.setPosition(cursorX, cursorY - 1.f);
                    target.draw(cursor);
                }

                // Subtle vertical scrollbar thumb when content exceeds visible height
                if (maxScroll > 0.5f) {
                    float trackX = position.x + size.x - 8.f;
                    float trackY = position.y + 8.f;
                    float trackH = std::max(16.f, size.y - 16.f);
                    float thumbH = std::max(22.f, trackH * (visibleH / totalH));
                    float thumbY = trackY + (multiLineScrollY / maxScroll) * (trackH - thumbH);
                    RoundedRectRenderer::render(target, sf::Vector2f(trackX, trackY), sf::Vector2f(4.f, trackH), 2.f, sf::Color(226, 232, 240));
                    RoundedRectRenderer::render(target, sf::Vector2f(trackX, thumbY), sf::Vector2f(4.f, thumbH), 2.f, sf::Color(148, 163, 184));
                }
            }
        } else {
            // Chế độ một dòng (Single-line)
            float textY = position.y + (size.y - fontSize) / 2.0f - 2.f;
            if (unicodeText.isEmpty() && !placeholder.empty() && !isFocused) {
                sf::Text sfText;
                sfText.setFont(*font);
                sfText.setCharacterSize(fontSize);
                sfText.setString(toSfString(placeholder));
                sfText.setFillColor(placeholderColor);
                sfText.setPosition(textX, textY);
                target.draw(sfText);
            } else {
                sf::String disp = getDisplayText();
                sf::Text sfText;
                sfText.setFont(*font);
                sfText.setCharacterSize(fontSize);
                sfText.setString(disp);
                sfText.setFillColor(textColor);

                // Tự động dịch ngang khi chuỗi dài hơn độ rộng ô
                sf::FloatRect bounds = sfText.getLocalBounds();
                float totalW = bounds.left + bounds.width;
                float drawX = textX;
                if (totalW > maxTextWidth) {
                    drawX = textX - (totalW - maxTextWidth);
                }

                auto measureSubW = [&](std::size_t count) -> float {
                    if (count == 0) return 0.f;
                    sf::Text mt;
                    mt.setFont(*font);
                    mt.setCharacterSize(fontSize);
                    mt.setString(disp.substring(0, std::min(count, disp.getSize())));
                    sf::FloatRect b = mt.getLocalBounds();
                    return b.left + b.width;
                };

                if (isFocused && hasSelection()) {
                    float xA = drawX + measureSubW(getSelMin());
                    float xB = drawX + measureSubW(getSelMax());
                    sf::RectangleShape selRect(sf::Vector2f(std::max(4.f, xB - xA), static_cast<float>(fontSize) + 4.f));
                    selRect.setPosition(xA, textY - 2.f);
                    selRect.setFillColor(sf::Color(59, 130, 246, 85));
                    target.draw(selRect);
                }

                sfText.setPosition(drawX, textY);
                target.draw(sfText);

                // Vẽ con trỏ nhấp nháy tại vị trí cursorPos
                if (isFocused && showCursor) {
                    float cursorX = drawX + measureSubW(cursorPos) + 1.f;
                    sf::RectangleShape cursor(sf::Vector2f(2.f, static_cast<float>(fontSize) + 4.f));
                    cursor.setFillColor(focusColor);
                    cursor.setPosition(cursorX, textY - 2.f);
                    target.draw(cursor);
                }
            }
        }

        // Khôi phục View ban đầu
        target.setView(origView);
    }

protected:
    virtual sf::String getDisplayText() const {
        return unicodeText;
    }
};

} // namespace UI

#endif // UI_INPUT_BOX_H

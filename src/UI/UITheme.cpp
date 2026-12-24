#include "../../include/UI/UITheme.h"
#include <cmath>

namespace UI {

const sf::Color Theme::BgDark          = sf::Color(11, 17, 32);      // #0B1120
const sf::Color Theme::BgMain          = sf::Color(15, 23, 42);      // #0F172A
const sf::Color Theme::SidebarBg       = sf::Color(15, 23, 42);      // #0F172A
const sf::Color Theme::CardBg          = sf::Color(30, 41, 59);      // #1E293B
const sf::Color Theme::CardBgHover     = sf::Color(39, 53, 73);      // #273549
const sf::Color Theme::CardBorder      = sf::Color(51, 65, 85);      // #334155
const sf::Color Theme::InputBg         = sf::Color(20, 30, 51);      // #141E33
const sf::Color Theme::InputBorder     = sf::Color(71, 85, 105);     // #475569
const sf::Color Theme::InputFocus      = sf::Color(99, 102, 241);    // #6366F1

const sf::Color Theme::Primary         = sf::Color(99, 102, 241);    // #6366F1 Indigo
const sf::Color Theme::PrimaryHover    = sf::Color(79, 70, 229);     // #4F46E5
const sf::Color Theme::PrimaryActive   = sf::Color(67, 56, 202);     // #4338CA
const sf::Color Theme::Cyan            = sf::Color(6, 182, 212);     // #06B6D4
const sf::Color Theme::CyanHover       = sf::Color(8, 145, 178);     // #0891B2
const sf::Color Theme::Success         = sf::Color(16, 185, 129);    // #10B981
const sf::Color Theme::Warning         = sf::Color(245, 158, 11);    // #F59E0B
const sf::Color Theme::Danger          = sf::Color(239, 68, 68);     // #EF4444
const sf::Color Theme::DangerHover     = sf::Color(220, 38, 38);     // #DC2626

const sf::Color Theme::TextPrimary     = sf::Color(248, 250, 252);   // #F8FAFC
const sf::Color Theme::TextSecondary   = sf::Color(148, 163, 184);   // #94A3B8
const sf::Color Theme::TextMuted       = sf::Color(100, 116, 139);   // #64748B
const sf::Color Theme::TextPlaceholder = sf::Color(71, 85, 105);     // #475569

const sf::Color Theme::SeatStandard    = sf::Color(59, 130, 246);    // #3B82F6
const sf::Color Theme::SeatVIP         = sf::Color(245, 158, 11);    // #F59E0B
const sf::Color Theme::SeatSweetbox    = sf::Color(236, 72, 153);    // #EC4899
const sf::Color Theme::SeatSelected    = sf::Color(16, 185, 129);    // #10B981
const sf::Color Theme::SeatBooked      = sf::Color(239, 68, 68);     // #EF4444
const sf::Color Theme::SeatMaintenance = sf::Color(71, 85, 105);     // #475569

sf::Font Theme::FontPrimary;
sf::Font Theme::FontSecondary;
sf::Font Theme::FontTitle;
sf::Font Theme::FontCinema;
bool Theme::FontsLoaded = false;

bool Theme::loadFonts(const std::string& fontDir) {
    if (FontsLoaded) return true;

    bool ok = false;
    std::vector<std::string> segoeCandidates = {
        fontDir + "/segoeui.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        fontDir + "/arial.ttf",
        "C:/Windows/Fonts/arial.ttf"
    };

    for (size_t i = 0; i < segoeCandidates.size(); ++i) {
        if (SFML_LOAD_FONT(FontPrimary, segoeCandidates[i])) {
            ok = true;
            break;
        }
    }

    // Load FontTitle with Segoe UI Bold to support 100% Vietnamese Unicode characters
    std::vector<std::string> segoeBoldCandidates = {
        fontDir + "/segoeuib.ttf",
        "C:/Windows/Fonts/segoeuib.ttf",
        fontDir + "/arialbd.ttf",
        "C:/Windows/Fonts/arialbd.ttf"
    };
    bool loadedBold = false;
    for (size_t i = 0; i < segoeBoldCandidates.size(); ++i) {
        if (SFML_LOAD_FONT(FontTitle, segoeBoldCandidates[i])) {
            loadedBold = true;
            break;
        }
    }
    if (!loadedBold) {
        FontTitle = FontPrimary;
    }

    // Standardize FontSecondary to Segoe UI to guarantee 100% Vietnamese Unicode support across all sub-texts and secondary labels
    FontSecondary = FontPrimary;

    // FontCinema: Bebas Neue for English brand display
    std::vector<std::string> bebasCandidates = {
        fontDir + "/BEBAS_NEUE_ZSMALL.ttf",
        fontDir + "/BebasNeue-Regular.ttf",
        fontDir + "/bebasneue.ttf"
    };
    bool loadedBebas = false;
    for (size_t i = 0; i < bebasCandidates.size(); ++i) {
        if (SFML_LOAD_FONT(FontCinema, bebasCandidates[i])) {
            loadedBebas = true;
            break;
        }
    }
    if (!loadedBebas) {
        FontCinema = FontTitle;
    }

    FontsLoaded = ok;
    return ok;
}

const sf::Texture& Theme::getActionPencilTexture() {
    static sf::Texture pencilTex;
    static bool ready = false;
    if (!ready) {
        const int icS = 26;
        sf::Image pImg;
        pImg.create(icS, icS, sf::Color(0, 0, 0, 0));
        for (int py = 0; py < icS; ++py) {
            for (int px = 0; px < icS; ++px) {
                int pHits = 0;
                for (int sy = 0; sy < 4; ++sy) {
                    for (int sx = 0; sx < 4; ++sx) {
                        float fx = (px + (sx + 0.5f) * 0.25f) - icS * 0.5f;
                        float fy = (py + (sy + 0.5f) * 0.25f) - icS * 0.5f;

                        float u = (fx - fy) * 0.70710678f;
                        float v = (fx + fy) * 0.70710678f;
                        bool inPencil = false;
                        if (u >= -3.2f && u <= 5.2f && std::fabs(v) <= 2.1f) {
                            bool border = (std::fabs(v) >= 1.0f) || (u >= 4.1f) || (std::fabs(u - 2.4f) <= 0.55f) || (std::fabs(u + 3.0f) <= 0.5f);
                            if (border) inPencil = true;
                        }
                        if (u >= -6.2f && u < -3.2f) {
                            float maxV = ((u + 6.2f) / 3.0f) * 2.1f;
                            if (std::fabs(v) <= maxV && (std::fabs(v) >= maxV - 1.1f || u <= -4.8f)) {
                                inPencil = true;
                            }
                        }
                        if (inPencil) pHits++;
                    }
                }
                if (pHits > 0) {
                    pImg.setPixel(px, py, sf::Color(51, 65, 85, static_cast<sf::Uint8>((pHits * 255) / 16)));
                }
            }
        }
        pencilTex.loadFromImage(pImg);
        pencilTex.setSmooth(true);
        ready = true;
    }
    return pencilTex;
}

const sf::Texture& Theme::getActionTrashTexture() {
    static sf::Texture trashTex;
    static bool ready = false;
    if (!ready) {
        const int icS = 26;
        sf::Image tImg;
        tImg.create(icS, icS, sf::Color(0, 0, 0, 0));

        auto distSeg = [](float px, float py, float ax, float ay, float bx, float by) -> float {
            float vx = bx - ax, vy = by - ay;
            float wx = px - ax, wy = py - ay;
            float c1 = vx * wx + vy * wy;
            if (c1 <= 0.f) return std::sqrt(wx * wx + wy * wy);
            float c2 = vx * vx + vy * vy;
            if (c2 <= c1) return std::sqrt((px - bx) * (px - bx) + (py - by) * (py - by));
            float b = c1 / c2;
            float pbx = ax + b * vx, pby = ay + b * vy;
            return std::sqrt((px - pbx) * (px - pbx) + (py - pby) * (py - pby));
        };

        for (int py = 0; py < icS; ++py) {
            for (int px = 0; px < icS; ++px) {
                int tHits = 0;
                for (int sy = 0; sy < 4; ++sy) {
                    for (int sx = 0; sx < 4; ++sx) {
                        float fx = (px + (sx + 0.5f) * 0.25f) - icS * 0.5f;
                        float fy = (py + (sy + 0.5f) * 0.25f) - icS * 0.5f;

                        bool inTrash = false;
                        if (distSeg(fx, fy, -5.8f, -4.6f, 5.8f, -4.6f) <= 0.75f) inTrash = true;
                        if (fy >= -7.0f && fy <= -4.6f && std::fabs(fx) <= 2.4f) {
                            if (fy <= -5.8f || std::fabs(fx) >= 1.25f) inTrash = true;
                        }
                        if (distSeg(fx, fy, -4.5f, -4.2f, -3.8f, 6.2f) <= 0.7f) inTrash = true;
                        if (distSeg(fx, fy,  4.5f, -4.2f,  3.8f, 6.2f) <= 0.7f) inTrash = true;
                        if (distSeg(fx, fy, -3.8f,  6.2f,  3.8f, 6.2f) <= 0.7f) inTrash = true;
                        if (distSeg(fx, fy, -1.5f, -1.8f, -1.3f, 3.8f) <= 0.6f) inTrash = true;
                        if (distSeg(fx, fy,  1.5f, -1.8f,  1.3f, 3.8f) <= 0.6f) inTrash = true;

                        if (inTrash) tHits++;
                    }
                }
                if (tHits > 0) {
                    tImg.setPixel(px, py, sf::Color(220, 38, 38, static_cast<sf::Uint8>((tHits * 255) / 16)));
                }
            }
        }
        trashTex.loadFromImage(tImg);
        trashTex.setSmooth(true);
        ready = true;
    }
    return trashTex;
}

} // namespace UI


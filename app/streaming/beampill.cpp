#include "beampill.h"
#include "beamdraw.h"

#include <string>

using namespace BeamDraw;
using BeamMenu::Layout;

namespace BeamPill {

namespace {

const char* const k_StatsChoices[BeamMenu::StatsChoices] = { "Off", "Basic", "Standard", "Advanced" };
const char* const k_Keys[] = { "Ctrl", "Alt", "Shift", "B" };

struct Ctx {
    SDL_Surface* s;
    const View& v;
    const Fonts& f;
    int ox, oy;             // subtracted from layout rects (panel content is drawn on its own surface)

    int px(float value) const { return (int)(value * v.scale + 0.5f); }
    SDL_Rect at(SDL_Rect r) const { return { r.x - ox, r.y - oy, r.w, r.h }; }
};

float clamp01(float t)
{
    return SDL_max(0.0f, SDL_min(1.0f, t));
}

int textWidth(TTF_Font* font, const char* text)
{
    int w = 0, h;
    if (font != nullptr && text != nullptr && text[0] != 0) {
        TTF_SizeUTF8(font, text, &w, &h);
    }
    return w;
}

// `text` cut to fit `maxWidth`, with an ellipsis when it was cut
std::string fitText(TTF_Font* font, const char* text, int maxWidth)
{
    std::string out = text != nullptr ? text : "";
    if (textWidth(font, out.c_str()) <= maxWidth) {
        return out;
    }
    while (!out.empty()) {
        // Drop one UTF-8 character
        size_t cut = out.size() - 1;
        while (cut > 0 && ((unsigned char)out[cut] & 0xC0) == 0x80) {
            cut--;
        }
        out.resize(cut);
        if (textWidth(font, (out + "\u2026").c_str()) <= maxWidth) {
            return out + "\u2026";
        }
    }
    return out;
}

SDL_Rect lerpRect(SDL_Rect a, SDL_Rect b, float t)
{
    auto l = [t](int x, int y) { return (int)(x + (y - x) * t + 0.5f); };
    return { l(a.x, b.x), l(a.y, b.y), l(a.w, b.w), l(a.h, b.h) };
}

SDL_Color surfaceColor()
{
    SDL_Color c = k_PanelBackground;
    c.a = 248;
    return c;
}

// The theme's darkest colour, for tracks and keycaps
SDL_Color wellColor()
{
    SDL_Color c = k_PillBackground;
    c.a = 255;
    return c;
}

SDL_Color hairline()
{
    return withAlpha(k_Text, 0.09f);
}

SDL_Color healthColor(int health)
{
    return health == BeamMenu::HealthOk ? k_Accent : k_Warning;
}

const char* healthLabel(int health)
{
    switch (health) {
    case BeamMenu::HealthNetwork: return "Dropping frames";
    case BeamMenu::HealthDecode: return "This computer can't keep up";
    case BeamMenu::HealthHostEncode: return "The PC is slow to encode";
    default: return "Connection good";
    }
}

// A card: shadow, hairline border, surface fill
void card(SDL_Surface* s, SDL_Rect r, float radius, float scale, float opacity, SDL_Color border)
{
    fillShadow(s, r, radius, 18 * scale, (int)(5 * scale + 0.5f), 0.5f * opacity);
    fillRoundedRect(s, r, radius, withAlpha(border, opacity));
    fillRoundedRect(s, { r.x + 1, r.y + 1, r.w - 2, r.h - 2 }, SDL_max(0.0f, radius - 1),
                    withAlpha(surfaceColor(), opacity));
}

// Signal bars, bottom-aligned at `bottom`
void bars(SDL_Surface* s, int x, int bottom, int barW, int gap, const int heights[3], int lit, SDL_Color on, float opacity)
{
    SDL_Color off = withAlpha(k_Text, 0.25f * opacity);
    for (int i = 0; i < 3; i++) {
        SDL_Rect r = { x + i * (barW + gap), bottom - heights[i], barW, heights[i] };
        fillRoundedRect(s, r, 1.0f, i < lit ? withAlpha(on, opacity) : off);
    }
}

int litBars(int health)
{
    return health == BeamMenu::HealthOk ? 3 : 2;
}

enum Icon { IconFullScreen, IconMinimize, IconPaste, IconStop, IconMouse, IconClose, IconWarning, IconInfo };

// Icons on an 18-unit grid, like their SVGs in the mockup
void icon(SDL_Surface* s, int kind, float x, float y, float size, SDL_Color c)
{
    float k = size / 18.0f;
    float w = 1.6f * k;
    auto line = [&](float x0, float y0, float x1, float y1) {
        drawLine(s, x + x0 * k, y + y0 * k, x + x1 * k, y + y1 * k, w, c);
    };
    auto box = [&](float bx, float by, float bw, float bh, float r) {
        strokeRoundedRect(s, { x + bx * k - w / 2, y + by * k - w / 2, bw * k + w, bh * k + w }, r * k + w / 2, w, c);
    };
    switch (kind) {
    case IconFullScreen:
        line(3, 7, 3, 3); line(3, 3, 7, 3);
        line(15, 7, 15, 3); line(15, 3, 11, 3);
        line(3, 11, 3, 15); line(3, 15, 7, 15);
        line(15, 11, 15, 15); line(15, 15, 11, 15);
        break;
    case IconMinimize:
        line(4, 12, 14, 12);
        break;
    case IconPaste:
        box(4, 3.5f, 10, 12, 2);
        fillRoundedRect(s, { (int)(x + 6.5f * k), (int)(y + 2 * k), (int)(5 * k + 0.5f), (int)(3 * k + 0.5f) }, k, c);
        break;
    case IconStop:
        fillRoundedRect(s, { (int)(x + 5 * k), (int)(y + 5 * k), (int)(8 * k + 0.5f), (int)(8 * k + 0.5f) }, 1.5f * k, c);
        break;
    case IconMouse:
        box(5, 2.5f, 8, 13, 4);
        line(9, 5, 9, 8);
        break;
    case IconClose:
        line(4.5f, 4.5f, 13.5f, 13.5f); line(13.5f, 4.5f, 4.5f, 13.5f);
        break;
    case IconWarning:
        line(9, 2.5f, 16, 15); line(16, 15, 2, 15); line(2, 15, 9, 2.5f);
        line(9, 7.5f, 9, 10.5f);
        fillRoundedRect(s, { (int)(x + 8.1f * k), (int)(y + 12.2f * k), (int)(1.8f * k + 0.5f), (int)(1.8f * k + 0.5f) }, k, c);
        break;
    case IconInfo:
        box(2, 2, 14, 14, 7);
        line(9, 8.5f, 9, 12.5f);
        fillRoundedRect(s, { (int)(x + 8.1f * k), (int)(y + 5 * k), (int)(1.8f * k + 0.5f), (int)(1.8f * k + 0.5f) }, k, c);
        break;
    }
}

void drawPill(const Ctx& c, const Layout& layout)
{
    const View& v = c.v;
    float lit = SDL_max(v.lit, v.open > 0 ? 1.0f : 0.0f);
    SDL_Color health = healthColor(v.health);

    // The tab hangs from the top edge: its top corners are off the surface
    SDL_Rect tab = layout.handle;
    tab.y -= c.px(8);
    tab.h += c.px(8);
    SDL_Rect r = lerpRect(tab, layout.pill, lit);
    float radius = c.px(7) + (layout.pill.h / 2.0f - c.px(7)) * lit;

    if (lit > 0) {
        fillShadow(c.s, r, radius, 16 * v.scale, c.px(4), 0.45f * lit);
    }
    SDL_Color tabColor = { 10, 12, 10, 158 };
    SDL_Color fill = mix(tabColor, surfaceColor(), lit);
    SDL_Color border = (v.open > 0 || v.dragging) ? mix(k_Border, k_Accent, 0.45f) : withAlpha(mix(surfaceColor(), k_Text, 0.12f), 1.0f);
    fillRoundedRect(c.s, r, radius, withAlpha(border, lit));
    fillRoundedRect(c.s, { r.x + 1, r.y + 1, r.w - 2, r.h - 2 }, SDL_max(0.0f, radius - 1), fill);

    // Idle: the bars
    float barsAlpha = clamp01(1.0f - lit * 2.5f);
    if (barsAlpha > 0) {
        const int heights[3] = { c.px(4), c.px(7), c.px(10) };
        int barW = c.px(4), gap = c.px(3);
        int x = r.x + (r.w - (3 * barW + 2 * gap)) / 2;
        bars(c.s, x, r.y + r.h - c.px(3), barW, gap, heights, litBars(v.health), health, barsAlpha);
    }

    // Lit: dot, name, ping
    float textAlpha = clamp01(lit * 2.0f - 1.0f);
    if (textAlpha > 0) {
        const SDL_Rect& p = layout.pill;
        int dot = c.px(8);
        int dotX = p.x + c.px(12), dotY = p.y + (p.h - dot) / 2;
        fillRoundedRect(c.s, { dotX - c.px(3), dotY - c.px(3), dot + c.px(6), dot + c.px(6) }, dot / 2.0f + c.px(3),
                        withAlpha(health, 0.22f * textAlpha));
        fillRoundedRect(c.s, { dotX, dotY, dot, dot }, dot / 2.0f, withAlpha(health, textAlpha));
        int x = dotX + dot + c.px(9);
        std::string name = fitText(c.f.title, v.hostName, c.px(200));
        x += drawText(c.s, c.f.title, name.c_str(), withAlpha(k_Text, textAlpha), x, p.y, p.h, -1);
        if (v.pingMs >= 0) {
            char ping[16];
            SDL_snprintf(ping, sizeof(ping), "%d ms", v.pingMs);
            drawText(c.s, c.f.body, ping, withAlpha(k_TextDim, textAlpha), x + c.px(9), p.y, p.h, -1);
        }
    }
}

void drawSwitch(const Ctx& c, SDL_Rect row, bool on, bool enabled)
{
    int w = c.px(34), h = c.px(20);
    SDL_Rect track = { row.x + row.w - c.px(8) - w, row.y + (row.h - h) / 2, w, h };
    float a = enabled ? 1.0f : 0.4f;
    fillRoundedRect(c.s, track, h / 2.0f, on ? withAlpha(k_Accent, a) : withAlpha(k_Text, 0.16f * a));
    int knob = c.px(14), inset = c.px(3);
    SDL_Rect k = { on ? track.x + w - inset - knob : track.x + inset, track.y + inset, knob, knob };
    fillRoundedRect(c.s, k, knob / 2.0f, on ? withAlpha(k_OnAccent, a) : withAlpha(mix(k_Text, k_TextDim, 0.1f), a));
}

void drawChoices(const Ctx& c, const SDL_Rect* choices, int count, const char* const* labels, int selected, int hoverBase)
{
    if (count <= 0) {
        return;
    }
    SDL_Rect first = c.at(choices[0]), last = c.at(choices[count - 1]);
    SDL_Rect track = { first.x - c.px(2), first.y - c.px(2), last.x + last.w - first.x + c.px(4), first.h + c.px(4) };
    fillRoundedRect(c.s, track, c.px(8), wellColor());
    for (int i = 0; i < count; i++) {
        SDL_Rect r = c.at(choices[i]);
        bool on = i == selected;
        bool hover = c.v.hovered == hoverBase + i;
        if (on) {
            fillRoundedRect(c.s, r, c.px(6), hairline());
            fillRoundedRect(c.s, { r.x + 1, r.y + 1, r.w - 2, r.h - 2 }, c.px(6) - 1, k_RowHover);
        }
        else if (hover) {
            fillRoundedRect(c.s, r, c.px(6), withAlpha(k_RowHover, 0.5f));
        }
        char number[4];
        const char* label = labels != nullptr ? labels[i] : number;
        if (labels == nullptr) {
            SDL_snprintf(number, sizeof(number), "%d", i + 1);
        }
        drawText(c.s, c.f.small, label, on || hover ? k_Text : k_TextDim, r.x + r.w / 2, r.y, r.h, 0);
    }
}

void drawPanelContent(const Ctx& c, const Layout& layout)
{
    const View& v = c.v;

    // Header: health, then what's streaming
    SDL_Rect header = c.at(layout.header);
    SDL_Color health = healthColor(v.health);
    const int heights[3] = { c.px(4), c.px(7), c.px(11) };
    bars(c.s, header.x + c.px(2), header.y + c.px(14), c.px(3), c.px(2), heights, litBars(v.health), health, 1.0f);
    drawText(c.s, c.f.title, healthLabel(v.health), health, header.x + c.px(20), header.y, c.px(18), -1);
    int x = header.x + c.px(20);
    int metaY = header.y + c.px(21), metaH = c.px(17);
    if (v.haveStats) {
        char resolution[32], rate[24];
        SDL_snprintf(resolution, sizeof(resolution), "%dp %d fps", v.videoHeight, v.fps);
        SDL_snprintf(rate, sizeof(rate), "%.0f Mbps", v.mbps);
        for (const char* part : { (const char*)resolution, v.codec, (const char*)rate }) {
            int w = drawText(c.s, c.f.small, part, k_TextDim, x, metaY, metaH, -1);
            if (w > 0) {
                x += w + c.px(12);
            }
        }
    }
    else {
        drawText(c.s, c.f.small, "Waiting for the first stats", k_TextDim, x, metaY, metaH, -1);
    }

    // Tiles
    for (int row = 0; row < BeamMenu::RowCount; row++) {
        if (!BeamMenu::isTile(row)) {
            continue;
        }
        SDL_Rect r = c.at(layout.rows[row]);
        bool enabled = v.enabled[row];
        bool hover = enabled && v.hovered == row;
        bool on = row == BeamMenu::RowFullScreen && v.fullScreen;
        SDL_Color bg = on ? (hover ? mix(k_Accent, k_Text, 0.15f) : k_Accent)
                          : (hover ? mix(k_RowHover, k_Accent, 0.16f) : k_RowHover);
        SDL_Color fg = !enabled ? k_TextDim : on ? k_OnAccent : hover ? k_Accent : k_Text;
        fillRoundedRect(c.s, r, c.px(10), bg);

        int kind = IconFullScreen;
        const char* label = "Fullscreen";
        if (row == BeamMenu::RowMinimize) {
            kind = IconMinimize;
            label = "Minimize";
        }
        else if (row == BeamMenu::RowPaste) {
            kind = v.pasting ? IconStop : IconPaste;
            label = v.pasting ? "Stop paste" : "Paste";
        }
        else if (row == BeamMenu::RowReleaseMouse) {
            kind = IconMouse;
            label = v.captured ? "Free mouse" : "Capture";
        }
        float size = 18 * v.scale;
        icon(c.s, kind, r.x + (r.w - size) / 2.0f, r.y + c.px(11), size, fg);
        drawText(c.s, c.f.small, label, on ? k_OnAccent : enabled ? k_Text : k_TextDim,
                 r.x + r.w / 2, r.y + c.px(35), c.px(16), 0);
    }

    // Rows
    const int rows[] = { BeamMenu::RowLocalCursor, BeamMenu::RowImmersion, BeamMenu::RowScreen, BeamMenu::RowStats };
    bool firstRow = true;
    for (int row : rows) {
        if (layout.rows[row].w <= 0) {
            continue;
        }
        SDL_Rect r = c.at(layout.rows[row]);
        bool enabled = v.enabled[row];
        bool isSwitch = row == BeamMenu::RowLocalCursor || row == BeamMenu::RowImmersion;
        if (!firstRow) {
            SDL_Rect line = { r.x + c.px(10), r.y, r.w - c.px(20), SDL_max(1, c.px(1)) };
            fillRoundedRect(c.s, line, 0, hairline());
        }
        firstRow = false;
        if (isSwitch && enabled && v.hovered == row) {
            fillRoundedRect(c.s, r, c.px(8), withAlpha(k_RowHover, 0.75f));
        }
        const char* label = row == BeamMenu::RowLocalCursor ? "Instant cursor"
                          : row == BeamMenu::RowImmersion ? "Send shortcuts to PC"
                          : row == BeamMenu::RowScreen ? "Screen" : "Stats";
        drawText(c.s, c.f.body, label, enabled ? k_Text : k_TextDim, r.x + c.px(10), r.y, r.h, -1);
        if (row == BeamMenu::RowLocalCursor) {
            drawSwitch(c, r, v.localCursor, enabled);
        }
        else if (row == BeamMenu::RowImmersion) {
            drawSwitch(c, r, v.immersion, enabled);
        }
        else if (row == BeamMenu::RowScreen) {
            drawChoices(c, layout.screenChips, layout.screens, nullptr, v.currentScreen, BeamMenu::HitScreenChip);
        }
        else {
            drawChoices(c, layout.statsChoices, BeamMenu::StatsChoices, k_StatsChoices, v.statsLevel,
                        BeamMenu::HitStatsChoice);
        }
    }

    // Footer: Disconnect, and the menu's shortcut
    SDL_Rect d = c.at(layout.rows[BeamMenu::RowDisconnect]);
    bool hover = v.hovered == BeamMenu::RowDisconnect;
    fillRoundedRect(c.s, d, c.px(9), withAlpha(k_Danger, hover ? 0.28f : 0.14f));
    float size = 15 * v.scale;
    icon(c.s, IconClose, d.x + c.px(13), d.y + (d.h - size) / 2.0f, size, k_Danger);
    drawText(c.s, c.f.title, "Disconnect", k_Danger, d.x + c.px(35), d.y, d.h, -1);

    SDL_Rect keys = c.at(layout.keys);
    int kx = keys.x;
    kx += drawText(c.s, c.f.small, "Menu", k_TextDim, kx, keys.y, keys.h, -1) + c.px(8);
    int capH = c.px(20);
    for (const char* key : k_Keys) {
        int w = textWidth(c.f.tiny, key) + c.px(10);
        SDL_Rect cap = { kx, keys.y + (keys.h - capH) / 2, w, capH };
        fillRoundedRect(c.s, cap, c.px(4), hairline());
        fillRoundedRect(c.s, { cap.x + 1, cap.y + 1, cap.w - 2, cap.h - 2 }, c.px(4) - 1,
                        wellColor());
        drawText(c.s, c.f.tiny, key, k_TextDim, cap.x + cap.w / 2, cap.y, cap.h, 0);
        kx += w + c.px(3);
    }
}

void drawNotice(const Ctx& c, const Layout& layout)
{
    const View& v = c.v;
    SDL_Rect r = layout.notice;
    card(c.s, r, c.px(12), v.scale, 1.0f, mix(surfaceColor(), k_Text, 0.12f));
    float size = 18 * v.scale;
    bool detail = v.noticeDetail != nullptr && v.noticeDetail[0] != 0;
    float iconY = detail ? r.y + c.px(10) : r.y + (r.h - size) / 2.0f;
    icon(c.s, v.noticeWarning ? IconWarning : IconInfo, r.x + c.px(12), iconY, size,
         v.noticeWarning ? k_Warning : k_Accent);
    int x = r.x + c.px(40);
    if (detail) {
        drawText(c.s, c.f.title, v.noticeTitle, k_Text, x, r.y + c.px(8), c.px(20), -1);
        drawText(c.s, c.f.small, v.noticeDetail, k_TextDim, x, r.y + c.px(28), c.px(17), -1);
    }
    else {
        drawText(c.s, c.f.title, v.noticeTitle, k_Text, x, r.y, r.h, -1);
    }
}

}

void measure(const View& view, const Fonts& fonts, BeamMenu::LayoutInput* in)
{
    auto px = [&view](float v) { return (int)(v * view.scale + 0.5f); };
    in->scale = view.scale;
    in->screens = view.screens;

    int name = SDL_min(px(200), textWidth(fonts.title, view.hostName));
    char ping[16];
    SDL_snprintf(ping, sizeof(ping), "%d ms", SDL_max(0, view.pingMs));
    in->pillWidth = px(12) + px(8) + px(9) + name + (view.pingMs >= 0 ? px(9) + textWidth(fonts.body, ping) : 0) + px(14);

    for (int i = 0; i < BeamMenu::StatsChoices; i++) {
        in->statsChoiceWidths[i] = textWidth(fonts.small, k_StatsChoices[i]) + px(18);
    }
    in->screenChoiceWidth = textWidth(fonts.small, view.screens >= 10 ? "12" : "8") + px(18);
    in->disconnectWidth = px(35) + textWidth(fonts.title, "Disconnect") + px(14);
    int keys = textWidth(fonts.small, "Menu") + px(8);
    for (const char* key : k_Keys) {
        keys += textWidth(fonts.tiny, key) + px(10) + px(3);
    }
    in->keysWidth = keys - px(3);

    in->noticeWidth = in->noticeHeight = 0;
    if (view.notice && fonts.title != nullptr) {
        bool detail = view.noticeDetail != nullptr && view.noticeDetail[0] != 0;
        int text = SDL_max(textWidth(fonts.title, view.noticeTitle), detail ? textWidth(fonts.small, view.noticeDetail) : 0);
        in->noticeWidth = SDL_min(px(600), px(40) + text + px(16));
        in->noticeHeight = detail ? px(54) : px(38);
    }
}

SDL_Surface* render(const View& view, const Fonts& fonts, const Layout& layout)
{
    if (layout.width <= 0 || layout.height <= 0) {
        return nullptr;
    }
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, layout.width, layout.height, 32, SDL_PIXELFORMAT_ARGB8888);
    if (surface == nullptr) {
        return nullptr;
    }
    SDL_FillRect(surface, nullptr, 0);
    Ctx c = { surface, view, fonts, 0, 0 };

    float open = clamp01(view.open);
    if (open > 0 && layout.panel.w > 0) {
        // The panel grows out of the pill; its content fades in once it has room
        SDL_Rect start = layout.pill;
        start.y += layout.pill.h / 2;
        start.h = layout.pill.h / 2;
        // Out to full width first, then down
        SDL_Rect wide = lerpRect(start, layout.panel, clamp01(open * 1.6f));
        SDL_Rect tall = lerpRect(start, layout.panel, open);
        SDL_Rect r = { wide.x, tall.y, wide.w, tall.h };
        float radius = start.h / 2.0f + (c.px(14) - start.h / 2.0f) * open;
        card(surface, r, radius, view.scale, clamp01(open * 3.0f), mix(surfaceColor(), k_Text, 0.12f));

        float contentAlpha = clamp01((open - 0.7f) / 0.3f);
        if (contentAlpha > 0) {
            SDL_Surface* content = SDL_CreateRGBSurfaceWithFormat(0, layout.panel.w, layout.panel.h, 32,
                                                                  SDL_PIXELFORMAT_ARGB8888);
            if (content != nullptr) {
                SDL_FillRect(content, nullptr, 0);
                Ctx cc = { content, view, fonts, layout.panel.x, layout.panel.y };
                drawPanelContent(cc, layout);
                SDL_SetSurfaceBlendMode(content, SDL_BLENDMODE_BLEND);
                SDL_SetSurfaceAlphaMod(content, (Uint8)(contentAlpha * 255 + 0.5f));
                SDL_Rect dst = { layout.panel.x, layout.panel.y - (int)((1.0f - contentAlpha) * c.px(8)), 0, 0 };
                SDL_Rect clip = { r.x + 1, r.y + 1, r.w - 2, r.h - 2 };
                SDL_SetClipRect(surface, &clip);
                SDL_BlitSurface(content, nullptr, surface, &dst);
                SDL_SetClipRect(surface, nullptr);
                SDL_FreeSurface(content);
            }
        }
    }

    if (!view.pillHidden) {
        drawPill(c, layout);
    }

    if (layout.notice.w > 0 && open <= 0) {
        drawNotice(c, layout);
    }
    return surface;
}

}

#include "beamdraw.h"

#include <cctype>
#include <cstdlib>
#include <cstring>

namespace BeamDraw {

SDL_Color k_PillBackground = {0x14, 0x14, 0x14, 0xEB};
SDL_Color k_PanelBackground = {0x1B, 0x1B, 0x1B, 0xF2};
SDL_Color k_Border = {0x2E, 0x2E, 0x2E, 0xFF};
SDL_Color k_RowHover = {0x2A, 0x2A, 0x2A, 0xFF};
SDL_Color k_Accent = {0x9A, 0xE6, 0x00, 0xFF};
SDL_Color k_OnAccent = {0x1B, 0x1B, 0x1B, 0xFF};
SDL_Color k_Text = {0xE8, 0xE8, 0xE8, 0xFF};
SDL_Color k_TextDim = {0x80, 0x80, 0x80, 0xFF};
SDL_Color k_Danger = {0xFF, 0x6B, 0x6B, 0xFF};
SDL_Color k_Handle = {0x9A, 0xE6, 0x00, 0xC0};
SDL_Color k_Warning = {0xF5, 0xC2, 0x11, 0xFF};

namespace {

Uint8 hexDigit(char c)
{
    if (c >= '0' && c <= '9') return (Uint8)(c - '0');
    if (c >= 'a' && c <= 'f') return (Uint8)(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return (Uint8)(c - 'A' + 10);
    return 0xFF;
}

bool parseHexColor(const char* value, Uint8* r, Uint8* g, Uint8* b)
{
    if (value == nullptr || value[0] != '#' || std::strlen(value) != 7) {
        return false;
    }
    Uint8 out[3];
    for (int i = 0; i < 3; i++) {
        Uint8 hi = hexDigit(value[1 + i * 2]);
        Uint8 lo = hexDigit(value[2 + i * 2]);
        if (hi == 0xFF || lo == 0xFF) {
            return false;
        }
        out[i] = (Uint8)((hi << 4) | lo);
    }
    *r = out[0];
    *g = out[1];
    *b = out[2];
    return true;
}

bool applyEnvColor(const char* name, SDL_Color& target)
{
    Uint8 r, g, b;
    if (!parseHexColor(std::getenv(name), &r, &g, &b)) {
        return false;
    }
    target.r = r;
    target.g = g;
    target.b = b;
    return true;
}

}

void applyBeamThemeEnv()
{
    bool themed = false;
    themed |= applyEnvColor("BEAM_COLOR_BG", k_PillBackground);
    themed |= applyEnvColor("BEAM_COLOR_SURFACE", k_PanelBackground);
    themed |= applyEnvColor("BEAM_COLOR_RAISED", k_RowHover);
    themed |= applyEnvColor("BEAM_COLOR_INK", k_Text);
    themed |= applyEnvColor("BEAM_COLOR_MUTED", k_TextDim);
    themed |= applyEnvColor("BEAM_COLOR_WARN", k_Warning);
    themed |= applyEnvColor("BEAM_COLOR_ERROR", k_Danger);
    themed |= applyEnvColor("BEAM_COLOR_ACCENT", k_Accent);
    themed |= applyEnvColor("BEAM_COLOR_ON_ACCENT", k_OnAccent);

    // Preserve the original translucent alphas and fixed-opacity companions
    k_PillBackground.a = 0xEB;
    k_PanelBackground.a = 0xF2;
    k_RowHover.a = 0xFF;
    k_Accent.a = 0xFF;
    k_OnAccent.a = 0xFF;
    k_Text.a = 0xFF;
    k_TextDim.a = 0xFF;
    k_Danger.a = 0xFF;
    k_Warning.a = 0xFF;
    k_Handle.r = k_Accent.r;
    k_Handle.g = k_Accent.g;
    k_Handle.b = k_Accent.b;
    k_Handle.a = 0xC0;

    if (themed) {
        // Subtle opaque border: ink at ~13% over surface
        const float t = 0.13f;
        k_Border.r = (Uint8)(k_PanelBackground.r * (1.0f - t) + k_Text.r * t + 0.5f);
        k_Border.g = (Uint8)(k_PanelBackground.g * (1.0f - t) + k_Text.g * t + 0.5f);
        k_Border.b = (Uint8)(k_PanelBackground.b * (1.0f - t) + k_Text.b * t + 0.5f);
        k_Border.a = 0xFF;
    }
    else {
        k_Border = {0x2E, 0x2E, 0x2E, 0xFF};
    }
}

const char* const k_FontCandidates[] = {
    "/usr/share/fonts/truetype/ubuntu/Ubuntu-M.ttf",
    "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf",
    "/usr/share/fonts/opentype/cantarell/Cantarell-VF.otf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/TTF/DejaVuSans.ttf",
};

const char* const k_RegularFontCandidates[] = {
    "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf",
    "/usr/share/fonts/opentype/cantarell/Cantarell-VF.otf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/TTF/DejaVuSans.ttf",
};

const char* const k_MonoFontCandidates[] = {
    "/usr/share/fonts/truetype/ubuntu/UbuntuMono-B.ttf",
    "/usr/share/fonts/truetype/ubuntu/UbuntuSansMono[wght].ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
    "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
    "/usr/share/fonts/truetype/ubuntu/Ubuntu-M.ttf",
};

namespace {

inline Uint8 blendChannel(Uint8 src, Uint8 dst, float srcA, float dstA, float outA)
{
    if (outA <= 0.0f) {
        return 0;
    }
    return (Uint8)((src * srcA + dst * dstA * (1.0f - srcA)) / outA + 0.5f);
}

// Straight-alpha "over" of a single pixel into an ARGB8888 surface
void blendPixel(SDL_Surface* surface, int x, int y, SDL_Color color, float coverage)
{
    if (x < 0 || y < 0 || x >= surface->w || y >= surface->h || coverage <= 0.0f) {
        return;
    }

    Uint32* pixel = (Uint32*)((Uint8*)surface->pixels + y * surface->pitch) + x;
    float srcA = (color.a / 255.0f) * SDL_min(coverage, 1.0f);
    float dstA = ((*pixel >> 24) & 0xFF) / 255.0f;
    float outA = srcA + dstA * (1.0f - srcA);

    Uint8 r = blendChannel(color.r, (*pixel >> 16) & 0xFF, srcA, dstA, outA);
    Uint8 g = blendChannel(color.g, (*pixel >> 8) & 0xFF, srcA, dstA, outA);
    Uint8 b = blendChannel(color.b, *pixel & 0xFF, srcA, dstA, outA);
    *pixel = ((Uint32)(outA * 255.0f + 0.5f) << 24) | (r << 16) | (g << 8) | b;
}

}

// Anti-aliased filled rounded rectangle
void fillRoundedRect(SDL_Surface* surface, SDL_Rect rect, float radius, SDL_Color color)
{
    radius = SDL_min(radius, SDL_min(rect.w, rect.h) / 2.0f);

    for (int y = rect.y; y < rect.y + rect.h; y++) {
        for (int x = rect.x; x < rect.x + rect.w; x++) {
            // Distance from the pixel center to the nearest corner circle center
            float px = x + 0.5f, py = y + 0.5f;
            float cx = SDL_max(rect.x + radius, SDL_min(px, rect.x + rect.w - radius));
            float cy = SDL_max(rect.y + radius, SDL_min(py, rect.y + rect.h - radius));
            float dist = SDL_sqrtf((px - cx) * (px - cx) + (py - cy) * (py - cy));
            blendPixel(surface, x, y, color, radius + 0.5f - dist);
        }
    }
}

namespace {

// Signed distance from a point to a rounded box (negative inside)
float roundedBoxDistance(float px, float py, float x, float y, float w, float h, float radius)
{
    float hw = w / 2.0f, hh = h / 2.0f;
    radius = SDL_min(radius, SDL_min(hw, hh));
    float qx = SDL_fabsf(px - (x + hw)) - (hw - radius);
    float qy = SDL_fabsf(py - (y + hh)) - (hh - radius);
    float ox = SDL_max(qx, 0.0f), oy = SDL_max(qy, 0.0f);
    return SDL_sqrtf(ox * ox + oy * oy) + SDL_min(SDL_max(qx, qy), 0.0f) - radius;
}

float clamp01(float v)
{
    return SDL_max(0.0f, SDL_min(1.0f, v));
}

}

void fillShadow(SDL_Surface* surface, SDL_Rect rect, float radius, float blur, int offsetY, float opacity)
{
    int reach = (int)SDL_ceilf(blur);
    int y0 = SDL_max(0, rect.y + offsetY - reach), y1 = SDL_min(surface->h, rect.y + offsetY + rect.h + reach);
    int x0 = SDL_max(0, rect.x - reach), x1 = SDL_min(surface->w, rect.x + rect.w + reach);
    SDL_Color black = { 0, 0, 0, 255 };
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            if (roundedBoxDistance(x + 0.5f, y + 0.5f, (float)rect.x, (float)rect.y,
                                   (float)rect.w, (float)rect.h, radius) < -1.0f) {
                continue;   // under the card itself
            }
            float d = roundedBoxDistance(x + 0.5f, y + 0.5f, (float)rect.x, (float)(rect.y + offsetY),
                                         (float)rect.w, (float)rect.h, radius);
            // Smooth falloff, roughly a gaussian's tail
            float t = clamp01(1.0f - SDL_max(0.0f, d + 1.0f) / blur);
            blendPixel(surface, x, y, black, opacity * t * t);
        }
    }
}

void strokeRoundedRect(SDL_Surface* surface, SDL_FRect rect, float radius, float width, SDL_Color color)
{
    int y0 = SDL_max(0, (int)rect.y - 1), y1 = SDL_min(surface->h, (int)SDL_ceilf(rect.y + rect.h) + 1);
    int x0 = SDL_max(0, (int)rect.x - 1), x1 = SDL_min(surface->w, (int)SDL_ceilf(rect.x + rect.w) + 1);
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            float d = roundedBoxDistance(x + 0.5f, y + 0.5f, rect.x, rect.y, rect.w, rect.h, radius);
            float coverage = clamp01(0.5f - d) * clamp01(0.5f + d + width);
            blendPixel(surface, x, y, color, coverage);
        }
    }
}

void drawLine(SDL_Surface* surface, float x0, float y0, float x1, float y1, float width, SDL_Color color)
{
    float r = width / 2.0f;
    int bx0 = SDL_max(0, (int)(SDL_min(x0, x1) - r) - 1), bx1 = SDL_min(surface->w, (int)(SDL_max(x0, x1) + r) + 2);
    int by0 = SDL_max(0, (int)(SDL_min(y0, y1) - r) - 1), by1 = SDL_min(surface->h, (int)(SDL_max(y0, y1) + r) + 2);
    float dx = x1 - x0, dy = y1 - y0;
    float len2 = dx * dx + dy * dy;
    for (int y = by0; y < by1; y++) {
        for (int x = bx0; x < bx1; x++) {
            float px = x + 0.5f - x0, py = y + 0.5f - y0;
            float t = len2 > 0 ? clamp01((px * dx + py * dy) / len2) : 0.0f;
            float ex = px - t * dx, ey = py - t * dy;
            float d = SDL_sqrtf(ex * ex + ey * ey) - r;
            blendPixel(surface, x, y, color, clamp01(0.5f - d));
        }
    }
}

SDL_Color withAlpha(SDL_Color color, float opacity)
{
    color.a = (Uint8)(color.a * clamp01(opacity) + 0.5f);
    return color;
}

SDL_Color mix(SDL_Color a, SDL_Color b, float t)
{
    t = clamp01(t);
    return { (Uint8)(a.r + (b.r - a.r) * t + 0.5f), (Uint8)(a.g + (b.g - a.g) * t + 0.5f),
             (Uint8)(a.b + (b.b - a.b) * t + 0.5f), (Uint8)(a.a + (b.a - a.a) * t + 0.5f) };
}

// Background plus a 1px border
void fillRoundedPanel(SDL_Surface* surface, SDL_Rect rect, float radius, SDL_Color background, int borderWidth)
{
    fillRoundedRect(surface, rect, radius, k_Border);
    SDL_Rect inner = { rect.x + borderWidth, rect.y + borderWidth, rect.w - 2 * borderWidth, rect.h - 2 * borderWidth };

    // The inner fill replaces rather than blends so translucency is preserved
    SDL_Rect bounds = { 0, 0, surface->w, surface->h }, clear;
    if (!SDL_IntersectRect(&inner, &bounds, &clear)) {
        return;
    }
    for (int y = clear.y; y < clear.y + clear.h; y++) {
        Uint32* row = (Uint32*)((Uint8*)surface->pixels + y * surface->pitch);
        for (int x = clear.x; x < clear.x + clear.w; x++) {
            row[x] &= 0x00FFFFFF;
        }
    }
    fillRoundedRect(surface, inner, SDL_max(0.0f, radius - borderWidth), background);
}

// Draws text vertically centered in the given band. Alignment: -1 left, 0 center, 1 right.
int drawText(SDL_Surface* surface, TTF_Font* font, const char* text, SDL_Color color,
             int x, int bandY, int bandHeight, int align)
{
    if (font == nullptr || text == nullptr || text[0] == 0) {
        return 0;
    }

    // Alpha goes on the finished text, so faded text fades evenly
    SDL_Color opaque = color;
    opaque.a = 255;
    SDL_Surface* textSurface = TTF_RenderUTF8_Blended(font, text, opaque);
    if (textSurface == nullptr) {
        return 0;
    }
    int width = textSurface->w;

    if (align == 0) {
        x -= textSurface->w / 2;
    }
    else if (align > 0) {
        x -= textSurface->w;
    }

    SDL_Rect dst = { x, bandY + (bandHeight - textSurface->h) / 2, textSurface->w, textSurface->h };
    SDL_SetSurfaceBlendMode(textSurface, SDL_BLENDMODE_BLEND);
    SDL_SetSurfaceAlphaMod(textSurface, color.a);
    SDL_BlitSurface(textSurface, nullptr, surface, &dst);
    SDL_FreeSurface(textSurface);
    return width;
}

TTF_Font* openFont(int pointSize, bool monospace)
{
    for (const char* path : monospace ? k_MonoFontCandidates : k_FontCandidates) {
        TTF_Font* font = TTF_OpenFont(path, pointSize);
        if (font != nullptr) {
            return font;
        }
    }

    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                "No font found for Beam controls overlay: %s",
                TTF_GetError());
    return nullptr;
}

TTF_Font* openRegularFont(int pointSize)
{
    for (const char* path : k_RegularFontCandidates) {
        TTF_Font* font = TTF_OpenFont(path, pointSize);
        if (font != nullptr) {
            return font;
        }
    }
    return openFont(pointSize);
}

SDL_Surface* createSurface(int width, int height)
{
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    if (surface != nullptr) {
        SDL_FillRect(surface, nullptr, 0);
    }
    return surface;
}

}

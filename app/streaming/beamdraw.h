#pragma once

// Beam: shared drawing for the in-stream overlays (controls pill, stats panel).
// Everything draws into ARGB8888 surfaces with straight alpha, which every
// renderer's overlay path accepts.

#include "SDL_compat.h"
#include <SDL_ttf.h>

namespace BeamDraw {

// Beam palette (matches the launcher). Loaded at startup from BEAM_COLOR_*
// environment variables by applyBeamThemeEnv(), falling back to the defaults
// below when a variable is absent or invalid.
extern SDL_Color k_PillBackground;
extern SDL_Color k_PanelBackground;
extern SDL_Color k_Border;
extern SDL_Color k_RowHover;
extern SDL_Color k_Accent;
extern SDL_Color k_OnAccent;
extern SDL_Color k_Text;
extern SDL_Color k_TextDim;
extern SDL_Color k_Danger;

// When idle the pill collapses to a slim handle on the top edge so it doesn't
// cover game UI or the host's cursor; hovering it expands the full pill.
inline constexpr SDL_Color k_HandleBacking = {0x00, 0x00, 0x00, 0x70};
extern SDL_Color k_Handle;
extern SDL_Color k_Warning;

// Reads the BEAM_COLOR_* palette overrides. Safe to call repeatedly.
void applyBeamThemeEnv();

// Anti-aliased filled rounded rectangle
void fillRoundedRect(SDL_Surface* surface, SDL_Rect rect, float radius, SDL_Color color);

// Soft drop shadow around a rounded rectangle (drawn before the card itself)
void fillShadow(SDL_Surface* surface, SDL_Rect rect, float radius, float blur, int offsetY, float opacity);

// Anti-aliased outline drawn inside a rounded rectangle
void strokeRoundedRect(SDL_Surface* surface, SDL_FRect rect, float radius, float width, SDL_Color color);

// Anti-aliased line with round caps
void drawLine(SDL_Surface* surface, float x0, float y0, float x1, float y1, float width, SDL_Color color);

// Background plus a border, keeping the background's translucency
void fillRoundedPanel(SDL_Surface* surface, SDL_Rect rect, float radius, SDL_Color background, int borderWidth);

// Draws text vertically centered in the given band. Alignment: -1 left, 0 center, 1 right.
// Returns the drawn width.
int drawText(SDL_Surface* surface, TTF_Font* font, const char* text, SDL_Color color,
             int x, int bandY, int bandHeight, int align);

// Opens the UI font (or the monospace one for numbers) at the given size
TTF_Font* openFont(int pointSize, bool monospace = false);

// The UI font's regular weight (openFont gives the medium one)
TTF_Font* openRegularFont(int pointSize);

// `color` with its alpha scaled by `opacity` (0..1)
SDL_Color withAlpha(SDL_Color color, float opacity);

// a + (b - a) * t per channel, alpha included
SDL_Color mix(SDL_Color a, SDL_Color b, float t);

SDL_Surface* createSurface(int width, int height);

}

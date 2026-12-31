#pragma once

// Beam: draws the in-stream pill, its panel and the notice card from a plain
// description of their state. No window, input or connection needed, so it
// can be rendered offline (tests/beam/render_pill) to see what it looks like.
//
// Idle, the pill is a tab of signal bars hanging from the top edge, coloured
// by the stream's health. Hovered, it becomes the signal pill: a health dot,
// the PC's name and the ping. Open, the panel grows out of it.

#include "SDL_compat.h"
#include <SDL_ttf.h>

#include "beammenu.h"

namespace BeamPill {

struct View {
    float scale;
    bool pillHidden;
    int hovered;            // a BeamMenu hit value
    bool dragging;

    // Animation progress, already eased: 0..1
    float open;             // the panel growing out of the pill
    float lit;              // the idle tab turning into the pill

    // Connection
    const char* hostName;
    int pingMs;             // < 0 = not known yet
    int health;             // BeamMenu::Health
    bool haveStats;
    int videoHeight, fps;
    const char* codec;
    double mbps;

    // Controls
    bool fullScreen, localCursor, immersion, pasting, captured;
    int statsLevel;         // 0 Off .. 3 Advanced
    int screens, currentScreen;
    bool enabled[BeamMenu::RowCount];

    // Notice card under the pill (hidden while the menu is open)
    bool notice;
    bool noticeWarning;
    const char* noticeTitle;
    const char* noticeDetail;   // "" = title only
};

struct Fonts {
    TTF_Font* title;        // medium, 14
    TTF_Font* body;         // regular, 14
    TTF_Font* small;        // regular, 12
    TTF_Font* tiny;         // medium, 11
};

// Text widths the layout needs
void measure(const View& view, const Fonts& fonts, BeamMenu::LayoutInput* input);

// The overlay surface (caller frees), or nullptr if it couldn't be made
SDL_Surface* render(const View& view, const Fonts& fonts, const BeamMenu::Layout& layout);

}

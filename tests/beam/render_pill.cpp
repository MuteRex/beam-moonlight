// Renders the in-stream pill, panel, notice and animation frames to BMP
// files, so the overlay can be looked at without a stream.
//   make -C tests/beam render && ./render_pill out-dir [scale] [viewport-width]

#include "streaming/beamdraw.h"
#include "streaming/beampill.h"

#include <string>

using namespace BeamPill;

static void save(const View& view, const Fonts& fonts, int viewport, float position, bool laidOutOpen,
                 const std::string& path)
{
    BeamMenu::LayoutInput in = {};
    measure(view, fonts, &in);
    in.viewportWidth = viewport;
    in.position = position;
    in.menuOpen = laidOutOpen;
    BeamMenu::Layout layout = BeamMenu::computeLayout(in);
    SDL_Surface* s = render(view, fonts, layout);
    if (s == nullptr || SDL_SaveBMP(s, path.c_str()) != 0) {
        SDL_Log("couldn't save %s: %s", path.c_str(), SDL_GetError());
    }
    else {
        SDL_Log("%s at x=%d", path.c_str(), layout.centred ? -1 : layout.originX);
    }
    SDL_FreeSurface(s);
}

int main(int argc, char** argv)
{
    std::string dir = argc > 1 ? argv[1] : ".";
    float scale = argc > 2 ? (float)SDL_atof(argv[2]) : 1.0f;
    int viewport = argc > 3 ? SDL_atoi(argv[3]) : 1920;
    if (TTF_Init() != 0) {
        return 1;
    }
    BeamDraw::applyBeamThemeEnv();
    auto pt = [scale](int size) { return (int)(size * scale + 0.5f); };
    Fonts fonts = { BeamDraw::openFont(pt(14)), BeamDraw::openRegularFont(pt(14)),
                    BeamDraw::openRegularFont(pt(12)), BeamDraw::openFont(pt(11)) };

    View view = {};
    view.scale = scale;
    view.hovered = BeamMenu::HitNone;
    view.hostName = "gaming-pc";
    view.pingMs = 9;
    view.health = BeamMenu::HealthOk;
    view.haveStats = true;
    view.videoHeight = 1080;
    view.fps = 60;
    view.codec = "HEVC";
    view.mbps = 12;
    view.localCursor = true;
    view.captured = true;
    view.statsLevel = 1;
    view.screens = 1;
    for (bool& e : view.enabled) {
        e = true;
    }

    save(view, fonts, viewport, 0.5f, false, dir + "/01-idle.bmp");
    view.lit = 0.5f;
    save(view, fonts, viewport, 0.5f, false, dir + "/02-lighting.bmp");
    view.lit = 1;
    view.hovered = BeamMenu::HitPill;
    save(view, fonts, viewport, 0.5f, false, dir + "/03-hover.bmp");
    for (int i = 1; i <= 4; i++) {
        view.open = i / 5.0f;
        save(view, fonts, viewport, 0.5f, true, dir + "/04-opening-" + std::to_string(i) + ".bmp");
    }
    view.open = 1;
    view.hovered = BeamMenu::RowPaste;
    save(view, fonts, viewport, 0.5f, true, dir + "/05-open.bmp");

    view.screens = 2;
    view.fullScreen = true;
    view.immersion = true;
    view.statsLevel = 0;
    view.health = BeamMenu::HealthNetwork;
    view.pingMs = 48;
    view.mbps = 8;
    view.hovered = BeamMenu::RowDisconnect;
    save(view, fonts, viewport, 0.5f, true, dir + "/06-open-warning.bmp");

    // Dragged to the right edge
    view.hovered = BeamMenu::HitNone;
    view.health = BeamMenu::HealthOk;
    view.pingMs = 9;
    save(view, fonts, viewport, 0.97f, true, dir + "/07-open-right.bmp");

    view.open = 0;
    view.lit = 0;
    view.notice = true;
    view.noticeWarning = true;
    view.noticeTitle = "The network is dropping frames";
    view.noticeDetail = "Try a lower bitrate, 5 GHz Wi-Fi or Ethernet";
    view.health = BeamMenu::HealthNetwork;
    save(view, fonts, viewport, 0.5f, false, dir + "/08-notice.bmp");
    view.noticeWarning = false;
    view.health = BeamMenu::HealthOk;
    view.noticeTitle = "Mouse locked to the game";
    view.noticeDetail = "Ctrl+Alt+Shift+Z frees it. Ctrl+Alt+Shift+B opens the Beam menu.";
    save(view, fonts, viewport, 0.5f, false, dir + "/09-hint.bmp");
    return 0;
}

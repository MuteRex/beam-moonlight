#include "beammenu.h"

#include <Limelight.h>

namespace BeamMenu {

namespace {

int clampInt(int v, int lo, int hi)
{
    return hi < lo ? (lo + hi) / 2 : SDL_max(lo, SDL_min(hi, v));
}

void unite(SDL_Rect& box, const SDL_Rect& r)
{
    if (r.w <= 0 || r.h <= 0) {
        return;
    }
    if (box.w <= 0) {
        box = r;
        return;
    }
    SDL_UnionRect(&box, &r, &box);
}

void offset(SDL_Rect& r, int dx)
{
    if (r.w > 0) {
        r.x -= dx;
    }
}

}

bool isTile(int row)
{
    return row == RowFullScreen || row == RowMinimize || row == RowPaste || row == RowReleaseMouse;
}

Layout computeLayout(const LayoutInput& in)
{
    auto px = [&in](float v) { return (int)(v * in.scale + 0.5f); };

    Layout layout = {};
    const int edge = px(8);         // closest any card gets to the viewport's side
    const int shadow = px(16);      // room for the drop shadow around cards
    const int pad = px(14);         // panel padding
    const int rowH = px(38);

    // Panel width: the widest of the rows, at least the design width
    int statsWidth = px(4);
    for (int i = 0; i < StatsChoices; i++) {
        statsWidth += SDL_max(0, in.statsChoiceWidths[i]);
    }
    int screens = in.screens >= 2 ? SDL_min(MaxScreens, in.screens) : 0;
    int screensWidth = px(4) + screens * SDL_max(px(24), in.screenChoiceWidth);
    int footerWidth = in.disconnectWidth + px(16) + in.keysWidth;
    int panelW = SDL_max(px(330), SDL_max(px(96) + SDL_max(statsWidth, screensWidth), footerWidth) + 2 * pad);
    int pillW = SDL_max(px(64), in.pillWidth);
    int pillH = px(32);

    // Unknown viewport: lay out around the middle of something wide enough
    int content = SDL_max(SDL_max(panelW, pillW), in.noticeWidth) + 2 * (edge + shadow);
    layout.centred = in.viewportWidth <= 0;
    int vw = layout.centred ? content : in.viewportWidth;
    float position = layout.centred || in.position != in.position ? 0.5f : SDL_max(0.0f, SDL_min(1.0f, in.position));

    int cx = clampInt((int)(position * vw + 0.5f), edge + pillW / 2, vw - edge - (pillW + 1) / 2);
    layout.pill = { cx - pillW / 2, px(6), pillW, pillH };
    int handleW = px(40);
    layout.handle = { cx - handleW / 2, 0, handleW, px(15) };

    int below = layout.pill.y + pillH + px(8);
    if (in.menuOpen) {
        int x = clampInt(cx - panelW / 2, edge, vw - edge - panelW);
        int y = below + pad;
        layout.header = { x + pad, y, panelW - 2 * pad, px(38) };
        y += px(38) + px(12);

        int tileGap = px(6);
        int tileW = (panelW - 2 * pad - 3 * tileGap) / 4;
        const int tiles[] = { RowFullScreen, RowMinimize, RowPaste, RowReleaseMouse };
        for (int i = 0; i < 4; i++) {
            layout.rows[tiles[i]] = { x + pad + i * (tileW + tileGap), y, tileW, px(58) };
        }
        y += px(58) + px(8);

        const int rows[] = { RowLocalCursor, RowImmersion, RowScreen, RowStats };
        for (int row : rows) {
            if (row == RowScreen && screens == 0) {
                continue;
            }
            layout.rows[row] = { x + px(6), y, panelW - px(12), rowH };
            y += rowH;
        }

        // Choices sit right-aligned in their rows, inside a 2px track
        int choiceH = px(26);
        const SDL_Rect& statsRow = layout.rows[RowStats];
        int cx2 = statsRow.x + statsRow.w - px(8) - px(2);
        for (int i = StatsChoices - 1; i >= 0; i--) {
            int w = SDL_max(0, in.statsChoiceWidths[i]);
            cx2 -= w;
            layout.statsChoices[i] = { cx2, statsRow.y + (rowH - choiceH) / 2 + px(2), w, choiceH - px(4) };
        }
        layout.screens = screens;
        if (screens > 0) {
            const SDL_Rect& screenRow = layout.rows[RowScreen];
            int w = SDL_max(px(24), in.screenChoiceWidth);
            int sx = screenRow.x + screenRow.w - px(8) - px(2) - screens * w;
            for (int i = 0; i < screens; i++) {
                layout.screenChips[i] = { sx + i * w, screenRow.y + (rowH - choiceH) / 2 + px(2), w, choiceH - px(4) };
            }
        }

        y += px(10);
        layout.rows[RowDisconnect] = { x + pad, y, in.disconnectWidth, px(32) };
        layout.keys = { x + panelW - pad - in.keysWidth, y, in.keysWidth, px(32) };
        y += px(32) + px(12);
        layout.panel = { x, below, panelW, y - below };
    }
    else if (in.noticeWidth > 0 && in.noticeHeight > 0) {
        int x = clampInt(cx - in.noticeWidth / 2, edge, vw - edge - in.noticeWidth);
        layout.notice = { x, below, in.noticeWidth, in.noticeHeight };
    }

    // The surface: everything plus room for shadows, kept inside the viewport
    SDL_Rect box = {};
    unite(box, layout.pill);
    unite(box, layout.handle);
    unite(box, layout.panel);
    unite(box, layout.notice);
    int left = SDL_max(0, box.x - shadow);
    int right = SDL_min(vw, box.x + box.w + shadow);
    layout.originX = left;
    layout.width = right - left;
    layout.height = box.y + box.h + shadow;

    offset(layout.pill, left);
    offset(layout.handle, left);
    offset(layout.panel, left);
    offset(layout.header, left);
    offset(layout.keys, left);
    offset(layout.notice, left);
    for (SDL_Rect& r : layout.rows) offset(r, left);
    for (SDL_Rect& r : layout.screenChips) offset(r, left);
    for (SDL_Rect& r : layout.statsChoices) offset(r, left);
    return layout;
}

int hitTest(const Layout& layout, bool menuOpen, bool pillHidden, int x, int y)
{
    SDL_Point point = { x, y };

    // The pill reaches up to the window edge, so a cursor pushed against it still hits
    if (!pillHidden && x >= layout.pill.x && x < layout.pill.x + layout.pill.w &&
            y >= 0 && y < layout.pill.y + layout.pill.h) {
        return HitPill;
    }
    if (!menuOpen || layout.panel.w <= 0) {
        return HitNone;
    }
    for (int i = 0; i < layout.screens; i++) {
        if (SDL_PointInRect(&point, &layout.screenChips[i])) {
            return HitScreenChip + i;
        }
    }
    for (int i = 0; i < StatsChoices; i++) {
        if (SDL_PointInRect(&point, &layout.statsChoices[i])) {
            return HitStatsChoice + i;
        }
    }
    for (int i = 0; i < RowCount; i++) {
        if (SDL_PointInRect(&point, &layout.rows[i])) {
            return i;
        }
    }
    return SDL_PointInRect(&point, &layout.panel) ? HitPanel : HitNone;
}

float tweenValue(const Tween& tween, Uint32 now)
{
    if (tween.duration == 0 || now - tween.start >= tween.duration) {
        return tween.to;
    }
    float t = (float)(now - tween.start) / tween.duration;
    float eased = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
    return tween.from + (tween.to - tween.from) * eased;
}

bool tweenRunning(const Tween& tween, Uint32 now)
{
    return tween.duration != 0 && now - tween.start < tween.duration;
}

void tweenTo(Tween& tween, float target, Uint32 now, Uint32 fullMs)
{
    if (target == tween.to) {
        return;
    }
    float current = tweenValue(tween, now);
    tween.from = current;
    tween.to = target;
    tween.start = now;
    tween.duration = SDL_max((Uint32)1, (Uint32)(fullMs * SDL_fabsf(target - current) + 0.5f));
}

float draggedPosition(float start, int dx, int viewportWidth)
{
    if (viewportWidth <= 0) {
        return start;
    }
    float position = start + (float)dx / viewportWidth;
    return SDL_max(0.0f, SDL_min(1.0f, position));
}

int evaluateHealth(HealthState& state, const HealthSample& sample)
{
    double frameMs = sample.targetFps > 0 ? 1000.0 / sample.targetFps : 16.7;

    state.badNetwork = sample.networkDropPct >= HealthDropPct ? state.badNetwork + 1 : 0;
    // Decoding near the frame interval leaves no room for rendering
    state.badDecode = sample.decodeMs > frameMs * 0.8 ? state.badDecode + 1 : 0;
    state.badHost = sample.hostMs >= HealthHostMs ? state.badHost + 1 : 0;

    if (state.badNetwork >= HealthNetworkSeconds) {
        return HealthNetwork;
    }
    if (state.badDecode >= HealthSlowSeconds) {
        return HealthDecode;
    }
    if (state.badHost >= HealthSlowSeconds) {
        return HealthHostEncode;
    }
    return HealthOk;
}

bool shouldCatchUp(int pendingFrames, bool isIdr, Uint32 nowMs, Uint32& lastMs)
{
    // An IDR already resets the picture, and a short queue is normal jitter
    if (isIdr || pendingFrames < CatchUpBacklog) {
        return false;
    }
    if (lastMs != 0 && nowMs - lastMs < CatchUpCooldownMs) {
        return false;
    }
    lastMs = SDL_max(nowMs, (Uint32)1);
    return true;
}

std::vector<SDL_Keycode> parseKeyList(const char* list)
{
    std::vector<SDL_Keycode> keys;
    if (list == nullptr) {
        return keys;
    }
    const char* start = list;
    for (const char* p = list; ; p++) {
        if (*p == ',' || *p == 0) {
            // Trim spaces around the name
            const char* end = p;
            while (start < end && *start == ' ') start++;
            while (end > start && end[-1] == ' ') end--;
            if (end > start && end - start < 64) {
                char name[64];
                SDL_memcpy(name, start, end - start);
                name[end - start] = 0;
                SDL_Keycode key = SDL_GetKeyFromName(name);
                if (key == SDLK_UNKNOWN) {
                    // "Scroll Lock" as people write it; SDL says "ScrollLock"
                    char packed[64];
                    int n = 0;
                    for (const char* c = name; *c; c++) {
                        if (*c != ' ') packed[n++] = *c;
                    }
                    packed[n] = 0;
                    key = SDL_GetKeyFromName(packed);
                }
                if (key != SDLK_UNKNOWN) {
                    keys.push_back(key);
                }
            }
            if (*p == 0) {
                break;
            }
            start = p + 1;
        }
    }
    return keys;
}

void hotspotReset(HotspotSolver& solver)
{
    SDL_zero(solver);
}

void hotspotSent(HotspotSolver& solver, int hostX, int hostY, Uint32 now)
{
    if (solver.sentAt != 0 && solver.sentX == hostX && solver.sentY == hostY) {
        return;   // keep the time it got there
    }
    solver.sentX = hostX;
    solver.sentY = hostY;
    solver.sentAt = SDL_max(now, (Uint32)1);
}

void hotspotPlane(HotspotSolver& solver, int planeX, int planeY, Uint32 now)
{
    solver.planeX = planeX;
    solver.planeY = planeY;
    solver.planeAt = SDL_max(now, (Uint32)1);
}

bool hotspotResolve(const HotspotSolver& solver, Uint32 now, int maxW, int maxH, int* hotX, int* hotY)
{
    if (solver.sentAt == 0 || solver.planeAt == 0 || now - solver.sentAt < HotspotRestMs ||
            solver.planeAt < solver.sentAt) {
        return false;
    }
    int x = solver.sentX - solver.planeX, y = solver.sentY - solver.planeY;
    if (x < 0 || y < 0 || x >= maxW || y >= maxH) {
        return false;
    }
    *hotX = x;
    *hotY = y;
    return true;
}

void mouseLockReport(MouseLock& state, bool visible, Uint32 now)
{
    if (state.known && state.visible == visible) {
        return;
    }
    state.known = true;
    state.visible = visible;
    state.changedAt = now;
    state.usedSince = 0;
}

void mouseLockUsed(MouseLock& state, Uint32 now)
{
    if (state.known && !state.visible && state.usedSince == 0) {
        state.usedSince = SDL_max(now, (Uint32)1);
    }
}

void mouseLockForget(MouseLock& state)
{
    SDL_zero(state);
}

int mouseLockStep(const MouseLock& state, bool locked, Uint32 now)
{
    if (!state.known) {
        return locked ? MouseLockUnlock : MouseLockNone;
    }
    if (!locked && !state.visible && state.usedSince != 0 && now - state.usedSince >= MouseLockConfirmMs) {
        return MouseLockLock;
    }
    if (locked && state.visible && now - state.changedAt >= MouseUnlockMs) {
        return MouseLockUnlock;
    }
    return MouseLockNone;
}

int resizeEdge(int x, int y, int width, int height)
{
    if (width < 4 * ResizeCornerPx || height < 4 * ResizeCornerPx || x < 0 || y < 0 || x >= width || y >= height) {
        return ResizeNone;
    }
    bool left = x < ResizeEdgePx, right = x >= width - ResizeEdgePx;
    bool top = y < ResizeEdgePx, bottom = y >= height - ResizeEdgePx;
    bool nearLeft = x < ResizeCornerPx, nearRight = x >= width - ResizeCornerPx;
    bool nearTop = y < ResizeCornerPx, nearBottom = y >= height - ResizeCornerPx;

    if ((top && nearLeft) || (left && nearTop)) return ResizeTopLeft;
    if ((top && nearRight) || (right && nearTop)) return ResizeTopRight;
    if ((bottom && nearLeft) || (left && nearBottom)) return ResizeBottomLeft;
    if ((bottom && nearRight) || (right && nearBottom)) return ResizeBottomRight;
    if (left) return ResizeLeft;
    if (right) return ResizeRight;
    if (bottom) return ResizeBottom;
    return ResizeNone;
}

void unpremultiply(Uint32* pixels, int count)
{
    for (int i = 0; i < count; i++) {
        Uint32 p = pixels[i];
        Uint32 a = p >> 24;
        if (a == 0 || a == 255) {
            continue;
        }
        Uint32 r = SDL_min(255u, ((p >> 16) & 0xff) * 255 / a);
        Uint32 g = SDL_min(255u, ((p >> 8) & 0xff) * 255 / a);
        Uint32 b = SDL_min(255u, (p & 0xff) * 255 / a);
        pixels[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }
}

bool immersionOn(int captureMode, bool fullScreen)
{
    return captureMode == CaptureAlways || (captureMode == CaptureFullScreen && fullScreen);
}

int toggledCaptureMode(int captureMode, bool fullScreen)
{
    return immersionOn(captureMode, fullScreen) ? CaptureOff : CaptureAlways;
}

bool wantHostCursorHidden(bool localCursor)
{
    return localCursor;
}

std::vector<KeyEvent> screenSwitchChord(int index)
{
    if (index < 0 || index >= MaxScreens) {
        return {};
    }
    return sunshineChord((short)(0x70 + index)); // VK_F1 + index
}

std::vector<KeyEvent> sunshineChord(short vk)
{
    std::vector<KeyEvent> events;

    // Left Ctrl, Alt, Shift (Windows VK codes, as Moonlight sends them)
    const short chord[] = { (short)(0x8000 | 0xA2), (short)(0x8000 | 0xA4), (short)(0x8000 | 0xA0) };
    const char held[] = { MODIFIER_CTRL, MODIFIER_CTRL | MODIFIER_ALT,
                          MODIFIER_CTRL | MODIFIER_ALT | MODIFIER_SHIFT };
    const short key = (short)(0x8000 | vk);

    for (int i = 0; i < 3; i++) {
        events.push_back({ chord[i], KEY_ACTION_DOWN, held[i] });
    }
    events.push_back({ key, KEY_ACTION_DOWN, held[2] });
    events.push_back({ key, KEY_ACTION_UP, held[2] });
    for (int i = 2; i >= 0; i--) {
        events.push_back({ chord[i], KEY_ACTION_UP, (char)(i > 0 ? held[i - 1] : 0) });
    }
    return events;
}

}

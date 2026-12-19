#include "beammenu.h"

#include <Limelight.h>

namespace BeamMenu {

Layout computeLayout(bool menuOpen, float scale, int screens, int noticeWidth, int noticeHeight)
{
    auto px = [scale](float v) { return (int)(v * scale + 0.5f); };

    Layout layout = {};
    layout.screens = SDL_max(1, SDL_min(MaxScreens, screens));

    int pillWidth = px(104), pillHeight = px(30), pillTop = px(6);
    // Wide enough for the Screen label plus its buttons
    int panelWidth = SDL_max(px(272), px(128) + layout.screens * px(29));

    bool notice = !menuOpen && noticeWidth > 0 && noticeHeight > 0;
    layout.width = menuOpen ? panelWidth : SDL_max(pillWidth, notice ? noticeWidth : 0);
    layout.pill = { (layout.width - pillWidth) / 2, pillTop, pillWidth, pillHeight };

    if (!menuOpen) {
        layout.height = pillTop + pillHeight;
        if (notice) {
            layout.notice = { (layout.width - noticeWidth) / 2, layout.height + px(8), noticeWidth, noticeHeight };
            layout.height = layout.notice.y + noticeHeight;
        }
        return layout;
    }

    int y = layout.pill.y + layout.pill.h + px(8);
    layout.panel = { 0, y, panelWidth, 0 };

    y += px(8);
    for (int i = 0; i < RowCount; i++) {
        // Separate the destructive action from the rest
        if (i == RowDisconnect) {
            y += px(9);
        }
        layout.rows[i] = { px(6), y, panelWidth - px(12), px(34) };
        y += px(34);
    }

    const SDL_Rect& screenRow = layout.rows[RowScreen];
    int chipW = px(24), chipH = px(22), chipGap = px(5);
    int chipX = screenRow.x + screenRow.w - px(8) - layout.screens * chipW - (layout.screens - 1) * chipGap;
    for (int i = 0; i < layout.screens; i++) {
        layout.screenChips[i] = { chipX + i * (chipW + chipGap), screenRow.y + (screenRow.h - chipH) / 2, chipW, chipH };
    }

    layout.footerY = y + px(4);
    y = layout.footerY + px(22);

    layout.panel.h = y - layout.panel.y;
    layout.height = y;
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
    if (!menuOpen) {
        return HitNone;
    }
    for (int i = 0; i < layout.screens; i++) {
        if (SDL_PointInRect(&point, &layout.screenChips[i])) {
            return HitScreenChip + i;
        }
    }
    for (int i = 0; i < RowCount; i++) {
        if (SDL_PointInRect(&point, &layout.rows[i])) {
            return i;
        }
    }
    return SDL_PointInRect(&point, &layout.panel) ? HitPanel : HitNone;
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

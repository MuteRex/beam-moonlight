// make -C tests/beam test

#include "streaming/beammenu.h"

#include <Limelight.h>
#include <cstdio>
#include <map>

using namespace BeamMenu;

static int g_Failures = 0;
static int g_Checks = 0;

#define CHECK(cond) do { g_Checks++; if (!(cond)) { g_Failures++; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static bool inside(const SDL_Rect& inner, const SDL_Rect& outer)
{
    return inner.x >= outer.x && inner.y >= outer.y &&
            inner.x + inner.w <= outer.x + outer.w && inner.y + inner.h <= outer.y + outer.h;
}

static bool overlaps(const SDL_Rect& a, const SDL_Rect& b)
{
    return SDL_HasIntersection(&a, &b) == SDL_TRUE;
}

static LayoutInput input(bool open, float scale, int screens, int viewport = 1920, float position = 0.5f)
{
    auto px = [scale](int v) { return (int)(v * scale + 0.5f); };
    LayoutInput in = {};
    in.scale = scale;
    in.viewportWidth = viewport;
    in.position = position;
    in.menuOpen = open;
    in.screens = screens;
    in.pillWidth = px(140);
    in.screenChoiceWidth = px(26);
    const int stats[StatsChoices] = { 36, 48, 68, 72 };
    for (int i = 0; i < StatsChoices; i++) {
        in.statsChoiceWidths[i] = px(stats[i]);
    }
    in.disconnectWidth = px(124);
    in.keysWidth = px(140);
    return in;
}

static void testLayoutGeometry()
{
    for (float scale : { 1.0f, 1.5f, 2.0f }) {
        for (int screens : { 1, 2, 3, 12 }) {
            Layout l = computeLayout(input(true, scale, screens));
            SDL_Rect surface = { 0, 0, l.width, l.height };
            CHECK(inside(l.pill, surface));
            CHECK(inside(l.panel, surface));
            CHECK(!overlaps(l.pill, l.panel));
            CHECK(inside(l.header, l.panel));
            for (int i = 0; i < RowCount; i++) {
                if (i == RowScreen && screens < 2) {
                    CHECK(l.rows[i].w == 0);
                    continue;
                }
                CHECK(inside(l.rows[i], l.panel));
                for (int j = i + 1; j < RowCount; j++) {
                    CHECK(!overlaps(l.rows[i], l.rows[j]));
                }
            }
            CHECK(l.screens == (screens >= 2 ? screens : 0));
            for (int i = 0; i < l.screens; i++) {
                CHECK(inside(l.screenChips[i], l.rows[RowScreen]));
            }
            for (int i = 0; i < StatsChoices; i++) {
                CHECK(inside(l.statsChoices[i], l.rows[RowStats]));
                if (i > 0) {
                    CHECK(l.statsChoices[i].x >= l.statsChoices[i - 1].x + l.statsChoices[i - 1].w);
                }
            }
            CHECK(inside(l.keys, l.panel));
            CHECK(!overlaps(l.keys, l.rows[RowDisconnect]));
            // Tiles share a row
            CHECK(l.rows[RowFullScreen].y == l.rows[RowReleaseMouse].y);
            CHECK(isTile(RowPaste) && !isTile(RowStats));
        }
    }
    // Twelve screens widen the panel instead of spilling out of it
    CHECK(computeLayout(input(true, 1.0f, 12)).panel.w > computeLayout(input(true, 1.0f, 2)).panel.w);
}

static void testPillPosition()
{
    // Centred by default; the surface sits at originX in the viewport
    Layout mid = computeLayout(input(false, 1.0f, 1));
    CHECK(SDL_abs(mid.originX + mid.pill.x + mid.pill.w / 2 - 960) <= 1);
    CHECK(!mid.centred);

    // Dragged to the far right: the pill and panel stay on screen
    for (bool open : { false, true }) {
        Layout l = computeLayout(input(open, 1.0f, 2, 1920, 1.0f));
        CHECK(l.originX >= 0 && l.originX + l.width <= 1920);
        CHECK(l.originX + l.pill.x + l.pill.w <= 1920 - 8);
        if (open) {
            CHECK(l.originX + l.panel.x + l.panel.w <= 1920 - 8);
        }
        Layout left = computeLayout(input(open, 1.0f, 2, 1920, 0.0f));
        CHECK(left.originX + left.pill.x >= 8);
        CHECK(left.originX >= 0);
    }

    // The panel hangs under the pill when there's room
    Layout l = computeLayout(input(true, 1.0f, 2, 1920, 0.3f));
    CHECK(SDL_abs((l.pill.x + l.pill.w / 2) - (l.panel.x + l.panel.w / 2)) <= 1);

    // Unknown viewport: centred by the renderer
    Layout unknown = computeLayout(input(true, 1.0f, 2, 0));
    CHECK(unknown.centred);

    // A viewport narrower than the panel still lays out
    Layout tiny = computeLayout(input(true, 1.0f, 2, 200));
    CHECK(tiny.width > 0 && tiny.panel.w > 0);

    // Dragging
    CHECK(draggedPosition(0.5f, 192, 1920) > 0.59f && draggedPosition(0.5f, 192, 1920) < 0.61f);
    CHECK(draggedPosition(0.9f, 1000, 1920) == 1.0f);
    CHECK(draggedPosition(0.1f, -1000, 1920) == 0.0f);
    CHECK(draggedPosition(0.4f, 50, 0) == 0.4f);
}

static int centerX(const SDL_Rect& r) { return r.x + r.w / 2; }
static int centerY(const SDL_Rect& r) { return r.y + r.h / 2; }

static void testHitTestClosed()
{
    Layout l = computeLayout(input(false, 1.0f, 2));
    CHECK(hitTest(l, false, false, centerX(l.pill), centerY(l.pill)) == HitPill);
    CHECK(hitTest(l, false, true, centerX(l.pill), centerY(l.pill)) == HitNone);
    CHECK(hitTest(l, false, false, l.width + 5, l.height + 5) == HitNone);
    // The idle tab is inside the pill's hit area, up to the window edge
    CHECK(hitTest(l, false, false, centerX(l.handle), 0) == HitPill);
    CHECK(hitTest(l, false, false, l.pill.x - 1, 0) == HitNone);
    CHECK(hitTest(l, false, false, l.pill.x + l.pill.w, 0) == HitNone);
}

static void testHitTestOpen()
{
    Layout l = computeLayout(input(true, 1.0f, 3));
    CHECK(hitTest(l, true, false, centerX(l.pill), centerY(l.pill)) == HitPill);
    CHECK(hitTest(l, true, true, centerX(l.pill), centerY(l.pill)) != HitPill);
    for (int i = 0; i < RowCount; i++) {
        CHECK(hitTest(l, true, false, l.rows[i].x + 3, l.rows[i].y + 3) == i);
    }
    for (int i = 0; i < l.screens; i++) {
        CHECK(hitTest(l, true, false, centerX(l.screenChips[i]), centerY(l.screenChips[i])) == HitScreenChip + i);
    }
    for (int i = 0; i < StatsChoices; i++) {
        CHECK(hitTest(l, true, false, centerX(l.statsChoices[i]), centerY(l.statsChoices[i])) == HitStatsChoice + i);
    }
    // Panel padding is part of the menu but not a control
    CHECK(hitTest(l, true, false, l.panel.x + 3, l.panel.y + 3) == HitPanel);
    CHECK(hitTest(l, true, false, l.width + 5, 5) == HitNone);
    // Closed (still laid out open while it animates shut): only the pill
    CHECK(hitTest(l, false, false, centerX(l.rows[RowPaste]), centerY(l.rows[RowPaste])) == HitNone);
}

static void testNoticeLayout()
{
    for (float scale : { 1.0f, 2.0f }) {
        LayoutInput in = input(false, scale, 2);
        in.noticeWidth = (int)(400 * scale);
        in.noticeHeight = (int)(54 * scale);
        Layout l = computeLayout(in);
        SDL_Rect surface = { 0, 0, l.width, l.height };
        CHECK(l.notice.w == in.noticeWidth && l.notice.h == in.noticeHeight);
        CHECK(inside(l.notice, surface));
        CHECK(l.notice.y >= l.pill.y + l.pill.h);
        CHECK(hitTest(l, false, false, centerX(l.pill), centerY(l.pill)) == HitPill);
        // The notice doesn't take clicks
        CHECK(hitTest(l, false, false, centerX(l.notice), centerY(l.notice)) == HitNone);

        // Never with the menu open
        in.menuOpen = true;
        CHECK(computeLayout(in).notice.w == 0);
    }
}

static void testTween()
{
    Tween t = {};
    CHECK(tweenValue(t, 1000) == 0.0f);
    tweenTo(t, 1.0f, 1000, 200);
    CHECK(tweenRunning(t, 1100));
    float mid = tweenValue(t, 1100);
    CHECK(mid > 0.5f && mid < 1.0f);     // eases out: past halfway at half time
    CHECK(tweenValue(t, 1200) == 1.0f);
    CHECK(!tweenRunning(t, 1200));
    // Reversed halfway: starts from where it is, and takes part of the time
    tweenTo(t, 1.0f, 1000, 200);
    Tween u = {};
    tweenTo(u, 1.0f, 0, 200);
    float at = tweenValue(u, 50);
    tweenTo(u, 0.0f, 50, 200);
    CHECK(SDL_fabsf(tweenValue(u, 50) - at) < 0.001f);
    CHECK(u.duration < 200);
    CHECK(tweenValue(u, 50 + u.duration) == 0.0f);
}

static void testImmersion()
{
    CHECK(!immersionOn(CaptureOff, false));
    CHECK(!immersionOn(CaptureOff, true));
    CHECK(!immersionOn(CaptureFullScreen, false));
    CHECK(immersionOn(CaptureFullScreen, true));
    CHECK(immersionOn(CaptureAlways, false));
    CHECK(immersionOn(CaptureAlways, true));

    // Toggling always lands on a mode that flips what the menu shows
    const int modes[] = { CaptureOff, CaptureFullScreen, CaptureAlways };
    for (int mode : modes) {
        for (bool fullScreen : { false, true }) {
            int next = toggledCaptureMode(mode, fullScreen);
            CHECK(immersionOn(next, fullScreen) != immersionOn(mode, fullScreen));
            CHECK(next == CaptureOff || next == CaptureAlways);
        }
    }
    // Windowed with the "fullscreen only" default: turning it on means always
    CHECK(toggledCaptureMode(CaptureFullScreen, false) == CaptureAlways);
}

static void testScreenSwitchChord()
{
    CHECK(screenSwitchChord(-1).empty());
    CHECK(screenSwitchChord(MaxScreens).empty());

    for (int index = 0; index < MaxScreens; index++) {
        std::vector<KeyEvent> events = screenSwitchChord(index);
        CHECK(events.size() == 8);
        if (events.size() != 8) {
            continue;
        }

        const short ctrl = (short)0x80A2, alt = (short)0x80A4, shift = (short)0x80A0;
        const short fKey = (short)(0x8000 | (0x70 + index));
        const char all = MODIFIER_CTRL | MODIFIER_ALT | MODIFIER_SHIFT;

        // Real modifier key-downs first: Sunshine tracks those, not the flags
        CHECK(events[0].keyCode == ctrl && events[0].action == KEY_ACTION_DOWN);
        CHECK(events[1].keyCode == alt && events[1].action == KEY_ACTION_DOWN);
        CHECK(events[2].keyCode == shift && events[2].action == KEY_ACTION_DOWN);
        CHECK(events[3].keyCode == fKey && events[3].action == KEY_ACTION_DOWN && events[3].modifiers == all);
        CHECK(events[4].keyCode == fKey && events[4].action == KEY_ACTION_UP);

        // Every key that goes down comes back up, and nothing is left held
        std::map<short, int> held;
        for (const KeyEvent& e : events) {
            held[e.keyCode] += e.action == KEY_ACTION_DOWN ? 1 : -1;
            CHECK(held[e.keyCode] >= 0);
        }
        for (const auto& entry : held) {
            CHECK(entry.second == 0);
        }
        CHECK(events.back().action == KEY_ACTION_UP && events.back().modifiers == 0);
    }

    // F1 for the first screen, F12 for the last
    CHECK(screenSwitchChord(0)[3].keyCode == (short)0x8070);
    CHECK(screenSwitchChord(11)[3].keyCode == (short)0x807B);
}

static void testHostCursor()
{
    // The local cursor hides the host's, whether or not the mouse is locked
    CHECK(wantHostCursorHidden(true));
    CHECK(!wantHostCursorHidden(false));

    std::vector<KeyEvent> events = sunshineChord(HostCursorKey);
    CHECK(events.size() == 8);
    if (events.size() == 8) {
        CHECK(events[3].keyCode == (short)0x804E && events[3].action == KEY_ACTION_DOWN);
        CHECK(events[3].modifiers == (MODIFIER_CTRL | MODIFIER_ALT | MODIFIER_SHIFT));
    }
}

static void testHealth()
{
    HealthState state = {};
    HealthSample bad = { 8.0, 2.0, 4.0, 60 };
    HealthSample good = { 0.0, 2.0, 4.0, 60 };
    // One bad second is a hiccup, two in a row is a warning
    CHECK(evaluateHealth(state, bad) == HealthOk);
    CHECK(evaluateHealth(state, bad) == HealthNetwork);
    CHECK(evaluateHealth(state, good) == HealthOk);
    CHECK(evaluateHealth(state, bad) == HealthOk);

    HealthState slow = {};
    HealthSample decode = { 0.0, 15.0, 4.0, 60 };   // 15 ms > 80% of 16.7 ms
    CHECK(evaluateHealth(slow, decode) == HealthOk);
    CHECK(evaluateHealth(slow, decode) == HealthOk);
    CHECK(evaluateHealth(slow, decode) == HealthDecode);
    // At 30 fps the same decode time is fine
    HealthState relaxed = {};
    HealthSample decode30 = { 0.0, 15.0, 4.0, 30 };
    for (int i = 0; i < 5; i++) {
        CHECK(evaluateHealth(relaxed, decode30) == HealthOk);
    }

    HealthState host = {};
    HealthSample encode = { 0.0, 2.0, 25.0, 60 };
    for (int i = 0; i < 2; i++) {
        CHECK(evaluateHealth(host, encode) == HealthOk);
    }
    CHECK(evaluateHealth(host, encode) == HealthHostEncode);
    // Network problems outrank the others
    HealthSample both = { 9.0, 2.0, 25.0, 60 };
    CHECK(evaluateHealth(host, both) == HealthHostEncode);
    CHECK(evaluateHealth(host, both) == HealthNetwork);
    // Unknown host latency (0) never warns
    HealthState unknown = {};
    HealthSample none = { 0.0, 2.0, 0.0, 60 };
    for (int i = 0; i < 5; i++) {
        CHECK(evaluateHealth(unknown, none) == HealthOk);
    }
}

static void testCatchUp()
{
    Uint32 last = 0;
    CHECK(!shouldCatchUp(CatchUpBacklog - 1, false, 1000, last));
    CHECK(!shouldCatchUp(10, true, 1000, last));       // an IDR already resets
    CHECK(last == 0);
    CHECK(shouldCatchUp(CatchUpBacklog, false, 1000, last));
    CHECK(last == 1000);
    CHECK(!shouldCatchUp(10, false, 1000 + CatchUpCooldownMs - 1, last));
    CHECK(shouldCatchUp(10, false, 1000 + CatchUpCooldownMs, last));
    // Tick 0 still counts as a catch-up
    Uint32 zero = 0;
    CHECK(shouldCatchUp(10, false, 0, zero));
    CHECK(zero != 0);
    CHECK(!shouldCatchUp(10, false, 5, zero));
}

static void testKeyList()
{
    CHECK(parseKeyList(nullptr).empty());
    CHECK(parseKeyList("").empty());
    std::vector<SDL_Keycode> keys = parseKeyList(" F13, Scroll Lock ,nonsense,,`");
    CHECK(keys.size() == 3);
    if (keys.size() == 3) {
        CHECK(keys[0] == SDLK_F13);
        CHECK(keys[1] == SDLK_SCROLLLOCK);
        CHECK(keys[2] == SDLK_BACKQUOTE);
    }
}

static void testHotspot()
{
    HotspotSolver solver;
    hotspotReset(solver);
    int hx = -1, hy = -1;
    CHECK(!hotspotResolve(solver, 1000, 64, 64, &hx, &hy));   // nothing yet

    // Pointer comes to rest at (100, 200); the plane follows 30 ms later.
    // The arrow's tip is 4,2 into the buffer.
    hotspotSent(solver, 100, 200, 1000);
    CHECK(!hotspotResolve(solver, 1010, 64, 64, &hx, &hy));   // no plane report yet
    hotspotPlane(solver, 96, 198, 1030);
    CHECK(!hotspotResolve(solver, 1000 + HotspotRestMs - 1, 64, 64, &hx, &hy));   // not at rest yet
    CHECK(hotspotResolve(solver, 1000 + HotspotRestMs, 64, 64, &hx, &hy));
    CHECK(hx == 4 && hy == 2);

    // Sending the same position again keeps the time it arrived
    hotspotSent(solver, 100, 200, 1500);
    CHECK(hotspotResolve(solver, 1500, 64, 64, &hx, &hy));

    // A plane report older than the pointer's last move says nothing
    hotspotSent(solver, 140, 220, 2000);
    CHECK(!hotspotResolve(solver, 3000, 64, 64, &hx, &hy));
    hotspotPlane(solver, 132, 204, 2040);   // I-beam: hotspot 8,16
    CHECK(hotspotResolve(solver, 3000, 64, 64, &hx, &hy));
    CHECK(hx == 8 && hy == 16);

    // Offsets outside the cursor buffer are never taken
    hotspotPlane(solver, 0, 0, 2100);
    CHECK(!hotspotResolve(solver, 3000, 64, 64, &hx, &hy));
    hotspotPlane(solver, 141, 220, 2100);
    CHECK(!hotspotResolve(solver, 3000, 64, 64, &hx, &hy));
}

static void testMouseLock()
{
    MouseLock state = {};
    CHECK(mouseLockStep(state, false, 0) == MouseLockNone);      // nothing known yet
    mouseLockUsed(state, 0);
    CHECK(mouseLockStep(state, false, 5000) == MouseLockNone);

    mouseLockReport(state, true, 100);
    mouseLockUsed(state, 200);
    CHECK(mouseLockStep(state, false, 5000) == MouseLockNone);   // visible: stays free

    // A video player hides the cursor while the mouse rests: no lock
    mouseLockReport(state, false, 1000);
    CHECK(mouseLockStep(state, false, 9000) == MouseLockNone);
    // ...and moving shows it again before the confirm time is up
    mouseLockUsed(state, 9000);
    mouseLockReport(state, true, 9000 + MouseLockConfirmMs - 100);
    CHECK(mouseLockStep(state, false, 9000 + MouseLockConfirmMs + 50) == MouseLockNone);

    // A game: the cursor stays hidden while the mouse is in use
    mouseLockReport(state, false, 10000);
    mouseLockUsed(state, 10050);
    mouseLockUsed(state, 10200);                                 // keeps the first use
    CHECK(mouseLockStep(state, false, 10050 + MouseLockConfirmMs - 1) == MouseLockNone);
    CHECK(mouseLockStep(state, false, 10050 + MouseLockConfirmMs) == MouseLockLock);
    // Asked again until the caller has locked (it may be busy, e.g. the menu is open)
    CHECK(mouseLockStep(state, false, 11000) == MouseLockLock);
    CHECK(mouseLockStep(state, true, 11000) == MouseLockNone);

    // The game shows its cursor (a menu): unlock after the debounce, and keep asking
    mouseLockReport(state, true, 12000);
    CHECK(mouseLockStep(state, true, 12000 + MouseUnlockMs - 1) == MouseLockNone);
    CHECK(mouseLockStep(state, true, 12000 + MouseUnlockMs) == MouseLockUnlock);
    CHECK(mouseLockStep(state, true, 13000) == MouseLockUnlock);
    CHECK(mouseLockStep(state, false, 13000) == MouseLockNone);

    // Use before the cursor hid doesn't count
    mouseLockUsed(state, 14000);
    mouseLockReport(state, false, 14100);
    CHECK(mouseLockStep(state, false, 15000) == MouseLockNone);

    // The helper goes away while locked: unlock
    mouseLockUsed(state, 15000);
    CHECK(mouseLockStep(state, false, 15000 + MouseLockConfirmMs) == MouseLockLock);
    mouseLockForget(state);
    CHECK(mouseLockStep(state, true, 16000) == MouseLockUnlock);
    CHECK(mouseLockStep(state, false, 16000) == MouseLockNone);

    // Tick 0 still counts as a use
    MouseLock zero = {};
    mouseLockReport(zero, false, 0);
    mouseLockUsed(zero, 0);
    CHECK(mouseLockStep(zero, false, MouseLockConfirmMs + 1) == MouseLockLock);
}

static void testResizeEdge()
{
    const int W = 960, H = 1040;
    CHECK(resizeEdge(500, 500, W, H) == ResizeNone);
    CHECK(resizeEdge(0, 500, W, H) == ResizeLeft);
    CHECK(resizeEdge(W - 1, 500, W, H) == ResizeRight);
    CHECK(resizeEdge(500, H - 1, W, H) == ResizeBottom);
    CHECK(resizeEdge(ResizeEdgePx, 500, W, H) == ResizeNone);         // just inside
    CHECK(resizeEdge(0, H - 5, W, H) == ResizeBottomLeft);
    CHECK(resizeEdge(10, H - 1, W, H) == ResizeBottomLeft);
    CHECK(resizeEdge(W - 3, H - 3, W, H) == ResizeBottomRight);
    CHECK(resizeEdge(0, 0, W, H) == ResizeTopLeft);
    CHECK(resizeEdge(W - 1, 10, W, H) == ResizeTopRight);
    CHECK(resizeEdge(W / 2, 0, W, H) == ResizeNone);                  // the pill's top edge
    CHECK(resizeEdge(200, 2, W, H) == ResizeNone);                    // the rest of the top edge
    CHECK(resizeEdge(-1, 500, W, H) == ResizeNone);
    CHECK(resizeEdge(0, 30, 40, 40) == ResizeNone);                   // tiny window: no edges
}

static void testUnpremultiply()
{
    Uint32 px[4] = { 0x00000000, 0xFFFFFFFF, 0x80404040, 0x80FF0000 };
    unpremultiply(px, 4);
    CHECK(px[0] == 0 && px[1] == 0xFFFFFFFF);
    CHECK(px[2] == 0x807F7F7F);
    CHECK((px[3] >> 24) == 0x80 && ((px[3] >> 16) & 0xff) == 0xFF);   // clamped
}

int main()
{
    testLayoutGeometry();
    testPillPosition();
    testTween();
    testHitTestClosed();
    testHitTestOpen();
    testImmersion();
    testScreenSwitchChord();
    testHostCursor();
    testNoticeLayout();
    testHealth();
    testCatchUp();
    testKeyList();
    testHotspot();
    testMouseLock();
    testResizeEdge();
    testUnpremultiply();

    std::printf("%d checks, %d failed\n", g_Checks, g_Failures);
    return g_Failures == 0 ? 0 : 1;
}

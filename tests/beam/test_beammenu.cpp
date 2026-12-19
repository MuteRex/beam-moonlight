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

static void testLayoutGeometry()
{
    const float scales[] = { 1.0f, 1.5f, 2.0f, 2.5f };
    for (float scale : scales) {
        for (int screens = 1; screens <= MaxScreens; screens++) {
            Layout l = computeLayout(true, scale, screens);
            CHECK(l.screens == screens);
            CHECK(l.width == l.panel.w);
            CHECK(l.height == l.panel.y + l.panel.h);
            CHECK(inside(l.pill, { 0, 0, l.width, l.height }));

            for (int i = 0; i < RowCount; i++) {
                CHECK(inside(l.rows[i], l.panel));
                if (i > 0) {
                    CHECK(l.rows[i].y >= l.rows[i - 1].y + l.rows[i - 1].h);
                }
            }
            // Disconnect sits apart from the rest
            CHECK(l.rows[RowDisconnect].y > l.rows[RowMinimize].y + l.rows[RowMinimize].h);
            CHECK(l.footerY >= l.rows[RowDisconnect].y + l.rows[RowDisconnect].h);

            const SDL_Rect& row = l.rows[RowScreen];
            for (int i = 0; i < screens; i++) {
                CHECK(inside(l.screenChips[i], row));
                // Room for the "Screen" label on the left
                CHECK(l.screenChips[i].x >= row.x + (int)(80 * scale));
                if (i > 0) {
                    CHECK(!overlaps(l.screenChips[i], l.screenChips[i - 1]));
                    CHECK(l.screenChips[i].x > l.screenChips[i - 1].x);
                }
            }
        }
    }
}

static void testScreenCountClamped()
{
    CHECK(computeLayout(true, 1.0f, 0).screens == 1);
    CHECK(computeLayout(true, 1.0f, -4).screens == 1);
    CHECK(computeLayout(true, 1.0f, 99).screens == MaxScreens);
    // A wide menu only when many screens need the room
    CHECK(computeLayout(true, 1.0f, 2).width == computeLayout(true, 1.0f, 1).width);
    CHECK(computeLayout(true, 1.0f, 12).width > computeLayout(true, 1.0f, 2).width);
}

static int centerX(const SDL_Rect& r) { return r.x + r.w / 2; }
static int centerY(const SDL_Rect& r) { return r.y + r.h / 2; }

static void testHitTestClosed()
{
    Layout l = computeLayout(false, 1.0f, 2);
    CHECK(l.width == l.pill.w);
    CHECK(hitTest(l, false, false, centerX(l.pill), centerY(l.pill)) == HitPill);
    CHECK(hitTest(l, false, true, centerX(l.pill), centerY(l.pill)) == HitNone);
    CHECK(hitTest(l, false, false, l.width + 5, l.height + 5) == HitNone);

    // A cursor pushed against the top edge still hits the pill, but not beside it
    CHECK(l.pill.y > 0);
    CHECK(hitTest(l, false, false, centerX(l.pill), 0) == HitPill);
    CHECK(hitTest(l, false, true, centerX(l.pill), 0) == HitNone);
    CHECK(hitTest(l, false, false, l.pill.x - 1, 0) == HitNone);
    CHECK(hitTest(l, false, false, l.pill.x + l.pill.w, 0) == HitNone);
}

static void testHitTestOpen()
{
    Layout l = computeLayout(true, 1.0f, 3);
    CHECK(hitTest(l, true, false, centerX(l.pill), centerY(l.pill)) == HitPill);
    // The pill can be hidden while the menu is open (Ctrl+Alt+Shift+B)
    CHECK(hitTest(l, true, true, centerX(l.pill), centerY(l.pill)) != HitPill);

    for (int i = 0; i < RowCount; i++) {
        // Left side of each row: the label, never a chip
        CHECK(hitTest(l, true, false, l.rows[i].x + 10, centerY(l.rows[i])) == i);
    }
    for (int i = 0; i < l.screens; i++) {
        CHECK(hitTest(l, true, false, centerX(l.screenChips[i]), centerY(l.screenChips[i])) == HitScreenChip + i);
    }

    // The gap above Disconnect is panel, not a row
    int gapY = l.rows[RowMinimize].y + l.rows[RowMinimize].h + 2;
    CHECK(hitTest(l, true, false, centerX(l.panel), gapY) == HitPanel);
    CHECK(hitTest(l, true, false, l.width + 5, 5) == HitNone);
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

static void testNoticeLayout()
{
    for (float scale : { 1.0f, 2.0f }) {
        Layout plain = computeLayout(false, scale, 2);
        Layout l = computeLayout(false, scale, 2, (int)(400 * scale), (int)(54 * scale));
        CHECK(l.notice.w == (int)(400 * scale) && l.notice.h == (int)(54 * scale));
        CHECK(l.notice.y >= l.pill.y + l.pill.h);
        CHECK(l.height == l.notice.y + l.notice.h);
        CHECK(l.width >= l.notice.w && l.notice.x >= 0);
        // The pill stays centred, so it hit-tests where it is drawn
        CHECK(l.pill.x + l.pill.w / 2 == l.width / 2 || l.pill.x + l.pill.w / 2 == l.width / 2 - 1 ||
              l.pill.x + (l.pill.w + 1) / 2 == l.width / 2);
        CHECK(hitTest(l, false, false, l.pill.x + 5, l.pill.y + 5) == HitPill);
        // The card itself takes no clicks
        CHECK(hitTest(l, false, false, l.notice.x + 5, l.notice.y + 5) == HitNone);
        // No notice: same layout as before
        CHECK(plain.notice.w == 0 && plain.height == plain.pill.y + plain.pill.h);
        // Hidden while the menu is open
        CHECK(computeLayout(true, scale, 2, 400, 54).notice.w == 0);
    }
    // A notice narrower than the pill doesn't shrink it
    Layout narrow = computeLayout(false, 1.0f, 2, 20, 30);
    CHECK(narrow.width >= narrow.pill.w);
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
    testScreenCountClamped();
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

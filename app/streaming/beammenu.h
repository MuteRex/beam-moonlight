#pragma once

// Beam: in-stream menu logic without SDL windows or a connection (tests/beam)

#include <SDL.h>
#include <vector>

namespace BeamMenu {

// Row order; SdlInputHandler::ControlsItem mirrors it (checked by static_assert)
enum Row {
    RowLocalCursor,
    RowFullScreen,
    RowImmersion,
    RowScreen,
    RowStats,
    RowPaste,
    RowReleaseMouse,
    RowMinimize,
    RowDisconnect,
    RowCount
};

// Hit-test results besides a row index
const int HitPanel = -3;        // inside the menu, between controls
const int HitNone = -2;
const int HitPill = -1;
const int HitScreenChip = 100;  // + screen index
const int HitStatsChoice = 200; // + 0 Off, 1 Basic, 2 Standard, 3 Advanced

// Sunshine switches monitors on Ctrl+Alt+Shift+F1..F12
const int MaxScreens = 12;
const int StatsChoices = 4;

// What the layout needs to know; text widths are measured by the renderer
struct LayoutInput {
    float scale;
    int viewportWidth;          // overlay pixels; 0 = unknown, centred
    float position;             // pill centre along the top edge, 0 left .. 1 right
    bool menuOpen;              // lay out the panel (also while it animates shut)
    int screens;                // the Screen row shows only for 2 or more
    int pillWidth;              // the lit pill (dot, name, ping)
    int screenChoiceWidth;      // one screen button
    int statsChoiceWidths[StatsChoices];
    int disconnectWidth;
    int keysWidth;              // "Menu" and its keycaps
    int noticeWidth, noticeHeight;  // 0 = no notice (never shown with the menu)
};

// Rects are in overlay-surface pixels. The surface goes at `originX` in the
// viewport, or centred when the viewport width is unknown.
struct Layout {
    int originX;
    bool centred;
    int width, height;
    SDL_Rect handle;            // idle: signal bars hanging from the top edge
    SDL_Rect pill;              // hovered or open
    SDL_Rect panel;
    SDL_Rect header;            // health line and stream details
    // Tiles for Fullscreen, Minimize, Paste and Release mouse; full-width rows
    // for the switches and choices; the Disconnect button. Screen's rect is
    // empty when the row is hidden.
    SDL_Rect rows[RowCount];
    SDL_Rect screenChips[MaxScreens];
    int screens;                // screen buttons laid out (0 = row hidden)
    SDL_Rect statsChoices[StatsChoices];
    SDL_Rect keys;
    SDL_Rect notice;            // zero size when there is none
};

Layout computeLayout(const LayoutInput& input);

int hitTest(const Layout& layout, bool menuOpen, bool pillHidden, int x, int y);

// True for the items drawn as tiles
bool isTile(int row);

// A value easing towards a target (ease-out cubic), for the overlay's motion
struct Tween {
    float from, to;
    Uint32 start, duration;
};

float tweenValue(const Tween& tween, Uint32 now);
bool tweenRunning(const Tween& tween, Uint32 now);
// Retarget from wherever the value is now; `fullMs` is for a 0 -> 1 change
void tweenTo(Tween& tween, float target, Uint32 now, Uint32 fullMs);

// Pill position after dragging it `dx` viewport pixels from `start`
float draggedPosition(float start, int dx, int viewportWidth);

// Stream health, judged once a second from the decoder's stats window. A
// warning needs a few bad seconds in a row, so one hiccup doesn't nag.
enum Health {
    HealthOk,
    HealthNetwork,      // frames lost on the network
    HealthDecode,       // this computer decodes slower than the frame rate
    HealthHostEncode,   // the host takes too long per frame
};

struct HealthSample {
    double networkDropPct;
    double decodeMs;
    double hostMs;      // 0 = not reported
    int targetFps;
};

struct HealthState {
    int badNetwork, badDecode, badHost;   // consecutive bad seconds
};

const double HealthDropPct = 5.0;
const int HealthNetworkSeconds = 2;
const int HealthSlowSeconds = 3;
const double HealthHostMs = 20.0;

// The worst problem that has lasted long enough, or HealthOk
int evaluateHealth(HealthState& state, const HealthSample& sample);

// Snap back to live: with this many frames already waiting to be decoded,
// drop them and wait for a fresh IDR (Moonlight would play the backlog until
// 15 frames pile up). At most once per CatchUpCooldownMs, since each IDR is a
// burst of data on a link that is already struggling.
const int CatchUpBacklog = 4;
const Uint32 CatchUpCooldownMs = 2000;

// `lastMs` is the tick of the previous catch-up (0 = never) and is updated
bool shouldCatchUp(int pendingFrames, bool isIdr, Uint32 nowMs, Uint32& lastMs);

// Keys that never reach the host (BEAM_LOCAL_KEYS="F13, Scroll Lock"), like
// Parsec's "Ignore Hotkey" for a push-to-talk key. Names are SDL key names;
// unknown names are skipped.
std::vector<SDL_Keycode> parseKeyList(const char* list);

// Host cursor from beam-cursord (Beam's host helper). KMS gives the cursor
// image and where its top-left sits, not the hotspot, so the hotspot is
// worked out from where Desktop mode told the host to put the pointer:
// hotspot = pointer - image top-left.
struct HotspotSolver {
    int sentX, sentY;        // last pointer position sent, host pixels
    Uint32 sentAt;           // when it got there (0 = nothing sent)
    int planeX, planeY;      // last cursor image top-left reported, host pixels
    Uint32 planeAt;          // when that report arrived (0 = none)
};

// Pointer still this long and the plane reported after it stopped: the
// report shows where the pointer came to rest, so pointer - plane is exact
const Uint32 HotspotRestMs = 100;

void hotspotReset(HotspotSolver& solver);
void hotspotSent(HotspotSolver& solver, int hostX, int hostY, Uint32 now);
void hotspotPlane(HotspotSolver& solver, int planeX, int planeY, Uint32 now);
// True with the hotspot (relative to the image top-left) once it is clear;
// `maxW/H` bound it to the cursor buffer
bool hotspotResolve(const HotspotSolver& solver, Uint32 now, int maxW, int maxH, int* hotX, int* hotY);

// One mouse mode, like Parsec: the mouse is free (absolute, drawn here) until
// the host hides its cursor while you are using the mouse in the stream, which
// means a game took it; then it is locked (relative) until the host's cursor
// shows again. A video player hiding the cursor while the mouse rests doesn't
// lock: moving shows its cursor again before MouseLockConfirmMs is up.
struct MouseLock {
    bool known;          // a visibility report has arrived
    bool visible;
    Uint32 changedAt;    // when the visibility last changed
    Uint32 usedSince;    // first mouse use while hidden (0 = none yet)
};

enum MouseLockAction { MouseLockNone, MouseLockLock, MouseLockUnlock };

const Uint32 MouseLockConfirmMs = 300;  // longer than a round trip plus the helper's poll
const Uint32 MouseUnlockMs = 150;

void mouseLockReport(MouseLock& state, bool visible, Uint32 now);
// The mouse moved or clicked in the stream
void mouseLockUsed(MouseLock& state, Uint32 now);
// The helper went away: nothing is known about the host any more
void mouseLockForget(MouseLock& state);
// What to do now; asks again every tick until the caller's state matches
int mouseLockStep(const MouseLock& state, bool locked, Uint32 now);

// Windowed stream: the window's own edges resize it, so it can be resized
// even when GNOME has snapped it (libdecor drops its resize borders then).
// Left, right and bottom edges and all four corners; the top edge only at
// its corners, so the pill and the title bar stay clickable.
enum ResizeEdge { ResizeNone, ResizeTopLeft, ResizeTopRight, ResizeLeft, ResizeRight,
                  ResizeBottomLeft, ResizeBottom, ResizeBottomRight };
const int ResizeEdgePx = 6;
const int ResizeCornerPx = 16;
int resizeEdge(int x, int y, int width, int height);

// KMS cursor pixels are premultiplied ARGB8888; SDL cursors want straight alpha
void unpremultiply(Uint32* pixels, int count);

// Matches StreamingPreferences::CaptureSysKeysMode (static_assert in controls.cpp)
enum CaptureMode { CaptureOff, CaptureFullScreen, CaptureAlways };

bool immersionOn(int captureMode, bool fullScreen);
int toggledCaptureMode(int captureMode, bool fullScreen);

struct KeyEvent {
    short keyCode;
    char action;
    char modifiers;
};

// Sunshine matches its shortcuts on modifier key-downs, not modifier flags.
// Ctrl+Alt+Shift+`vk` (a Windows VK code), sent as separate key events.
std::vector<KeyEvent> sunshineChord(short vk);
std::vector<KeyEvent> screenSwitchChord(int index);

// Sunshine's Ctrl+Alt+Shift+N flips whether it draws the cursor into the
// video. It is one global flag on the host that outlives the session.
const short HostCursorKey = 0x4E;

// With the local cursor on, the client draws the cursor (no lag) and the host
// stops drawing its own. Independent of the lock, so locking never sends the
// chord (its Ctrl/Alt/Shift would reach the game).
bool wantHostCursorHidden(bool localCursor);

}

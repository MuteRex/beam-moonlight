// Beam: clickable in-session pill and options menu drawn over the stream.
//
// The pill sits top-center. Clicking it (or Ctrl+Alt+Shift+B, the only way
// while a game has the mouse locked) opens a menu whose items invoke the existing special key combo handlers, so no stream
// control logic is duplicated here. The pill and menu are composited into a
// single surface and handed to the OverlayManager, which every renderer
// already knows how to draw.

#include "input.h"

#include <Limelight.h>
#include "SDL_compat.h"
#include "streaming/session.h"
#include "streaming/beamdraw.h"
#include "streaming/beammenu.h"
#include "streaming/beampill.h"
#include "streaming/beamlive.h"
#include "streaming/beamnotice.h"
#include "streaming/beamstats.h"

using namespace BeamDraw;

namespace {

const int k_ScreenChipBase = BeamMenu::HitScreenChip;

}

void SdlInputHandler::setControlsVisible(bool visible)
{
    // Every menu item needs a row, and Disconnect must be the last one
    static_assert((int)ControlsItemMax == (int)BeamMenu::RowCount, "menu rows out of sync");
    static_assert((int)ControlsItemDisconnect == (int)BeamMenu::RowDisconnect, "Disconnect must be last");
    static_assert((int)ControlsItemImmersion == (int)BeamMenu::RowImmersion, "Immersion row out of sync");
    static_assert((int)ControlsItemLocalCursor == (int)BeamMenu::RowLocalCursor, "Local cursor row out of sync");
    static_assert((int)ControlsItemScreen == (int)BeamMenu::RowScreen, "Screen row out of sync");
    static_assert(ControlsItemPill == BeamMenu::HitPill && ControlsItemNone == BeamMenu::HitNone &&
                  ControlsItemPanel == BeamMenu::HitPanel, "hit values out of sync");
    static_assert(k_ControlsMaxScreens == BeamMenu::MaxScreens, "screen button count out of sync");
    static_assert((int)StreamingPreferences::CSK_OFF == (int)BeamMenu::CaptureOff &&
                  (int)StreamingPreferences::CSK_FULLSCREEN == (int)BeamMenu::CaptureFullScreen &&
                  (int)StreamingPreferences::CSK_ALWAYS == (int)BeamMenu::CaptureAlways, "capture modes out of sync");

#ifdef Q_OS_LINUX
    m_ControlsVisible = visible;
#else
    // The overlay is only positioned by the Linux renderers
    m_ControlsVisible = false;
    (void)visible;
#endif

    if (!m_ControlsVisible) {
        m_ControlsMenuOpen = false;
    }

    refreshControls();
}

void SdlInputHandler::refreshControls()
{
    float scale = 1.0f;
    SDL_DisplayMode mode;
    if (m_Window != nullptr && SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(m_Window), &mode) == 0) {
        scale = SDL_max(1.0f, SDL_min(2.5f, mode.h / 1080.0f));
    }

    // Fonts are sized for the scale, so reopen them if it changed
    if (scale != m_ControlsScale) {
        cleanupControls();
        m_ControlsScale = scale;
    }

    renderControls();
}

void SdlInputHandler::cleanupControls()
{
    if (m_ControlsAnimTimer != 0) {
        SDL_RemoveTimer(m_ControlsAnimTimer);
        m_ControlsAnimTimer = 0;
    }

    TTF_Font** fonts[] = { &m_ControlsFont, &m_ControlsBodyFont, &m_ControlsSmallFont, &m_ControlsTinyFont };
    bool opened = false;
    for (TTF_Font** font : fonts) {
        if (*font != nullptr) {
            TTF_CloseFont(*font);
            *font = nullptr;
            opened = true;
        }
    }
    if (opened) {
        // Balances the TTF_Init() in renderControls()
        TTF_Quit();
    }
}

bool SdlInputHandler::controlsAcceptPointer()
{
    // With relative mouse capture there is no on-screen cursor to click with,
    // so the pill only takes clicks while the mouse is free or uncaptured.
    // The menu itself releases capture while it is open.
    return m_ControlsVisible &&
            (m_ControlsMenuOpen || (!m_ControlsPillHidden && (m_AbsoluteMouseMode || !isCaptureActive())));
}

int SdlInputHandler::controlsHitTest(int windowX, int windowY)
{
    int windowWidth, windowHeight;
    SDL_GetWindowSize(m_Window, &windowWidth, &windowHeight);

    int x, y;
    if (!Session::get()->getOverlayManager().windowPointToOverlay(Overlay::OverlayControls,
                                                                  windowX, windowY,
                                                                  windowWidth, windowHeight,
                                                                  &x, &y)) {
        return ControlsItemNone;
    }

    // The layout as last drawn, so hits land where things are on screen
    return BeamMenu::hitTest(m_ControlsLayout, m_ControlsMenuOpen, m_ControlsPillHidden, x, y);
}

bool SdlInputHandler::viewportPixels(int* width, float* pixelsPerPoint)
{
    int points, h, pixels;
    SDL_GetWindowSize(m_Window, &points, &h);
    SDL_GetWindowSizeInPixels(m_Window, &pixels, &h);
    if (points <= 0 || pixels <= 0) {
        return false;
    }
    *width = pixels;
    *pixelsPerPoint = (float)pixels / points;
    return true;
}

void SdlInputHandler::setControlsHostName(const char* name)
{
    SDL_strlcpy(m_ControlsHostName, name != nullptr && name[0] != 0 ? name : "Beam", sizeof(m_ControlsHostName));
}

bool SdlInputHandler::handleControlsButtonEvent(SDL_MouseButtonEvent* event)
{
    bool pillPressed = m_ControlsPressedItem == ControlsItemPill;

    // A press on the pill owns the button until it's released, wherever that is
    if (!controlsAcceptPointer() && !pillPressed) {
        return false;
    }

    int hit = controlsHitTest(event->x, event->y);

    if (event->button == SDL_BUTTON_LEFT && event->state == SDL_RELEASED && m_PillDragging) {
        m_PillDragging = false;
        m_ControlsPressedItem = ControlsItemNone;
        // Beam keeps the spot for next time
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "BEAM-PILL-POSITION %.4f", m_PillPosition);
        updateControlsLit();
        renderControls();
        return true;
    }

    if (!m_ControlsMenuOpen) {
        if (hit != ControlsItemPill && !pillPressed) {
            return false;
        }

        if (event->button == SDL_BUTTON_LEFT) {
            if (event->state == SDL_PRESSED) {
                m_ControlsPressedItem = ControlsItemPill;
                m_PillPressX = event->x;
                m_PillDragStart = m_PillPosition;
            }
            else {
                m_ControlsPressedItem = ControlsItemNone;
                if (hit == ControlsItemPill) {
                    setControlsMenuOpen(true);
                }
            }
        }

        // Clicks on the pill never reach the host
        return true;
    }

    // While the menu is open, it owns all clicks
    if (event->state == SDL_PRESSED) {
        m_ControlsPressedItem = hit;
        if (hit == ControlsItemPill && event->button == SDL_BUTTON_LEFT) {
            m_PillPressX = event->x;
            m_PillDragStart = m_PillPosition;
        }
        return true;
    }

    int pressed = m_ControlsPressedItem;
    m_ControlsPressedItem = ControlsItemNone;

    if (event->button != SDL_BUTTON_LEFT || hit != pressed) {
        return true;
    }

    if (hit == ControlsItemPill || hit == ControlsItemNone) {
        // Clicking the pill again or anywhere outside the menu dismisses it
        setControlsMenuOpen(false);
    }
    else if (hit >= BeamMenu::HitStatsChoice) {
        setStatsLevel(hit - BeamMenu::HitStatsChoice);
        renderControls();
    }
    else if (hit >= k_ScreenChipBase) {
        // Keep the menu open so the new screen can be seen behind it
        switchHostScreen(hit - k_ScreenChipBase);
        renderControls();
    }
    else if (hit == ControlsItemScreen) {
        switchHostScreen((m_ControlsScreen + 1) % m_ControlsScreens);
        renderControls();
    }
    else if (hit == ControlsItemImmersion) {
        if (m_SpecialKeyCombos[KeyComboToggleKeyboardGrab].enabled) {
            toggleImmersion();
            renderControls();
        }
    }
    else if (hit == ControlsItemLocalCursor) {
        m_LocalCursor = !m_LocalCursor;
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "BEAM-LOCAL-CURSOR %s", m_LocalCursor ? "on" : "off");
        applyLocalCursor();
        renderControls();
    }
    else if (hit == ControlsItemStats) {
        // Off → Basic → Standard → Advanced → Off
        Overlay::OverlayManager& overlays = Session::get()->getOverlayManager();
        int level = overlays.isOverlayEnabled(Overlay::OverlayDebug) ? BeamStats::level() : 0;
        setStatsLevel((level + 1) % BeamMenu::StatsChoices);
        renderControls();
    }
    else if (hit >= 0 && comboForItem(hit) != KeyComboMax) {
        KeyCombo combo = comboForItem(hit);

        // Close first so capture is restored before the action changes it
        setControlsMenuOpen(false);

        if (m_SpecialKeyCombos[combo].enabled) {
            performSpecialKeyCombo(combo);
        }
    }

    return true;
}

void SdlInputHandler::setStatsLevel(int level)
{
    Overlay::OverlayManager& overlays = Session::get()->getOverlayManager();
    if (level <= 0) {
        overlays.setOverlayState(Overlay::OverlayDebug, false);
        return;
    }
    BeamStats::setLevel(SDL_min(level, (int)BeamStats::LevelAdvanced));
    if (!overlays.isOverlayEnabled(Overlay::OverlayDebug)) {
        overlays.setOverlayState(Overlay::OverlayDebug, true);
    }
    BeamStats::refresh();
}

void SdlInputHandler::handleControlsMotionEvent(int windowX, int windowY)
{
    if (m_ControlsPressedItem == ControlsItemPill) {
        int viewportWidth;
        float ratio;
        if (viewportPixels(&viewportWidth, &ratio)) {
            int dx = (int)((windowX - m_PillPressX) * ratio);
            // A few pixels of slack, so a click with a shaky hand still opens the menu
            if (!m_PillDragging && SDL_abs(dx) >= (int)(5 * m_ControlsScale)) {
                m_PillDragging = true;
                updateControlsLit();
            }
            if (m_PillDragging) {
                float position = BeamMenu::draggedPosition(m_PillDragStart, dx, viewportWidth);
                if ((int)(position * viewportWidth) != (int)(m_PillPosition * viewportWidth)) {
                    m_PillPosition = position;
                    renderControls();
                }
                return;
            }
        }
    }

    int hit = controlsAcceptPointer() ? controlsHitTest(windowX, windowY) : (int)ControlsItemNone;
    if (hit == ControlsItemPanel) {
        hit = ControlsItemNone;
    }

    if (hit != m_ControlsHoveredItem) {
        m_ControlsHoveredItem = hit;
        updateControlsLit();
        renderControls();
    }

    bool pointerOver = controlsAcceptPointer() && controlsHitTest(windowX, windowY) != ControlsItemNone;
    if (pointerOver != m_ControlsPointerOver) {
        m_ControlsPointerOver = pointerOver;
        updateControlsCursor();
    }
}

void SdlInputHandler::updateControlsLit()
{
    bool lit = m_ControlsMenuOpen || m_PillDragging || m_ControlsHoveredItem == ControlsItemPill;
    Uint32 now = SDL_GetTicks();
    if (m_ControlsLitAnim.to != (lit ? 1.0f : 0.0f)) {
        BeamMenu::tweenTo(m_ControlsLitAnim, lit ? 1.0f : 0.0f, now, lit ? 150 : 220);
        scheduleControlsAnimation();
    }
}

namespace {

Uint32 SDLCALL animationTimerCallback(Uint32, void*)
{
    SDL_Event event = {};
    event.type = SDL_USEREVENT;
    event.user.code = SDL_CODE_BEAM_ANIMATE;
    SDL_PushEvent(&event);
    return 0;
}

}

void SdlInputHandler::scheduleControlsAnimation()
{
    if (m_ControlsAnimTimer == 0) {
        // About one frame at 60 Hz; each step schedules the next while it runs
        m_ControlsAnimTimer = SDL_AddTimer(15, animationTimerCallback, nullptr);
    }
}

void SdlInputHandler::stepControlsAnimation()
{
    m_ControlsAnimTimer = 0;
    renderControls();
    Uint32 now = SDL_GetTicks();
    if (BeamMenu::tweenRunning(m_ControlsOpenAnim, now) || BeamMenu::tweenRunning(m_ControlsLitAnim, now)) {
        scheduleControlsAnimation();
    }
}

void SdlInputHandler::onLiveStatus()
{
    BeamLive::Info status;
    if (!BeamLive::current(&status)) {
        return;
    }
    // The idle tab only shows health; the pill and panel show the numbers too
    bool showing = m_ControlsMenuOpen || m_ControlsLitAnim.to > 0;
    if (showing || status.health != m_ControlsHealthShown) {
        m_ControlsHealthShown = status.health;
        renderControls();
    }
}

void SdlInputHandler::updateControlsCursor()
{
    // The host's cursor shape outside the pill and menu, the arrow over them
    applyHostCursorShape();

    // Without the local cursor, the free mouse is hidden and the host draws one
    // into the video, but the overlay is drawn over that. Show the real cursor
    // while it's over the pill or menu, or while the menu is open.
    if (!isCaptureActive() || !m_AbsoluteMouseMode ||
            m_MouseCursorCapturedVisibilityState != SDL_DISABLE) {
        return;
    }

    SDL_ShowCursor((m_ControlsPointerOver || m_ControlsMenuOpen) ? SDL_ENABLE : SDL_DISABLE);
}

void SdlInputHandler::setControlsMenuOpen(bool open)
{
    if (!m_ControlsVisible || open == m_ControlsMenuOpen) {
        return;
    }

    if (open) {
        if (isCaptureActive()) {
            // Buttons held when the menu opens would otherwise never be released on the host
            Uint32 buttons = SDL_GetMouseState(nullptr, nullptr);
            static const struct { Uint32 sdl; int ml; } buttonMap[] = {
                { SDL_BUTTON_LMASK, BUTTON_LEFT }, { SDL_BUTTON_MMASK, BUTTON_MIDDLE },
                { SDL_BUTTON_RMASK, BUTTON_RIGHT }, { SDL_BUTTON_X1MASK, BUTTON_X1 },
                { SDL_BUTTON_X2MASK, BUTTON_X2 },
            };
            for (const auto& button : buttonMap) {
                if (buttons & button.sdl) {
                    LiSendMouseButtonEvent(BUTTON_ACTION_RELEASE, button.ml);
                }
            }

            // Relative capture hides the cursor, so release it while the menu is up
            if (!m_AbsoluteMouseMode) {
                m_ControlsRestoreCapture = true;
                setCaptureActive(false);
            }
        }
    }
    else if (m_ControlsRestoreCapture) {
        m_ControlsRestoreCapture = false;
        setCaptureActive(true);
    }

    m_ControlsMenuOpen = open;
    m_ControlsPressedItem = ControlsItemNone;
    m_ControlsHoveredItem = ControlsItemNone;
    BeamMenu::tweenTo(m_ControlsOpenAnim, open ? 1.0f : 0.0f, SDL_GetTicks(), open ? 280 : 180);
    updateControlsLit();
    scheduleControlsAnimation();
    renderControls();
    updateControlsCursor();
}

void SdlInputHandler::renderControls()
{
    Overlay::OverlayManager& overlayManager = Session::get()->getOverlayManager();
    Uint32 now = SDL_GetTicks();
    float open = BeamMenu::tweenValue(m_ControlsOpenAnim, now);
    float lit = BeamMenu::tweenValue(m_ControlsLitAnim, now);

    BeamNotice::Notice notice;
    bool hasNotice = m_ControlsVisible && BeamNotice::current(&notice);

    if (!m_ControlsVisible || (m_ControlsPillHidden && !m_ControlsMenuOpen && open <= 0 && !hasNotice)) {
        SDL_zero(m_ControlsLayout);
        overlayManager.updateOverlaySurface(Overlay::OverlayControls, nullptr);
        return;
    }

    if (m_ControlsFont == nullptr && m_ControlsBodyFont == nullptr) {
        if (TTF_Init() != 0) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "TTF_Init() failed: %s",
                        TTF_GetError());
            return;
        }
        auto pt = [this](int size) { return (int)(size * m_ControlsScale + 0.5f); };
        m_ControlsFont = openFont(pt(14));
        m_ControlsBodyFont = openRegularFont(pt(14));
        m_ControlsSmallFont = openRegularFont(pt(12));
        m_ControlsTinyFont = openFont(pt(11));
        if (m_ControlsFont == nullptr && m_ControlsBodyFont == nullptr) {
            cleanupControls();
            return;
        }
    }

    BeamLive::Info live;
    bool haveLive = BeamLive::current(&live);

    BeamPill::View view = {};
    view.scale = m_ControlsScale;
    view.pillHidden = m_ControlsPillHidden;
    view.hovered = m_ControlsHoveredItem;
    view.dragging = m_PillDragging;
    view.open = open;
    view.lit = lit;
    view.hostName = m_ControlsHostName;
    view.pingMs = haveLive ? live.pingMs : -1;
    view.health = haveLive ? live.health : BeamMenu::HealthOk;
    view.haveStats = haveLive && live.videoHeight > 0;
    view.videoHeight = live.videoHeight;
    view.fps = live.fps;
    view.codec = live.codec;
    view.mbps = live.mbps;
    view.fullScreen = (SDL_GetWindowFlags(m_Window) & SDL_WINDOW_FULLSCREEN) != 0;
    view.localCursor = m_LocalCursor;
    view.immersion = isImmersionOn();
    view.pasting = isPasting();
    view.captured = isCaptureActive() || m_ControlsRestoreCapture;
    view.statsLevel = overlayManager.isOverlayEnabled(Overlay::OverlayDebug) ? BeamStats::level() : 0;
    view.screens = m_ControlsScreens;
    view.currentScreen = m_ControlsScreen;
    for (int i = 0; i < ControlsItemMax; i++) {
        KeyCombo combo = comboForItem(i);
        view.enabled[i] = combo == KeyComboMax || m_SpecialKeyCombos[combo].enabled;
    }
    // Without a desktop environment system keys are always captured
    view.enabled[ControlsItemImmersion] = m_SpecialKeyCombos[KeyComboToggleKeyboardGrab].enabled;
    view.notice = hasNotice;
    view.noticeWarning = hasNotice && notice.level == BeamNotice::LevelWarning;
    view.noticeTitle = hasNotice ? notice.title : "";
    view.noticeDetail = hasNotice ? notice.detail : "";

    BeamPill::Fonts fonts = { m_ControlsFont, m_ControlsBodyFont, m_ControlsSmallFont, m_ControlsTinyFont };
    BeamMenu::LayoutInput input = {};
    BeamPill::measure(view, fonts, &input);
    float ratio;
    if (!viewportPixels(&input.viewportWidth, &ratio)) {
        input.viewportWidth = 0;
    }
    input.position = m_PillPosition;
    // Laid out open until the panel has finished closing
    input.menuOpen = m_ControlsMenuOpen || open > 0;
    if (input.menuOpen) {
        input.noticeWidth = input.noticeHeight = 0;
    }
    m_ControlsLayout = BeamMenu::computeLayout(input);

    overlayManager.setOverlayOriginX(Overlay::OverlayControls, m_ControlsLayout.centred ? -1 : m_ControlsLayout.originX);
    overlayManager.updateOverlaySurface(Overlay::OverlayControls, BeamPill::render(view, fonts, m_ControlsLayout));
}

SdlInputHandler::KeyCombo SdlInputHandler::comboForItem(int item)
{
    switch (item) {
    case ControlsItemFullScreen: return KeyComboToggleFullScreen;
    case ControlsItemStats: return KeyComboToggleStatsOverlay;
    case ControlsItemPaste: return KeyComboPasteText;
    case ControlsItemReleaseMouse: return KeyComboUngrabInput;
    case ControlsItemMinimize: return KeyComboToggleMinimize;
    case ControlsItemDisconnect: return KeyComboQuit;
    default: return KeyComboMax;   // handled in the menu itself
    }
}

bool SdlInputHandler::isImmersionOn()
{
    // The mode, not whether the grab is live: the grab is dropped while the
    // menu has the mouse released, and the menu should still say "On"
    bool fullScreen = (SDL_GetWindowFlags(m_Window) & SDL_WINDOW_FULLSCREEN) != 0;
    return BeamMenu::immersionOn(m_CaptureSystemKeysMode, fullScreen);
}

void SdlInputHandler::toggleImmersion()
{
    // Ctrl+Alt+Shift combos stay local, so Ctrl+Alt+Shift+B still opens the menu
    bool fullScreen = (SDL_GetWindowFlags(m_Window) & SDL_WINDOW_FULLSCREEN) != 0;
    m_CaptureSystemKeysMode = (StreamingPreferences::CaptureSysKeysMode)
            BeamMenu::toggledCaptureMode(m_CaptureSystemKeysMode, fullScreen);
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Beam: send shortcuts to PC %s",
                m_CaptureSystemKeysMode == StreamingPreferences::CSK_ALWAYS ? "on" : "off");
    updateKeyboardGrabState();
}

namespace {

// Sunshine on Linux drops back-to-back key events
int sendKeysThreadProc(void* data)
{
    std::vector<BeamMenu::KeyEvent>* events = (std::vector<BeamMenu::KeyEvent>*)data;
    for (const BeamMenu::KeyEvent& event : *events) {
        LiSendKeyboardEvent2(event.keyCode, event.action, event.modifiers, 0);
        SDL_Delay(15);
    }
    delete events;
    return 0;
}

}

void SdlInputHandler::switchHostScreen(int index)
{
    if (index < 0 || index >= m_ControlsScreens) {
        return;
    }

    auto* events = new std::vector<BeamMenu::KeyEvent>(BeamMenu::screenSwitchChord(index));
    SDL_Thread* thread = SDL_CreateThread(sendKeysThreadProc, "BeamScreen", events);
    if (thread == nullptr) {
        delete events;
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Beam: couldn't start screen switch: %s", SDL_GetError());
        return;
    }
    SDL_DetachThread(thread);

    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Beam: switching host to screen %d", index + 1);
    m_ControlsScreen = index;
}

void SdlInputHandler::applyLocalCursor()
{
    // The local cursor: SDL draws the free pointer with no stream latency,
    // like Parsec, and Sunshine stops drawing its own so there aren't two.
    // The shape comes from beam-cursord when it runs, else it's an arrow.
    bool local = BeamMenu::wantHostCursorHidden(m_LocalCursor);
    // The helper says the host hid its cursor: hide this one too
    bool hostHidden = m_HostCursorConnected && m_HostPlane.have && !m_HostPlane.visible;
    m_MouseCursorCapturedVisibilityState = local && !hostHidden ? SDL_ENABLE : SDL_DISABLE;
    if (isCaptureActive() && m_AbsoluteMouseMode) {
        SDL_ShowCursor(m_MouseCursorCapturedVisibilityState);
    }
    updateControlsCursor();

    if (local == m_HostCursorHidden) {
        return;
    }
    auto* events = new std::vector<BeamMenu::KeyEvent>(BeamMenu::sunshineChord(BeamMenu::HostCursorKey));
    SDL_Thread* thread = SDL_CreateThread(sendKeysThreadProc, "BeamCursor", events);
    if (thread == nullptr) {
        delete events;
        return;
    }
    SDL_DetachThread(thread);
    m_HostCursorHidden = local;

    // Beam reads this back from the log to know the host's state next time
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "BEAM-HOST-CURSOR %s", local ? "hidden" : "shown");
}

void SdlInputHandler::restoreHostCursor()
{
    if (!m_HostCursorHidden) {
        return;
    }
    // Synchronous: the connection closes right after this
    for (const BeamMenu::KeyEvent& event : BeamMenu::sunshineChord(BeamMenu::HostCursorKey)) {
        if (LiSendKeyboardEvent2(event.keyCode, event.action, event.modifiers, 0) != 0) {
            // Connection already gone; the host keeps its cursor hidden
            return;
        }
        SDL_Delay(15);
    }
    m_HostCursorHidden = false;
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "BEAM-HOST-CURSOR shown");
}

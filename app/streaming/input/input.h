#pragma once

#include "settings/streamingpreferences.h"
#include "backend/computermanager.h"

#include "SDL_compat.h"
#include <SDL_ttf.h>

#include "streaming/beammenu.h"

#include <map>
#include <string>
#include <vector>

namespace BeamCursor { class Client; struct Message; }

// Beam: asks the main thread to redraw the controls overlay (session.cpp)
#define SDL_CODE_BEAM_REFRESH_CONTROLS 120
// Beam: a message from the host cursor helper (beamcursor.h)
#define SDL_CODE_BEAM_CURSOR 121
// Beam: the pill's animation wants its next frame
#define SDL_CODE_BEAM_ANIMATE 122
// Beam: new connection status for the pill (beamlive.h)
#define SDL_CODE_BEAM_LIVE 123

struct GamepadState {
    SDL_GameController* controller;
    SDL_JoystickID jsId;
    short index;

#if !SDL_VERSION_ATLEAST(2, 0, 9)
    SDL_Haptic* haptic;
    int hapticMethod;
    int hapticEffectId;
#endif

    SDL_TimerID mouseEmulationTimer;
    uint32_t lastStartDownTime;

    bool clickpadButtonEmulationEnabled;
    bool emulatedClickpadButtonDown;

#if SDL_VERSION_ATLEAST(2, 0, 14)
    uint8_t gyroReportPeriodMs;
    float lastGyroEventData[SDL_arraysize(SDL_ControllerSensorEvent::data)];
    uint32_t lastGyroEventTime;

    uint8_t accelReportPeriodMs;
    float lastAccelEventData[SDL_arraysize(SDL_ControllerSensorEvent::data)];
    uint32_t lastAccelEventTime;
#endif

    int buttons;
    short lsX, lsY;
    short rsX, rsY;
    unsigned char lt, rt;
};


struct DualSenseOutputReport{
    uint8_t validFlag0;
    uint8_t validFlag1;

    /* For DualShock 4 compatibility mode. */
    uint8_t motorRight;
    uint8_t motorLeft;

    /* Audio controls */
    uint8_t reserved[4];
    uint8_t muteButtonLed;

    uint8_t powerSaveControl;
    uint8_t rightTriggerEffectType;
    uint8_t rightTriggerEffect[DS_EFFECT_PAYLOAD_SIZE];
    uint8_t leftTriggerEffectType;
    uint8_t leftTriggerEffect[DS_EFFECT_PAYLOAD_SIZE];
    uint8_t reserved2[6];

    /* LEDs and lightbar */
    uint8_t validFlag2;
    uint8_t reserved3[2];
    uint8_t lightbarSetup;
    uint8_t ledBrightness;
    uint8_t playerLeds;
    uint8_t lightbarRed;
    uint8_t lightbarGreen;
    uint8_t lightbarBlue;
};

// activeGamepadMask is a short, so we're bounded by the number of mask bits
#define MAX_GAMEPADS 16

#define MAX_FINGERS 2

#define GAMEPAD_HAPTIC_METHOD_NONE 0
#define GAMEPAD_HAPTIC_METHOD_LEFTRIGHT 1
#define GAMEPAD_HAPTIC_METHOD_SIMPLERUMBLE 2

#define GAMEPAD_HAPTIC_SIMPLE_HIFREQ_MOTOR_WEIGHT 0.33
#define GAMEPAD_HAPTIC_SIMPLE_LOWFREQ_MOTOR_WEIGHT 0.8

// Beam: one step of a paste: a key press/release, or a run of UTF-8 text
struct BeamPasteEvent {
    short keyCode;      // 0 = text event
    char action;
    char modifiers;
    std::string text;
};

class SdlInputHandler
{
public:
    explicit SdlInputHandler(StreamingPreferences& prefs, int streamWidth, int streamHeight);

    ~SdlInputHandler();

    void setWindow(SDL_Window* window);

    void handleKeyEvent(SDL_KeyboardEvent* event);

    void handleMouseButtonEvent(SDL_MouseButtonEvent* event);

    void handleMouseMotionEvent(SDL_MouseMotionEvent* event);

    void handleMouseWheelEvent(SDL_MouseWheelEvent* event);

    void handleControllerAxisEvent(SDL_ControllerAxisEvent* event);

    void handleControllerButtonEvent(SDL_ControllerButtonEvent* event);

    void handleControllerDeviceEvent(SDL_ControllerDeviceEvent* event);

#if SDL_VERSION_ATLEAST(2, 0, 14)
    void handleControllerSensorEvent(SDL_ControllerSensorEvent* event);

    void handleControllerTouchpadEvent(SDL_ControllerTouchpadEvent* event);
#endif

#if SDL_VERSION_ATLEAST(2, 24, 0)
    void handleJoystickBatteryEvent(SDL_JoyBatteryEvent* event);
#endif

    void handleJoystickArrivalEvent(SDL_JoyDeviceEvent* event);

    void sendText(QString& string);

    void rumble(uint16_t controllerNumber, uint16_t lowFreqMotor, uint16_t highFreqMotor);

    void rumbleTriggers(uint16_t controllerNumber, uint16_t leftTrigger, uint16_t rightTrigger);

    void setMotionEventState(uint16_t controllerNumber, uint8_t motionType, uint16_t reportRateHz);

    void setControllerLED(uint16_t controllerNumber, uint8_t r, uint8_t g, uint8_t b);

    void setAdaptiveTriggers(uint16_t controllerNumber, DualSenseOutputReport *report);

    void handleTouchFingerEvent(SDL_TouchFingerEvent* event);

    int getAttachedGamepadMask();

    void raiseAllKeys();

    void notifyMouseLeave();

    void notifyFocusLost();

    void notifyFocusGained();

    bool isCaptureActive();

    bool isSystemKeyCaptureActive();

    void setCaptureActive(bool active);

    bool isMouseInVideoRegion(int mouseX, int mouseY, int windowWidth = -1, int windowHeight = -1);

    void updateKeyboardGrabState();

    void updatePointerRegionLock();

    // Beam: in-session pill/menu overlay (controls.cpp)
    void setControlsVisible(bool visible);

    void refreshControls();

    // Beam: next frame of the pill's animation, and new connection status
    void stepControlsAnimation();
    void onLiveStatus();

    // Beam: the PC's name, shown in the pill
    void setControlsHostName(const char* name);

    // Beam: the local (instant) cursor, and the host's back before disconnecting
    void applyLocalCursor();

    void restoreHostCursor();

    // Beam: host cursor helper (BEAM_CURSOR_HELPER=host:port): the host's own
    // cursor shape, and locking the mouse while a game hides the host's
    // cursor (see BeamMenu::MouseLock). hostcursor.cpp.
    void startHostCursor();

    void stopHostCursor();

    void handleHostCursorEvent(BeamCursor::Message* message);

    static
    QString getUnmappedGamepads();

private:
    enum KeyCombo {
        KeyComboQuit,
        KeyComboUngrabInput,
        KeyComboToggleFullScreen,
        KeyComboToggleStatsOverlay,
        KeyComboToggleMouseMode,
        KeyComboToggleCursorHide,
        KeyComboToggleMinimize,
        KeyComboPasteText,
        KeyComboTogglePointerRegionLock,
        KeyComboQuitAndExit,
        KeyComboToggleKeyboardGrab,
        KeyComboToggleControlsMenu,
        KeyComboMax
    };

    GamepadState*
    findStateForGamepad(SDL_JoystickID id);

    void sendGamepadState(GamepadState* state);

    void sendGamepadBatteryState(GamepadState* state, SDL_JoystickPowerLevel level);

    void handleAbsoluteFingerEvent(SDL_TouchFingerEvent* event);

    void emulateAbsoluteFingerEvent(SDL_TouchFingerEvent* event);

    void disableTouchFeedback();

    void handleRelativeFingerEvent(SDL_TouchFingerEvent* event);

    void performSpecialKeyCombo(KeyCombo combo);

    void typeTextAsKeys(const char* text);

    static void buildPasteEvents(const char* text, std::vector<BeamPasteEvent>& events);

    void cancelPaste();

    bool isPasting();

    enum ControlsItem {
        ControlsItemPanel = -3,
        ControlsItemNone = -2,
        ControlsItemPill = -1,
        ControlsItemLocalCursor,
        ControlsItemFullScreen,
        ControlsItemImmersion,
        ControlsItemScreen,
        ControlsItemStats,
        ControlsItemPaste,
        ControlsItemReleaseMouse,
        ControlsItemMinimize,
        ControlsItemDisconnect,
        ControlsItemMax
    };

    bool controlsAcceptPointer();

    int controlsHitTest(int windowX, int windowY);

    bool handleControlsButtonEvent(SDL_MouseButtonEvent* event);

    void handleControlsMotionEvent(int windowX, int windowY);

    void updateControlsCursor();

    void applyHostCursorShape();

    void noteHostPointer(int x, int y, int videoWidth, int videoHeight);

    void readHostCursorMessage(BeamCursor::Message* message, Uint32 now);

    // Beam: locked = relative mouse for a game; free = absolute
    void setMouseLocked(bool locked);

    // Beam: the mouse moved or clicked in the stream (for MouseLock)
    void noteMouseUsed();

    bool videoRect(SDL_Rect* dst);

    static KeyCombo comboForItem(int item);

    bool isImmersionOn();

    void toggleImmersion();

    void switchHostScreen(int index);

    void setControlsMenuOpen(bool open);

    // Lit while hovered, open or dragged; animates the change
    void updateControlsLit();
    void setStatsLevel(int level);   // 0 = off
    void scheduleControlsAnimation();
    bool viewportPixels(int* width, float* pixelsPerPoint);

    void renderControls();

    void cleanupControls();

    static
    Uint32 longPressTimerCallback(Uint32 interval, void* param);

    static
    Uint32 mouseEmulationTimerCallback(Uint32 interval, void* param);

    static
    Uint32 releaseLeftButtonTimerCallback(Uint32 interval, void* param);

    static
    Uint32 releaseRightButtonTimerCallback(Uint32 interval, void* param);

    static
    Uint32 dragTimerCallback(Uint32 interval, void* param);

    SDL_Window* m_Window;
    bool m_MultiController;
    bool m_GamepadMouse;
    bool m_SwapMouseButtons;
    bool m_ReverseScrollDirection;
    bool m_SwapFaceButtons;

    bool m_NeedsManualCaptureOnLeave;
    bool m_MouseWasInVideoRegion;
    bool m_PendingMouseButtonsAllUpOnVideoRegionLeave;
    bool m_PointerRegionLockActive;
    bool m_PointerRegionLockToggledByUser;

    int m_GamepadMask;
    GamepadState m_GamepadState[MAX_GAMEPADS];
    QSet<uint32_t> m_KeysDown;
    bool m_FakeMouseCaptureActive;
    bool m_KeyboardCaptureActive;
    QString m_OldIgnoreDevices;
    QString m_OldIgnoreDevicesExcept;
    QStringList m_IgnoreDeviceGuids;
    StreamingPreferences::CaptureSysKeysMode m_CaptureSystemKeysMode;
    int m_MouseCursorCapturedVisibilityState;

    struct {
        KeyCombo keyCombo;
        SDL_Keycode keyCode;
        SDL_Scancode scanCode;
        bool enabled;
    } m_SpecialKeyCombos[KeyComboMax];

    SDL_TouchFingerEvent m_LastTouchDownEvent;
    SDL_TouchFingerEvent m_LastTouchUpEvent;
    SDL_TimerID m_LongPressTimer;
    int m_StreamWidth;
    int m_StreamHeight;
    bool m_AbsoluteMouseMode;
    bool m_AbsoluteTouchMode;
    bool m_DisabledTouchFeedback;

    SDL_TouchFingerEvent m_TouchDownEvent[MAX_FINGERS];
    SDL_TimerID m_LeftButtonReleaseTimer;
    SDL_TimerID m_RightButtonReleaseTimer;
    SDL_TimerID m_DragTimer;
    char m_DragButton;

    // Beam: controls overlay state
    bool m_ControlsVisible;
    bool m_ControlsPillHidden;
    bool m_ControlsMenuOpen;
    bool m_ControlsRestoreCapture;
    bool m_ControlsPointerOver;
    int m_ControlsHoveredItem;
    int m_ControlsPressedItem;
    float m_ControlsScale;
    TTF_Font* m_ControlsFont;        // medium 14
    TTF_Font* m_ControlsBodyFont;    // regular 14
    TTF_Font* m_ControlsSmallFont;   // regular 12
    TTF_Font* m_ControlsTinyFont;    // medium 11
    BeamMenu::Layout m_ControlsLayout;   // as last drawn; hit tests use it
    BeamMenu::Tween m_ControlsOpenAnim;  // panel growing out of the pill
    BeamMenu::Tween m_ControlsLitAnim;   // idle tab turning into the pill
    SDL_TimerID m_ControlsAnimTimer;
    float m_PillPosition;            // along the top edge, 0..1 (BEAM_PILL_POSITION)
    bool m_PillDragging;
    int m_PillPressX;                // window x where the pill was pressed
    float m_PillDragStart;
    int m_ControlsHealthShown;
    char m_ControlsHostName[64];
    int m_ControlsScreens;       // screen buttons shown (BEAM_SCREENS)
    int m_ControlsScreen;        // host screen we last switched to
    std::vector<SDL_Keycode> m_LocalKeys;   // never sent to the host (BEAM_LOCAL_KEYS)
    bool m_HintedRelative;       // "mouse locked" hint shown this session
    BeamCursor::Client* m_HostCursorClient;
    bool m_HostCursorConnected;
    bool m_HostCursorFailNoticed;        // "helper isn't running" said once
    BeamMenu::MouseLock m_MouseLock;
    BeamMenu::HotspotSolver m_HotspotSolver;
    struct {
        bool have, visible;
        int modeWidth, modeHeight, x, y;
    } m_HostPlane;
    struct {
        Uint32 id;
        int width, height, offsetX, offsetY;
        std::vector<Uint32> pixels;
    } m_HostShape;
    std::map<Uint32, SDL_Point> m_HostHotspots;  // per shape, relative to its cropped image
    SDL_Cursor* m_HostSdlCursor;
    Uint32 m_HostSdlCursorKey;                   // shape, hotspot and scale it was built for
    bool m_LocalCursor;          // the free mouse is drawn locally (BEAM_LOCAL_CURSOR)
    bool m_HostCursorHidden;     // what we last told Sunshine (BEAM_HOST_CURSOR_HIDDEN at start)
    float m_ScrollRemainderX, m_ScrollRemainderY;  // Beam: sub-unit touchpad scroll

    // Beam: background typing for paste
    SDL_Thread* m_PasteThread;
    SDL_atomic_t m_PasteCancel;
    SDL_atomic_t m_PasteRunning;
    int m_NumFingersDown;

    static const int k_ButtonMap[];

    // Beam: Sunshine switches monitors on Ctrl+Alt+Shift+F1..F12
    static const int k_ControlsMaxScreens = 12;
};

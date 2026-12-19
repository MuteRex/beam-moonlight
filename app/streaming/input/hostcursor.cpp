// Beam: the host's own cursor, from beam-cursord (Beam's host helper).
//
// Parsec's host sends its cursor image and tells the client when to switch
// between absolute and relative mouse. Sunshine sends neither, so Beam's host
// helper reads them from KMS: the cursor plane's image, where it sits, and
// whether it's empty (an app hid the cursor). The local pointer takes the
// host's shape, and while a game hides the host's cursor the mouse locks
// (relative), unlocking where the host's pointer is once it shows again.
// Without the helper the mouse never locks.

#include "input.h"

#include <Limelight.h>
#include <QByteArray>
#include <QtGlobal>
#include "SDL_compat.h"
#include "streaming/beamcursor.h"
#include "streaming/beammenu.h"
#include "streaming/beamnotice.h"
#include "streaming/streamutils.h"

void SdlInputHandler::startHostCursor()
{
    QByteArray address = qgetenv("BEAM_CURSOR_HELPER");
    if (!address.isEmpty() && m_HostCursorClient == nullptr) {
        m_HostCursorClient = new BeamCursor::Client(address.toStdString());
    }
}

void SdlInputHandler::stopHostCursor()
{
    delete m_HostCursorClient;
    m_HostCursorClient = nullptr;
    m_HostCursorConnected = false;
    if (m_HostSdlCursor != nullptr) {
        SDL_SetCursor(SDL_GetDefaultCursor());
        SDL_FreeCursor(m_HostSdlCursor);
        m_HostSdlCursor = nullptr;
        m_HostSdlCursorKey = 0;
    }
}

bool SdlInputHandler::videoRect(SDL_Rect* dst)
{
    int windowWidth, windowHeight;
    SDL_GetWindowSize(m_Window, &windowWidth, &windowHeight);
    SDL_Rect src = { 0, 0, m_StreamWidth, m_StreamHeight };
    *dst = { 0, 0, windowWidth, windowHeight };
    StreamUtils::scaleSourceToDestinationSurface(&src, dst);
    return dst->w > 0 && dst->h > 0;
}

void SdlInputHandler::noteHostPointer(int x, int y, int videoWidth, int videoHeight)
{
    // Where Sunshine will put the host's pointer, in the host's pixels
    if (!m_HostCursorConnected || !m_HostPlane.have || videoWidth <= 0 || videoHeight <= 0) {
        return;
    }
    BeamMenu::hotspotSent(m_HotspotSolver, x * m_HostPlane.modeWidth / videoWidth,
                          y * m_HostPlane.modeHeight / videoHeight, SDL_GetTicks());
}

void SdlInputHandler::applyHostCursorShape()
{
    // Over the pill and menu the plain arrow is right, whatever the host shows
    bool want = m_HostCursorConnected && m_LocalCursor && m_AbsoluteMouseMode && m_HostShape.id != 0 &&
            m_HostPlane.have && m_HostPlane.modeWidth > 0 && !m_ControlsPointerOver && !m_ControlsMenuOpen;
    if (!want) {
        if (m_HostSdlCursor != nullptr) {
            SDL_SetCursor(SDL_GetDefaultCursor());
            SDL_FreeCursor(m_HostSdlCursor);
            m_HostSdlCursor = nullptr;
            m_HostSdlCursorKey = 0;
        }
        return;
    }

    // Until the hotspot is worked out, the image's top-left (right for arrows)
    SDL_Point hot = { 0, 0 };
    auto known = m_HostHotspots.find(m_HostShape.id);
    if (known != m_HostHotspots.end()) {
        hot = known->second;
    }

    // Draw it at the size the host's cursor appears in the video
    SDL_Rect dst;
    float scale = videoRect(&dst) ? (float)dst.w / m_HostPlane.modeWidth : 1.0f;
    if (SDL_fabsf(scale - 1.0f) < 0.05f) {
        scale = 1.0f;
    }
    Uint32 key = m_HostShape.id ^ ((Uint32)hot.x << 20) ^ ((Uint32)hot.y << 10) ^ (Uint32)(scale * 100);
    if (key == m_HostSdlCursorKey && m_HostSdlCursor != nullptr) {
        return;
    }

    SDL_Surface* source = SDL_CreateRGBSurfaceWithFormatFrom(m_HostShape.pixels.data(), m_HostShape.width,
                                                             m_HostShape.height, 32, m_HostShape.width * 4,
                                                             SDL_PIXELFORMAT_ARGB8888);
    if (source == nullptr) {
        return;
    }
    SDL_Surface* image = source;
    if (scale != 1.0f) {
        int w = SDL_max(1, (int)(m_HostShape.width * scale + 0.5f));
        int h = SDL_max(1, (int)(m_HostShape.height * scale + 0.5f));
        image = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
        if (image != nullptr) {
            SDL_SetSurfaceBlendMode(source, SDL_BLENDMODE_NONE);
            SDL_BlitScaled(source, nullptr, image, nullptr);
        }
        else {
            image = source;
            scale = 1.0f;
        }
    }
    int hotX = SDL_min(image->w - 1, (int)(hot.x * scale + 0.5f));
    int hotY = SDL_min(image->h - 1, (int)(hot.y * scale + 0.5f));
    SDL_Cursor* cursor = SDL_CreateColorCursor(image, hotX, hotY);
    if (image != source) {
        SDL_FreeSurface(image);
    }
    SDL_FreeSurface(source);
    if (cursor == nullptr) {
        return;
    }

    SDL_SetCursor(cursor);
    if (m_HostSdlCursor != nullptr) {
        SDL_FreeCursor(m_HostSdlCursor);
    }
    m_HostSdlCursor = cursor;
    m_HostSdlCursorKey = key;
}

void SdlInputHandler::noteMouseUsed()
{
    // Free mouse: only use over the video counts, not over the letterbox bars
    if (m_AbsoluteMouseMode && !m_MouseWasInVideoRegion) {
        return;
    }
    BeamMenu::mouseLockUsed(m_MouseLock, SDL_GetTicks());
}

void SdlInputHandler::setMouseLocked(bool locked)
{
    bool absolute = !locked;
    if (absolute == m_AbsoluteMouseMode) {
        return;
    }

    // Only lock while the stream has the mouse: never grab it from another
    // window or from under the open menu. Unlocking always happens, so the
    // mouse can't stay stuck locked after the game.
    bool captured = isCaptureActive();
    if (locked && (!captured || m_ControlsMenuOpen)) {
        return;
    }

    if (captured) {
        setCaptureActive(false);
    }
    m_AbsoluteMouseMode = absolute;
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "BEAM-MOUSE-LOCK %s", locked ? "on" : "off");
    applyLocalCursor();
    if (captured) {
        setCaptureActive(true);
    }

    // Like Parsec, the cursor comes back where the host's pointer is
    SDL_Rect dst;
    if (absolute && captured && m_HostPlane.have && m_HostPlane.modeWidth > 0 && videoRect(&dst)) {
        SDL_Point hot = { 0, 0 };
        auto known = m_HostHotspots.find(m_HostShape.id);
        if (known != m_HostHotspots.end()) {
            hot = known->second;
        }
        int hostX = m_HostPlane.x + m_HostShape.offsetX + hot.x;
        int hostY = m_HostPlane.y + m_HostShape.offsetY + hot.y;
        SDL_WarpMouseInWindow(m_Window, dst.x + hostX * dst.w / m_HostPlane.modeWidth,
                              dst.y + hostY * dst.h / SDL_max(1, m_HostPlane.modeHeight));
    }
    renderControls();
}

void SdlInputHandler::handleHostCursorEvent(BeamCursor::Message* message)
{
    Uint32 now = SDL_GetTicks();

    if (message != nullptr) {
        readHostCursorMessage(message, now);
        delete message;
    }

    // Every message and every 100 ms tick (the helper's stream can be busy
    // for seconds while the pointer moves): settled hotspots, then the lock
    if (m_HostShape.id != 0 && m_HostHotspots.count(m_HostShape.id) == 0) {
        int hx, hy;
        if (BeamMenu::hotspotResolve(m_HotspotSolver, now, m_HostShape.width, m_HostShape.height, &hx, &hy)) {
            m_HostHotspots[m_HostShape.id] = { hx, hy };
            applyHostCursorShape();
        }
    }
    int action = BeamMenu::mouseLockStep(m_MouseLock, !m_AbsoluteMouseMode, now);
    if (action == BeamMenu::MouseLockLock) {
        setMouseLocked(true);
    }
    else if (action == BeamMenu::MouseLockUnlock) {
        setMouseLocked(false);
    }
}

void SdlInputHandler::readHostCursorMessage(BeamCursor::Message* message, Uint32 now)
{
    switch (message->type) {
    case 'C':
        m_HostCursorConnected = true;
        break;
    case 'F':
        // The helper isn't reachable: games would get a free mouse that
        // stops at the window edge, so say why once
        if (!m_HostCursorFailNoticed) {
            m_HostCursorFailNoticed = true;
            BeamNotice::show(BeamNotice::SourceHint, BeamNotice::LevelWarning, "Games can't lock the mouse",
                             "beam-cursord isn't running on the PC", 8000);
        }
        break;
    case 'D':
        // Without the helper nothing tells us the host's state any more
        m_HostCursorConnected = false;
        m_HostPlane.have = false;
        BeamMenu::mouseLockForget(m_MouseLock);
        setMouseLocked(false);
        applyLocalCursor();
        break;
    case 'I':
        m_HostShape.id = message->shape;
        m_HostShape.width = message->width;
        m_HostShape.height = message->height;
        m_HostShape.offsetX = message->offsetX;
        m_HostShape.offsetY = message->offsetY;
        m_HostShape.pixels.swap(message->pixels);
        applyHostCursorShape();
        break;
    case 'P': {
        bool visibilityChanged = !m_HostPlane.have || m_HostPlane.visible != message->visible;
        m_HostPlane.have = true;
        m_HostPlane.visible = message->visible;
        m_HostPlane.modeWidth = message->modeWidth;
        m_HostPlane.modeHeight = message->modeHeight;
        m_HostPlane.x = message->x;
        m_HostPlane.y = message->y;
        if (message->visible) {
            BeamMenu::hotspotPlane(m_HotspotSolver, message->x + m_HostShape.offsetX,
                                   message->y + m_HostShape.offsetY, now);
        }
        BeamMenu::mouseLockReport(m_MouseLock, message->visible, now);
        if (visibilityChanged) {
            // A hidden host cursor hides the local cursor too (a video
            // player hid it, say), until the mouse locks
            applyLocalCursor();
        }
        break;
    }
    }
}

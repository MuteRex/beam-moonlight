#include "overlaymanager.h"
#include "path.h"

using namespace Overlay;

OverlayManager::OverlayManager() :
    m_PlacementLock(0),
    m_CustomSurfaceLock(SDL_CreateMutex()),
    m_Renderer(nullptr),
    m_FontData(Path::readDataFile("ModeSeven.ttf"))
{
    memset(m_Overlays, 0, sizeof(m_Overlays));
    for (auto& overlay : m_Overlays) {
        overlay.originX = -1;
    }

    m_Overlays[OverlayType::OverlayDebug].color = {0xD0, 0xD0, 0x00, 0xFF};
    m_Overlays[OverlayType::OverlayDebug].fontSize = 20;

    m_Overlays[OverlayType::OverlayStatusUpdate].color = {0xCC, 0x00, 0x00, 0xFF};
    m_Overlays[OverlayType::OverlayStatusUpdate].fontSize = 36;

    // While TTF will usually not be initialized here, it is valid for that not to
    // be the case, since Session destruction is deferred and could overlap with
    // the lifetime of a new Session object.
    //SDL_assert(TTF_WasInit() == 0);

    if (TTF_Init() != 0) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "TTF_Init() failed: %s",
                    TTF_GetError());
        return;
    }
}

OverlayManager::~OverlayManager()
{
    for (int i = 0; i < OverlayType::OverlayMax; i++) {
        if (m_Overlays[i].surface != nullptr) {
            SDL_FreeSurface(m_Overlays[i].surface);
        }
        if (m_Overlays[i].font != nullptr) {
            TTF_CloseFont(m_Overlays[i].font);
        }
        if (m_Overlays[i].customSurface != nullptr) {
            SDL_FreeSurface(m_Overlays[i].customSurface);
        }
    }
    SDL_DestroyMutex(m_CustomSurfaceLock);

    TTF_Quit();

    // For similar reasons to the comment in the constructor, this will usually,
    // but not always, deinitialize TTF. In the cases where Session objects overlap
    // in lifetime, there may be an additional reference on TTF for the new Session
    // that means it will not be cleaned up here.
    //SDL_assert(TTF_WasInit() == 0);
}

bool OverlayManager::isOverlayEnabled(OverlayType type)
{
    return m_Overlays[type].enabled;
}

char* OverlayManager::getOverlayText(OverlayType type)
{
    return m_Overlays[type].text;
}

void OverlayManager::updateOverlayText(OverlayType type, const char* text)
{
    SDL_utf8strlcpy(m_Overlays[type].text, text, sizeof(m_Overlays[0].text));
    setOverlayTextUpdated(type);
}

int OverlayManager::getOverlayMaxTextLength()
{
    return sizeof(m_Overlays[0].text);
}

int OverlayManager::getOverlayFontSize(OverlayType type)
{
    return m_Overlays[type].fontSize;
}

SDL_Surface* OverlayManager::getUpdatedOverlaySurface(OverlayType type)
{
    // If a new surface is available, return it. If not, return nullptr.
    // Caller must free the surface on success.
    return (SDL_Surface*)SDL_AtomicSetPtr((void**)&m_Overlays[type].surface, nullptr);
}

void OverlayManager::setOverlayTextUpdated(OverlayType type)
{
    // Only update the overlay state if it's enabled. If it's not enabled,
    // the renderer has already been notified by setOverlayState().
    if (m_Overlays[type].enabled) {
        notifyOverlayUpdated(type);
    }
}

void OverlayManager::setOverlayState(OverlayType type, bool enabled)
{
    bool stateChanged = m_Overlays[type].enabled != enabled;

    m_Overlays[type].enabled = enabled;

    if (stateChanged) {
        if (!enabled) {
            // Set the text to empty string on disable
            m_Overlays[type].text[0] = 0;
        }

        notifyOverlayUpdated(type);
    }
}

SDL_Color OverlayManager::getOverlayColor(OverlayType type)
{
    return m_Overlays[type].color;
}

void OverlayManager::setOverlayRenderer(IOverlayRenderer* renderer)
{
    m_Renderer = renderer;

    // Text overlays are refreshed by their owners, but custom surfaces are
    // static, so hand them to the new renderer ourselves.
    if (m_Renderer != nullptr) {
        for (int i = 0; i < OverlayType::OverlayMax; i++) {
            SDL_LockMutex(m_CustomSurfaceLock);
            SDL_Surface* copy = m_Overlays[i].enabled && m_Overlays[i].customSurface != nullptr ?
                        SDL_DuplicateSurface(m_Overlays[i].customSurface) : nullptr;
            SDL_UnlockMutex(m_CustomSurfaceLock);
            if (copy != nullptr) {
                updateOverlaySurface((OverlayType)i, copy, false);
            }
        }
    }
}

void OverlayManager::updateOverlaySurface(OverlayType type, SDL_Surface* surface, bool setEnabled)
{
    SDL_LockMutex(m_CustomSurfaceLock);

    if (!setEnabled && !m_Overlays[type].enabled) {
        // Overlay was switched off meanwhile; drop the late update
        SDL_UnlockMutex(m_CustomSurfaceLock);
        if (surface != nullptr) {
            SDL_FreeSurface(surface);
        }
        return;
    }

    if (m_Overlays[type].customSurface != nullptr && m_Overlays[type].customSurface != surface) {
        SDL_FreeSurface(m_Overlays[type].customSurface);
    }
    m_Overlays[type].customSurface = surface;
    if (setEnabled) {
        m_Overlays[type].enabled = surface != nullptr;
    }

    if (surface == nullptr) {
        SDL_AtomicLock(&m_PlacementLock);
        SDL_zero(m_Overlays[type].placedRect);
        SDL_AtomicUnlock(&m_PlacementLock);
    }

    IOverlayRenderer* renderer = m_Renderer;
    if (renderer == nullptr) {
        SDL_UnlockMutex(m_CustomSurfaceLock);
        return;
    }

    // The renderer takes ownership of what it pulls, so give it a copy and
    // keep the original for future renderers.
    SDL_Surface* oldSurface = (SDL_Surface*)SDL_AtomicSetPtr(
        (void**)&m_Overlays[type].surface,
        surface != nullptr ? SDL_DuplicateSurface(surface) : nullptr);
    SDL_UnlockMutex(m_CustomSurfaceLock);

    renderer->notifyOverlayUpdated(type);

    if (oldSurface != nullptr) {
        SDL_FreeSurface(oldSurface);
    }
}

SDL_Rect OverlayManager::placeTopCenterOverlay(OverlayType type, int surfaceWidth, int surfaceHeight,
                                               int viewportWidth, int viewportHeight)
{
    SDL_AtomicLock(&m_PlacementLock);
    int originX = m_Overlays[type].originX;
    SDL_Rect rect;
    rect.x = originX >= 0 ? SDL_max(0, SDL_min(originX, viewportWidth - surfaceWidth))
                          : SDL_max(0, (viewportWidth - surfaceWidth) / 2);
    rect.y = 0;
    rect.w = surfaceWidth;
    rect.h = surfaceHeight;

    m_Overlays[type].placedRect = rect;
    m_Overlays[type].placedViewportWidth = viewportWidth;
    m_Overlays[type].placedViewportHeight = viewportHeight;
    SDL_AtomicUnlock(&m_PlacementLock);

    return rect;
}

void OverlayManager::setOverlayOriginX(OverlayType type, int x)
{
    SDL_AtomicLock(&m_PlacementLock);
    m_Overlays[type].originX = x;
    SDL_AtomicUnlock(&m_PlacementLock);
}

bool OverlayManager::windowPointToOverlay(OverlayType type, int windowX, int windowY,
                                          int windowWidth, int windowHeight,
                                          int* overlayX, int* overlayY)
{
    SDL_AtomicLock(&m_PlacementLock);
    SDL_Rect rect = m_Overlays[type].placedRect;
    int viewportWidth = m_Overlays[type].placedViewportWidth;
    int viewportHeight = m_Overlays[type].placedViewportHeight;
    SDL_AtomicUnlock(&m_PlacementLock);

    if (rect.w == 0 || rect.h == 0 || windowWidth <= 0 || windowHeight <= 0) {
        return false;
    }

    // Renderers may draw in drawable pixels while input arrives in window
    // points (HiDPI), so scale between the two.
    int x = windowX * viewportWidth / windowWidth;
    int y = windowY * viewportHeight / windowHeight;
    if (x < rect.x || y < rect.y || x >= rect.x + rect.w || y >= rect.y + rect.h) {
        return false;
    }

    *overlayX = x - rect.x;
    *overlayY = y - rect.y;
    return true;
}

void OverlayManager::notifyOverlayUpdated(OverlayType type)
{
    if (m_Renderer == nullptr) {
        return;
    }

    // Construct the required font to render the overlay
    if (m_Overlays[type].font == nullptr) {
        if (m_FontData.isEmpty()) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "SDL overlay font failed to load");
            return;
        }

        // m_FontData must stay around until the font is closed
        m_Overlays[type].font = TTF_OpenFontRW(SDL_RWFromConstMem(m_FontData.constData(), m_FontData.size()),
                                               1,
                                               m_Overlays[type].fontSize);
        if (m_Overlays[type].font == nullptr) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "TTF_OpenFont() failed: %s",
                        TTF_GetError());

            // Can't proceed without a font
            return;
        }
    }

    // Exchange the old surface with the new one
    SDL_Surface* oldSurface = (SDL_Surface*)SDL_AtomicSetPtr(
        (void**)&m_Overlays[type].surface,
        m_Overlays[type].enabled ?
            // The _Wrapped variant is required for line breaks to work
            RenderTextOutlinedWrapped(m_Overlays[type].font,
                                      m_Overlays[type].text,
                                      m_Overlays[type].color,
                                      {0, 0, 0, 255},
                                      4,
                                      1024)
            : nullptr);

    // Notify the renderer
    m_Renderer->notifyOverlayUpdated(type);

    // Free the old surface
    if (oldSurface != nullptr) {
        SDL_FreeSurface(oldSurface);
    }
}

SDL_Surface* OverlayManager::RenderTextOutlinedWrapped(TTF_Font* font, const char* text, SDL_Color textColor, SDL_Color outlineColor, int outlineWidth, int wrapWidth) {
    if (text == nullptr || text[0] == '\0') {
        return nullptr;
    }

    int oldOutline = TTF_GetFontOutline(font);
    TTF_SetFontOutline(font, outlineWidth);

    // Verify that the string won't require wrapping (which could cause the outline and the text
    // to diverge due to different wrapping positions).
    //
    // FIXME: We do this rather than just disabling wrapping entirely (wrapWidth = 0) because we
    // need further testing to ensure that all renderers can handle non-NPOT overlay textures.
    for (const QString& line : QString(text).split('\n')) {
        int extent, count;
        if (TTF_MeasureUTF8(font, line.toUtf8(), wrapWidth, &extent, &count) == 0 && count < line.size()) {
            // If it requires wrapping, render it without the outline
            TTF_SetFontOutline(font, oldOutline);
            return TTF_RenderUTF8_Blended_Wrapped(font, text, textColor, wrapWidth);
        }
    }

    // Draw text twice, but outline is a bit bigger
    auto outlineSurface = TTF_RenderUTF8_Blended_Wrapped(font, text, outlineColor, wrapWidth);
    TTF_SetFontOutline(font, 0);
    auto textSurface = TTF_RenderUTF8_Blended_Wrapped(font, text, textColor, wrapWidth);
    TTF_SetFontOutline(font, oldOutline);

    if (outlineSurface == nullptr || textSurface == nullptr) {
        SDL_FreeSurface(outlineSurface);
        SDL_FreeSurface(textSurface);
        return nullptr;
    }

    // Merge the texts
    SDL_Rect dst = { outlineWidth, outlineWidth, textSurface->w, textSurface->h };
    SDL_BlitSurface(textSurface, nullptr, outlineSurface, &dst);

    SDL_FreeSurface(textSurface);
    return outlineSurface;
}



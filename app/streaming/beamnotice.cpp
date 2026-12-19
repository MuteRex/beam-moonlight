#include "beamnotice.h"
#include "input/input.h"

#include <QtGlobal>

namespace BeamNotice {

namespace {

SDL_SpinLock s_Lock;
Notice s_Notice;
bool s_Active;
Uint32 s_ExpiresAt;     // 0 = until cleared
SDL_TimerID s_Timer;

void requestRedraw()
{
    // Drawing needs the main thread (fonts, overlay surface)
    SDL_Event event = {};
    event.type = SDL_USEREVENT;
    event.user.code = SDL_CODE_BEAM_REFRESH_CONTROLS;
    SDL_PushEvent(&event);
}

Uint32 SDLCALL expireCallback(Uint32, void*)
{
    requestRedraw();
    return 0;
}

}

void show(int source, int level, const char* title, const char* detail, Uint32 durationMs)
{
    SDL_AtomicLock(&s_Lock);
    bool replace = !s_Active || s_Notice.level <= level || s_Notice.source == source ||
            (s_ExpiresAt != 0 && SDL_TICKS_PASSED(SDL_GetTicks(), s_ExpiresAt));
    if (replace) {
        SDL_strlcpy(s_Notice.title, title, sizeof(s_Notice.title));
        SDL_strlcpy(s_Notice.detail, detail != nullptr ? detail : "", sizeof(s_Notice.detail));
        s_Notice.level = level;
        s_Notice.source = source;
        s_Active = true;
        s_ExpiresAt = durationMs != 0 ? SDL_max(SDL_GetTicks() + durationMs, (Uint32)1) : 0;
    }
    SDL_TimerID oldTimer = replace ? s_Timer : 0;
    if (replace) {
        s_Timer = durationMs != 0 ? SDL_AddTimer(durationMs + 20, expireCallback, nullptr) : 0;
    }
    SDL_AtomicUnlock(&s_Lock);

    if (oldTimer != 0) {
        SDL_RemoveTimer(oldTimer);
    }
    if (replace) {
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "BEAM-NOTICE %s: %s", title, detail != nullptr ? detail : "");
        requestRedraw();
    }
}

void clear(int source)
{
    SDL_AtomicLock(&s_Lock);
    bool cleared = s_Active && s_Notice.source == source;
    if (cleared) {
        s_Active = false;
    }
    SDL_AtomicUnlock(&s_Lock);

    if (cleared) {
        requestRedraw();
    }
}

bool current(Notice* out)
{
    SDL_AtomicLock(&s_Lock);
    if (s_Active && s_ExpiresAt != 0 && SDL_TICKS_PASSED(SDL_GetTicks(), s_ExpiresAt)) {
        s_Active = false;
    }
    bool active = s_Active;
    if (active) {
        *out = s_Notice;
    }
    SDL_AtomicUnlock(&s_Lock);
    return active;
}

bool warningsEnabled()
{
    static int enabled = -1;
    if (enabled < 0) {
        bool set = false;
        int value = qEnvironmentVariableIntValue("BEAM_WARNINGS", &set);
        enabled = !set || value != 0;
    }
    return enabled != 0;
}

void reset()
{
    SDL_AtomicLock(&s_Lock);
    s_Active = false;
    SDL_TimerID timer = s_Timer;
    s_Timer = 0;
    SDL_AtomicUnlock(&s_Lock);
    if (timer != 0) {
        SDL_RemoveTimer(timer);
    }
}

}

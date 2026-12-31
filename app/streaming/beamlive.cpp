#include "beamlive.h"
#include "input/input.h"

#include "SDL_compat.h"

namespace BeamLive {

namespace {

SDL_SpinLock s_Lock;
Info s_Status;

}

void publish(const Info& info)
{
    SDL_AtomicLock(&s_Lock);
    s_Status = info;
    s_Status.have = true;
    SDL_AtomicUnlock(&s_Lock);

    SDL_Event event = {};
    event.type = SDL_USEREVENT;
    event.user.code = SDL_CODE_BEAM_LIVE;
    SDL_PushEvent(&event);
}

bool current(Info* out)
{
    SDL_AtomicLock(&s_Lock);
    *out = s_Status;
    SDL_AtomicUnlock(&s_Lock);
    return out->have;
}

void reset()
{
    SDL_AtomicLock(&s_Lock);
    s_Status = {};
    SDL_AtomicUnlock(&s_Lock);
}

}

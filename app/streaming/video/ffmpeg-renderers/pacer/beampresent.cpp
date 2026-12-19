#include "beampresent.h"

#include <Limelight.h>
#include <SDL_syswm.h>

#ifdef HAS_WAYLAND
#include <wayland-client.h>
#include <string.h>
#include <time.h>
#include "presentation-time-client.h"

namespace
{
struct Pending {
    uint64_t receiveMono;
    uint64_t renderMono;
};

wl_display* s_Display;
wl_surface* s_Surface;
wp_presentation* s_Presentation;
SDL_mutex* s_Lock;
bool s_Enabled;

// One-second window
uint64_t s_WindowStart;
int s_Frames, s_Discarded;
double s_Present, s_Total, s_Max;

uint64_t monotonicUs()
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

void registryGlobal(void*, wl_registry* registry, uint32_t name, const char* interface, uint32_t)
{
    if (strcmp(interface, wp_presentation_interface.name) == 0) {
        s_Presentation = (wp_presentation*)wl_registry_bind(registry, name, &wp_presentation_interface, 1);
    }
}
void registryRemove(void*, wl_registry*, uint32_t) {}
const wl_registry_listener k_RegistryListener = { registryGlobal, registryRemove };

void logWindowLocked(uint64_t now)
{
    if (s_WindowStart == 0) {
        s_WindowStart = now;
        return;
    }
    if (now - s_WindowStart < 1000000) {
        return;
    }
    if (s_Frames > 0) {
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "BEAM-PRESENT frames=%d discarded=%d present=%.2f total=%.2f max=%.2f",
                    s_Frames, s_Discarded, s_Present / s_Frames / 1000.0,
                    s_Total / s_Frames / 1000.0, s_Max / 1000.0);
    }
    s_WindowStart = now;
    s_Frames = s_Discarded = 0;
    s_Present = s_Total = s_Max = 0;
}

void fbSyncOutput(void*, struct wp_presentation_feedback*, wl_output*) {}

void fbPresented(void* data, struct wp_presentation_feedback* fb, uint32_t secHi, uint32_t secLo,
                 uint32_t nsec, uint32_t, uint32_t, uint32_t, uint32_t)
{
    Pending* p = (Pending*)data;
    // Mutter reports CLOCK_MONOTONIC, the clock monotonicUs() reads
    uint64_t shown = ((((uint64_t)secHi) << 32) | secLo) * 1000000 + nsec / 1000;
    SDL_LockMutex(s_Lock);
    double total = (double)(int64_t)(shown - p->receiveMono);
    s_Frames++;
    s_Present += (double)(int64_t)(shown - p->renderMono);
    s_Total += total;
    if (total > s_Max) {
        s_Max = total;
    }
    logWindowLocked(monotonicUs());
    SDL_UnlockMutex(s_Lock);
    delete p;
    wp_presentation_feedback_destroy(fb);
}

void fbDiscarded(void* data, struct wp_presentation_feedback* fb)
{
    SDL_LockMutex(s_Lock);
    s_Discarded++;
    SDL_UnlockMutex(s_Lock);
    delete (Pending*)data;
    wp_presentation_feedback_destroy(fb);
}

const wp_presentation_feedback_listener k_FeedbackListener = { fbSyncOutput, fbPresented, fbDiscarded };
}

void BeamPresent::initialize(SDL_Window* window)
{
    if (s_Enabled || SDL_getenv("BEAM_PRESENT_LOG") == nullptr) {
        return;
    }
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_WAYLAND) {
        return;
    }
    s_Display = info.info.wl.display;
    s_Surface = info.info.wl.surface;

    // Bind on a private queue so SDL's own queue isn't disturbed, then hand
    // the global to the default queue, which SDL dispatches
    wl_event_queue* queue = wl_display_create_queue(s_Display);
    wl_display* wrapped = (wl_display*)wl_proxy_create_wrapper(s_Display);
    wl_proxy_set_queue((wl_proxy*)wrapped, queue);
    wl_registry* registry = wl_display_get_registry(wrapped);
    wl_registry_add_listener(registry, &k_RegistryListener, nullptr);
    wl_display_roundtrip_queue(s_Display, queue);
    wl_registry_destroy(registry);
    wl_proxy_wrapper_destroy(wrapped);
    if (s_Presentation) {
        wl_proxy_set_queue((wl_proxy*)s_Presentation, nullptr);
    }
    wl_event_queue_destroy(queue);
    if (!s_Presentation) {
        return;
    }
    s_Lock = SDL_CreateMutex();
    s_Enabled = true;
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "BEAM-PRESENT measuring presentation times");
}

void BeamPresent::request(uint64_t receiveUs, uint64_t renderStartUs)
{
    if (!s_Enabled) {
        return;
    }
    // LiGetMicroseconds() is CLOCK_MONOTONIC_RAW; convert to CLOCK_MONOTONIC
    int64_t offset = (int64_t)monotonicUs() - (int64_t)LiGetMicroseconds();
    Pending* p = new Pending { receiveUs + offset, renderStartUs + offset };
    struct wp_presentation_feedback* fb = wp_presentation_feedback(s_Presentation, s_Surface);
    wp_presentation_feedback_add_listener(fb, &k_FeedbackListener, p);
}

void BeamPresent::shutdown()
{
    // Outstanding feedbacks die with the window's connection; nothing to free
    s_Enabled = false;
}

#else

void BeamPresent::initialize(SDL_Window*) {}
void BeamPresent::request(uint64_t, uint64_t) {}
void BeamPresent::shutdown() {}

#endif

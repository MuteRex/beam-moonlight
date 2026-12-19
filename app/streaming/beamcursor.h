#pragma once

// Beam: client for beam-cursord, Beam's host helper that reports the host's
// cursor image, position and visibility (Sunshine's protocol has none). A
// background thread reads it and hands each message to the main thread as an
// SDL_CODE_BEAM_CURSOR user event; data1 is a BeamCursor::Message* (null for
// the 100 ms tick) that the receiver deletes.

#include "SDL_compat.h"

#include <string>
#include <vector>

namespace BeamCursor {

struct Message {
    char type;                  // 'P' position, 'I' image, 'C' connected, 'D' disconnected,
                                // 'F' the first connect failed (helper not running)
    // 'P'
    Uint32 crtc;
    int modeWidth, modeHeight;
    int x, y;                   // cursor buffer top-left, CRTC pixels
    bool visible;
    // 'I'
    Uint32 shape;
    int width, height, offsetX, offsetY;
    std::vector<Uint32> pixels; // ARGB8888, straight alpha
};

class Client {
public:
    // `address` is "host:port"; reconnects every 2 s while running
    explicit Client(const std::string& address);
    ~Client();

private:
    static int threadProc(void* context);
    void run();

    std::string m_Host, m_Port;
    SDL_Thread* m_Thread;
    SDL_atomic_t m_Quit;
};

}

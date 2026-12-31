#pragma once

// Beam: the connection at a glance for the pill, published by the decoder
// about once a second from any thread and read by the overlay on the main
// thread.

namespace BeamLive {

struct Info {
    bool have;
    int health;         // BeamMenu::Health
    int pingMs;         // < 0 = not known yet
    int videoHeight;
    int fps;
    char codec[32];
    double mbps;
};

void publish(const Info& info);
// False until the first publish of the session
bool current(Info* out);
void reset();

}

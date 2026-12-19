#pragma once

#include <SDL.h>
#include <stdint.h>

// Beam: measures when frames actually reach the screen, using the
// compositor's presentation feedback (wp_presentation). Off unless
// BEAM_PRESENT_LOG=1; logs a BEAM-PRESENT line per second. Used to compare
// this fork's latency with Beam's in-process prototype on equal terms.
namespace BeamPresent
{
void initialize(SDL_Window* window);
// Call right before the frame is rendered and committed. Times are
// LiGetMicroseconds() values.
void request(uint64_t receiveUs, uint64_t renderStartUs);
void shutdown();
}

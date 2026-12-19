#pragma once

// Beam: a short notice card under the in-stream pill, like Parsec's overlay
// hints and warnings ("Your network seems to be slow"). One slot: a warning
// replaces an info notice, never the other way round. Any thread may post;
// the controls overlay draws it on the main thread.

#include "SDL_compat.h"

namespace BeamNotice {

enum Level { LevelInfo, LevelWarning };

// Who posted it, so a cleared condition removes only its own notice
enum Source {
    SourceHint,
    SourceHealth,
    SourceConnection,
};

struct Notice {
    char title[96];
    char detail[128];
    int level;
    int source;
};

// Shows `title` (and `detail`, may be null) for `durationMs`; 0 = until cleared
void show(int source, int level, const char* title, const char* detail, Uint32 durationMs);

void clear(int source);

// False when nothing is showing
bool current(Notice* out);

// Warnings from stream stats (BEAM_WARNINGS=0 turns them off)
bool warningsEnabled();

void reset();

}

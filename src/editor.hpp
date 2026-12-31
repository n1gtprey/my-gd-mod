#pragma once
#include <string>

namespace autodeco {

struct Settings {
    bool fill;
    bool patterns;
    bool spikeGlow;
    bool groundGlow;
    bool blackBackground;
    int color; // index into kPresets
};

struct Result {
    bool ok;
    std::string message;
};

// Both work on the level that is open in the editor.
Result decorate(Settings const& settings);
Result removeDecoration();

} // namespace autodeco

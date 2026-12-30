#pragma once
#include <string>

namespace autodeco {

struct Settings {
    bool darkFill;
    bool hazardGlow;
    bool darkBackground;
};

struct Result {
    bool ok;
    std::string message;
};

// Both work on the level that is open in the editor.
Result decorate(Settings const& settings);
Result removeDecoration();

} // namespace autodeco

#pragma once
// Writes decoration pieces in the game's level string format.
#include "neon.hpp"

#include <cstdio>
#include <string>

namespace autodeco {

// Glow lives on its own editor layer, so it stays out of the way while editing layer 0.
constexpr int kEditorLayer = 99;

inline bool isGlow(Piece const& p) {
    return p.id == kGlowStraight || p.id == kGlowOuter || p.id == kGlowInner || p.id == kGlowRound;
}

// `yOffset` is the difference between editor coordinates and level string coordinates.
inline std::string serialize(std::vector<Piece> const& pieces, double yOffset) {
    std::string out;
    out.reserve(pieces.size() * 80);
    char buffer[256];
    for (auto const& p : pieces) {
        std::snprintf(buffer, sizeof(buffer),
            "1,%d,2,%.3f,3,%.3f,6,%.3f,20,%d,21,%d,24,%d,25,%d,128,%.4f,129,%.4f",
            p.id, p.x, p.y - yOffset, p.rotation, kEditorLayer, p.channel, p.zLayer, p.zOrder,
            p.scaleX, p.scaleY);
        out += buffer;
        if (p.flipX) out += ",4,1";
        if (p.flipY) out += ",5,1";
        if (isGlow(p)) out += ",103,1"; // "high detail": Low Detail Mode hides the glow
        out += ';';
    }
    return out;
}

} // namespace autodeco

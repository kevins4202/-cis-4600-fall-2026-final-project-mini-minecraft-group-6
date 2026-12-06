#pragma once
#include "blocktype.h"
#include <cstddef>
#include <functional>
#include <unordered_map>

namespace Redstone {
using Position = std::array<int, 3>;
struct PositionHash {
    std::size_t operator()(const Position &p) const {
        std::size_t seed = 0;
        for (int value : p)
            seed ^= std::hash<int>{}(value) + std::size_t(0x9e3779b9u)
                    + (seed << 6) + (seed >> 2);
        return seed;
    }
};
using Circuit = std::unordered_map<Position, BlockType, PositionHash>;
using BlockReader = std::function<BlockType(const Position &)>;
using PowerMap = std::unordered_map<Position, int, PositionHash>;
inline constexpr std::array<Position, 4> HORIZONTAL{{
    {{1, 0, 0}}, {{-1, 0, 0}}, {{0, 0, 1}}, {{0, 0, -1}}
}};
inline constexpr std::array<Position, 6> ADJACENT{{
    {{1, 0, 0}}, {{-1, 0, 0}}, {{0, 0, 1}}, {{0, 0, -1}},
    {{0, 1, 0}}, {{0, -1, 0}}
}};
inline Position offset(const Position &a, const Position &b) {
    return {{a[0] + b[0], a[1] + b[1], a[2] + b[2]}};
}
// Shared by meshing and simulation, including one-block steps with clearance.
bool wireNeighbor(const Position &p, int direction, const BlockReader &read, Position &neighbor);
int wireConnectionMask(const Position &p, const BlockReader &read);
struct Evaluation {
    Circuit components;
    Circuit pendingTorches; // Batch to apply at the NEXT 0.1-second redstone tick.
};
// Evaluate with CURRENT torch states. Never iterate torches to a fixed point:
// a feedback loop may be a valid clock, and must not block the render loop.
Evaluation solve(const Circuit &components, const BlockReader &world);
constexpr float TICK_SECONDS = 0.1f;
}
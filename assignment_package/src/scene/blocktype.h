#pragma once
#include <array>

// Original terrain IDs stay unchanged. Power and mounting orientation fit in
// the same byte, so the existing mesh-worker snapshots remain self-contained.
enum BlockType : unsigned char {
    EMPTY, GRASS, DIRT, STONE, WATER, SNOW, LAVA, ICE, BEDROCK,
    REDSTONE_WIRE,
    REDSTONE_WIRE_1, REDSTONE_WIRE_2, REDSTONE_WIRE_3,
    REDSTONE_WIRE_4, REDSTONE_WIRE_5, REDSTONE_WIRE_6,
    REDSTONE_WIRE_7, REDSTONE_WIRE_8, REDSTONE_WIRE_9,
    REDSTONE_WIRE_10, REDSTONE_WIRE_11, REDSTONE_WIRE_12,
    REDSTONE_WIRE_13, REDSTONE_WIRE_14, REDSTONE_WIRE_15,
    REDSTONE_LEVER, REDSTONE_LEVER_ON,
    REDSTONE_LEVER_XPOS, REDSTONE_LEVER_XPOS_ON,
    REDSTONE_LEVER_XNEG, REDSTONE_LEVER_XNEG_ON,
    REDSTONE_LEVER_ZPOS, REDSTONE_LEVER_ZPOS_ON,
    REDSTONE_LEVER_ZNEG, REDSTONE_LEVER_ZNEG_ON,
    REDSTONE_LEVER_CEILING, REDSTONE_LEVER_CEILING_ON,
    REDSTONE_TORCH_OFF, REDSTONE_TORCH,
    REDSTONE_TORCH_XPOS_OFF, REDSTONE_TORCH_XPOS_ON,
    REDSTONE_TORCH_XNEG_OFF, REDSTONE_TORCH_XNEG_ON,
    REDSTONE_TORCH_ZPOS_OFF, REDSTONE_TORCH_ZPOS_ON,
    REDSTONE_TORCH_ZNEG_OFF, REDSTONE_TORCH_ZNEG_ON,
    REDSTONE_LAMP, REDSTONE_LAMP_ON,
    SAND, SANDSTONE, CACTUS
};

inline bool isLiquid(BlockType t) { return t == WATER || t == LAVA; }
inline bool isRedstoneWire(BlockType t) { return t >= REDSTONE_WIRE && t <= REDSTONE_WIRE_15; }
inline bool isRedstoneLever(BlockType t) { return t >= REDSTONE_LEVER && t <= REDSTONE_LEVER_CEILING_ON; }
inline bool isRedstoneTorch(BlockType t) { return t >= REDSTONE_TORCH_OFF && t <= REDSTONE_TORCH_ZNEG_ON; }
inline bool isRedstoneLamp(BlockType t) { return t == REDSTONE_LAMP || t == REDSTONE_LAMP_ON; }
inline bool isMountedRedstone(BlockType t) { return isRedstoneLever(t) || isRedstoneTorch(t); }
inline bool isRedstone(BlockType t) { return isRedstoneWire(t) || isMountedRedstone(t) || isRedstoneLamp(t); }
inline bool needsSupport(BlockType t) { return isRedstoneWire(t) || isMountedRedstone(t); }
inline bool isSolidBlock(BlockType t) { return t != EMPTY && !isLiquid(t) && !needsSupport(t); }
inline bool isRedstoneConductor(BlockType t) { return isSolidBlock(t) && t != ICE; }
inline int redstonePower(BlockType t) { return isRedstoneWire(t) ? int(t) - int(REDSTONE_WIRE) : 0; }
inline BlockType redstoneWireAtPower(int power) {
    const int clamped = power < 0 ? 0 : (power > 15 ? 15 : power);
    return static_cast<BlockType>(int(REDSTONE_WIRE) + clamped);
}
inline bool componentPowered(BlockType t) {
    if (isRedstoneLever(t)) return (int(t) - int(REDSTONE_LEVER)) % 2 == 1;
    if (isRedstoneTorch(t)) return (int(t) - int(REDSTONE_TORCH_OFF)) % 2 == 1;
    return false;
}
inline int componentMount(BlockType t) {
    if (isRedstoneLever(t)) return (int(t) - int(REDSTONE_LEVER)) / 2;
    if (isRedstoneTorch(t)) return (int(t) - int(REDSTONE_TORCH_OFF)) / 2;
    return 0;
}
inline BlockType withComponentPower(BlockType t, bool on) {
    if (!isMountedRedstone(t)) return t;
    return static_cast<BlockType>(int(t) - int(componentPowered(t)) + int(on));
}

// Outward normal of the clicked support face: floor, four walls, ceiling.
inline constexpr std::array<std::array<int, 3>, 6> REDSTONE_MOUNT_NORMALS{{
    {{0, 1, 0}}, {{1, 0, 0}}, {{-1, 0, 0}},
    {{0, 0, 1}}, {{0, 0, -1}}, {{0, -1, 0}}
}};
inline std::array<int, 3> supportOffset(BlockType t) {
    const auto &n = REDSTONE_MOUNT_NORMALS[componentMount(t)];
    return {{-n[0], -n[1], -n[2]}};
}
inline BlockType orientedRedstone(BlockType item, const std::array<int, 3> &normal) {
    if (!isMountedRedstone(item)) return item;
    for (int i = 0; i < 6; ++i) {
        if (normal != REDSTONE_MOUNT_NORMALS[i]) continue;
        if (isRedstoneTorch(item)) {
            if (i == 5) return EMPTY;
            return static_cast<BlockType>(int(REDSTONE_TORCH) + 2 * i);
        }
        return static_cast<BlockType>(int(REDSTONE_LEVER) + 2 * i);
    }
    return EMPTY;
}
inline BlockType inventoryBlockType(BlockType t) {
    if (isRedstoneWire(t)) return REDSTONE_WIRE;
    if (isRedstoneLever(t)) return REDSTONE_LEVER;
    if (isRedstoneTorch(t)) return REDSTONE_TORCH;
    if (isRedstoneLamp(t)) return REDSTONE_LAMP;
    return t;
}
constexpr float REDSTONE_WIRE_HEIGHT = 1.f / 64.f;
constexpr float REDSTONE_WIRE_HIT_HEIGHT = 1.f / 16.f;
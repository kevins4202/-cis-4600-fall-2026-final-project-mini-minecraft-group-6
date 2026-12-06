#include "redstone.h"
#include <algorithm>
#include <queue>

namespace Redstone {
bool wireNeighbor(const Position &p, int direction, const BlockReader &read, Position &next) {
    next = offset(p, HORIZONTAL[direction]);
    if (isRedstoneWire(read(next))) return true;
    if (isSolidBlock(read(next))) {
        if (isSolidBlock(read(offset(p, {{0, 1, 0}})))) return false;
        next[1] += 1;
    } else {
        next[1] -= 1;
    }
    return isRedstoneWire(read(next));
}
int wireConnectionMask(const Position &p, const BlockReader &read) {
    int mask = 0;
    for (int i = 0; i < 4; ++i) {
        Position next;
        const BlockType adjacent = read(offset(p, HORIZONTAL[i]));
        if (wireNeighbor(p, i, read, next) || isMountedRedstone(adjacent) || isRedstoneLamp(adjacent))
            mask |= 1 << i;
    }
    if (mask == 1 || mask == 2) return 3;
    if (mask == 4 || mask == 8) return 12;
    return mask;
}
Evaluation solve(const Circuit &components, const BlockReader &world) {
    Evaluation evaluation{components, {}};
    Circuit &result = evaluation.components;
    const BlockReader read = [&](const Position &p) {
        const auto found = result.find(p);
        return found == result.end() ? world(p) : found->second;
    };
    PowerMap strong, powered;
    std::queue<Position> frontier;
    const auto powerBlock = [&](const Position &p, int power, bool strongly) {
        if (!isRedstoneConductor(read(p))) return;
        powered[p] = std::max(powered[p], power);
        if (strongly) strong[p] = std::max(strong[p], power);
    };
    const auto seedWire = [&](const Position &p, int power) {
        const auto found = result.find(p);
        if (found != result.end() && isRedstoneWire(found->second)
            && redstonePower(found->second) < power) {
            found->second = redstoneWireAtPower(power);
            frontier.push(p);
        }
    };
    for (auto &entry : result) {
        if (isRedstoneWire(entry.second)) entry.second = REDSTONE_WIRE;
        if (isRedstoneLamp(entry.second)) entry.second = REDSTONE_LAMP;
    }
    for (const auto &entry : result) {
        const BlockType type = entry.second;
        if (!isMountedRedstone(type) || !componentPowered(type)) continue;
        const Position support = offset(entry.first, supportOffset(type));
        if (isRedstoneLever(type)) powerBlock(support, 15, true);
        for (const Position &direction : ADJACENT) {
            const Position next = offset(entry.first, direction);
            if (isRedstoneTorch(type) && next == support) continue;
            seedWire(next, 15);
            if (isRedstoneTorch(type)) powerBlock(next, 15, direction[1] == 1);
            else if (isRedstoneLamp(read(next))) powerBlock(next, 15, false);
        }
    }
    // Strongly powered blocks feed dust; weak dust-powered blocks cannot feed
    // power back into their own input, but can disable attached torches.
    for (const auto &entry : strong)
        for (const Position &direction : ADJACENT)
            seedWire(offset(entry.first, direction), entry.second);
    while (!frontier.empty()) {
        const Position p = frontier.front();
        frontier.pop();
        const int power = redstonePower(result.at(p)) - 1;
        if (power <= 0) continue;
        for (int direction = 0; direction < 4; ++direction) {
            Position next;
            if (wireNeighbor(p, direction, read, next)) seedWire(next, power);
        }
    }
    for (const auto &entry : result) {
        const int power = redstonePower(entry.second);
        if (power == 0) continue;
        powerBlock(offset(entry.first, {{0, -1, 0}}), power, false);
        const int mask = wireConnectionMask(entry.first, read);
        for (int i = 0; i < 4; ++i)
            if (mask == 0 || (mask & (1 << i)))
                powerBlock(offset(entry.first, HORIZONTAL[i]), power, false);
    }
    for (auto &entry : result) {
        if (isRedstoneTorch(entry.second)) {
            const Position support = offset(entry.first, supportOffset(entry.second));
            const bool shouldBeOn = powered.count(support) == 0;
            if (componentPowered(entry.second) != shouldBeOn)
                evaluation.pendingTorches[entry.first] = withComponentPower(entry.second, shouldBeOn);
        } else if (isRedstoneLamp(entry.second)) {
            bool on = powered.count(entry.first) != 0;
            for (const Position &direction : ADJACENT)
                on = on || powered.count(offset(entry.first, direction)) != 0;
            entry.second = on ? REDSTONE_LAMP_ON : REDSTONE_LAMP;
        }
    }
    return evaluation;
}
}
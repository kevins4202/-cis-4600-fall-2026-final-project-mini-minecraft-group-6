#pragma once

#include "scene/blocktype.h"
#include <array>
#include <algorithm>
#include <utility>

// Nine usable hotbar slots plus three rows of storage. Session-only inventory.
class Inventory {
public:
    static constexpr int SLOT_COUNT = 9;
    static constexpr int STORAGE_ROWS = 3;
    static constexpr int TOTAL_SLOTS = SLOT_COUNT * (STORAGE_ROWS + 1);
    static constexpr int STACK_LIMIT = 64;
    // Collectable types are independent of what the player starts with.
    static constexpr std::array<BlockType, 12> TYPES{{GRASS, DIRT, STONE, SNOW, ICE,
        REDSTONE_WIRE, REDSTONE_LEVER, REDSTONE_LAMP, REDSTONE_TORCH,
        SAND, SANDSTONE, CACTUS}};
    static constexpr std::array<BlockType, 9> STARTER_TYPES{{GRASS, DIRT, STONE, SNOW, ICE,
        REDSTONE_WIRE, REDSTONE_LEVER, REDSTONE_LAMP, REDSTONE_TORCH}};
    static_assert(STARTER_TYPES.size() <= SLOT_COUNT, "Starter stacks must fit the hotbar");
    struct Stack {
        BlockType type = EMPTY;
        int count = 0;
    };

    Inventory(int startingCount = 16) {
        const int count = std::clamp(startingCount, 0, STACK_LIMIT);
        if (count > 0)
            for (size_t i = 0; i < STARTER_TYPES.size(); ++i) m_slots[i] = {STARTER_TYPES[i], count};
    }
    static int indexOf(BlockType type) {
        type = inventoryBlockType(type);
        for (size_t i = 0; i < TYPES.size(); ++i)
            if (TYPES[i] == type) return static_cast<int>(i);
        return -1;
    }
    static const char *name(BlockType type) {
        type = inventoryBlockType(type);
        switch (type) {
        case GRASS: return "Grass";
        case DIRT: return "Dirt";
        case STONE: return "Stone";
        case SNOW: return "Snow";
        case ICE: return "Ice";
        case SAND: return "Sand";
        case SANDSTONE: return "Sandstone";
        case CACTUS: return "Cactus";
        case REDSTONE_WIRE: return "Redstone dust";
        case REDSTONE_LEVER: return "Lever";
        case REDSTONE_TORCH: return "Redstone torch";
        case REDSTONE_LAMP: return "Redstone lamp";
        default: return "Empty slot";
        }
    }
    int count(BlockType type) const {
        type = inventoryBlockType(type);
        if (indexOf(type) < 0) return 0;
        int total = 0;
        for (const Stack &stack : m_slots)
            if (stack.type == type) total += stack.count;
        return total;
    }
    BlockType slotType(int slot) const {
        return validSlot(slot) ? m_slots[slot].type : EMPTY;
    }
    int slotCount(int slot) const { return validSlot(slot) ? m_slots[slot].count : 0; }
    int selectedSlot() const { return m_selectedSlot; }
    BlockType selected() const { return slotType(m_selectedSlot); }
    int selectedCount() const { return slotCount(m_selectedSlot); }
    bool selectSlot(int slot) {
        if (slot < 0 || slot >= SLOT_COUNT) return false;
        m_selectedSlot = slot;
        return true;
    }
    void cycleSlots(int steps) {
        m_selectedSlot = ((m_selectedSlot + steps % SLOT_COUNT) % SLOT_COUNT + SLOT_COUNT) % SLOT_COUNT;
    }
    bool select(BlockType type) {
        type = inventoryBlockType(type);
        if (indexOf(type) < 0) return false;
        for (int i = 0; i < SLOT_COUNT; ++i)
            if (m_slots[i].type == type) return selectSlot(i);
        return false;
    }
    bool canCollect(BlockType type) const { return collectionSlot(type) >= 0; }
    bool collect(BlockType type) {
        type = inventoryBlockType(type);
        const int slot = collectionSlot(type);
        if (slot < 0) return false;
        m_slots[slot].type = type;
        ++m_slots[slot].count;
        return true;
    }
    bool consumeSelected() {
        Stack &stack = m_slots[m_selectedSlot];
        if (stack.count == 0) return false;
        if (--stack.count == 0) stack = {};
        return true;
    }
    // Move into an empty slot, merge matching stacks, or swap different stacks.
    bool moveStack(int source, int target) {
        if (!validSlot(source) || !validSlot(target) || source == target || m_slots[source].count == 0)
            return false;
        Stack &from = m_slots[source];
        Stack &to = m_slots[target];
        if (from.type == to.type) {
            const int moved = std::min(from.count, STACK_LIMIT - to.count);
            if (moved == 0) return false;
            to.count += moved;
            from.count -= moved;
            if (from.count == 0) from = {};
        } else {
            std::swap(from, to);
        }
        return true;
    }

private:
    static bool validSlot(int slot) { return slot >= 0 && slot < TOTAL_SLOTS; }
    int collectionSlot(BlockType type) const {
        type = inventoryBlockType(type);
        if (indexOf(type) < 0) return -1;
        // Top up existing stacks before filling empty hotbar/storage slots.
        for (int i = 0; i < TOTAL_SLOTS; ++i)
            if (m_slots[i].type == type && m_slots[i].count < STACK_LIMIT) return i;
        for (int i = 0; i < TOTAL_SLOTS; ++i)
            if (m_slots[i].count == 0) return i;
        return -1;
    }
    std::array<Stack, TOTAL_SLOTS> m_slots{};
    int m_selectedSlot = 2;
};
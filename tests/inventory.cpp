#include "inventory.h"
#include "inventorywidget.h"
#include <QApplication>
#include <QMouseEvent>
#include <QImage>
#include <iostream>
#include <stdexcept>

void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    Inventory inventory(0);
    check(inventory.selected() == EMPTY, "Zero supplies leaves an empty selected slot");
    for (BlockType type : Inventory::TYPES) {
        check(!inventory.consumeSelected(), "Empty inventory must reject placement");
        check(inventory.collect(type), "Collect a supported block");
        check(inventory.select(type), "Select each collected type");
        check(inventory.count(type) == 1, "Collect exact type once");
        check(inventory.consumeSelected(), "Owned block can be placed");
        check(inventory.count(type) == 0, "Placement consumes exactly one");
        check(!inventory.consumeSelected(), "Cannot place twice from one collected block");
    }
    for (BlockType type : {EMPTY, BEDROCK, WATER, LAVA}) {
        check(!inventory.collect(type), "Invalid type cannot enter inventory");
        check(!inventory.select(type), "Invalid type cannot become selected");
        check(inventory.count(type) == 0, "Invalid type has no count");
    }
    check(inventory.selectSlot(8), "Empty slot is selectable");
    check(inventory.selected() == EMPTY && !inventory.consumeSelected(), "Empty slot cannot place");
    inventory.cycleSlots(1);
    check(inventory.selectedSlot() == 0, "Scroll wraps from last slot to first");
    inventory.cycleSlots(-1);
    check(inventory.selectedSlot() == 8, "Scroll wraps from first slot to last");
    check(!inventory.selectSlot(9) && !inventory.selectSlot(-1), "Reject out-of-range slots");
    Inventory stacks(0);
    for (int i = 0; i < 70; ++i) check(stacks.collect(STONE), "Collect beyond one stack");
    check(stacks.slotCount(0) == 64 && stacks.slotCount(1) == 6, "Stacks split at 64");
    check(stacks.moveStack(1, 9), "Move partial stack into storage");
    check(stacks.selectSlot(0) && stacks.consumeSelected(), "Consume from selected stack");
    check(stacks.moveStack(9, 0), "Merge matching stacks up to limit");
    check(stacks.slotCount(0) == 64 && stacks.slotCount(9) == 5 && stacks.count(STONE) == 69,
          "Merge preserves overflow and total count");
    check(!stacks.moveStack(0, 0) && !stacks.moveStack(-1, 9), "Reject invalid moves");
    Inventory full(0);
    for (int i = 0; i < Inventory::TOTAL_SLOTS * Inventory::STACK_LIMIT; ++i)
        check(full.collect(STONE), "Fill all hotbar and storage stacks");
    check(!full.canCollect(STONE) && !full.collect(STONE) && !full.collect(DIRT),
          "Full inventory rejects collection without losing existing items");
    Inventory defaults;
    for (BlockType type : Inventory::STARTER_TYPES)
        check(defaults.count(type) == 16, "Starting supplies must be consistent");
    for (BlockType type : {SAND, SANDSTONE, CACTUS})
        check(defaults.count(type) == 0 && defaults.canCollect(type),
              "New biome blocks are collectable without being starter items");
    for (int id = int(EMPTY); id <= int(CACTUS); ++id) {
        const BlockType type = static_cast<BlockType>(id);
        Inventory collected(0);
        const bool expected = type != EMPTY && type != BEDROCK && !isLiquid(type);
        check(collected.collect(type) == expected, "Every current block type has collection coverage");
        if (expected)
            check(collected.slotType(0) == inventoryBlockType(type) && collected.count(type) == 1,
                  "Collect powered and mounted variants as the base item");
    }
    check(!defaults.collect(static_cast<BlockType>(255)), "Unknown block IDs are rejected");

    // Use a five-stack fixture so transfer tests do not depend on starter choices.
    Inventory starter(0);
    for (BlockType type : {GRASS, DIRT, STONE, SNOW, ICE})
        for (int i = 0; i < 16; ++i) starter.collect(type);
    InventoryWidget widget(starter);
    widget.resize(800, 600);
    widget.show();
    check(widget.testAttribute(Qt::WA_TransparentForMouseEvents), "Closed HUD must pass world clicks");
    widget.setOpen(true);
    check(!widget.testAttribute(Qt::WA_TransparentForMouseEvents), "Open inventory must capture clicks");
    check(widget.cursor().shape() == Qt::ArrowCursor, "Open inventory releases cursor");
    auto click = [&](QPointF point, Qt::MouseButton button = Qt::LeftButton) {
        QMouseEvent event(QEvent::MouseButtonPress, point, point,
                          button, button, Qt::NoModifier);
        QApplication::sendEvent(&widget, &event);
        check(event.isAccepted(), "Inventory clicks must not propagate to world");
    };
    // At 800x600: hotbar slot centers y=552; storage rows y=334,398,462.
    click(QPointF(144, 552));
    click(QPointF(144, 334));
    check(starter.slotType(0) == EMPTY && starter.slotType(9) == GRASS,
          "Clicking source then storage destination moves the stack");
    click(QPointF(144, 334));
    click(QPointF(656, 552));
    check(starter.slotType(9) == EMPTY && starter.slotType(8) == GRASS,
          "Storage stack can move into a formerly blank hotbar slot");
    click(QPointF(208, 552));
    click(QPointF(656, 552));
    check(starter.slotType(8) == DIRT && starter.slotType(1) == GRASS,
          "Clicking occupied destination swaps both stacks");
    for (BlockType type : {GRASS, DIRT, STONE, SNOW, ICE})
        check(starter.count(type) == 16, "Moving stacks never loses or duplicates items");
    click(QPointF(272, 552));
    click(QPointF(1, 1), Qt::RightButton);
    click(QPointF(400, 334));
    check(starter.slotType(2) == STONE && starter.slotType(13) == EMPTY,
          "Right-click cancels pending move");
    // Close and reopen after selecting a source: no dangling held stack.
    click(QPointF(272, 552));
    widget.setOpen(false);
    widget.setOpen(true);
    click(QPointF(400, 334));
    check(starter.slotType(2) == STONE, "Closing cancels move without losing stack");
    // Render the newly collectable materials in storage to check all new icons.
    for (BlockType type : {SAND, SANDSTONE, CACTUS}) {
        starter.collect(type);
        int source = 0;
        while (starter.slotType(source) != type) ++source;
        starter.moveStack(source, 9 + Inventory::indexOf(type) - Inventory::indexOf(SAND));
    }
    QImage preview(widget.size(), QImage::Format_ARGB32_Premultiplied);
    preview.fill(Qt::transparent);
    widget.render(&preview);
    preview.save("/tmp/mini-minecraft-inventory.png");
    widget.setOpen(false);
    check(widget.testAttribute(Qt::WA_TransparentForMouseEvents), "Closing restores world clicks");
    std::cout << "Inventory model and overlay checks passed\n";
}

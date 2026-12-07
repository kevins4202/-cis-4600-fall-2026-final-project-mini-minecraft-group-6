#include "inventorywidget.h"
#include "scene/atlaslayout.h"
#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <QTransform>
#include <algorithm>

InventoryWidget::InventoryWidget(Inventory &inventory, QWidget *parent)
    : QWidget(parent), m_inventory(inventory) {
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    const QImage atlas(":/textures/minecraft_textures_all.png");
    const std::array<AtlasLayout::Tile, Inventory::TYPES.size()> tiles{{AtlasLayout::GRASS_TOP,
                                                                        AtlasLayout::DIRT, AtlasLayout::STONE, AtlasLayout::SNOW, AtlasLayout::ICE,
                                                                        AtlasLayout::REDSTONE_DUST, AtlasLayout::LEVER_HANDLE, AtlasLayout::REDSTONE_LAMP_OFF, AtlasLayout::REDSTONE_TORCH_ON,
        AtlasLayout::SAND, AtlasLayout::SANDSTONE_TOP, AtlasLayout::CACTUS_TOP}};
    for (size_t i = 0; i < tiles.size(); ++i) {
        const int tileWidth = atlas.width() / 16;
        const int tileHeight = atlas.height() / 16;
        m_icons[i] = QPixmap::fromImage(atlas.copy(tiles[i].column * tileWidth,
                                                   tiles[i].rowFromTop * tileHeight, tileWidth, tileHeight));
        AtlasLayout::Tile side = tiles[i];
        switch (Inventory::TYPES[i]) {
        case GRASS: side = AtlasLayout::GRASS_SIDE; break;
        case REDSTONE_LEVER: side = AtlasLayout::LEVER_BASE; break;
        case SANDSTONE: side = AtlasLayout::SANDSTONE_SIDE; break;
        case CACTUS: side = AtlasLayout::CACTUS_SIDE; break;
        default: break;
        }
        m_sideIcons[i] = QPixmap::fromImage(atlas.copy(side.column * tileWidth,
                                                       side.rowFromTop * tileHeight, tileWidth, tileHeight));
        if (Inventory::TYPES[i] == REDSTONE_WIRE) {
            QPainter tint(&m_icons[i]);
            tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
            tint.fillRect(m_icons[i].rect(), QColor(190, 20, 12));
        }
    }
}

void InventoryWidget::setOpen(bool open) {
    m_open = open;
    m_moveSource = -1;
    setAttribute(Qt::WA_TransparentForMouseEvents, !open);
    setCursor(open ? Qt::ArrowCursor : Qt::BlankCursor);
    raise();
    update();
}

QRect InventoryWidget::hotbarRect() const {
    const int slotSize = std::min(64, std::max(1, (width() - 24) / Inventory::SLOT_COUNT));
    const int w = slotSize * Inventory::SLOT_COUNT + 8;
    return QRect((width() - w) / 2, height() - slotSize - 20, w, slotSize + 8);
}

QRect InventoryWidget::slotRect(int index) const {
    const QRect bar = hotbarRect();
    const int size = (bar.width() - 8) / Inventory::SLOT_COUNT;
    if (index < Inventory::SLOT_COUNT)
        return QRect(bar.x() + 4 + index * size, bar.y() + 4, size, size);
    const int storageIndex = index - Inventory::SLOT_COUNT;
    const QRect storage = storageRect();
    return QRect(storage.x() + 4 + (storageIndex % Inventory::SLOT_COUNT) * size,
                 storage.y() + 32 + (storageIndex / Inventory::SLOT_COUNT) * size,
                 size, size);
}

QRect InventoryWidget::storageRect() const {
    const QRect bar = hotbarRect();
    const int size = (bar.width() - 8) / Inventory::SLOT_COUNT;
    const int h = size * Inventory::STORAGE_ROWS + 40;
    return QRect(bar.x(), bar.y() - h - 14, bar.width(), h);
}

namespace {
void bevel(QPainter &p, const QRect &rect, QColor base, QColor light, QColor dark) {
    p.fillRect(rect, base);
    p.fillRect(QRect(rect.x(), rect.y(), rect.width(), 3), light);
    p.fillRect(QRect(rect.x(), rect.y(), 3, rect.height()), light);
    p.fillRect(QRect(rect.x(), rect.bottom() - 2, rect.width(), 3), dark);
    p.fillRect(QRect(rect.right() - 2, rect.y(), 3, rect.height()), dark);
}

void cubeFace(QPainter &p, const QPixmap &texture, const QPolygonF &face, int shade) {
    if (texture.isNull()) return;
    const QPolygonF source{QPointF(0, 0), QPointF(texture.width(), 0),
                           QPointF(texture.width(), texture.height()), QPointF(0, texture.height())};
    QTransform transform;
    if (!QTransform::quadToQuad(source, face, transform)) return;
    p.save();
    p.setTransform(transform, true);
    p.drawPixmap(0, 0, texture);
    p.restore();
    if (shade > 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, shade));
        p.drawPolygon(face);
    }
}

void shadowText(QPainter &p, QRect rect, int alignment, const QString &text, QColor color = Qt::white) {
    p.setPen(QColor(20, 20, 20));
    p.drawText(rect.translated(2, 2), alignment, text);
    p.setPen(color);
    p.drawText(rect, alignment, text);
}
}

void InventoryWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.setRenderHint(QPainter::Antialiasing, false);
    const QRect bar = hotbarRect();
    if (m_open) p.fillRect(rect(), QColor(0, 0, 0, 95));
    bevel(p, bar, QColor(65, 65, 65, 235), QColor(168, 168, 168), QColor(25, 25, 25));
    if (m_open) {
        bevel(p, storageRect(), QColor(174, 174, 174), QColor(236, 236, 236), QColor(60, 60, 60));
    }
    QFont countFont = font();
    countFont.setPixelSize(17);
    countFont.setBold(true);
    p.setFont(countFont);
    const int visibleSlots = m_open ? Inventory::TOTAL_SLOTS : Inventory::SLOT_COUNT;
    for (int i = 0; i < visibleSlots; ++i) {
        const BlockType type = m_inventory.slotType(i);
        const QRect slot = slotRect(static_cast<int>(i));
        bevel(p, slot.adjusted(2, 2, -2, -2), QColor(107, 107, 107, 235),
              QColor(42, 42, 42), QColor(154, 154, 154));
        if (i == m_inventory.selectedSlot()) {
            bevel(p, slot, QColor(190, 190, 190), QColor(250, 250, 250), QColor(65, 65, 65));
            bevel(p, slot.adjusted(4, 4, -4, -4), QColor(115, 115, 115, 245),
                  QColor(45, 45, 45), QColor(165, 165, 165));
        }
        if (i == m_moveSource) {
            p.setPen(QPen(QColor(255, 218, 100), 3));
            p.setBrush(Qt::NoBrush);
            p.drawRect(slot.adjusted(2, 2, -2, -2));
        }
        QFont keyFont = font();
        keyFont.setPixelSize(10);
        p.setFont(keyFont);
        if (i < Inventory::SLOT_COUNT)
            shadowText(p, slot.adjusted(6, 3, -3, -3), Qt::AlignLeft | Qt::AlignTop,
                       QString::number(i + 1), QColor(210, 210, 210));
        p.setFont(countFont);
        if (type == EMPTY) continue;
        // Draw a small textured cube, using the side tile for grass's dirt edge.
        p.save();
        p.translate(slot.center().x(), slot.y() + slot.height() * 0.12);
        const qreal scale = slot.width() / 64.0;
        p.scale(scale, scale);
        const int icon = Inventory::indexOf(type);
        if (isRedstoneWire(type) || isMountedRedstone(type)) {
            if (isRedstoneLever(type)) p.drawPixmap(QRect(-12, 33, 24, 10), m_sideIcons[icon]);
            p.drawPixmap(QRect(-21, 2, 42, 42), m_icons[icon]);
        } else {
            cubeFace(p, m_icons[icon], QPolygonF{QPointF(0, 0), QPointF(21, 11),
                                                 QPointF(0, 22), QPointF(-21, 11)}, 0);
            cubeFace(p, m_sideIcons[icon], QPolygonF{QPointF(-21, 11), QPointF(0, 22),
                                                     QPointF(0, 45), QPointF(-21, 34)}, 45);
            cubeFace(p, m_sideIcons[icon], QPolygonF{QPointF(0, 22), QPointF(21, 11),
                                                     QPointF(21, 34), QPointF(0, 45)}, 85);
        }
        p.restore();
        shadowText(p, slot.adjusted(4, 0, -6, -4), Qt::AlignRight | Qt::AlignBottom,
                   QString::number(m_inventory.slotCount(i)),
                   m_inventory.slotCount(i) > 0 ? Qt::white : QColor(180, 180, 180));
    }
    QFont labelFont = font();
    labelFont.setPixelSize(15);
    labelFont.setBold(true);
    p.setFont(labelFont);
    const QRect nameRect(0, bar.y() - 28, width(), 22);
    if (!m_open && m_inventory.selected() != EMPTY) {
        shadowText(p, nameRect, Qt::AlignCenter, Inventory::name(m_inventory.selected()));
    } else if (m_open) {
        const QRect storage = storageRect();
        shadowText(p, storage.adjusted(12, 4, -12, -storage.height() + 28),
                   Qt::AlignLeft | Qt::AlignVCenter, "Inventory");
        labelFont.setPixelSize(13);
        labelFont.setBold(false);
        p.setFont(labelFont);
        const QRect hint(0, storage.y() - 32, width(), 24);
        shadowText(p, hint, Qt::AlignCenter, m_moveSource < 0
                                                 ? "Click a stack, then a destination to move it.  |  I / Esc: Close"
                                                 : "Click a destination to move, merge or swap.  |  Right-click: Cancel");
    }
}

void InventoryWidget::mousePressEvent(QMouseEvent *event) {
    if (m_open && event->button() == Qt::RightButton) {
        m_moveSource = -1;
        update();
    }
    if (m_open && event->button() == Qt::LeftButton) {
        for (int i = 0; i < Inventory::TOTAL_SLOTS; ++i) {
            if (!slotRect(i).contains(event->position().toPoint())) continue;
            if (i < Inventory::SLOT_COUNT) m_inventory.selectSlot(i);
            if (m_moveSource >= 0) {
                m_inventory.moveStack(m_moveSource, i);
                m_moveSource = -1;
            } else if (m_inventory.slotCount(i) > 0) {
                m_moveSource = i;
            }
            update();
            break;
        }
    }
    event->accept(); // Includes clicks outside the inventory: never edit the world.
}
void InventoryWidget::mouseReleaseEvent(QMouseEvent *event) { event->accept(); }
void InventoryWidget::mouseMoveEvent(QMouseEvent *event) { event->accept(); }
// Let the game handle scrolling consistently with the menu open or closed.
void InventoryWidget::wheelEvent(QWheelEvent *event) { event->ignore(); }
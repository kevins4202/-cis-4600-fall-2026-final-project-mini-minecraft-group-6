#pragma once

#include "inventory.h"
#include <QWidget>
#include <QPixmap>
#include <array>

// A transparent HUD when closed, and a mouse-blocking inventory when open.
class InventoryWidget : public QWidget {
public:
    InventoryWidget(Inventory &inventory, QWidget *parent = nullptr);
    void setOpen(bool open);
    bool isOpen() const { return m_open; }

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    QRect hotbarRect() const;
    QRect slotRect(int index) const;
    QRect storageRect() const;
    Inventory &m_inventory;
    bool m_open = false;
    int m_moveSource = -1;
    std::array<QPixmap, Inventory::TYPES.size()> m_icons;
    std::array<QPixmap, Inventory::TYPES.size()> m_sideIcons;
};

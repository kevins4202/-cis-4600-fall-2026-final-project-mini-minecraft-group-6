QT += core widgets openglwidgets
CONFIG += console c++17
CONFIG -= app_bundle
TARGET = inventory_test
INCLUDEPATH += ../assignment_package/src ../assignment_package/include
SOURCES += inventory.cpp ../assignment_package/src/inventorywidget.cpp
HEADERS += ../assignment_package/src/inventory.h ../assignment_package/src/inventorywidget.h
RESOURCES += ../assignment_package/textures.qrc

QT += core widgets openglwidgets multimedia
CONFIG += console c++17
CONFIG -= app_bundle
TARGET = inventory_world_test
# Clang/GCC test target only: inspect state without changing the public game API.
QMAKE_CXXFLAGS += -fno-access-control
INCLUDEPATH += ../assignment_package/src ../assignment_package/include
HEADERS += ../assignment_package/src/mygl.h
RESOURCES += ../assignment_package/textures.qrc ../assignment_package/glsl.qrc ../assignment_package/sounds.qrc
SOURCES += inventory_world.cpp \
    ../assignment_package/src/mygl.cpp \
    ../assignment_package/src/soundmanager.cpp \
    ../assignment_package/src/scene/redstone.cpp \
    ../assignment_package/src/inventorywidget.cpp \
    ../assignment_package/src/scene/texture.cpp \
    ../assignment_package/src/scene/worldaxes.cpp \
    ../assignment_package/src/scene/blockoutline.cpp \
    ../assignment_package/src/scene/player.cpp \
    ../assignment_package/src/scene/entity.cpp \
    ../assignment_package/src/scene/camera.cpp \
    ../assignment_package/src/scene/terrain.cpp \
    ../assignment_package/src/scene/terrainworkers.cpp \
    ../assignment_package/src/scene/chunk.cpp \
    ../assignment_package/src/scene/noise.cpp \
    ../assignment_package/src/scene/quad.cpp \
    ../assignment_package/src/framebuffer.cpp \
    ../assignment_package/src/drawable.cpp \
    ../assignment_package/src/shaderprogram.cpp \
    ../assignment_package/src/openglcontext.cpp

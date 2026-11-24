QT += core widgets openglwidgets
CONFIG += console c++17
CONFIG -= app_bundle
TARGET = opengl_mesh_test
INCLUDEPATH += ../assignment_package/src ../assignment_package/include
RESOURCES += ../assignment_package/glsl.qrc ../assignment_package/textures.qrc
SOURCES += opengl_mesh.cpp \
    ../assignment_package/src/scene/chunk.cpp \
    ../assignment_package/src/scene/texture.cpp \
    ../assignment_package/src/drawable.cpp \
    ../assignment_package/src/shaderprogram.cpp \
    ../assignment_package/src/openglcontext.cpp

SOURCES += ../assignment_package/src/scene/terrain.cpp \
    ../assignment_package/src/scene/terrainworkers.cpp \
    ../assignment_package/src/scene/noise.cpp

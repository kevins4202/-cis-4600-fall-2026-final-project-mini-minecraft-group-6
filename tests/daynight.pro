QT += core widgets openglwidgets
CONFIG += console c++17
CONFIG -= app_bundle
TARGET = daynight_test
INCLUDEPATH += ../assignment_package/src ../assignment_package/include
RESOURCES += ../assignment_package/glsl.qrc ../assignment_package/textures.qrc
SOURCES += daynight.cpp \
    ../assignment_package/src/scene/quad.cpp \
    ../assignment_package/src/scene/chunk.cpp \
    ../assignment_package/src/scene/texture.cpp \
    ../assignment_package/src/drawable.cpp \
    ../assignment_package/src/shaderprogram.cpp \
    ../assignment_package/src/openglcontext.cpp

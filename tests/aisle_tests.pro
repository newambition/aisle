QT += core gui qml quick quickcontrols2 network concurrent testlib
CONFIG += c++17 testcase
TARGET = aisle_tests
TEMPLATE = app

INCLUDEPATH += ../src /usr/include/AppStreamQt
LIBS += -lAppStreamQt -lz

HEADERS += $$files(../src/*.h)
SOURCES += aisle_tests.cpp $$files(../src/*.cpp)
SOURCES -= ../src/main.cpp
RESOURCES += ../src/resources.qrc

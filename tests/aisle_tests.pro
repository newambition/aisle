QT = core testlib network
CONFIG += testcase
TARGET = aisle_tests
DESTDIR = $$PWD
SOURCES = aisle_tests.cpp fakes.cpp
HEADERS = fakes.h ../src/seams.h

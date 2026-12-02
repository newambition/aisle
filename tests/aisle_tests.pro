QT = core testlib network
CONFIG += testcase
TARGET = aisle_tests
DESTDIR = $$PWD
SOURCES = aisle_tests.cpp
HEADERS = fakes.h ../src/seams.h

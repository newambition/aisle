QT = core testlib network
CONFIG += testcase
TARGET = aisle_tests
DESTDIR = $$PWD
SOURCES = aisle_tests.cpp tst_build.cpp tst_core.cpp fakes.cpp ../src/resourceids.cpp
HEADERS = fakes.h ../src/seams.h resourceids_cases.h ../src/resourceids.h
SOURCES += ../src/atomicfile.cpp ../src/filelock.cpp ../src/errors.cpp
HEADERS += ../src/atomicfile.h ../src/filelock.h ../src/errors.h

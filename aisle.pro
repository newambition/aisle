QT += network quick quickcontrols2
TARGET = aisle
SOURCES = src/main.cpp src/httpclient.cpp src/resourceids.cpp src/atomicfile.cpp src/filelock.cpp
HEADERS = src/seams.h src/httpclient.h src/resourceids.h src/atomicfile.h src/filelock.h
SOURCES += src/errors.cpp
HEADERS += src/errors.h
RESOURCES = src/resources.qrc

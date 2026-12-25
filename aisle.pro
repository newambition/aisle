QT += core gui qml quick quickcontrols2 network concurrent

CONFIG += c++17 release
TARGET = aisle
TEMPLATE = app

# AppStreamQt ships CMake files only, so link it directly.
INCLUDEPATH += /usr/include/AppStreamQt
LIBS += -lAppStreamQt -lz

HEADERS += \
    src/aiexplainer.h \
    src/aurreviewcontroller.h \
    src/appstreamdata.h \
    src/aur.h \
    src/aurscanner.h \
    src/backend.h \
    src/cachedfile.h \
    src/flathub.h \
    src/localapps.h \
    src/catalog.h \
    src/cli.h \
    src/iconprovider.h \
    src/listingmodel.h \
    src/queue.h \
    src/reviewstore.h \
    src/singleinstance.h \
    src/steprunner.h \
    src/system.h \
    src/theme.h \
    src/transaction.h \
    src/translator.h \
    src/updates.h \
    src/vercmp.h

SOURCES += \
    src/main.cpp \
    src/aiexplainer.cpp \
    src/aurreviewcontroller.cpp \
    src/appstreamdata.cpp \
    src/aur.cpp \
    src/aurscanner.cpp \
    src/backend.cpp \
    src/cachedfile.cpp \
    src/flathub.cpp \
    src/localapps.cpp \
    src/catalog.cpp \
    src/cli.cpp \
    src/iconprovider.cpp \
    src/listingmodel.cpp \
    src/queue.cpp \
    src/reviewstore.cpp \
    src/singleinstance.cpp \
    src/steprunner.cpp \
    src/system.cpp \
    src/theme.cpp \
    src/transaction.cpp \
    src/translator.cpp \
    src/updates.cpp \
    src/vercmp.cpp

RESOURCES += src/resources.qrc

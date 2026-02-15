QT       += core gui
greaterThan(QT_MAJOR_VERSION, 4): QT += widgets
CONFIG += c++11
DEFINES += QT_DEPRECATED_WARNINGS
QMAKE_CC = /home/alientek/buildroot-2022.02.3/output/host/bin/arm-buildroot-linux-uclibcgnueabihf-gcc
QMAKE_CXX = /home/alientek/buildroot-2022.02.3/output/host/bin/arm-buildroot-linux-uclibcgnueabihf-g++
QMAKE_LINK = /home/alientek/buildroot-2022.02.3/output/host/bin/arm-buildroot-linux-uclibcgnueabihf-g++
TARGET_ARCH = $${QT_ARCH}
contains(TARGET_ARCH,arm){
    CONFIG += link_pkgconfig
    PKGCONFIG += opencv
} else {
    LIBS += -L/usr/local/lib \
            -lopencv_core \
            -lopencv_highgui \
            -lopencv_imgproc \
            -lopencv_videoio \
            -lopencv_imgcodecs
    INCLUDEPATH += /usr/local/include
}

SOURCES += \
    camera.cpp \
    main.cpp \
    widget.cpp

HEADERS += \
    camera.h \
    widget.h
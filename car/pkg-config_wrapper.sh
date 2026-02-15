#!/bin/sh
PKG_CONFIG_SYSROOT_DIR=/home/alientek/buildroot-2022.02.3/output/host/arm-buildroot-linux-uclibcgnueabihf/sysroot
export PKG_CONFIG_SYSROOT_DIR
PKG_CONFIG_LIBDIR=/home/alientek/buildroot-2022.02.3/output/host/arm-buildroot-linux-uclibcgnueabihf/sysroot/usr/lib/pkgconfig:/home/alientek/buildroot-2022.02.3/output/host/arm-buildroot-linux-uclibcgnueabihf/sysroot/usr/share/pkgconfig:/home/alientek/buildroot-2022.02.3/output/host/arm-buildroot-linux-uclibcgnueabihf/sysroot/usr/lib/arm-buildroot-linux-uclibcgnueabihf/pkgconfig
export PKG_CONFIG_LIBDIR
exec pkg-config "$@"

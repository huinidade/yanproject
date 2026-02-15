#!/bin/bash


echo "=== Camera Diagnostics ==="
echo "Checking /dev/video* devices..."
ls -l /dev/video*

insmod leddevice.ko 
insmod leddrv.ko
echo ""
echo "=== Supported Formats for /dev/video1 ==="
if [ -e /dev/video1 ]; then
    v4l2-ctl -d /dev/video1 --list-formats-ext
else
    echo "/dev/video1 not found!"
fi

echo ""
echo "=== Supported Controls for /dev/video1 ==="
if [ -e /dev/video1 ]; then
    v4l2-ctl -d /dev/video1 --list-ctrls
else
    echo "/dev/video1 not found!"
fi

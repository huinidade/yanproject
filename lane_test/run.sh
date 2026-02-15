#!/bin/sh

export QT_QPA_FONTDIR=/usr/share/fonts/dejavu
export QT_QPA_PLATFORM=linuxfb:tty=/dev/fb0
export LIBV4L2_NO_CONVERSION=1
export OPENCV_VIDEOIO_V4L2_USE_LIBV4L=0

# --- 触摸屏配置 (Touchscreen Setup) ---
echo "Available Input Devices:"
ls /dev/input/

# 方案 B: 使用 tslib 插件 (通常在嵌入式上更稳定)
# 既然您系统里有 ts_calibrate，说明支持 tslib
export TSLIB_TSDEVICE=/dev/input/event0
export TSLIB_CONFFILE=/etc/ts.conf
export TSLIB_PLUGINDIR=/usr/lib/ts
export TSLIB_CALIBFILE=/etc/pointercal
export TSLIB_CONSOLEDEVICE=none
export TSLIB_FBDEVICE=/dev/fb0

# 告诉 Qt 使用 tslib 而不是 evdev
export QT_QPA_GENERIC_PLUGINS=tslib:$TSLIB_TSDEVICE
export QT_QPA_EGLFS_TSLIB=1

# 如果 tslib 也不行，您可以尝试取消下面这行的注释，启用鼠标模拟
# export QT_QPA_PLATFORM=linuxfb:tty=/dev/fb0:mousedriver=input
export TSLIB_CONFFILE=/etc/ts.conf
export TSLIB_PLUGINDIR=/usr/lib/ts
export TSLIB_CALIBFILE=/etc/pointercal
export TSLIB_CONSOLEDEVICE=none
export TSLIB_FBDEVICE=/dev/fb0

echo "Starting lane_test with Touch Support..."
./lane_test

# --- 自动控制功能配置 (已移至程序内或启动前) ---
# v4l2-ctl -d /dev/video1 -c white_balance_automatic=1
# v4l2-ctl -d /dev/video1 -c auto_exposure=0 2>/dev/null || v4l2-ctl -d /dev/video1 -c auto_exposure=3
# v4l2-ctl -d /dev/video1 -c gain_automatic=1


# 强制设置 /dev/video1 为 UYVY
echo "Setting /dev/video1 format to UYVY..."
v4l2-ctl -d /dev/video1 --set-fmt-video=width=640,height=480,pixelformat=UYVY,field=none
v4l2-ctl -d /dev/video1 --get-fmt-video

# 清除 GStreamer 缓存 (关键步骤：更新库后必须清除)
echo "Clearing GStreamer registry cache..."
rm -rf ~/.cache/gstreamer-1.0
rm -rf /var/lib/gstreamer-1.0/registry.arm.bin

# 检查 appsink 是否存在
echo "Checking for appsink plugin..."
if gst-inspect-1.0 appsink > /dev/null 2>&1; then
    echo "appsink plugin found."
else
    echo "CRITICAL ERROR: appsink plugin not found!"
    echo "Checking GST_PLUGIN_PATH..."
    export GST_PLUGIN_PATH=/usr/lib/gstreamer-1.0
    echo "Set GST_PLUGIN_PATH to $GST_PLUGIN_PATH"
    gst-inspect-1.0 appsink
fi

# 设置 GStreamer 调试级别，以便在应用程序出错时看到更多信息
export GST_DEBUG=2

# 3. 运行程序
echo "Starting Application..."
chmod +x ./lane_test
./lane_test

#!/bin/sh

export QT_QPA_FONTDIR=/usr/share/fonts/dejavu
export QT_QPA_PLATFORM=linuxfb:tty=/dev/fb0
export LIBV4L2_NO_CONVERSION=1

# 1. 配置摄像头链路
echo "Configuring Camera Link..."
# 重置所有链接
media-ctl -r
# 建立链接
media-ctl -l '"ov5640 1-003c":0->"csi":0[1]'
# 配置格式 - 显式配置所有节点
media-ctl -V '"ov5640 1-003c":0[fmt:UYVY8_2X8/640x480 field:none]'
media-ctl -V '"csi":0[fmt:UYVY8_2X8/640x480 field:none]'
media-ctl -V '"csi":1[fmt:UYVY8_2X8/640x480 field:none]'

# 打印拓扑结构以供调试
echo "Current Media Topology:"
media-ctl -p

# 强制设置 /dev/video1 为 UYVY
echo "Setting /dev/video1 format to UYVY..."
# 尝试多种像素格式：优先 NV12（更常见于 DMA/DRM/EGL 路径），回退到 UYVY / YUYV
try_format() {
    fmt=$1
    echo "Attempting pixel format: $fmt"
    v4l2-ctl -d /dev/video1 --set-fmt-video=width=640,height=480,pixelformat=$fmt,field=none >/dev/null 2>&1 || true
    v4l2-ctl -d /dev/video1 --get-fmt-video
    echo "Testing stream with gst-launch (short timeout)..."
    # 使用 timeout 限制测试时间，避免阻塞太久
    if timeout 4 gst-launch-1.0 v4l2src device=/dev/video1 ! video/x-raw,format=$fmt,width=640,height=480,framerate=30/1 ! videoconvert ! fakesink >/dev/null 2>&1; then
        echo "Format $fmt appears to work. Using this format."
        return 0
    else
        echo "Format $fmt failed."
        return 1
    fi
}

# 先尝试 NV12 -> UYVY -> YUYV
if try_format NV12; then
    SELECTED_FMT=NV12
elif try_format UYVY; then
    SELECTED_FMT=UYVY
elif try_format YUYV; then
    SELECTED_FMT=YUYV
else
    echo "ERROR: No usable pixel format found for /dev/video1"
    SELECTED_FMT=UYVY
fi

echo "Selected pixel format: $SELECTED_FMT"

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

# 3. 运行程序 (GDB)
echo "Starting Application with GDB..."
chmod +x ./lane_test
gdb ./lane_test

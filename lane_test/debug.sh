#!/bin/sh
# align_ov5640.sh
DEV=/dev/video1
MEDIA=/dev/media0

echo "=== 1. 让 sensor 输出它最舒服的 640×480 YUYV ==="
media-ctl -d $MEDIA -V "'ov5640 1-003c':0[fmt:YUYV8_2X8/640x480 field:none]"

echo "=== 2. CSI 桥接器跟着 sensor 走 ==="
media-ctl -d $MEDIA -V "'csi':0[fmt:YUYV8_2X8/640x480 field:none]"
media-ctl -d $MEDIA -V "'csi':1[fmt:YUYV8_2X8/640x480 field:none]"

echo "=== 3. Video 节点也锁成同格式 ==="
v4l2-ctl -d $DEV --set-fmt-video=width=640,height=480,pixelformat=YUYV,field=none

echo "=== 4. 检查三段是否一致 ==="
media-ctl -d $MEDIA -p | grep -E "ov5640|csi.*fmt:"
v4l2-ctl -d $DEV --get-fmt-video
#!/bin/bash
echo "Testing supported resolutions for /dev/video1..."

# Try common resolutions
for w in 640 320 160; do
  for h in 480 240 120; do
    echo "Testing ${w}x${h} UYVY..."
    if v4l2-ctl -d /dev/video1 --set-fmt-video=width=$w,height=$h,pixelformat=UYVY,field=any 2>/dev/null; then
        echo "  -> SET-FMT OK"
        # Try to stream a few frames to verify
        if v4l2-ctl -d /dev/video1 --stream-mmap --stream-to=/dev/null --stream-count=5 2>/dev/null; then
            echo "  -> STREAM OK: ${w}x${h} is VALID"
            echo "  -> USE THIS RESOLUTION IN CODE"
            exit 0
        else
            echo "  -> STREAM FAILED"
        fi
    else
        echo "  -> SET-FMT FAILED"
    fi
  done
done

echo "No working resolution found in common list."

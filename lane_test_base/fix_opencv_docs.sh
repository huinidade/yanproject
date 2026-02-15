#!/bin/bash

# 定义 OpenCV 路径
OPENCV_PATH="/home/alientek/opencv/opencv-3.4.1"
OUTPUT_DIR="/home/alientek/QT_program/lane_test/doc_qt"

if [ ! -d "$OPENCV_PATH" ]; then
    echo "错误: 找不到目录 $OPENCV_PATH"
    exit 1
fi

cd "$OPENCV_PATH"
echo "已进入目录: $(pwd)"

# 创建优化的 Doxyfile_Qt
cat > Doxyfile_Qt <<INNEREOF
PROJECT_NAME           = "OpenCV"
PROJECT_NUMBER         = "3.4.1"
OUTPUT_DIRECTORY       = $OUTPUT_DIR

# --- 极简模式：只包含最核心的模块 ---
INPUT                  = ./modules/core/include \
                         ./modules/imgproc/include \
                         ./modules/highgui/include \
                         ./modules/imgcodecs/include \
                         ./modules/videoio/include

RECURSIVE              = YES
FILE_PATTERNS          = *.h *.hpp

# 排除模式
EXCLUDE_PATTERNS       = */3rdparty/* \
                         */test/* \
                         */ts/* \
                         */samples/* \
                         */apps/* \
                         */.git/* \
                         */detail/* \
                         */hal/* \
                         */cuda/* \
                         */opencl/* \
                         */internal/* \
                         */private/* \
                         */ocl/* \
                         */gpu/* \
                         */operations.hpp \
                         */eigen.hpp \
                         */optim.hpp \
                         */utility.hpp

# --- 生成配置 ---
GENERATE_HTML          = YES
GENERATE_LATEX         = NO
GENERATE_MAN           = NO
GENERATE_RTF           = NO
GENERATE_XML           = NO

# --- MathJax ---
USE_MATHJAX            = YES
MATHJAX_FORMAT         = HTML-CSS
MATHJAX_RELPATH        = https://cdnjs.cloudflare.com/ajax/libs/mathjax/2.7.5/

# --- Qt Help 配置 ---
GENERATE_QHP           = YES
QCH_FILE               = opencv-3.4.1.qch
QHP_NAMESPACE          = org.opencv.3.4.1
QHP_VIRTUAL_FOLDER     = opencv
# 不让 Doxygen 自动运行 qhelpgenerator，我们手动运行以便修复 XML
# QHG_LOCATION           = /usr/lib/qt5/bin/qhelpgenerator

# --- 简化配置 ---
EXTRACT_ALL            = NO
EXTRACT_PRIVATE        = NO
EXTRACT_STATIC         = NO
EXTRACT_LOCAL_CLASSES  = NO
WARN_IF_UNDOCUMENTED   = NO
SEARCHENGINE           = NO

# 关闭图形生成
HAVE_DOT               = NO
CLASS_GRAPH            = NO
COLLABORATION_GRAPH    = NO
GROUP_GRAPHS           = NO
INCLUDE_GRAPH          = NO
INCLUDED_BY_GRAPH      = NO
CALL_GRAPH             = NO
CALLER_GRAPH           = NO
DIRECTORY_GRAPH        = NO

# 其他选项
HTML_DYNAMIC_SECTIONS  = NO
FULL_PATH_NAMES        = NO
INNEREOF

echo "已创建配置文件 Doxyfile_Qt"

# 清理旧的生成目录
if [ -d "$OUTPUT_DIR" ]; then
    echo "清理旧的 doc_qt 目录..."
    rm -rf "$OUTPUT_DIR"
fi

# 运行 Doxygen
echo "开始运行 Doxygen..."
doxygen Doxyfile_Qt

# 修复 index.qhp
QHP_FILE="$OUTPUT_DIR/html/index.qhp"
if [ -f "$QHP_FILE" ]; then
    echo "正在修复 index.qhp..."
    # 查找 </toc> 的行号
    TOC_LINE=$(grep -n "</toc>" "$QHP_FILE" | cut -d: -f1)
    if [ ! -z "$TOC_LINE" ]; then
        # 删除 </toc> 上一行的 </section> (这是 Doxygen 生成的额外标签)
        FIX_LINE=$((TOC_LINE - 1))
        sed -i "${FIX_LINE}d" "$QHP_FILE"
        echo "已修复 index.qhp (删除了第 $FIX_LINE 行)"
    else
        echo "警告: 未找到 </toc> 标签"
    fi
    
    # 手动运行 qhelpgenerator
    echo "正在运行 qhelpgenerator..."
    cd "$OUTPUT_DIR/html"
    qhelpgenerator index.qhp -o opencv-3.4.1.qch
    
    if [ -f "opencv-3.4.1.qch" ]; then
        echo "========================================"
        echo "成功！文档已生成："
        echo "$OUTPUT_DIR/html/opencv-3.4.1.qch"
        echo "========================================"
        echo "现在请在 Qt Creator 中注册此文件：工具 -> 选项 -> 帮助 -> 文档 -> 添加"
    else
        echo "========================================"
        echo "qhelpgenerator 运行失败。"
        echo "========================================"
    fi
else
    echo "========================================"
    echo "Doxygen 未生成 index.qhp 文件。"
    echo "========================================"
fi

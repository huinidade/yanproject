#include "imageProcessor.h"
#include <QDebug>
#include <QMutexLocker>
#include <fcntl.h>
#include <unistd.h>

imageProcessor::imageProcessor(QObject* parent)
    : QObject(parent)
    , cannyLowThreshold(50)
    , cannyHighThreshold(150)
    , houghThreshold(50)
    , processEnable(true)
    , processMode(2)
    , isInitialized(false)
    , isNightMode(false)
    , ledFd(-1)
{
    qDebug() << "ImageProcess Initializing...";
    
    // 初始化 LED
    ledFd = open("/dev/camera_led", O_RDWR);
    if (ledFd < 0) {
        // qDebug() << "Failed to open /dev/camera_led"; // 减少启动日志
    } else {
        controlLed(false);
    }

    isInitialized = true;
    m_clahe = cv::createCLAHE(2.0, cv::Size(8,8));
}

imageProcessor::~imageProcessor(){
    if (ledFd >= 0) {
        controlLed(false);
        close(ledFd);
    }
}

void imageProcessor::controlLed(bool on) {
    if (ledFd < 0) return;
    char cmd = on ? '1' : '0';
    write(ledFd, &cmd, 1);
}

cv::Mat imageProcessor::process(const cv::Mat &input){
    if (input.empty()) return cv::Mat();

    // 1. 灰度转换 (尽量复用内存)
    if (input.type() == CV_8UC2) {
        m_gray.create(input.size(), CV_8UC1);
        cv::cvtColor(input, m_gray, cv::COLOR_YUV2GRAY_UYVY);
    } else if (input.channels() == 3) {
        m_gray.create(input.size(), CV_8UC1);
        cv::cvtColor(input, m_gray, cv::COLOR_BGR2GRAY);
    } else {
        // 如果已经是灰度，不要直接赋值(引用)，而是 clone? 
        // 不，为了性能，我们尽量只读 input。如果必须修改，再 clone。
        // 但这里我们后面要用 m_gray 做处理，所以如果 input 是灰度，直接让 m_gray 指向它即可(浅拷贝)
        m_gray = input; 
    }

    // 2. 更新 ROI (仅当尺寸变化时)
    if (m_gray.cols != m_lastCols || m_gray.rows != m_lastRows) {
        QMutexLocker locker(&m_roiMutex); // Protect ROI update
        m_lastCols = m_gray.cols;
        m_lastRows = m_gray.rows;
        // 定义底部 ROI (使用 1/2 高度，与 Hough 模式保持一致)
        int roiH = m_gray.rows / 2; 
        roidRect = cv::Rect(0, m_gray.rows - roiH, m_gray.cols, roiH);
        qDebug() << "ROI Updated:" << roidRect.width << "x" << roidRect.height;
    }

    // 3. 夜间模式检测
    checkNightMode(m_gray);

    if (!processEnable) return m_gray.clone();

    // 4. 图像增强 (仅夜间模式)
    cv::Mat workingGray = m_gray;
    if (isNightMode) {
        // apply 可能会修改原图，如果是引用的 input，需要注意。
        // 这里为了安全和简单，CLAHE 会输出到新 Mat，或者原地操作。
        // m_clahe->apply(m_gray, m_gray); // In-place 可能导致问题如果 m_gray 是 input 的引用
        // 为了稳妥且快，我们仅在需要时做深拷贝
        if (workingGray.data == input.data) {
             workingGray = input.clone();
        }
        m_clahe->apply(workingGray, workingGray);
    }

    // 5. 核心处理
    // 结果复用 m_result，避免反复分配
    m_result.create(workingGray.size(), CV_8UC3); // 确保是 BGR
    
    // 默认背景是原图转彩色
    if (workingGray.type() == CV_8UC1)
        cv::cvtColor(workingGray, m_result, cv::COLOR_GRAY2BGR);
    else
        workingGray.copyTo(m_result);

    switch (processMode) {
    case 0: // No Processing
        // Do nothing, m_result already contains the image
        break;
    case 1:
        detectLaneBasic(workingGray, m_result);
        break;
    case 2:
        detectWithHough(workingGray, m_result); // 结果画在 m_result 上
        break;
    case 3:
        detectByProjection(workingGray, m_result); // New Projection Method
        break;
    default:
        detectByProjection(workingGray, m_result); // Default to Projection
        break;
    }

    emit processCompleted(m_result);
    return m_result;
}

void imageProcessor::checkNightMode(const cv::Mat &frame) {
    if (frame.empty()) return;
    
    // 【优化3】不需要每帧都算 mean，可以降采样算，或者隔几帧算一次
    static int skipCounter = 0;
    if (++skipCounter % 5 != 0) return; // 每 5 帧算一次

    cv::Scalar meanScalar = cv::mean(frame);
    double brightness = meanScalar[0];
    
    emit brightnessDetected(brightness); // UI 更新可以用

    // 滞后比较
    const double THRESH_ON = 40.0;
    const double THRESH_OFF = 60.0;

    if (!isNightMode && brightness < THRESH_ON) {
        isNightMode = true;
        controlLed(true);
        emit nightModeChanged(true);
    } else if (isNightMode && brightness > THRESH_OFF) {
        isNightMode = false;
        controlLed(false);
        emit nightModeChanged(false);
    }
}

void imageProcessor::detectLaneBasic(const cv::Mat &input, cv::Mat &result) {
    // 简单边缘检测演示
    cv::GaussianBlur(input, m_edges, cv::Size(5,5), 0);
    cv::Canny(m_edges, m_edges, cannyLowThreshold, cannyHighThreshold);
    
    // 将边缘叠加到红色通道
    std::vector<cv::Mat> channels;
    cv::split(result, channels);
    // channels[2] = channels[2] | m_edges; // 简单叠加
    cv::bitwise_or(channels[2], m_edges, channels[2]);
    cv::merge(channels, result);
    
    cv::rectangle(result, roidRect, cv::Scalar(0, 255, 0), 1);
}

void imageProcessor::detectWithHough(const cv::Mat &input, cv::Mat &result) {
    // 1. 预处理 (高斯 + Canny)
    // input 已经是 workingGray
    cv::GaussianBlur(input, m_edges, cv::Size(5,5), 0);
    cv::Canny(m_edges, m_edges, cannyLowThreshold, cannyHighThreshold);

    // 2. ROI 提取 (双侧 ROI)
    int h = input.rows;
    int w = input.cols;
    int roiH = h / 2; // 下半部分
    int roiY = h - roiH;
    int middleGap = 80;
    int roiW = (w - middleGap) / 2;

    // Ensure ROI is within bounds
    if (roiW <= 0 || roiH <= 0) return;

    cv::Rect leftRect(0, roiY, roiW, roiH);
    cv::Rect rightRect(w - roiW, roiY, roiW, roiH);

    // 3. Hough 变换 (分别检测左右)
    // std::vector<cv::Vec4i> leftLines, rightLines; // Removed local allocation
    
    // 检测左边
    cv::Mat leftRoiEdge = m_edges(leftRect); // 引用，不拷贝
    cv::HoughLinesP(leftRoiEdge, m_leftLines, 1, CV_PI/180, houghThreshold, 25, 20);

    // 检测右边
    cv::Mat rightRoiEdge = m_edges(rightRect);
    cv::HoughLinesP(rightRoiEdge, m_rightLines, 1, CV_PI/180, houghThreshold, 25, 20);

    // 4. 拟合车道线 (鲁棒直线拟合)
    LaneLine leftFit = fitSingleLane(m_leftLines, true, leftRect);
    LaneLine rightFit = fitSingleLane(m_rightLines, false, rightRect);

    // 5. 绘制结果 (直接在 result 上画)
    // 画 ROI 框 (调试用，绿色)
    cv::rectangle(result, leftRect, cv::Scalar(0, 255, 0), 1);
    cv::rectangle(result, rightRect, cv::Scalar(0, 255, 0), 1);

    // 画拟合线 (白色粗线)
    if (leftFit.valid && !leftFit.curvePoints.empty()) {
        cv::line(result, leftFit.curvePoints[0], leftFit.curvePoints[1], cv::Scalar(255, 255, 255), 2, cv::LINE_AA);
    }
    if (rightFit.valid && !rightFit.curvePoints.empty()) {
        cv::line(result, rightFit.curvePoints[0], rightFit.curvePoints[1], cv::Scalar(255, 255, 255), 2, cv::LINE_AA);
    }

    // 6. 计算偏移量
    double offsetMeters = 0.0;
    if (leftFit.valid && rightFit.valid) {
        int carCenter = w / 2;
        int laneCenter = (leftFit.pt1.x + rightFit.pt1.x) / 2;
        double offsetPixels = carCenter - laneCenter;
        offsetMeters = offsetPixels * 0.003; // 1px ≈ 3mm

        // 可视化报警 (图像中心显示文字)
        if (std::abs(offsetMeters) > 0.3) {
            controlLed(true); // 物理报警
            cv::putText(result, "WARNING!", cv::Point(w/2 - 60, h/2), 
                        cv::FONT_HERSHEY_SIMPLEX, 1.0, cv::Scalar(0, 0, 255), 2);
        } else {
            if (!isNightMode) controlLed(false);
        }
    } else {
        if (!isNightMode) controlLed(false);
    }

    // 发送结果给 UI 线程
    emit laneFitted(leftFit, rightFit, offsetMeters);
}

LaneLine imageProcessor::fitSingleLane(const std::vector<cv::Vec4i>& lines, bool left, const cv::Rect& roi) {
    LaneLine ll;
    m_pts.clear(); // Reuse member vector

    // 1. 收集点并转为【全图坐标】
    for (const auto& l : lines) {
        int x1 = l[0]; int y1 = l[1];
        int x2 = l[2]; int y2 = l[3];

        double dx = x2 - x1;
        double dy = y2 - y1;
        if (std::abs(dx) < 1e-6) dx = 1e-6;
        double k = dy / dx;

        // 过滤水平噪点
        if (std::abs(k) < 0.1) continue;

        // 局部坐标 -> 全图坐标
        m_pts.emplace_back(x1 + roi.x, y1 + roi.y);
        m_pts.emplace_back(x2 + roi.x, y2 + roi.y);
    }

    // 点太少，返回无效
    if (m_pts.size() < 2) return ll;

    // 2. 鲁棒直线拟合
    cv::Vec4f lineParams;
    cv::fitLine(m_pts, lineParams, cv::DIST_L12, 0, 0.01, 0.01);

    float vx = lineParams[0];
    float vy = lineParams[1];
    float x0 = lineParams[2];
    float y0 = lineParams[3];

    // 防止垂直计算异常
    if (std::abs(vy) < 1e-5) return ll;

    // 3. 计算 ROI 顶底交点 (全图坐标)
    int y_top = roi.y;
    int y_btm = roi.y + roi.height;

    float x_top = x0 + (vx / vy) * (y_top - y0);
    float x_btm = x0 + (vx / vy) * (y_btm - y0);

    // 4. 平滑滤波
    LaneHistory* hist = left ? &m_leftHist : &m_rightHist;
    if (!hist->inited) {
        hist->topX = x_top;
        hist->btmX = x_btm;
        hist->inited = true;
    } else {
        // 简单低通滤波
        hist->topX = hist->topX * 0.6f + x_top * 0.4f;
        hist->btmX = hist->btmX * 0.6f + x_btm * 0.4f;
    }

    // 5. 生成结果
    ll.valid = true;
    ll.pt1 = cv::Point((int)hist->btmX, y_btm); // 底部点
    ll.pt2 = cv::Point((int)hist->topX, y_top); // 顶部点
    
    // 为了兼容之前的接口，存入 curvePoints
    ll.curvePoints.clear();
    ll.curvePoints.push_back(ll.pt2);
    ll.curvePoints.push_back(ll.pt1);

    return ll;
}

// 剩余的 Getter/Setter 保持不变...
void imageProcessor::setCannyThresholds(int low, int high) { cannyLowThreshold = low; cannyHighThreshold = high; }
void imageProcessor::setHoughThresholds(int threshold) { houghThreshold = threshold; }
void imageProcessor::setProcessEnable(bool enable) { processEnable = enable; }
void imageProcessor::setprocessMode(int mode) { processMode = mode; }
void imageProcessor::getCurrentParameters(int &cannyLow, int &cannyHigh, int &houghThreshold) const {
    cannyLow = cannyLowThreshold; cannyHigh = cannyHighThreshold; houghThreshold = houghThreshold;
}

void imageProcessor::detectByProjection(const cv::Mat &input, cv::Mat &result) {
    // 1. Edge Detection (Robustness Fix)
    // Use m_edges buffer to avoid allocation
    cv::GaussianBlur(input, m_edges, cv::Size(5,5), 0);
    cv::Canny(m_edges, m_edges, cannyLowThreshold, cannyHighThreshold);
    
    // 2. ROI on Edges
    cv::Mat roi;
    {
        QMutexLocker locker(&m_roiMutex); // Protect ROI access
        roi = m_edges(roidRect);
    }

    // 3. 垂直投影（核心优化：6-10ms）
    cv::Mat hist;
    cv::reduce(roi, hist, 0, cv::REDUCE_SUM, CV_32F); // 每列求和

    // 4. 平滑
    cv::GaussianBlur(hist, hist, cv::Size(1, 5), 0);

    // 5. 找左右峰值
    int mid = hist.cols / 2;
    double leftMaxVal, rightMaxVal;
    cv::Point leftMaxLoc, rightMaxLoc;
    cv::minMaxLoc(hist.colRange(0, mid), NULL, &leftMaxVal, NULL, &leftMaxLoc);
    cv::minMaxLoc(hist.colRange(mid, hist.cols), NULL, &rightMaxVal, NULL, &rightMaxLoc);
    rightMaxLoc.x += mid;

    // 6. 阈值判断 (Edge Projection Logic)
    // 255 * 20 pixels = 5100. If a line has >20 pixels in vertical column, it's a line.
    double threshold = 20.0 * 255.0; 
    
    // 7. 复用静态 LaneLine 对象（避免堆分配）
    static LaneLine left, right;
    left.valid = (leftMaxVal > threshold);
    right.valid = (rightMaxVal > threshold);
    
    // Draw on result
    if (left.valid) {
        cv::line(result, 
                 cv::Point(leftMaxLoc.x, roidRect.y), 
                 cv::Point(leftMaxLoc.x, roidRect.y + roidRect.height),
                 cv::Scalar(0, 255, 0), 2);
        left.pt1 = cv::Point(leftMaxLoc.x, roidRect.y);
        left.pt2 = cv::Point(leftMaxLoc.x, roidRect.y + roidRect.height);
    }
    if (right.valid) {
        cv::line(result, 
                 cv::Point(rightMaxLoc.x, roidRect.y), 
                 cv::Point(rightMaxLoc.x, roidRect.y + roidRect.height),
                 cv::Scalar(0, 255, 0), 2);
        right.pt1 = cv::Point(rightMaxLoc.x, roidRect.y);
        right.pt2 = cv::Point(rightMaxLoc.x, roidRect.y + roidRect.height);
    }
    
    // Calculate offset
    double offsetMeters = 0.0;
    if (left.valid && right.valid) {
        int carCenter = input.cols / 2;
        int laneCenter = (leftMaxLoc.x + rightMaxLoc.x) / 2;
        double offsetPixels = carCenter - laneCenter;
        offsetMeters = offsetPixels * 0.003; // 1px ≈ 3mm
        
        if (std::abs(offsetMeters) > 0.3) {
            controlLed(true);
            cv::putText(result, "WARNING!", cv::Point(input.cols/2 - 60, input.rows/2), 
                        cv::FONT_HERSHEY_SIMPLEX, 1.0, cv::Scalar(0, 0, 255), 2);
        } else {
            if (!isNightMode) controlLed(false);
        }
    } else {
        if (!isNightMode) controlLed(false);
    }

    emit laneFitted(left, right, offsetMeters);
}


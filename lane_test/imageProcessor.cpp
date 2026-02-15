#include "imageProcessor.h"
#include <QDebug>
#include<QDateTime>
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
    qDebug()<<"ImageProcess Initailizing...";
    int roidX = 0;
    int roidY = 150;
    int roidWidth = 320;
    // int roidhHeight = 240; // 原始值 240 导致 y+height (180+240=420) > image.rows (240)
    int roidhHeight = 90;     // 修正为 60 (240-180)，适配 320x240 分辨率
    roidRect = cv::Rect(roidX,roidY,roidWidth,roidhHeight);
    
    // Open LED device
    ledFd = open("/dev/camera_led", O_RDWR);
    if (ledFd < 0) {
        qDebug() << "Failed to open /dev/camera_led";
    } else {
        qDebug() << "LED device opened successfully";
        controlLed(false); // Ensure off at start
    }

    isInitialized = true;
    m_clahe = cv::createCLAHE(2.0, cv::Size(8,8));

}

imageProcessor::~imageProcessor(){
    if (ledFd >= 0) {
        controlLed(false);
        close(ledFd);
    }
    qDebug()<<"ImageProcess destroyed";
}



cv::Mat imageProcessor::process(const cv::Mat &input){
    if (input.empty()){
        return cv::Mat();
    }

    cv::Mat gray;
    // Handle different input formats
    if (input.type() == CV_8UC2) {
        // Reverting to UYVY as confirmed by script
        m_gray.create(input.size(), CV_8UC1); // 复用 buffer
        cv::cvtColor(input, m_gray, cv::COLOR_YUV2GRAY_UYVY); 
        gray = m_gray;
    } else if (input.channels() == 3) {
        m_gray.create(input.size(), CV_8UC1); // 复用 buffer
        cv::cvtColor(input, m_gray, cv::COLOR_BGR2GRAY);
        gray = m_gray;
    } else {
        gray = input; // 已经是灰度图，直接引用，不 clone
    }

    // Update ROI if image size changed
    if (gray.cols != m_lastCols || gray.rows != m_lastRows) {
        m_lastCols = gray.cols;
        m_lastRows = gray.rows;
        // Define ROI as bottom 1/4 of the image
        int newY = gray.rows * 3 / 4;
        int newH = gray.rows - newY;
        roidRect = cv::Rect(0, newY, gray.cols, newH);
        qDebug() << "Updated ROI to:" << roidRect.x << roidRect.y << roidRect.width << roidRect.height;
    }

    // Update night mode status using grayscale brightness
    checkNightMode(gray);

    if (!processEnable){
        return gray.clone();
    }

    cv::Mat workingGray = gray;
    
    // Apply Histogram Equalization if Night Mode is active to improve visibility
    if (isNightMode) {
        // cv::equalizeHist(workingGray, workingGray);
        m_clahe->apply(workingGray, workingGray); // 使用 CLAHE
        // Optional: Add text to indicate Night Mode
        cv::putText(workingGray, "Night Mode", cv::Point(workingGray.cols - 100, 20), 
                   cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(255), 1);
    }

    cv::Mat result;

    switch (processMode) {
    case 0:
        result = workingGray.clone();
        break;
    case 1:
        detectLaneBasic(workingGray, result);
        break;
    case 2:
    default:
        detectWithHough(workingGray, result);
        break;
    }

    emit processCompleted(result);
    return result;
}

// Modified to work on Gray image and return Mask
void imageProcessor:: detectLaneBasic(const cv::Mat &input, cv::Mat &result){
    // input is Gray
    cv::Mat processed;
    cv::GaussianBlur(input, processed, cv::Size(5,5), 0);
    cv::Mat edges = detectEdges(processed);
    
    // Return full edge map with ROI rectangle drawn
    result = edges.clone();
    cv::rectangle(result, roidRect, cv::Scalar(255), 1);
}

// Modified to work on Gray image and return Mask
void imageProcessor:: detectWithHough(const cv::Mat &input, cv::Mat &result){
    // input is Gray
    cv::Mat processed;
    cv::GaussianBlur(input, processed, cv::Size(5,5), 0);
    cv::Mat edges = detectEdges(processed);
    cv::Mat roi = extractROI(edges); // 320x60
    
    std::vector<cv::Vec4i> lines = detectLineWithHough(roi);
    
    // Return full original image with overlays
    result = input.clone();
    
    // Draw ROI rectangle
    cv::rectangle(result, roidRect, cv::Scalar(255), 1);
    
    // 把 ROI 里的 lines 聚成左右两类并拟合
    LaneLine left  = fitSingleLane(lines, true);
    LaneLine right = fitSingleLane(lines, false);

    // 画到全图
    if (left.valid && !left.curvePoints.empty())
        cv::polylines(result, left.curvePoints, false, cv::Scalar(255), 2, cv::LINE_AA);
    if (right.valid && !right.curvePoints.empty())
        cv::polylines(result, right.curvePoints, false, cv::Scalar(255), 2, cv::LINE_AA);

    // 计算车辆偏移（简单版：图像中心 - 车道中心）
    double offsetMeters = 0.0;
    if (left.valid && right.valid) {
        int carCenter = result.cols / 2;
        int laneCenter = (left.pt1.x + right.pt1.x) / 2;
        double offsetPixels = carCenter - laneCenter;   // 像素偏移
        offsetMeters = offsetPixels * 0.003;     // 按 1 px ≈ 3 mm 估算
        cv::putText(result, cv::format("Offset:%.2fm", offsetMeters),
                    cv::Point(10, 30), cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(255), 2);
    }
    
    emit laneFitted(left, right, offsetMeters);
}

// Modified signature to draw in-place on the mask
void imageProcessor::drawLines(cv::Mat &result, const std::vector<cv::Vec4i> &lines, int xOffset, int yOffset)
{
    if (!processEnable || result.empty()) {
        return;
    }

    std::vector<cv::Vec4i> leftLaneLines;
    std::vector<cv::Vec4i> rightLaneLines;

    for (size_t i = 0; i < lines.size(); ++i) {
        cv::Vec4i line = lines[i];
        int x1 = line[0];
        int y1 = line[1];
        int x2 = line[2];
        int y2 = line[3];

        double slope;
        if (x2 - x1 == 0) {
            slope = 999.0;
        } else {
            slope = static_cast<double>(y2 - y1) / static_cast<double>(x2 - x1);
        }
        if (std::fabs(slope) < 0.05) { // 降低斜率阈值
            continue;
        }

        int lineCenterX = (x1 + x2) / 2;
        // Note: lineCenterX is relative to ROI width (0-320), result.cols is 320.
        // So comparison is valid.
        
        // 暂时注释掉左右分区判断，先全画出来方便调试
        // if (slope < 0 && lineCenterX < result.cols / 2) {
            leftLaneLines.push_back(line);
            cv::line(result, cv::Point(x1 + xOffset, y1 + yOffset), cv::Point(x2 + xOffset, y2 + yOffset), cv::Scalar(255), 3, cv::LINE_AA);
        // } else if (slope > 0 && lineCenterX > result.cols / 2) {
        //     rightLaneLines.push_back(line);
        //     cv::line(result, cv::Point(x1 + xOffset, y1 + yOffset), cv::Point(x2 + xOffset, y2 + yOffset), cv::Scalar(255), 3, cv::LINE_AA);
        // }
    }

    if (!leftLaneLines.empty() || !rightLaneLines.empty()) {
        std::string status = "Lanes: ";
        if (!leftLaneLines.empty()) status += "Left ";
        if (!rightLaneLines.empty()) status += "Right";
        cv::putText(result, status,
                    cv::Point(10, result.rows - 10),
                    cv::FONT_HERSHEY_SIMPLEX,
                    0.5,
                    cv::Scalar(255),
                    1);
    }
}


std::vector<cv::Vec4i> imageProcessor:: detectLineWithHough(const cv::Mat &edges){
    m_lines.clear();

    // 应用霍夫变换检测直线
    // 参数说明：
    // edges: 输入边缘图像
    // lines: 输出直线
    // 1: rho的精度（像素）
    // CV_PI/180: theta的精度（弧度）
    // m_houghThreshold: 阈值，大于该值的线才被检测到
    // 50: 最小线长度
    // 10: 最大线间隔
    cv::HoughLinesP(edges, m_lines, 1, CV_PI/180, houghThreshold, 50, 10);
    return m_lines;

}
cv::Mat imageProcessor:: preprocessImage(const cv::Mat &input){
    cv::Mat processed;
    if (input.type() == CV_8UC2) {
        // Input is UYVY (YUV422), use optimized conversion to Gray
        cv::cvtColor(input, processed, cv::COLOR_YUV2GRAY_UYVY);
    } else if (input.channels()==3){
        cv::cvtColor(input,processed,cv::COLOR_BGR2GRAY);

    }else{
        processed = input.clone();
    }
    cv::GaussianBlur(processed,processed,cv::Size(5,5),0);
    return processed;
}
cv::Mat imageProcessor:: detectEdges(const cv::Mat &input){
    cv::Mat edges;
    cv::Canny(input ,edges,cannyLowThreshold,cannyHighThreshold);
    return edges;
}
cv::Mat imageProcessor:: extractROI(const cv::Mat &input){
    int x = std::max (0,roidRect.x);
    int y = std::max (0,roidRect.y);
    int width = std::min(input.cols - x,roidRect.width);
    int height = std::min(input.rows - y ,roidRect.height);
    if (width<=0 ||height<=0){
        return cv::Mat();
    }
    return input(cv::Rect(x, y, width, height));
}
//set agrv
void imageProcessor:: setCannyThresholds(int low,int high){
    if (low>=0&&high>=0 &&low<high){
        cannyLowThreshold = low;
        // 强制高阈值至少是低阈值的3倍，防止边缘断裂
        cannyHighThreshold = std::max(high, low * 3);
        
        emit parameterChanged();
        qDebug()<<"canny threshold updated"<<"low: "<<low<<"high:"<<cannyHighThreshold;

    }
}

void imageProcessor:: setHoughThresholds(int threshold){
    if (threshold > 0) {
        houghThreshold = threshold;
        emit parameterChanged();
        qDebug() << "HoughThresholds updated:" << threshold;
    }
}
void imageProcessor:: setProcessEnable(bool enable){
    processEnable = enable;
}
void imageProcessor:: setprocessMode(int mode){
    if (mode >= 0 && mode <= 2) {
       processMode = mode;
        qDebug() << "Process Mode :" << mode;
    }
}

void imageProcessor::getCurrentParameters(int &cannyLow, int &cannyHigh, int &HoughThreshold) const
{
    cannyLow = cannyLowThreshold;
    cannyHigh = cannyHighThreshold;
    HoughThreshold = houghThreshold;
}

void imageProcessor::checkNightMode(const cv::Mat &frame) {
    if (frame.empty()) return;

    // Calculate average brightness
    cv::Scalar meanScalar = cv::mean(frame);
    double brightness = meanScalar[0]; // Assuming Gray or single channel, or BGR mean

    // Debug brightness every 30 frames (approx 1 sec) to help tune thresholds
    static int debugCounter = 0;
    if (++debugCounter % 30 == 0) {
         qDebug() << "Current Brightness:" << brightness << "NightMode:" << isNightMode;
    }

    emit brightnessDetected(brightness);

    // Hysteresis thresholds
    const double NIGHT_THRESHOLD_ON = 40.0;
    const double NIGHT_THRESHOLD_OFF = 60.0;

    if (!isNightMode && brightness < NIGHT_THRESHOLD_ON) {
        isNightMode = true;
        qDebug() << "Night Mode ON (Brightness:" << brightness << ")";
        controlLed(true);
        emit nightModeChanged(true);
    } else if (isNightMode && brightness > NIGHT_THRESHOLD_OFF) {
        isNightMode = false;
        qDebug() << "Night Mode OFF (Brightness:" << brightness << ")";
        controlLed(false);
        emit nightModeChanged(false);
    }
}
LaneLine imageProcessor::fitSingleLane(const std::vector<cv::Vec4i>& lines, bool left)
{
    std::vector<cv::Point2f> pts;
    for (const auto& l : lines) {
        int x1 = l[0], y1 = l[1], x2 = l[2], y2 = l[3];
        double k = (static_cast<double>(y2 - y1)) / (x2 - x1 + 1e-6);
        
        if (left && k > -0.3) continue;
        if (!left && k < 0.3) continue;
        
        pts.emplace_back(x1, y1);
        pts.emplace_back(x2, y2);
    }
    
    LaneLine ll;
    if (pts.size() < 6) return ll; // 曲线拟合至少需要更多点

    // 二次曲线拟合: x = ay^2 + by + c
    // 构造矩阵 A 和 B
    cv::Mat A(pts.size(), 3, CV_32F);
    cv::Mat B(pts.size(), 1, CV_32F);
    for (size_t i = 0; i < pts.size(); ++i) {
        float y = pts[i].y;
        float x = pts[i].x;
        A.at<float>(i, 0) = y * y;
        A.at<float>(i, 1) = y;
        A.at<float>(i, 2) = 1.0f;
        B.at<float>(i, 0) = x;
    }

    cv::Mat X;
    if (!cv::solve(A, B, X, cv::DECOMP_SVD)) return ll;

    float a = X.at<float>(0);
    float b = X.at<float>(1);
    float c = X.at<float>(2);

    // 生成曲线点用于画图
    ll.curvePoints.clear();
    for (int y_roi = 0; y_roi <= roidRect.height; y_roi += 5) {
        int x_roi = a * y_roi * y_roi + b * y_roi + c;
        ll.curvePoints.push_back(cv::Point(x_roi + roidRect.x, y_roi + roidRect.y));
    }

    // 为了兼容之前的偏移计算，保留 pt1 (底部点)
    int y_bottom = roidRect.height;
    ll.pt1 = cv::Point(a * y_bottom * y_bottom + b * y_bottom + c + roidRect.x, y_bottom + roidRect.y);
    
    ll.valid = true;
    return ll;
}
void imageProcessor::controlLed(bool on) {
    if (ledFd < 0) return;
    
    char cmd = on ? '1' : '0';
    if (write(ledFd, &cmd, 1) != 1) {
        qDebug() << "Failed to write to LED device";
    }
}

#ifndef IMAGEPROCESSOR_H
#define IMAGEPROCESSOR_H

#include <QObject>
#include <QMutex>
#include <opencv2/opencv.hpp>
#include <vector>

// 车道线结构体 (保留，用于传递结果)
struct LaneLine {
    bool valid = false;
    cv::Point2i pt1, pt2;           // 直线端点 (拟合后的)
    std::vector<cv::Point> curvePoints; // 曲线点集 (实际上现在是直线的点集)
};

class imageProcessor : public QObject
{
    Q_OBJECT
public:
    explicit imageProcessor(QObject* parent = nullptr);
    ~imageProcessor();

    // 核心处理函数
    cv::Mat process(const cv::Mat &input);

    // 参数设置接口
    void setCannyThresholds(int low, int high);
    void setHoughThresholds(int threshold);
    void setProcessEnable(bool enable);
    void setprocessMode(int mode);
    void getCurrentParameters(int &cannyLow, int &cannyHigh, int &houghThreshold) const;

signals:
    void processCompleted(const cv::Mat &result);
    void parameterChanged();
    void brightnessDetected(double value);
    void nightModeChanged(bool isNight);
    void laneFitted(const LaneLine& left, const LaneLine& right, double offset);

private:
    // 内部处理函数
    void checkNightMode(const cv::Mat &frame);
    void detectWithHough(const cv::Mat &input, cv::Mat &result);
    void detectByProjection(const cv::Mat &input, cv::Mat &result); // New Projection Method
    void detectLaneBasic(const cv::Mat &input, cv::Mat &result);
    LaneLine fitSingleLane(const std::vector<cv::Vec4i>& lines, bool left, const cv::Rect& roi);
    void controlLed(bool on);

    // 算法参数
    int cannyLowThreshold;
    int cannyHighThreshold;
    int houghThreshold;
    bool processEnable;
    int processMode;
    bool isInitialized;
    bool isNightMode;

    // ROI 与 缓存
    cv::Rect roidRect; // 底部 ROI 区域
    QMutex m_roiMutex; // Protect ROI access
    
    // 【优化1】内存复用：避免每次 process 都分配新内存
    cv::Mat m_gray;    // 灰度图缓存
    cv::Mat m_edges;   // 边缘图缓存
    cv::Mat m_result;  // 结果图缓存 (BGR)
    
    // 【优化4】复用 HoughLinesP 的 vector
    std::vector<cv::Vec4i> m_leftLines;
    std::vector<cv::Vec4i> m_rightLines;
    // 【优化4】复用 fitSingleLane 的 vector
    std::vector<cv::Point2f> m_pts; 

    cv::Ptr<cv::CLAHE> m_clahe;
    int m_lastCols = 0;
    int m_lastRows = 0;

    // 硬件相关
    int ledFd;

    // 【优化2】平滑滤波历史记录 (用于 fitSingleLane)
    struct LaneHistory {
        float topX = 0;
        float btmX = 0;
        bool inited = false;
    };
    LaneHistory m_leftHist;
    LaneHistory m_rightHist;
};

Q_DECLARE_METATYPE(LaneLine)

#endif // IMAGEPROCESSOR_H

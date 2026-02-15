#ifndef IMAGEPROCESSOR_H
#define IMAGEPROCESSOR_H

#include <QObject>
#include <opencv2/opencv.hpp>
#include <iostream>
namespace cv {
    class VideoCapture;
    class Mat;
}

// 新增结构体：一条车道线
struct LaneLine {
    bool   valid = false;
    double slope = 0.0;      // 斜率（直线版保留）
    double intercept = 0.0;  // 截距（直线版保留）
    cv::Point2i pt1, pt2;    // 直线端点
    std::vector<cv::Point> curvePoints; // 曲线点集
};

class imageProcessor:public QObject
{
    Q_OBJECT
public:
    imageProcessor(QObject *parent= nullptr);
    ~imageProcessor();


    //process
    cv::Mat process(const cv::Mat &input);

    void detectLaneBasic(const cv::Mat &input, cv::Mat &result);

    void detectWithHough(const cv::Mat &input, cv::Mat &result);

    void drawLines(cv::Mat &result, const std::vector<cv::Vec4i> &lines, int xOffset = 0, int yOffset = 0);

    // 新增拟合入口
    LaneLine fitSingleLane(const std::vector<cv::Vec4i>& lines, bool left);

    //set agrv
    void setCannyThresholds(int low,int high);

    void setHoughThresholds(int threshold);
    void setProcessEnable(bool enable);
    void setprocessMode(int mode);
    void getCurrentParameters(int &cannyLow, int &cannyHigh, int &houghThreshold) const;
signals:
    void processCompleted(const cv::Mat &result);
    void parameterChanged();
    void brightnessDetected(double);
    void nightModeChanged(bool isNight);
    void laneFitted(const LaneLine& left, const LaneLine& right, double offset);

private:
    cv::Mat preprocessImage(const cv::Mat &input);
    cv::Mat detectEdges(const cv::Mat &input);
    cv::Mat extractROI(const cv::Mat &input);// Region of Interest

    std::vector<cv::Vec4i> detectLineWithHough(const cv::Mat &edges);
    void checkNightMode(const cv::Mat &frame);

private:
    std::vector<cv::Vec4i> m_lines;   // 复用，避免每帧构造

    int cannyLowThreshold;
    int cannyHighThreshold;
    int houghThreshold;
    bool processEnable;
    int processMode;
    bool isInitialized;

    cv:: Rect roidRect;
    cv::Mat m_gray;
    cv::Mat m_edges;
    cv::Ptr<cv::CLAHE> m_clahe;
    int m_lastCols = 0;
    int m_lastRows = 0;

    // Night Mode
    bool isNightMode;
    int ledFd; // File descriptor for LED
    void controlLed(bool on);

};

#endif // IMAGEPROCESSOR_H

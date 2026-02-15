#ifndef IMAGEPROCESSOR_H
#define IMAGEPROCESSOR_H

#include <QObject>
#include <opencv2/opencv.hpp>
#include <iostream>
namespace cv {
    class VideoCapture;
    class Mat;
}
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

    void drawLines(cv::Mat &result, const std::vector<cv::Vec4i> &lines);

    //set agrv
    void setCannyThresholds(int low,int high);

    void setHoughThresholds(int threshold);
    void setProcessEnable(bool enable);
    void setprocessMode(int mode);
    void getCurrentParameters(int &cannyLow, int &cannyHigh, int &houghThreshold) const;
signals:
    void processCompleted(const cv::Mat &result);
    void parameterChanged();

private:
    cv::Mat preprocessImage(const cv::Mat &input);
    cv::Mat detectEdges(const cv::Mat &input);
    cv::Mat extractROI(const cv::Mat &input);// Region of Interest

    std::vector<cv::Vec4i> detectLineWithHough(const cv::Mat &edges);

private:

    int cannyLowThreshold;
    int cannyHighThreshold;
    int houghThreshold;
    bool processEnable;
    int processMode;

    bool isInitialized;

    cv:: Rect roidRect;

};

#endif // IMAGEPROCESSOR_H

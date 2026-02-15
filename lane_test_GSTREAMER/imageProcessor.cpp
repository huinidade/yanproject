#include "imageProcessor.h"
#include <QDebug>
#include<QDateTime>
imageProcessor::imageProcessor(QObject* parent)
    :QObject(parent)
    ,cannyHighThreshold(50)
    ,cannyLowThreshold(150)
    ,houghThreshold(50)
    ,processEnable(true)
    ,processMode(2)
    ,isInitialized(false)
{
    qDebug()<<"ImageProcess Initailizing...";
    int roidX = 0;
    int roidY = 180;
    int roidWidth = 320;
    // int roidhHeight = 240; // 原始值 240 导致 y+height (180+240=420) > image.rows (240)
    int roidhHeight = 60;     // 修正为 60 (240-180)，适配 320x240 分辨率
    roidRect = cv::Rect(roidX,roidY,roidWidth,roidhHeight);
    isInitialized = true;

}



imageProcessor::~imageProcessor(){
    qDebug()<<"ImageProcess destroyed";
}



cv::Mat imageProcessor:: process(const cv::Mat &input){
    if(!processEnable||input.empty()){
        // If input is UYVY, convert to RGB for display if processing is disabled
        if (input.type() == CV_8UC2) {
            cv::Mat rgb;
            cv::cvtColor(input, rgb, cv::COLOR_YUV2RGB_UYVY);
            return rgb;
        }
        return input.clone();
    }
    cv::Mat result;
    
    // Prepare result image for drawing (must be RGB/BGR)
    if (input.type() == CV_8UC2) {
        cv::cvtColor(input, result, cv::COLOR_YUV2BGR_UYVY); // Convert to BGR for drawing
    } else {
        result = input.clone();
    }

    switch (processMode) {
    case 0:
        // Already converted above if needed
        break;
    case 1:
        detectLaneBasic(input, result); // Pass input and result buffer
        break;
    case 2:
        detectWithHough(input, result); // Pass input and result buffer
        break;
    default:
        break;
    }
    emit processCompleted(result);
    return result;
}

// Modified signature to accept result buffer
void imageProcessor:: detectLaneBasic(const cv::Mat &input, cv::Mat &result){
    if(!processEnable||input.empty()){
        return;
    }
    auto startTime = QDateTime::currentSecsSinceEpoch();
    // result is already prepared in process()
    cv::Mat processed = preprocessImage(input);
    cv::Mat edges = detectEdges(processed);
    cv::Mat roi = extractROI(edges);
    cv::Mat edgesColor;
    cv::cvtColor(roi,edgesColor,cv::COLOR_GRAY2BGR);
    edgesColor.setTo(cv::Scalar(0,255,255),roi!= 0);
    float alpha = 0.3f;
    
    // 使用实际截取到的 roi 尺寸，而不是原始的 roidRect 尺寸，防止越界
    int safeX = std::max(0, roidRect.x);
    int safeY = std::max(0, roidRect.y);
    cv::Rect destRect(safeX, safeY, edgesColor.cols, edgesColor.rows);

    // 确保 destRect 在 result 范围内 (双重保险)
    destRect = destRect & cv::Rect(0, 0, result.cols, result.rows);

    if (destRect.width > 0 && destRect.height > 0) {
        cv::addWeighted(result(destRect)
                        ,1.0f-alpha
                        ,edgesColor(cv::Rect(0,0,destRect.width, destRect.height)) // 确保源图像大小也匹配
                        ,alpha
                        ,0.0
                        ,result(destRect));
    }

    cv::rectangle(result,destRect,cv::Scalar(255,0,0),2); // 画出实际处理的区域

cv::putText(
    result,
    "Lane Detection",
    cv::Point(10, 30),  // 必须指定文字起始坐标
    cv::FONT_HERSHEY_SIMPLEX,
    0.7,
    cv::Scalar(255, 255, 255),
    2,
    cv::LINE_AA  // 或 cv::LINE_8
);    auto endTime = QDateTime::currentSecsSinceEpoch();
    auto processTime = endTime-startTime;
    std::string timeText = "Time:"+std::to_string(processTime)+"ms";
    cv::putText(result,timeText,cv::Point(10,60),cv::FONT_HERSHEY_SIMPLEX,0.5,cv::Scalar(0,255,0),1);
    qDebug()<<"The Detection of detectLaneBasic Lane already complete"<<processTime<<"ms";
    // return result; // Void function now

}

// Modified signature to accept result buffer
void imageProcessor:: detectWithHough(const cv::Mat &input, cv::Mat &result){
    if(!processEnable||input.empty()){
        return;
    }
    auto startTime = QDateTime::currentSecsSinceEpoch();
    // result is already prepared in process()
    cv::Mat processed = preprocessImage(input);
    cv::Mat edges = detectEdges(processed);
    cv::Mat roi = extractROI(edges);
    std::vector<cv::Vec4i> lines =detectLineWithHough(roi);
    drawLines(result,lines); // Modified drawLines to draw on result in-place
    cv::rectangle(result,roidRect,cv::Scalar(255,0,0),2);
    cv::putText(result, "Hough Lane Detection",
                cv::Point(10, 30),
                cv::FONT_HERSHEY_SIMPLEX,
                0.7,
                cv::Scalar(255, 255, 255),
                2);
    std::string linesText = "Lines"+std::to_string(lines.size());
    cv::putText(result,linesText
                ,cv::Point(10,36),
                cv::FONT_HERSHEY_SIMPLEX,
                0.5
                ,cv::Scalar(0,233,1),1);
    auto endTime = QDateTime::currentSecsSinceEpoch();
    auto processTime = endTime-startTime;
    std::string timeText = "Time:"+std::to_string(processTime)+"ms";
    cv::putText(result,timeText,cv::Point(10,60),cv::FONT_HERSHEY_SIMPLEX,0.5,cv::Scalar(0,255,0),1);
    qDebug()<<"The Detection of detectWithHough Lane already complete"<<processTime<<"ms";
    // return lanesImage; // Void function now


}

// Modified signature to draw in-place
void imageProcessor:: drawLines(cv::Mat &result, const std::vector<cv::Vec4i> &lines){
    if(!processEnable||result.empty()){
        return;
    }
    // cv::Mat result = input.clone(); // Don't clone, draw on input directly

    std::vector<cv::Vec4i> leftLaneLines;
    std::vector<cv::Vec4i> rightLaneLines;


    for (size_t i= 0; i<lines.size();i++){
        cv::Vec4d line = lines[i];
        int x1 = line[0];
        int y1 = line[1];
        int x2 = line[2];
        int y2 = line[3];

        double slope;
        if (x2-x1==0){
            slope = 999.0;

        }else{
            slope = (double)(y2-y1)/(double)(x2-x1);
        }
        if(fabs(slope)<0.1){
            continue;
        }
        int lineCenterX = (x1 + x2) / 2;
        if (slope<0 && lineCenterX<result.cols/2){
            //left
            leftLaneLines.push_back(line);
            cv::line(result,cv::Point(x1,y1+roidRect.y)
                     ,cv::Point(x2,y2+roidRect.y),
                     cv::Scalar(255,3,5),3,cv::LINE_AA);
        }else if (slope<0 && lineCenterX<result.cols/2) {
            //right
            rightLaneLines.push_back(line);
            cv::line(result,cv::Point(x1,y1+roidRect.y)
                     ,cv::Point(x2,y2+roidRect.y),
                     cv::Scalar(0,3,255),3,cv::LINE_AA);
        }
    }
    if (!leftLaneLines.empty()||!rightLaneLines.empty()){
        std::string status = "Lanes: ";
        if (!leftLaneLines.empty()) status += "Left ";
        if (!rightLaneLines.empty()) status += "Right";

        cv::putText(result, status,
                    cv::Point(10, result.rows - 20),
                    cv::FONT_HERSHEY_SIMPLEX,
                    0.7,
                    cv::Scalar(0, 255, 0),
                    2);
    }
    // return result;

}
std::vector<cv::Vec4i> imageProcessor:: detectLineWithHough(const cv::Mat &edges){
    std::vector<cv::Vec4i> lines;
    if (edges.empty()) {
        return lines;
    }
    // 应用霍夫变换检测直线
    // 参数说明：
    // edges: 输入边缘图像
    // lines: 输出直线
    // 1: rho的精度（像素）
    // CV_PI/180: theta的精度（弧度）
    // m_houghThreshold: 阈值，大于该值的线才被检测到
    // 50: 最小线长度
    // 10: 最大线间隔
    cv::HoughLinesP(edges, lines, 1, CV_PI/180, houghThreshold, 50, 10);
    return lines;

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
    cv::Rect safeRoi(x,y,width,height);
    return input(safeRoi).clone();
}
//set agrv
void imageProcessor:: setCannyThresholds(int low,int high){
    if (low>=0&&high>=0 &&low<high){
        cannyHighThreshold = high;
        cannyLowThreshold = low;
        emit parameterChanged();
        qDebug()<<"canny threshold updated"<<"low: "<<low<<"high:"<<high;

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

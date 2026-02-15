#include "imgageprocessor.h"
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
    int roidhHeight = 240;
    roidRect = cv::Rect(roidX,roidY,roidWidth,roidhHeight);
    isInitialized = true;

}



imageProcessor::~mgageProcessor(){
    qDebug()<<"ImageProcess destroyed";
}



cv::Mat imageProcessor:: process(const cv::Mat &input){
    if(!processEnable||input.empty()){
        return input.clone();
    }
    cv::Mat result;
    switch (processMode) {
    case 0:
        return input.clone();
        break;
    case 1:
        result = detectLaneBasic(input);
        break;
    case 2:
        result = detectWithHough(input);
        break;
    default:
        result = input.clone();
        break;
    }
    emit processCompleted(result);
}

cv::Mat imageProcessor:: detectLaneBasic(const cv:: Mat &input){
    if(!processEnable||input.empty()){
        return cv::Mat();
    }
    auto startTime = QDateTime::currentSecsSinceEpoch();
    cv::Mat result = input.clone;
    cv::Mat processed = preprocessImage(input);
    cv::Mat edges = detectEdges(processed);
    cv::Mat roi = extractROI(edges);
    cv::Mat edgesColor;
    cv::cvtColor(roi,edgesColor,cv::COLOR_GRAY2BGR);
    edgesColor.setTo(cv::Scalar(0,255,255),roi!= 0);
    float alpha = 0.3f;
    cv::addWeighted(result(cv::Rect(0,roidRect.y,result.cols,roidRect.height))
                    ,1.0f-alpha
                    ,edgesColor
                    ,alpha
                    ,0.0
                    ,result(cv::Rect(cv::Rect(0,roidRect.y,result.cols,roidRect.height))));
    cv::rectangle(result,roidRect,cv::Scalar(255,0,0),2);
    cv::putText(result,"Lane Detection",cv::FONT_HERSHEY_SIMPLEX,0.7,cv::Scalar(255,255,255),2);
    auto endTime = QDateTime::currentSecsSinceEpoch();
    auto processTime = endTime-startTime;
    std::string timeText = "Time:"+std::to_string(processTime)+"ms";
    cv::putText(result,timeText,cv::Point(10,60),cv::FONT_HERSHEY_SIMPLEX,0.5,cv::Scalar(0,255,0),1);
    qDebug()<<"The Detection of detectLaneBasic Lane already complete"<<processTime<<"ms";
    return result;

}

cv::Mat imageProcessor:: detectWithHough(const cv:: Mat &input){
    if(!processEnable||input.empty()){
        return cv::Mat();
    }
    auto startTime = QDateTime::currentSecsSinceEpoch();
    cv::Mat result = input.clone;
    cv::Mat processed = preprocessImage(input);
    cv::Mat edges = detectEdges(processed);
    cv::Mat roi = extractROI(edges);
    std::vector<cv::Vec4i> lines =detectLineWithHough(roi);
    cv::Mat lanesImage = drawLines(result,lines);
    cv::rectangle(lanesImage,roidRect,cv::Scalar(255,0,0),2);
    cv::putText(lanesImage, "Hough Lane Detection",
                cv::Point(10, 30),
                cv::FONT_HERSHEY_SIMPLEX,
                0.7,
                cv::Scalar(255, 255, 255),
                2);
    std::string linesText = "Lines"+std::to_string(lines.size());
    cv::putText(lanesImage,linesText,
                ,cv::Point(10,36),
                cv::FONT_HERSHEY_SIMPLEX,
                0.5
                ,cv::Scalar(0,233,1),1);
    auto endTime = QDateTime::currentSecsSinceEpoch();
    auto processTime = endTime-startTime;
    std::string timeText = "Time:"+std::to_string(processTime)+"ms";
    cv::putText(result,timeText,cv::Point(10,60),cv::FONT_HERSHEY_SIMPLEX,0.5,cv::Scalar(0,255,0),1);
    qDebug()<<"The Detection of detectWithHough Lane already complete"<<processTime<<"ms";
    return lanesImage;


}

cv:: Mat imageProcessor:: drawLines(const cv:: Mat &input, const std::vector<cv::Vec4i> &lines){
    if(!processEnable||input.empty()){
        return cv::Mat();
    }
    cv::Mat result = input.clone();

    std::vector<cv::Vec4i> leftLaneLines;
    std::vector<cv::Vec4i> rightLaneLines;


    for (size_t i= 0; i<lines.size();i++){
        cv::Vec4 line =lines[i];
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
        if (slope<0 && lineCenterX<input.cols/2){
            //left
            leftLaneLines.push_back(line);
            cv::line(result,cv::Point(x1,y1+roidRect.y)
                     ,cv::Point(x2,y2+roidRect.y),
                     cv::Scalar(255,3,5),3,cv::LINE_AA);
        }else if (slope<0 && lineCenterX<input.cols/2) {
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
    return result;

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
    cv::HoughLinesP(edges, lines, 1, CV_PI/180, m_houghThreshold, 50, 10);
    return lines;

}
cv::Mat imageProcessor:: preprocessImage(const cv::Mat &input){
    cv::Mat processed;
    if (input.channels()==3){
        cv::cvtColor(input,processed,cv::COLOR_BGR2GRAY);

    }else{
        processed = input.clone();
    }
    cv::GaussianBlur(processed,processed,cv::Size(5,5),0);
    return processed;
}
cv::Mat imageProcessor:: detectEdges(const cv::Mat &input){
    cv::Mat edges;
    cv::Canny(inp ,edge,cannyLowThreshold,cannyHighThreshold);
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
    m_processingEnabled = enabled;
}
void imageProcessor:: setprocessMode(int mode){
    if (mode >= 0 && mode <= 2) {
       setprocessMode = mode;
        qDebug() << "Process Mode :" << mode;
    }
}

void imageProcessor::getCurrentParameters(int &cannyLow, int &cannyHigh, int &HoughThreshold) const
{
    cannyLow = cannyLowThreshold;
    cannyHigh = cannyHighThreshold;
    HoughThreshold = houghThreshold;
}

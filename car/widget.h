#ifndef WIDGET_H
#define WIDGET_H
#include <QWidget>
#include <QTimer>
#include <QLabel>
#include <QVBoxLayout>
#include <QDebug>
#include "camera.h"



class Widget : public QWidget
{
    Q_OBJECT

public:
    explicit Widget(QWidget *parent = nullptr);
    ~Widget();

private slots:
    void captureFrame();

private:
    void initLayout();

    Camera *camera;
    QTimer *timer;
    QLabel *statusLabel;
    int frameCount = 0;
};
#endif // WIDGET_H
